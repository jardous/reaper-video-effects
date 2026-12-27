"""Verify the comparison wipe and final title layout."""

import unittest
from PIL import Image
import reel


class DemoTests(unittest.TestCase):
    """Test the transition endpoints and pixel alignment."""

    def test_wipe(self):
        """Check that the divider moves in one direction and pauses halfway."""
        xs = [reel.divider(i) for i in range(60)]
        self.assertEqual(xs, sorted(xs, reverse=True))
        self.assertEqual([xs[0], xs[24], xs[59]], [1280, 640, 0])

    def test_sides(self):
        """Protect the original on the left and processed footage on the right."""
        a = Image.new("RGB", (1280, 720), "red")
        b = Image.new("RGB", (1280, 720), "blue")
        image = reel.compare(a, b, 0, 24)
        self.assertEqual(image.getpixel((410, 350)), (255, 0, 0))
        self.assertEqual(image.getpixel((870, 350)), (0, 0, 255))
        self.assertEqual(reel.outro([b]*6, 90).size, a.size)
        self.assertEqual(reel.intro(a, 71).size, a.size)
