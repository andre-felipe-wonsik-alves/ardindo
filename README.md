# Tópicos Especiais em Interfaces Computacionais

## Resumo do projeto

Consiste em estabelecer uma comunicação entre 3 _arduinos_, usando a seguinte topologia:

```mermaid
flowchart TD
    A[Arduino 1] <-->|Comunicam| B(Arduino 2)
    C[Arduino 3] <-->|Comunicam| B(Arduino 2)
    B[Arduino 2] --> |Repassa| D(Computador)
```

## Nosso trabalho

Seguindo essa estrutura como base, pensamos em fazer um jogo da velha. Seu desenho consiste em:

```mermaid
flowchart TD
    P1[Jogador 1] <-->|RF24| GW[Gateway]
    P2[Jogador 2] <-->|RF24| GW
    GW -->|Mensagem pela porta serial| SERIAL_MONITOR[Monitor Python]
    SERIAL_MONITOR -->|POST /board e /player| API[API Flask]
    SERIAL_MONITOR -->|POST /position| API
    FRONTEND[Interface web] -->|GET /state| API
```

### Fluxo de uma jogada

```mermaid
flowchart TD
    CURTO[Clique curto] --> POS[Enviar TYPE_POSITION]
    POS --> PREVIEW[Gateway envia seleção pela serial]
    PREVIEW --> MONITOR_POS[Monitor envia POST /position]
    MONITOR_POS --> API_POS[API guarda player e position]
    API_POS --> FRONTEND_POS[Frontend mostra uma prévia semitransparente]
    SELECIONA[Selecionar posição de 0 a 8] --> SEGURA[Segurar o botão por 3 segundos]
    SEGURA --> PLAY[Jogador envia TYPE_PLAY]
    PLAY --> GW[Gateway recebe o payload de 4 bytes]
    GW --> ENCERRADA{Partida encerrada?}
    ENCERRADA -->|Sim| ERR_FIM[TYPE_ERR - partida encerrada]
    ENCERRADA -->|Não| DESTINO{Destino 12 e origem 26 ou 5?}
    DESTINO -->|Não| IGNORA[Pacote ignorado]
    DESTINO -->|Sim| REPETIDA{Já existe o mesmo símbolo na posição?}
    REPETIDA -->|Sim| ACK_REPETIDO[ACK de retransmissão]
    REPETIDA -->|Não| TURNO{Origem corresponde ao turno atual?}
    TURNO -->|Não| ERR_TURNO[TYPE_ERR - fora de turno]
    TURNO -->|Sim| CASA{Posição válida e casa vazia?}
    CASA -->|Não| ERR_CASA[TYPE_ERR - posição inválida]
    CASA -->|Sim| APLICAR[Aplicar X ou O]
    APLICAR --> ACK[Enviar TYPE_ACK]
    ACK --> FIM{Vitória ou empate?}
    FIM -->|Sim| ENCERRA[gameOver = true]
    FIM -->|Não| ALTERNA[Alternar isPlayerOne]
    ENCERRA --> SERIAL[Gateway envia estado pela serial]
    ALTERNA --> SERIAL
    SERIAL --> MONITOR[Monitor Python lê e normaliza]
    MONITOR --> BOARD[POST /board]
    MONITOR --> PLAYER[POST /player]
    BOARD --> API[API Flask atualiza tabuleiro]
    PLAYER --> API
    FRONTEND_REQ[Frontend] -->|GET /state| API
```

Os pacotes enviados pelas placas do jogador têm quatro bytes:

```text
[tipo, origem, destino, posição]
```

Os quatro campos têm tamanho fixo de um byte cada:

| Campo | Significado |
|---|---|
| Tipo | `1 = ACK`, `2 = ERR`, `3 = PLAY`, `4 = POSITION` |
| Origem | `26` para jogador 1 ou `5` para jogador 2 |
| Destino | `12` para o gateway |
| Posição | Casa selecionada, de `0` a `8` |

O firmware identifica o jogador pela origem. Não existe campo separado de jogador no payload.

Cada clique curto envia `TYPE_POSITION`. O gateway só confirma com `ACK` e envia a seleção pela serial se for a vez daquele jogador; fora de turno, responde `ERR` e não atualiza a prévia. A API publica a seleção válida em `selection`, e o frontend mostra `X` ou `O` em transparência na casa vazia selecionada.

Ao manter o botão pressionado por três segundos, o jogador envia `TYPE_PLAY`. O jogador aguarda até 400 ms por um pacote válido. Se recebe `ACK`, informa confirmação; se recebe `ERR`, informa rejeição. Sem resposta válida, o firmware tenta reenviar até 10 vezes.

### Vitória, empate e reinício

```mermaid
flowchart TD
    JOGADA[Jogada válida aplicada] --> X_O{Símbolo atual formou uma linha?}
    X_O -->|Não| EMPATE{Todas as casas estão preenchidas?}
    X_O -->|Sim| VITORIA[gameOver = true]
    EMPATE -->|Não| TURNO[Alternar isPlayerOne]
    EMPATE -->|Sim| EMPATE_OK[gameOver = true]
    VITORIA --> SERIAL_V[Gateway envia estado pela serial]
    EMPATE_OK --> SERIAL_E[Gateway envia estado pela serial]
    TURNO --> SERIAL_T[Gateway envia estado pela serial]
    SERIAL_V --> MONITOR[Monitor envia /board e /player]
    SERIAL_E --> MONITOR
    SERIAL_T --> MONITOR
    MONITOR --> API[API recalcula winner, draw e score]
    FRONTEND_REQ[Frontend] -->|GET /state| API
```

