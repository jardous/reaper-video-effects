"""Verify the Bloodshot adapter with actual FFmpeg media and Vulkan renders."""

import subprocess
import tempfile
import unittest
from pathlib import Path

from render_take import effect, render, probe


class RenderTests(unittest.TestCase):
    """Exercise render settings and non-destructive selection handling."""

    def test_controls(self):
        """Check endpoints and reject invalid presets and strength."""
        for name in ("warm", "cool", "lift", "contrast", "grain", "blur"):
            self.assertNotEqual(effect(name, 1), effect(name, 100))
        for value in (0, -1, 101, float("nan")):
            with self.assertRaises(ValueError):
                effect("warm", value)
        with self.assertRaises(KeyError):
            effect("unknown", 50)

    def test_take(self):
        """Check audio, trims, spaces in paths, rejected loops and overwrite protection."""
        with tempfile.TemporaryDirectory() as folder:
            src = Path(folder) / "clip with spaces.mp4"
            out = Path(folder) / "take.mp4"
            subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                            "testsrc2=s=320x240:r=25:d=1", "-f", "lavfi", "-i",
                            "anullsrc=r=48000:cl=stereo", "-t", "1", "-c:v",
                            "libx264", "-c:a", "aac", src], check=True)
            original = src.read_bytes()
            with self.assertRaises(ValueError):
                render(src, out, 0.8, 0.5, "warm", 50)
            self.assertFalse(out.exists())
            render(src, out, 0.2, 0.6, "warm", 50)
            info, audio = probe(out)
            self.assertTrue(audio)
            self.assertEqual(int(info["nb_frames"]), 15)
            layered = Path(folder) / "layered.mp4"
            render(src, layered, 0.2, 0.6, "warm", 35, "contrast", 20, "grain", 25)
            layered_info, layered_audio = probe(layered)
            self.assertTrue(layered_audio)
            self.assertEqual(int(layered_info["nb_frames"]), 15)
            with self.assertRaises(ValueError):
                render(src, out, 0, 1, "cool", 60)
            self.assertEqual(src.read_bytes(), original)
