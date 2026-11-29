import unittest
from supply_model import mining_headroom, bounded_reward


class SupplyResearchTests(unittest.TestCase):
    def test_illustrative_caps(self):
        self.assertEqual(mining_headroom(500_000_000, 145_000_000), 355_000_000)
        self.assertEqual(mining_headroom(200_000_000, 145_000_000), 55_000_000)

    def test_exact_integer_boundary(self):
        cap = 500_000_000 * 100_000_000  # illustrative eight-decimal scale
        self.assertEqual(bounded_reward(cap, cap - 1, 100), 1)
        self.assertEqual(bounded_reward(cap, cap, 100), 0)
        self.assertEqual(bounded_reward(cap, cap - 1000, 100), 100)

    def test_invalid_inputs(self):
        for cap, issued in [(100, 101), (-1, 0), (100, -1)]:
            with self.assertRaises(ValueError):
                mining_headroom(cap, issued)
        with self.assertRaises(TypeError):
            mining_headroom(100.0, 50)
        with self.assertRaises(TypeError):
            mining_headroom(100, True)
        with self.assertRaises(ValueError):
            bounded_reward(100, 50, -1)
        with self.assertRaises(TypeError):
            bounded_reward(100, 50, 1.5)


if __name__ == "__main__":
    unittest.main()
