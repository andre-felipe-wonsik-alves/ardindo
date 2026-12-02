
from dataclasses import dataclass
from typing import Literal


@dataclass
class PositionRequest:
    event: Literal["POSITION"]
    player: int
    position: int


@dataclass
class PlayRequest:
    event: Literal["PLAY"]
    board: list[list[str]]
    player: bool


TTTRequest = PositionRequest | PlayRequest
