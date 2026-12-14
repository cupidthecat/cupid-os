import re
import unittest
from tools.checkout_paths import build_input
from pathlib import Path

from tests.checkout import source_file


ROOT = Path(__file__).resolve().parents[1]


class KeyboardSubscriberIsolationTests(unittest.TestCase):
    def test_usb_keyboard_uses_the_production_subscriber_path(self):
        hid = source_file(ROOT, "src/drivers/usb/usb_hid.cc").read_text(
            encoding="utf-8"
        )
        driver = source_file(ROOT, "src/drivers/keyboard/keyboard.cc").read_text(
            encoding="utf-8"
        )

        self.assertIn("keyboard_inject_scancode(hid_to_ps2[k]);", hid)
        injected = re.search(
            r"void keyboard_inject_scancode\(uint8_t raw_scancode\) "
            r"\{.*?\n\}",
            driver,
            re.S,
        )
        self.assertIsNotNone(injected)
        self.assertIn("fire_subscriber(raw_scancode);", injected.group(0))

    def test_guest_smoke_waits_for_real_modifier_input(self):
        program = (build_input(ROOT, "src/apps/bin/kbdsub_test.cc")).read_text(
            encoding="utf-8"
        )
        driver = source_file(ROOT, "src/drivers/keyboard/keyboard.cc").read_text(
            encoding="utf-8"
        )
        self.assertIn(
            "[kbdsub] waiting for USB Shift make/break",
            program,
        )
        self.assertIn("yield();", program)
        self.assertIn("last_sc != 0x2A", program)
        self.assertNotIn("keyboard_test_sub_inject", program)
        self.assertRegex(driver, r"if \(sc != 0x2Au\)\s+return;")

        for name in ("cupidc_bindings.cc", "cupidc_desktop.cc"):
            adapter = source_file(ROOT, "src/kernel/lang/cupidc/bindings/" + name)
            self.assertNotIn('BIND("keyboard_test_sub_inject"', adapter.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