#### Reinício

```mermaid
sequenceDiagram
    participant F as Frontend
    participant A as API Flask
    participant M as Monitor Python
    participant G as Gateway Arduino

    F->>A: POST /reset
    A->>A: Limpa board, player, winner e draw
    A->>A: Preserva o placar
    A->>A: Define reset_requested = true

    loop A cada 100 ms
        M->>A: GET /reset/status
        A-->>M: reset true ou false
    end

    alt reset = true
        M->>G: Escreve RESET pela porta serial
        M->>A: POST /reset/ack
        A->>A: Define reset_requested = false
        G->>G: Limpa board com "-"
        G->>G: Define isPlayerOne = true
        G->>G: Define gameOver = false
        G->>M: Envia estado vazio pela serial
        M->>A: POST /board
        M->>A: POST /player
        A->>A: Normaliza "-" para ""
    end

    loop A cada 500 ms
        F->>A: GET /state
        A-->>F: Estado e placar atualizados
    end
```

No reset:

- A API limpa o estado da partida imediatamente e preserva o placar.
- O monitor consulta `/reset/status` a cada 100 ms.
- Ao encontrar `reset: true`, o monitor escreve `RESET\n` pela serial.
- Em seguida, o monitor chama `/reset/ack`; essa chamada apenas limpa `reset_requested`.
- `/reset/ack` não confirma diretamente que o gateway recebeu ou concluiu o reset.
- O gateway limpa o tabuleiro com `-`, volta o turno para o jogador 1 e desativa `gameOver`.
- Quando o gateway envia o estado pela serial, o monitor publica `/board` e `/player` na API.
- O estado vazio recebido com `-` é normalizado pela API para `""`, evitando vitória ou empate falso.

## Estrutura da comunicação serial

Após uma jogada válida ou um reset, o gateway envia uma linha pseudo-JSON pela porta serial:

```text
{board: [["-","-","-"],["-","-","-"],["-","-","-"]], isPlayerOne: true, winner: null, draw: false}
```

O monitor usa uma expressão regular para colocar aspas nas chaves e converter a linha com `json.loads()`. Depois envia:

```text
POST /board  -> matriz 3x3
POST /player -> booleano
POST /position -> {player, position}
```

Os dois campos `winner` e `draw` produzidos pelo gateway são ignorados pelo parser. A API recalcula esses dados a partir do tabuleiro.

Na seleção, o gateway envia uma linha separada:

```text
{type: "POSITION", player: 1, position: 4}
```

O parser cria uma requisição `PositionRequest`, que é enviada por `POST /position`. A API valida `player` (1 ou 2) e `position` (0 a 8), e o frontend mostra a prévia somente em uma casa vazia e enquanto não houver vitória ou empate.

O Flask mantém o estado e o placar apenas na memória do processo. Reiniciar a API apaga o tabuleiro, o turno, o vencedor e o placar.

## Frontend

O navegador não recebe eventos em tempo real de WebSocket ou SSE.

Ele chama `GET /state` imediatamente após carregar e repete a consulta a cada 500 ms. A resposta atualiza:

- as nove casas;
- o jogador ativo;
- vitória ou empate;
- placar do jogador 1;
- placar do jogador 2;
- quantidade de empates.
- a posição selecionada, exibida como prévia do símbolo;

O botão Reiniciar envia `POST /reset`. As casas não são clicáveis; todas as jogadas são enviadas pelos botões físicos das placas dos jogadores.

## Como executar

### Monitor serial

Na raiz do projeto, crie o ambiente virtual e instale as dependências:

```bash
make install
```

Em outro terminal, execute a API Flask:

```bash
make run-api
```

Depois, execute o monitor serial na raiz do projeto:

```bash
make run
```

A API ficará disponível em `http://localhost:5000`.

O monitor usa a porta fixa `/dev/ttyUSB0` e não faz detecção automática de outras portas. Em sistemas que exibam o Arduino como `/dev/ttyACM0`, ajuste o campo `port` em `src/backend/serial/main.py` ou libere outro dispositivo USB conforme necessário.

## Uso de IA

Durante o projeto, houve o uso de LLMs para o desenvolvimento de alguns trechos de código. Especificamente:

1. Expressão regular no arquivo `src/backend/serial/ttt_parser.py`
2. Métodos `_sendSerial()` e `_handleSerialReset()` no `src/backend/gateway.ino/gateway.ino.ino`
3. Base da página html `src/frontend/index.html` e estilização `src/frontend/style.css`
4. Explicado como utilizar o Flask e criar suas rotas no `src/backend/api/api.py` e utilizar as mesmas no script do `src/frontend/index.html`

## Referências

Monitor de porta serial - [https://rahulsreedharan.medium.com/serial-port-programming-on-linux-using-python-and-pyserial-54f052f9f714](https://rahulsreedharan.medium.com/serial-port-programming-on-linux-using-python-and-pyserial-54f052f9f714)
