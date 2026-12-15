"""End-to-end: the standby carousel (PROTOCOL.md section 15).

With standby.mode "carousel", the panel asks Home Assistant for a picture at
a time once it rests, shows each for the interval, falls back to the clock
when there are none, and passes over a picture it can't decode.
"""

from __future__ import annotations

import io
from pathlib import Path

from PIL import Image
from test_display import serve

CAROUSEL = {
    "display": {"timeout_s": 2},
    "standby": {"mode": "carousel", "carousel": {"interval_s": 5}},
}


def jpeg(colour: tuple[int, int, int], size: tuple[int, int] = (320, 320)) -> bytes:
    out = io.BytesIO()
    Image.new("RGB", size, colour).save(out, "JPEG", quality=80)
    return out.getvalue()


def test_the_carousel_goes_round_the_pictures(tmp_path: Path) -> None:
    pictures = [("red", jpeg((200, 0, 0))), ("green", jpeg((0, 200, 0)))]
    room, lines = serve(tmp_path, "w100", seconds=16, config=CAROUSEL, pictures=pictures)
    requests = room.image_requests
    # At rest after 2 s: the first right away, then one 5 s before each is
    # due, round the list.
    assert len(requests) >= 3
    assert [r.get("after") for r in requests[:3]] == [None, "red", "green"]
    assert all(r["source"] == "carousel" for r in requests)
    assert all((r["width"], r["height"]) == (320, 320) for r in requests)
    assert any("standby picture red shown" in line for line in lines)
    assert not any("standby clock shown" in line for line in lines)


def test_a_smaller_picture_is_shown_too(tmp_path: Path) -> None:
    pictures = [("small", jpeg((0, 0, 200), (200, 120)))]
    _, lines = serve(tmp_path, "w100", seconds=6, config=CAROUSEL, pictures=pictures)
    assert any("standby picture small shown" in line for line in lines)


def test_without_pictures_standby_shows_the_clock(tmp_path: Path) -> None:
    # None: an older Home Assistant, which doesn't know the request.
    for pictures, code in (([], "no_images"), (None, "unknown_type")):
        (tmp_path / code).mkdir()
        room, lines = serve(tmp_path / code, "w100", seconds=6, config=CAROUSEL, pictures=pictures)
        assert len(room.image_requests) == 1  # the next try is a minute later
        assert any(f"no pictures from Home Assistant ({code})" in line for line in lines)
        assert any("standby clock shown" in line for line in lines)


def test_a_picture_it_can_t_decode_is_passed_over(tmp_path: Path) -> None:
    pictures = [
        ("broken", b"\xff\xd8 not really a JPEG"),
        ("big", jpeg((10, 10, 10), (400, 300))),
        ("good", jpeg((0, 0, 200))),
    ]
    room, lines = serve(tmp_path, "w100", seconds=16, config=CAROUSEL, pictures=pictures)
    assert [r.get("after") for r in room.image_requests[:3]] == [None, "broken", "big"]
    assert any("picture broken can't be shown" in line for line in lines)
    big = "picture big can't be shown: 400x300 is bigger than 320x320"
    assert any(big in line for line in lines)
    assert any("standby picture good shown" in line for line in lines)


def test_the_clock_mode_asks_for_nothing(tmp_path: Path) -> None:
    config = {"display": {"timeout_s": 2}}
    pictures = [("red", jpeg((1, 2, 3)))]
    room, lines = serve(tmp_path, "w100", seconds=5, config=config, pictures=pictures)
    assert room.image_requests == []
    assert any("standby clock shown" in line for line in lines)
