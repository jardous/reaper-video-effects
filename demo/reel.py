"""Produce a silent 22-second comparison reel from real Bloodshot renders."""

import logging
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from render_take import probe, render

W, H, FPS = 1280, 720, 24
SHOTS = [("warm", 60), ("cool", 90), ("contrast", 70),
         ("lift", 60), ("grain", 100), ("blur", 48)]
MINT = "#abff68"
WHITE = "#f4f4ed"
BLACK = "#0e1114"
FONT = Path("/usr/share/fonts/liberation")
TITLE = ImageFont.truetype(FONT / "LiberationSans-Bold.ttf", 106)
HEAD = ImageFont.truetype(FONT / "LiberationSans-Bold.ttf", 62)
BODY = ImageFont.truetype(FONT / "LiberationSans-Regular.ttf", 30)
LABEL = ImageFont.truetype(FONT / "LiberationMono-Regular.ttf", 20)
FF = ["ffmpeg", "-nostdin", "-v", "error", "-threads", "4"]


def ease(t):
    """Keep the wipe stationary at both ends for a clear comparison."""
    t = min(1, max(0, t))
    return t * t * (3 - 2 * t)


def divider(frame):
    """Reveal the processed right side, pausing at a balanced split."""
    position = 1 - 0.5 * ease(frame / 15) - 0.5 * ease((frame - 33) / 15)
    return round(W * position)


def decode(path, first, count):
    """Read an exact clip segment as RGB, failing on a truncated frame."""
    data = subprocess.check_output(FF + ["-ss", str(first / FPS), "-i", str(path),
        "-frames:v", str(count), "-f", "rawvideo", "-pix_fmt", "rgb24", "-"])
    size = W * H * 3
    if len(data) != count * size:
        raise ValueError(f"Short decode: {path}")
    return [Image.frombytes("RGB", (W, H), data[i:i+size]) for i in range(0, len(data), size)]


def plate(frame, alpha):
    """Darken the footage behind the opening and closing typography."""
    return Image.blend(frame, Image.new("RGB", frame.size, BLACK), alpha)


