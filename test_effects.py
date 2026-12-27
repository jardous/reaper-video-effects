"""Evaluate the effects' arithmetic subset on RGB arrays without launching REAPER."""

import ast
import unittest

import numpy as np

from build import ROOT, SOURCES, controls, package


def render(source, frame, **settings):
    """Interpret the actual pixel statements, allowing only basic arithmetic and API math."""
    body = source.split('gfx_evalrect(0,0,project_w,project_h,"')[1].split('");')[0]
    env = {name: values[0] for name, values in controls(source).items()}
    env.update(settings)
    env.update(zip("rgb", frame.astype(float).T))
    env.update(min=np.minimum, max=np.maximum, floor=np.floor)
    for line in body.strip().splitlines():
        tree = ast.parse(line.strip())
        for node in ast.walk(tree):
            if not isinstance(node, (ast.Module, ast.Assign, ast.Name, ast.Store,
                                     ast.Load, ast.Constant, ast.BinOp, ast.Call,
                                     ast.Mult, ast.Div, ast.Add, ast.Sub)):
                raise ValueError(line)
        exec(compile(tree, "pixel", "exec"), {"__builtins__": {}}, env)
    return np.stack([env[c] for c in "rgb"]).T


class EffectTests(unittest.TestCase):
    """Check packaging, bypass, rendering limits, and characteristic colors."""

    def setUp(self):
        """Include extreme colors and a dense grid of midtones."""
        self.frame = np.indices((16, 16, 16)).reshape(3, -1).T * 17
        self.sources = {p.stem: p.read_text() for p in SOURCES}

    def test_chains(self):
        """Ensure all shipped chains contain the current source and knob values."""
        self.assertEqual(len(SOURCES), 6)
        for path in SOURCES:
            chain = (ROOT / "FXChains" / (path.stem + ".RfxChain")).read_text()
            self.assertEqual(chain, package(path))
            self.assertEqual(chain.count("\n>\n"), 2)

    def test_mix_and_bounds(self):
        """Check exact bypass, visible defaults, and each knob at both limits."""
        for name, source in self.sources.items():
            with self.subTest(name=name):
                np.testing.assert_array_equal(render(source, self.frame, amount=0), self.frame)
                self.assertGreater(np.mean(abs(render(source, self.frame) - self.frame)), 5)
                for knob, (_, low, high) in controls(source).items():
                    for value in (low, high):
                        pixels = render(source, self.frame, **{knob: value})
                        self.assertTrue(np.all((pixels >= -1e-8) & (pixels <= 255.00000001)))

    def test_colors(self):
        """Verify grayscale, key isolation, poster levels and the direction of each tint."""
        samples = np.array([[0, 0, 0], [255, 255, 255], [255, 0, 0], [0, 255, 0]])
        out = {name: render(src, samples) for name, src in self.sources.items()}
        np.testing.assert_allclose(np.ptp(out["Silver Print"], axis=1), 0, atol=1e-8)
        np.testing.assert_allclose(out["Red Spotlight"][2], samples[2])
        self.assertAlmostEqual(np.ptp(out["Red Spotlight"][3]), 0)
        np.testing.assert_allclose(out["Neon Ink"][:2], [[28, 9, 74], [255, 112, 154]])
        self.assertGreater(out["Amber Fade"][0, 0], out["Amber Fade"][0, 2])
        self.assertGreater(out["Teal Shadows"][0, 2], out["Teal Shadows"][0, 0])
        self.assertLess(out["Teal Shadows"][1, 2], out["Teal Shadows"][1, 0])
        poster = render(self.sources["Arcade Poster"], self.frame)
        np.testing.assert_array_equal(np.unique(poster), [0, 85, 170, 255])
