#include <RF24.h>
#include <RF24_config.h>
#include <nRF24L01.h>
#include <printf.h>

#define CE_PIN  7
#define CSN_PIN 8

#define TIMEOUT_ENVIA        400  
#define TIMEOUT_RECEBE       400
#define BUTTON_DEBOUNCE      150
#define LONG_CLICK_DURATION 3000
#define BLINK_INTERVAL       350
#define BLINK_LOOP_INTERVAL 1300
#define TENTATIVAS_ENVIA      10

#define ADDR_GATEWAY  12 //plaquina do gateway
#define ADDR_PLAYER_1 26
#define ADDR_PLAYER_2  5

// Tipos de pacote
#define TYPE_ACK      1
#define TYPE_ERR      2
#define TYPE_PLAY     3
#define TYPE_POSITION 4

// [tipo;origem;destino;posição]
#define ID_TIPO      0
#define ID_ORIGEM    1
#define ID_DESTINO   2
#define ID_POSICAO   3
#define PAYLOAD_SIZE 4

RF24 radio(CE_PIN, CSN_PIN);

uint64_t address[2] = { 0x3030303030LL, 0x3030303030LL };

// !!!!!!!!!!!!!!! TROCAR DE ACORDO COM A PLACA
const byte MEU_ADDR = ADDR_PLAYER_1;

byte pacote[PAYLOAD_SIZE];

// Define o pino A0 com o nome 'botao'
const int botao = A0;

// Variáveis para controlar o estado do botão
bool estadoAnterior = HIGH; 
unsigned long tempoPressionado = 0;
bool comandoExecutado = false;
unsigned long ultimaMudanca = 0;

int posicao = -1;
int blinksRestantes = 0;
unsigned long ultimoBlink = 0;

bool radioReady = false;
unsigned long lastRadioCheck = 0;

void setup() {
  // Configura A0 como entrada e ativa o resistor pull-up interno
  // Com o INPUT_PULLUP, o pino fica em HIGH (1) por padrão e vai para LOW (0) quando pressionado
  pinMode(botao, INPUT_PULLUP);
  
  // Inicia a comunicação serial para ver o resultado no Monitor Serial
  Serial.begin(115200);
  while (!Serial) {
    //some boards need to wait to ensure access to serial over USB
  }

  if (!configureRadio()) {
   Serial.println(F("radio hardware is not responding!!"));
   return;
  }

  // For debugging info
  printf_begin();              // needed only once for printing details
  radio.printDetails();        // (smaller) function that prints raw register values
  radio.printPrettyDetails();  // (larger) function that prints human readable data
}

bool configureRadio() {
  lastRadioCheck = millis();

#if defined(FAILURE_HANDLING)
  radio.failureDetected = false;
#endif

  radioReady = radio.begin();
  if (!radioReady) return false;

  // because these examples are likely run with nodes in close proximity to
  // each other.
  radio.setPALevel(RF24_PA_MAX);  // RF24_PA_MAX is default.
  radio.setChannel(100);
  // save on transmission time by setting the radio to only transmit the
  // number of bytes we need to transmit a float
  radio.setPayloadSize(PAYLOAD_SIZE);
  radio.setAutoAck(false);
  radio.setCRCLength(RF24_CRC_DISABLED);
  radio.setDataRate(RF24_250KBPS);
  // set the TX address of the RX node into the TX pipe
  radio.openWritingPipe(address[0]);  // always uses pipe 0

  // set the RX address of the TX node into a RX pipe
  radio.openReadingPipe(0, address[1]);  // using pipe 1
  radio.startListening();
  return true;
}

bool serviceRadio() {
  bool failed = false;

#if defined(FAILURE_HANDLING)
  failed = radio.failureDetected;
#endif
  
  if (!failed && millis() - lastRadioCheck < 1000) return radioReady;
  lastRadioCheck = millis();

  if (!radioReady || failed || !radio.isChipConnected() || radio.getChannel() != 100 || 
      radio.getPayloadSize() != PAYLOAD_SIZE || radio.getDataRate() != RF24_250KBPS ||
      radio.getCRCLength() != RF24_CRC_DISABLED) {
    Serial.println(F("Reinicializando rádio.."));
    return configureRadio();
  }

  return true;
}

void envia(int tipo) {
  pacote[ID_TIPO]     = tipo;
  pacote[ID_ORIGEM]   = MEU_ADDR;
  pacote[ID_DESTINO]  = ADDR_GATEWAY;
  pacote[ID_POSICAO]  = posicao;

  unsigned int tentativasEnvio = 0;

  if (posicao < 0 || posicao > 8) {
    Serial.println("Selecione uma posição antes de enviar!");
    return;
  }

  while (tentativasEnvio < TENTATIVAS_ENVIA) {
    if (!serviceRadio()) {
      Serial.println(F("Radio indisponível"));
      return;
    }

    radio.stopListening();
    radio.flush_rx();
    radio.write(pacote, PAYLOAD_SIZE);
    radio.startListening();

    unsigned long tempo = millis();
    Serial.println(F("Pacote enviado! Aguardando ACK..."));
    while (millis() - tempo < TIMEOUT_ENVIA) {
      if (!radio.available()) continue;

      byte bufferRx[PAYLOAD_SIZE];
      radio.read(bufferRx, PAYLOAD_SIZE);
      
      if (bufferRx[ID_DESTINO] != MEU_ADDR ||
          bufferRx[ID_ORIGEM] != ADDR_GATEWAY ||
          bufferRx[ID_POSICAO] != posicao) continue;

      if (bufferRx[ID_TIPO] == TYPE_ACK) {
        Serial.println(F("Jogada confirmada!"));
        if (tipo == TYPE_PLAY) posicao = -1;
        return;
      }

      if (bufferRx[ID_TIPO] == TYPE_ERR) {
        Serial.println(F("Jogada rejeitada, tente novamente!"));
        if (tipo == TYPE_PLAY) posicao = -1;
        return;
      }
    }

    Serial.println(F("Reenviando a mesma jogada.."));
    tentativasEnvio++;
    delay(100 + MEU_ADDR); // evita colisão.
  }

  if(tentativasEnvio >= TENTATIVAS_ENVIA) Serial.println(F("Tentativas esgotadas, tente novamente!"));
}

void clique() {
   unsigned long agora = millis();
  // Lê o estado atual do botão
  bool estadoAtual = digitalRead(botao);

  if (estadoAnterior == LOW && !comandoExecutado && (agora - tempoPressionado >= LONG_CLICK_DURATION)) {
    comandoExecutado = true;
    envia(TYPE_PLAY);
  }

   // Verifica se o botão continua pressionado
  if (estadoAtual != estadoAnterior && (agora - ultimaMudanca >= BUTTON_DEBOUNCE)) {
    // Atualiza o estado anterior para a próxima leitura
    estadoAnterior = estadoAtual;
    ultimaMudanca = agora;

    // 'LOW' (pressionado)
    if (estadoAtual == LOW) {
      tempoPressionado = agora;
      comandoExecutado = false;

    } else {
        if(!comandoExecutado){
          posicao++;
          if (posicao > 8){
            posicao = 0;
          }

          envia(TYPE_POSITION);
          Serial.println(posicao);
          Serial.flush();
        }
    }
  }
}

void loop() {
  serviceRadio();
  clique();
}
