"""Package native REAPER video processor chains from the editable sources."""

import logging
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SOURCES = sorted((ROOT / "effects").glob("*.eel"))


def controls(source):
    """Read knob names and their default, minimum and maximum values in order."""
    knobs = {}
    for line in source.splitlines():
        if line.startswith("//@param"):
            match = re.fullmatch(r"//@param(\d+):(\w+) '[^']+' (.*)", line)
            if not match or int(match[1]) != len(knobs) + 1 or match[2] in knobs:
                raise ValueError(line)
            default, low, high, center, step = map(float, match[3].split())
            if not (low <= default <= high and low <= center <= high and step > 0):
                raise ValueError(line)
            knobs[match[2]] = (default, low, high)
    if not knobs:
        raise ValueError("Missing video parameters")
    return knobs


def package(path):
    """Embed the source and explicit starting knob positions for immediate playback."""
    source = path.read_text()
    defaults = " ".join(f"{values[0]:g}" for values in controls(source).values())
    code = "\n".join("|" + line for line in source.splitlines())
    return (
        "BYPASS 0 0 0\n"
        f'<VIDEO_EFFECT "Video processor" "{path.stem}"\n'
        f"<CODE\n{code}\n>\nCODEPARM {defaults}\n>\nWAK 0 0\n"
    )


if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO)
    output = ROOT / "FXChains"
    output.mkdir(exist_ok=True)
    for path in SOURCES:
        try:
            (output / (path.stem + ".RfxChain")).write_text(package(path))
            logging.info("event=packed effect=%r", path.stem)
        except (OSError, ValueError):
            logging.exception("event=pack_failed effect=%r", path.stem)
            raise
