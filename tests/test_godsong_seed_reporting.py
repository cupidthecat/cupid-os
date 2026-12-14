from pathlib import Path
from tools.checkout_paths import build_input
import unittest


ROOT = Path(__file__).resolve().parents[1]
SOURCE = build_input(ROOT, "src/apps/bin/godsong.cc")


class GodsongSeedReportingTests(unittest.TestCase):
    def test_reported_seed_is_not_the_advanced_rng_state(self):
        text = SOURCE.read_text(encoding="utf-8")

        self.assertIn("int gs_input_seed;", text)
        self.assertGreaterEqual(text.count("gs_input_seed = gs_seed;"), 2)
        self.assertRegex(
            text,
            r'print\("godsong seed="\);\s+print_int\(gs_input_seed\);',
        )
        self.assertNotRegex(
            text,
            r'print\("godsong seed="\);\s+print_int\(gs_seed\);',
        )


if __name__ == "__main__":
    unittest.main()
