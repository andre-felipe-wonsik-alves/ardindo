import json
import re

from model.ttt_request import PlayRequest, PositionRequest, TTTRequest


def parse_message(raw: str) -> TTTRequest | None:
    """Recebe uma string vinda da serial e tenta montar um TTTRequest."""
    try:
        normalized = _normalize(raw.strip())
        data = json.loads(normalized)

        event = data["type"]

        if event == "POSITION":
            player = data["player"]
            position = data["position"]
            if type(player) is not int or player not in (1, 2):
                raise ValueError("player deve ser 1 ou 2")
            if type(position) is not int or not 0 <= position <= 8:
                raise ValueError("position deve estar entre 0 e 8")
            return PositionRequest(event=event, player=player, position=position)

        if event == "PLAY":
            board = data["board"]
            player = data["isPlayerOne"]
            if type(player) is not bool:
                raise ValueError("isPlayerOne deve ser booleano")
            return PlayRequest(event=event, board=board, player=player)

        raise ValueError(f"tipo de mensagem desconhecido: {event!r}")

    except (KeyError, ValueError, TypeError) as error:
        print(f"[ PARSER ] Mensagem inválida ignorada: {error!r}  |  raw={raw!r}")
        return None


def _normalize(raw: str) -> str:
    """Adiciona aspas nas chaves sem aspas para tornar o JSON válido."""
    return re.sub(r'(?<!["\w])(\w+)(?=\s*:)', r'"\1"', raw)