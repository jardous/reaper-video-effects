"""Render a bounded video selection with Bloodshot and retain the source audio."""

import json
import logging
import math
import os
import subprocess
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

ENGINE = Path.home() / "Projects/bloodshot/target/bloodshot"


def effect(name, strength):
    """Map a percentage to one supported Bloodshot effect."""
    if not 0 < strength <= 100:
        raise ValueError("Strength must be above 0 and at most 100")
    mix = strength / 100
    return {
        "warm": {"type": "grade", "kelvin": 6500 + 5000 * mix},
        "cool": {"type": "grade", "kelvin": 6500 - 3500 * mix},
        "lift": {"type": "grade", "stops": 2 * mix},
        "contrast": {"type": "grade", "contrast": 1 + mix},
        "blur": {"type": "blur", "radius": 30 * mix},
        "grain": {"type": "film_grain", "amount": mix, "luma": 0.06},
    }[name]


def probe(path):
    """Inspect video timing and audio availability before modifying the timeline."""
    result = subprocess.check_output(["/usr/bin/ffprobe", "-v", "error", "-show_streams",
                                      "-of", "json", str(path)])
    streams = json.loads(result)["streams"]
    video = next(s for s in streams if s["codec_type"] == "video")
    return video, any(s["codec_type"] == "audio" for s in streams)


def render(source, dest, start, duration, name, strength, *extra):
    """Publish a new take only after validating the frame count and audio streams."""
    if len(extra) % 2:
        raise ValueError("Missing effect strength")
    settings = [effect(name, strength)]
    for index in range(0, len(extra), 2):
        settings.append(effect(extra[index], float(extra[index + 1])))
    if dest.exists() or start < 0 or duration <= 0:
        raise ValueError("Invalid trim or output already exists")
    video, audio = probe(source)
    rate = Fraction(video["avg_frame_rate"])
    if rate <= 0 or rate != Fraction(video["r_frame_rate"]):
        raise ValueError("Use constant frame rate footage")
    first = round(start * rate)
    count = math.ceil(duration * rate - 1e-7)
    if first + count > int(video["nb_frames"]):
        raise ValueError("Selection extends beyond the source video")
    project = {
        "version": 1, "size": [video["width"], video["height"]], "rate": str(rate),
        "media": {"src1": "source.mp4"},
        "clips": [{"id": "clip1", "src": "src1", "track": 0, "at": 0,
                   "in": first, "duration": count, "effects": settings}],
    }
    logging.info("event=render effects=%s frames=%d", settings, count)
    with tempfile.TemporaryDirectory(dir=dest.parent) as folder:
        root = Path(folder)
        (root / "source.mp4").symlink_to(source.resolve(strict=True))
        (root / "cut.json").write_text(json.dumps(project))
        # Bloodshot compiles its render helper on demand in a source checkout.
        env = dict(os.environ, WGPU_HOME=str(ENGINE.parent / "wgpu-29"))
        subprocess.run([ENGINE, "project", "render", "cut.json", "-o", "video.mp4"],
                       cwd=root, check=True, env=env)
        # Preserve source timing on audio independently of frame-rounded video edits.
        cmd = ["/usr/bin/ffmpeg", "-v", "error", "-i", "video.mp4"]
        if audio:
            cmd += ["-ss", str(start), "-t", str(duration), "-i", str(source.resolve())]
        cmd += ["-map", "0:v:0", "-c:v", "copy"]
        if audio:
            cmd += ["-map", "1:a:0", "-c:a", "aac", "-b:a", "256k"]
        subprocess.run(cmd + ["take.mp4"], cwd=root, check=True)
        output, has_audio = probe(root / "take.mp4")
        if int(output["nb_frames"]) != count or audio != has_audio:
            raise RuntimeError("Unexpected frame count or missing audio")
        dest.hardlink_to(root / "take.mp4")
    logging.info("event=complete file=%r", str(dest))


if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO)
    try:
        src, out, offset, length, preset, amount, *extra = sys.argv[1:]
        render(Path(src), Path(out), float(offset), float(length), preset, float(amount), *extra)
    except Exception:
        logging.exception("event=render_failed")
        sys.exit(1)
