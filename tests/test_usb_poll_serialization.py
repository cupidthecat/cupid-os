import re
import unittest
from pathlib import Path

from tests.checkout import source_file


ROOT = Path(__file__).resolve().parents[1]


class UsbPollSerializationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.usb = source_file(ROOT, "src/drivers/usb/usb.cc").read_text(
            encoding="utf-8"
        )
        cls.header = source_file(ROOT, "src/drivers/usb/usb.h").read_text(
            encoding="utf-8"
        )
        cls.kernel = source_file(ROOT, "src/kernel/core/kernel.cc").read_text(
            encoding="utf-8"
        )
        cls.doom = (
            source_file(ROOT, "src/kernel/doom/doomgeneric_cupidos.cc")
        ).read_text(encoding="utf-8")
        cls.hid = source_file(ROOT, "src/drivers/usb/usb_hid.cc").read_text(
            encoding="utf-8"
        )
        cls.ehci = source_file(ROOT, "src/drivers/usb/ehci.cc").read_text(
            encoding="utf-8"
        )

    def test_overlapping_pollers_are_folded_into_one_usb_cycle(self):
        poll = re.search(
            r"void usb_poll\(void\) \{.*?\n\}",
            self.usb,
            re.S,
        )
        self.assertIsNotNone(poll)
        body = poll.group(0)
        self.assertRegex(
            body,
            r"__atomic_exchange_n\(\s*&usb_poll_active,\s*1u,\s*__ATOMIC_ACQUIRE\)",
        )
        self.assertIn(
            "__atomic_store_n(&usb_poll_active, 0u, __ATOMIC_RELEASE);",
            body,
        )
        for call in (
            "ehci_poll_ports();",
            "ehci_poll_interrupts();",
            "uhci_poll_ports();",
            "uhci_poll_interrupts();",
            "usb_process_pending();",
        ):
            self.assertIn(call, body)

    def test_worker_and_fallback_use_the_serialized_entry_point(self):
        self.assertIn("void usb_poll(void);", self.header)
        self.assertRegex(self.kernel, r"(?s)static void usb_poll_worker\(void\) \{.*?usb_poll\(\);")
        self.assertIn('process_create(usb_poll_worker, "usb-poll", DEFAULT_STACK_SIZE)', self.kernel)
        self.assertRegex(self.kernel, r"void kernel_poll_usb\(void\) \{\s*if \(usb_poll_worker_pid == 0u\)\s+usb_poll\(\);")
        self.assertIn("kernel_poll_usb();", self.doom)
        self.assertNotRegex(self.doom, r"\busb_poll\(\);")
        for direct_call in (
            "ehci_poll_ports();",
            "ehci_poll_interrupts();",
            "uhci_poll_ports();",
            "uhci_poll_interrupts();",
            "usb_process_pending();",
        ):
            self.assertNotIn(direct_call, self.kernel)
            self.assertNotIn(direct_call, self.doom)

    def test_ehci_irq_defers_port_work_to_the_serialized_poll(self):
        irq = re.search(
            r"static void ehci_irq_handler_fn\(usb_hc_t \*hc\) \{"
            r".*?\n\}",
            self.ehci,
            re.S,
        )
        self.assertIsNotNone(irq)
        irq_body = irq.group(0)
        self.assertIn("&c->pending_ports", irq_body)
        self.assertIn("__atomic_fetch_or", irq_body)
        self.assertNotIn("usb_port_change(", irq_body)

        poll = re.search(
            r"void ehci_poll_ports\(void\) \{.*?\n\}",
            self.ehci,
            re.S,
        )
        self.assertIsNotNone(poll)
        poll_body = poll.group(0)
        self.assertIn("__atomic_exchange_n(", poll_body)
        self.assertIn("usb_port_change(&c->hc, port)", poll_body)

    def test_mouse_runtime_evidence_is_rate_limited(self):
        self.assertIn(
            "now_ms - hid_mouse_last_log_ms >= 250u",
            self.hid,
        )
        self.assertIn(
            "usb_hid: mouse activity report=%u",
            self.hid,
        )


if __name__ == "__main__":
    unittest.main()
