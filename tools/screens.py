"""Screenshots of the panel's screens, with the demo room playing Home Assistant.

    python3 tools/screens.py OUTDIR [--panel CMD] [--only NAME ...]

For each screen, a headless panel starts with an input script and saves its
screen when the script ends; meanwhile this pairs with it and serves the demo
room. CI keeps the results, so a pull request shows what the screens look like.
"""

from __future__ import annotations

import argparse
import asyncio
import shlex
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

from nesto_client import DemoRoom, NestoClient

# Pairing and synchronisation happen in the first seconds; input starts after.
SETTLE = "w4000"

SCREENS = {
    "waiting": None,  # no Home Assistant at all
    "home": f"{SETTLE} w200",
    "home-fan": f"{SETTLE} r+5 w300",
    "home-scene": f"{SETTLE} r+4 w300",
    "light": f"{SETTLE} p r+2 w2500",
    "light-colour-temperature": f"{SETTLE} p p r-3 w2500",
    "climate": f"{SETTLE} r+2 p r+2 w2500",
    "climate-mode": f"{SETTLE} r+2 p p w300",
    "cover": f"{SETTLE} r+3 p r-2 w2500",
    "fan": f"{SETTLE} r+6 p r+2 w2500",
    "home-ceiling-fan": f"{SETTLE} r+6 p r+2 w2500 h w300",
    "home-lock": f"{SETTLE} r+7 w300",
    "lock": f"{SETTLE} r+7 p w300",
    "lock-unlock": f"{SETTLE} r+7 p r+1 w300",
    "home-media": f"{SETTLE} r+8 w300",
    "media": f"{SETTLE} r+8 p w300",
    "media-track": f"{SETTLE} r+8 p p p w300",
    "settings": f"{SETTLE} r+10 p w300",
    "settings-forget": f"{SETTLE} r+10 p r+1 p w300",
    "settings-info": f"{SETTLE} r+10 p r+3 p w500",
    "settings-info-ha": f"{SETTLE} r+10 p r+3 p w3500 r+7 w300",
    "settings-info-network": f"{SETTLE} r+10 p r+3 p w500 r+12 w300",
    # Wi-Fi, with the simulator's pretend networks: the list once scanned,
    # typing a password on the ring (letters, then the digits page), and
    # joining an open network.
    "wifi": f"{SETTLE} r+10 p r+2 p w2000",
    "wifi-keyboard": f"{SETTLE} r+10 p r+2 p w2000 r+2 p r+15 p r+3 p r-11 p r+4 w300",
    "wifi-keyboard-digits": f"{SETTLE} r+10 p r+2 p w2000 r+2 p r-3 p r+4 p w300",
    "wifi-joining": f"{SETTLE} r+10 p r+2 p w2000 r+3 p w300",
    "wifi-forget": f"{SETTLE} r+10 p r+2 p w2000 p w300",
    "accents": f"{SETTLE} r+1 w300",
    # The timeout below rests the display; the clock shows once the fade ends.
    "standby-analog": f"{SETTLE} w3500",
    "standby-digital": f"{SETTLE} w3500",
    "standby-digital-12h": f"{SETTLE} w3500",
    # A picture instead (PICTURES below), with the time over it.
    "standby-carousel": f"{SETTLE} w4000",
    # Notifications, sent right after synchronising (NOTICES below).
    "notice": f"{SETTLE} r+1 w300",
    "notice-open": f"{SETTLE} w300",  # the first button, as it pops up
    "notice-critical": f"{SETTLE} w300",
    # The selection stays on the light it was on; the entry is just above.
    "home-notifications": f"{SETTLE} r-1 w300",
    "notifications": f"{SETTLE} r-1 p r+1 w300",
}

# Settings for the screens that need some, as Home Assistant sends them.
# The standby clocks at 60% rather than the default 20%, so they show.
CONFIGS = {
    "standby-analog": {
        "display": {"timeout_s": 2},
        "standby": {"brightness": 60, "clock": {"seconds": True}},
    },
    "standby-digital": {
        "display": {"timeout_s": 2},
        "standby": {"brightness": 60, "clock": {"style": "digital", "seconds": True}},
    },
    "standby-digital-12h": {
        "display": {"timeout_s": 2},
        "standby": {"brightness": 60, "clock": {"style": "digital", "seconds": True}},
        "locale": {"hour12": True},
    },
    "standby-carousel": {
        "display": {"timeout_s": 2},
        "standby": {"mode": "carousel", "brightness": 60},
    },
}


