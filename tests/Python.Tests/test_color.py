from pathlib import Path
import sys
import unittest

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from thestars.catalog_format import SpectralType
from thestars.color import (
    blackbody_rgb,
    color_index_to_temp,
    normalize_direction,
    spectral_type_to_enum,
)


def reference_ballesteros(bv):
    bv = max(-0.5, min(3.0, bv))
    return max(1000.0, min(40000.0, 4600.0 * (1.0 / (0.92 * bv + 1.7) + 1.0 / (0.92 * bv + 0.62))))


class BlackbodyTests(unittest.TestCase):
    def test_known_golden_vectors(self):
        vectors = {
            1000.0: (1.0, 0.2663545845364998, 0.0),
            1900.0: (1.0, 0.516729961793658, 0.0),
            2000.0: (1.0, 0.5367385310486179, 0.05452576587829767),
            5778.0: (1.0, 0.9505801431936411, 0.9041131611607817),
            6600.0: (1.0, 1.0, 1.0),
            10000.0: (0.7909974347833513, 0.8551792944545848, 1.0),
            40000.0: (0.5948014942531991, 0.7275657510810973, 1.0),
        }
        for temp, expected in vectors.items():
            with self.subTest(temp=temp):
                actual = blackbody_rgb(temp)
                for a, e in zip(actual, expected):
                    self.assertAlmostEqual(a, e, places=12)

    def test_clamp_boundaries(self):
        self.assertEqual(blackbody_rgb(0.0), blackbody_rgb(1000.0))
        self.assertEqual(blackbody_rgb(-500.0), blackbody_rgb(1000.0))
        self.assertEqual(blackbody_rgb(50000.0), blackbody_rgb(40000.0))
        self.assertEqual(blackbody_rgb(1e12), blackbody_rgb(40000.0))
        self.assertEqual(blackbody_rgb(1900.0)[2], 0.0)

    def test_range_sweep_in_unit_interval(self):
        for temp in range(-1000, 100001, 137):
            r, g, b = blackbody_rgb(float(temp))
            for channel in (r, g, b):
                self.assertGreaterEqual(channel, 0.0)
                self.assertLessEqual(channel, 1.0)

    def test_non_finite_or_non_numeric_rejected(self):
        for bad in (float("nan"), float("inf"), float("-inf"), "5000", None, True):
            with self.subTest(value=bad):
                with self.assertRaises(ValueError):
                    blackbody_rgb(bad)


class TemperatureTests(unittest.TestCase):
    def test_defaults(self):
        for value in (None, "", "   ", "abc", "nan", "inf", "-inf", "1,5"):
            with self.subTest(value=value):
                self.assertEqual(color_index_to_temp(value), 5778.0)

    def test_clamps_and_formula(self):
        self.assertAlmostEqual(color_index_to_temp(-1.0), color_index_to_temp(-0.5), places=12)
        self.assertAlmostEqual(color_index_to_temp(5.0), color_index_to_temp(3.0), places=12)
        self.assertAlmostEqual(color_index_to_temp(-0.5), 32459.677419354844, places=9)
        self.assertAlmostEqual(color_index_to_temp(3.0), 2392.336880091278, places=9)
        for bv in (-0.5, -0.2, 0.0, 0.25, 0.65, 1.0, 2.0, 3.0):
            with self.subTest(bv=bv):
                actual = color_index_to_temp(str(bv))
                self.assertAlmostEqual(actual, reference_ballesteros(bv), places=9)
                self.assertEqual(actual, color_index_to_temp(bv))
                self.assertTrue(1000.0 <= actual <= 40000.0)

    def test_monotonic_decrease_across_clamp_range(self):
        temps = [color_index_to_temp(str(bv)) for bv in (-0.5, 0.0, 0.5, 1.0, 2.0, 3.0)]
        for a, b in zip(temps, temps[1:]):
            self.assertGreater(a, b)


class SpectralAndDirectionTests(unittest.TestCase):
    def test_spectral_letters_and_case(self):
        expected = {"O": 0, "B": 1, "A": 2, "F": 3, "G": 4, "K": 5, "M": 6, "L": 7}
        for letter, value in expected.items():
            with self.subTest(letter=letter):
                self.assertEqual(spectral_type_to_enum(letter + "2V"), SpectralType(value))
                self.assertEqual(spectral_type_to_enum(letter.lower()), value)
        self.assertEqual(spectral_type_to_enum("  k5 iii "), SpectralType.K)
        self.assertIsInstance(spectral_type_to_enum("g2"), SpectralType)

    def test_spectral_unknown(self):
        for value in (None, "", "   ", "C", "R", "N", "W", "S", "D", "(", "s", "U", "?"):
            with self.subTest(value=value):
                self.assertEqual(spectral_type_to_enum(value), SpectralType.Unknown)
                self.assertEqual(int(spectral_type_to_enum(value)), 255)

    def test_normalize_direction_values(self):
        self.assertEqual(normalize_direction(3.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        self.assertEqual(normalize_direction(0.0, -4.0, 0.0), (0.0, -1.0, 0.0))
        dx, dy, dz = normalize_direction(1.0, 2.0, 2.0)
        self.assertAlmostEqual(dx, 1.0 / 3.0, places=15)
        self.assertAlmostEqual(dy, 2.0 / 3.0, places=15)
        self.assertAlmostEqual(dz, 2.0 / 3.0, places=15)
        self.assertAlmostEqual((dx * dx + dy * dy + dz * dz) ** 0.5, 1.0, places=15)

    def test_normalize_direction_tiny_and_nonfinite(self):
        self.assertEqual(normalize_direction(0.00001, 0.0, 0.0), (0.0, 0.0, 1.0))
        self.assertEqual(normalize_direction(0.0, 0.0, 0.0), (0.0, 0.0, 1.0))
        x, y, z = normalize_direction(0.0001, 0.0, 0.0)
        self.assertAlmostEqual(x, 1.0, places=12)
        self.assertEqual(y, 0.0)
        self.assertEqual(z, 0.0)
        for args in ((float("nan"), 0, 1), (1, float("inf"), 0), (1, 2, float("-inf"))):
            with self.subTest(args=args):
                with self.assertRaises(ValueError):
                    normalize_direction(*args)


if __name__ == "__main__":
    unittest.main()
