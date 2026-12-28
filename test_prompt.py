"""Verify offline commands and the boundary between model output and REAPER."""

import unittest
from unittest.mock import patch

from video_prompt import plan


class PromptTests(unittest.TestCase):
    """Cover both backends and ambiguous or unsupported requests."""

    def test_live(self):
        """Check menu values, placement and percentage mapping."""
        self.assertEqual(plan("make this look like an 80s rock concert"),
                         plan("VHS 40% + floating embers 70 + warm 30"))
        self.assertIn("22 set 0.12500000", plan("embers"))
        self.assertIn("3 set 0.35000000", plan("cool 30"))
        self.assertIn("25 set 0.00000000", plan("overlay speed 0"))
        self.assertIn("23 add -0.15000000", plan("less embers"))
        self.assertIn("18 check 0.50000000", plan("no vhs"))

    def test_render(self):
        """Choose rendering only for compatible commands."""
        self.assertEqual(plan("warm 35 and subtle film grain").splitlines()[-1], "warm 35 grain 25")
        self.assertEqual(plan("render: contrast 50").splitlines()[0], "render")
        self.assertEqual(plan("warm 35").splitlines()[0], "live")

    def test_reject(self):
        """Reject conflicts and partial interpretations before applying changes."""
        for text in ("", "laser fan + snow", "vhs + thermal", "warm + cool", "vhs + grain",
                     "live: blur", "render: less grain", "blur 0", "rain 110", "warm; ls",
                     "warm + unknown", "render: grain + grain", "more rain 10", "vhs + effect mix"):
            with self.subTest(text=text), self.assertRaises(ValueError):
                plan(text)

    @patch("video_prompt.translate")
    def test_model(self, translate):
        """Require model commands to pass exactly the same validation."""
        translate.return_value = "laser fan 80"
        self.assertEqual(plan("ollama:example stage lights"), plan("laser fan 80"))
        translate.return_value = "warm 30\n22 set 1"
        with self.assertRaises(ValueError):
            plan("ollama:example stage lights")