def intro(still, index):
    """Open on a slow push into the source frame."""
    margin = round(32 * index / 72)
    image = plate(still.crop((margin, margin*9//16, W-margin, H-margin*9//16)).resize((W,H)), .52)
    draw = ImageDraw.Draw(image)
    shift = round(65 * (1 - ease(index / 15)))
    draw.rectangle((66, 122, 66+round(135*ease(index/16)), 130), MINT)
    draw.text((66, 155), "REAPER   /   VIDEO EDITING                                PROOF OF CONCEPT", MINT, LABEL)
    draw.text((60+shift, 229), "BLOODSHOT", WHITE, TITLE)
    draw.text((63+shift, 353), "Six effects. One guitar.", WHITE, HEAD)
    draw.text((66, 598), "ORIGINAL  /  PROCESSED                                 VULKAN   +   FFMPEG 9.1", WHITE, LABEL)
    return image


def compare(original, processed, shot, index):
    """Keep both halves pixel-aligned and label the active effect."""
    x = divider(index)
    image = processed.copy()
    if x:
        image.paste(original.crop((0, 0, x, H)), (0, 0))
    draw = ImageDraw.Draw(image, "RGBA")
    if 0 < x < W:
        draw.rectangle((x-1, 0, x+1, H), MINT)
    if x >= 220:
        draw.rectangle((44, 37, 196, 79), BLACK)
        draw.text((61, 46), "ORIGINAL", WHITE, LABEL)
    if W-x >= 244:
        draw.rectangle((1036, 37, 1236, 79), MINT)
        draw.text((1064, 46), "BLOODSHOT", BLACK, LABEL)
    name, amount = SHOTS[shot]
    draw.rectangle((0, 567, W, H), (8, 10, 13, 218))
    draw.text((47, 598), f"0{shot+1} / 06", MINT, LABEL)
    draw.text((180, 589), name.upper(), WHITE, HEAD)
    draw.text((1230, 627), f"STRENGTH   {amount}%", WHITE, BODY, anchor="rm")
    for i in range(6):
        left = 48 + i*198
        draw.rectangle((left, 685, left+190, 689), "#505355")
        fill = 1 if i < shot else (index+1)/60 if i == shot else 0
        if fill:
            draw.rectangle((left, 685, left+round(190*fill), 689), MINT)
    return image


def outro(stills, index):
    """Show the six processed frames and the confirmed take workflow."""
    image = Image.new("RGB", (W, H), BLACK)
    draw = ImageDraw.Draw(image)
    draw.text((48, 34), "REAPER   /   BLOODSHOT                                     PROOF OF CONCEPT", MINT, LABEL)
    draw.text((44, 80), "Keep the original take.", WHITE, HEAD)
    for i, still in enumerate(stills):
        x, y = 48 + i%3*396, 185 + i//3*180
        card = still.crop((0, 120, W, 600)).resize((384, 144))
        image.paste(plate(card, 1-ease((index-i*2)/8)), (x,y))
        draw.rectangle((x, y+107, x+134, y+144), BLACK)
        draw.text((x+7, y+113), SHOTS[i][0].upper(), MINT, LABEL)
    draw.text((48, 557), "Render as a new take. Press T to compare. Undo to revert.", WHITE, BODY)
    draw.text((48, 653), "AI-GENERATED FOOTAGE   /   REAL BLOODSHOT RENDERS   /   REAPER TAKE TEST PASSED", MINT, LABEL)
    return image


def build(source, output):
    """Retain only the finished H.264 reel, with no soundtrack or embedded audio."""
    video, _ = probe(source)
    duration = float(video["duration"])
    with tempfile.TemporaryDirectory(dir=HERE) as folder:
        work = Path(folder)
        base = work / "original.mp4"
        # Fit three shots into each camera pass, reversing the second pass at the cut.
        vf = f"setpts={7.5/duration}*(PTS-STARTPTS),fps=24,scale=1280:720,tpad=stop_mode=clone:stop_duration=1"
        subprocess.run(FF + ["-i", str(source), "-an", "-vf", vf, "-frames:v", "180",
            "-c:v", "libx264", "-threads", "4", "-pix_fmt", "yuv420p", "-crf", "14", base], check=True)
        files = []
        for i, (name, amount) in enumerate(SHOTS):
            start = min(i, 5-i)*60
            result = work / f"{name}.mp4"
            render(base, result, start/FPS, 2.5, name, amount)
            files.append((start, result))
        product = work / "demo.mp4"
        cmd = FF + ["-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "1280x720", "-r", "24",
                    "-i", "-", "-an", "-c:v", "libx264", "-threads", "4", "-crf", "16",
                    "-pix_fmt", "yuv420p", "-movflags", "+faststart", product]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE) as encoder:
            first = decode(base, 0, 1)[0]
            for frame in range(72):
                encoder.stdin.write(intro(first, frame).tobytes())
            stills = []
            for i, (start, result) in enumerate(files):
                originals, renders = decode(base, start, 60), decode(result, 0, 60)
                stills.append(renders[30])
                for frame in range(60):
                    k = frame if i < 3 else 59-frame
                    encoder.stdin.write(compare(originals[k], renders[k], i, frame).tobytes())
                del originals, renders
            for frame in range(96):
                encoder.stdin.write(outro(stills, frame).tobytes())
        if encoder.returncode:
            raise RuntimeError(f"Encoder exited with {encoder.returncode}")
        info, audio = probe(product)
        if int(info["nb_frames"]) != 528 or audio:
            raise RuntimeError("Unexpected output length or audio stream")
        output.hardlink_to(product)
        logging.info("event=published file=%s frames=528", output)


if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO)
    try:
        build(Path(sys.argv[1]), HERE / "REAPER-Bloodshot.mp4")
    except Exception:
        logging.exception("event=demo_failed")
        raise