def landscape() -> bytes:
    """A made-up picture for the carousel: an evening sky, a sun and hills."""
    import io

    from PIL import Image, ImageDraw

    image = Image.new("RGB", (320, 320))
    draw = ImageDraw.Draw(image)
    for y in range(320):  # deep blue at the top to orange at the horizon
        t = y / 220
        draw.line([(0, y), (319, y)], (int(30 + 215 * t), int(40 + 100 * t), int(110 - 60 * t)))
    draw.ellipse((185, 120, 255, 190), (255, 214, 120))
    draw.polygon(
        [(0, 230), (90, 180), (170, 225), (250, 190), (320, 220), (320, 320), (0, 320)],
        (40, 70, 50),
    )
    draw.polygon([(0, 270), (120, 235), (220, 265), (320, 245), (320, 320), (0, 320)], (25, 45, 35))
    out = io.BytesIO()
    image.save(out, "JPEG", quality=85)
    return out.getvalue()


# The carousel's pictures for the screens that show them.
PICTURES = {"standby-carousel": lambda: [("evening", landscape())]}

DOOR = {
    "nid": "door",
    "title": "Front door",
    "message": "Someone is at the door",
    "icon": "door",
    "priority": "high",
    "duration_s": 0,
    "actions": [{"id": "open", "label": "Open"}, {"id": "ignore", "label": "Ignore"}],
}
LEAK = {
    "nid": "leak",
    "title": "Water leak",
    "message": "The sensor under the kitchen sink is wet. Turn the water off at the main valve"
    " and check the pipes under the sink before using it again.",
    "icon": "water",
    "priority": "critical",
}
LOW = [
    {
        "nid": "wash",
        "title": "Washing machine",
        "message": "The wash has finished",
        "priority": "low",
    },
    {"nid": "bins", "message": "Bins go out tonight", "priority": "low"},
]

# Notifications for the screens that need some: each after so many seconds.
NOTICES = {
    "notice": [(0, DOOR)],
    "notice-open": [(0, DOOR)],
    "notice-critical": [(0, LEAK)],
    "home-notifications": [(0, n) for n in LOW],
    "notifications": [(0, n) for n in LOW],
}

# The "accents" screen gets a room of its own, named with letters beyond ASCII,
# so the fonts' coverage shows: Spanish, Esperanto, the degree sign.
ACCENTS = (
    "Salón comedor",
    [
        {
            "key": "a",
            "kind": "light",
            "name": "Lámpara del salón",
            "icon": "lamp",
            "features": {"brightness": True},
        },
        {"key": "b", "kind": "switch", "name": "Ĉambro ĝardeno"},
        {"key": "c", "kind": "sensor", "name": "Ŝranko ŭ", "features": {"unit": "°C"}},
    ],
    {"a": {"on": True, "brightness": 35}, "b": {"on": True}, "c": {"value": "21,5"}},
)


def free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


async def serve_demo(port: int, process: subprocess.Popen, name: str) -> None:
    """Pairs with the panel and serves the demo room until the panel exits."""
    for _ in range(100):
        try:
            client = await NestoClient.connect("127.0.0.1", port)
            break
        except OSError:
            await asyncio.sleep(0.1)
    else:
        raise RuntimeError("the panel never started listening")

    async def accept(code: str) -> bool:
        return True

    key = await client.pair(accept)
    await client.close()
    client = await NestoClient.connect("127.0.0.1", port)
    await client.authenticate(key)
    try:
        if name == "accents":
            await client.synchronise(*ACCENTS)
            while True:
                await client.receive()
        room = DemoRoom()
        room.config = CONFIGS.get(name)
        room.notices = NOTICES.get(name, [])
        if name in PICTURES:
            room.pictures = PICTURES[name]()
        await room.serve(client)
    except (asyncio.IncompleteReadError, ConnectionError):
        pass  # the panel saved its screenshot and quit


def take(name: str, script: str | None, out: Path, panel: list[str]) -> None:
    port = free_port()
    with tempfile.TemporaryDirectory() as state:
        command = [*panel, "--headless", "--no-mdns", "--port", str(port)]
        command += ["--state-dir", state, "--panel-id", "0a1b2c3d4e5f"]
        command += ["--script", script or "w1500", "--screenshot", str(out / f"{name}.png")]
        process = subprocess.Popen(command, stderr=subprocess.PIPE, text=True)
        if script:
            asyncio.run(serve_demo(port, process, name))
        _, log = process.communicate(timeout=60)
    if process.returncode != 0:
        sys.exit(f"{name}: the panel failed:\n{log}")
    print(f"{name}.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("outdir", type=Path)
    parser.add_argument("--panel", default="/build/sim/nesto", help="how to run the panel")
    parser.add_argument("--only", nargs="*", choices=sorted(SCREENS), help="only these screens")
    args = parser.parse_args()
    args.outdir.mkdir(parents=True, exist_ok=True)
    for name, script in SCREENS.items():
        if not args.only or name in args.only:
            take(name, script, args.outdir, shlex.split(args.panel))


if __name__ == "__main__":
    main()
