"""Check the PaperDIY wiring against M5Stack's own board data.

Earlier ports of this board copied pins that M5GFX later corrected (GPIO45 was
driven as the panel output-enable). This test compares our pins with the data in
M5GFX and M5Unified at pinned releases, so such drift shows up as a failure.

Sources are read from a local checkout when M5GFX_DIR / M5UNIFIED_DIR are set,
otherwise downloaded from GitHub at the pinned tag. Without network access the
tests skip, unless REQUIRE_M5_SOURCES=1 (use that in CI) which turns a missing
source into a failure.

Run: python3 -m unittest libs/hardware/BoardPaperDIY/test/host/test_m5gfx_parity.py
"""

import os
import re
import ssl
import unittest
import urllib.error
import urllib.request
from pathlib import Path

M5GFX_TAG = "0.3.1"
M5UNIFIED_TAG = "0.3.1"
M5GFX_DATA_PATH = "src/board_detect/m5/generated/esp32s3_board_data.hpp"
M5UNIFIED_TABLE_PATH = "src/M5Unified.inl"

HARDWARE = Path(__file__).resolve().parents[3]
PINS_HEADER = HARDWARE / "BoardPaperDIY/include/BoardPaperDIYPins.h"
PM1_HEADER = HARDWARE / "BoardConfig/include/M5Pm1.h"
BOARD_CONFIG = HARDWARE / "BoardConfig/include/BoardConfig.h"
CONFIG_SOURCE = HARDWARE / "BoardPaperDIY/src/PaperDiyLgfxConfig.cpp"


def ssl_context():
    """Verified TLS. Prefer certifi's CA bundle: some Python builds ship without system roots."""
    try:
        import certifi

        return ssl.create_default_context(cafile=certifi.where())
    except ImportError:
        return ssl.create_default_context()


def fetch(env_name, repo, tag, path):
    local = os.environ.get(env_name)
    if local:
        return (Path(local) / path).read_text(encoding="utf-8")
    url = f"https://raw.githubusercontent.com/m5stack/{repo}/{tag}/{path}"
    try:
        with urllib.request.urlopen(url, timeout=30, context=ssl_context()) as response:
            return response.read().decode("utf-8")
    except (urllib.error.URLError, TimeoutError) as error:
        if os.environ.get("REQUIRE_M5_SOURCES") == "1":
            raise
        raise unittest.SkipTest(f"cannot read {url}: {error}")


def block(text, opener, closer):
    start = text.index(opener)
    return text[start : text.index(closer, start)]


def constants(text):
    return {name: int(value) for name, value in re.findall(r"constexpr\s+(?:std::)?\w+\s+(\w+)\s*=\s*(-?\d+)\s*;", text)}


def defines(text):
    return {name: int(value) for name, value in re.findall(r"#define\s+(PAPERDIY_EP_\w+)\s+\(?(-?\d+)\)?", text)}


class M5GfxParityTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        data = fetch("M5GFX_DIR", "M5GFX", M5GFX_TAG, M5GFX_DATA_PATH)
        cls.wiring = constants(block(data, "namespace paperdiy {", "} // namespace paperdiy"))
        specs = block(data, "namespace specs { namespace paperdiy {", "namespace pmic")
        cls.specs = constants(specs)
        cls.ours = defines(PINS_HEADER.read_text())

    def test_parallel_data_bus(self):
        for index in range(8):
            with self.subTest(line=f"D{index}"):
                self.assertEqual(self.ours[f"PAPERDIY_EP_D{index}"], self.wiring[f"display_data{index}"])

    def test_timing_and_power_pins(self):
        pairs = {
            "PAPERDIY_EP_SPH": "display_sph",
            "PAPERDIY_EP_SPV": "display_spv",
            "PAPERDIY_EP_CKV": "display_ckv",
            "PAPERDIY_EP_LE": "display_le",
            "PAPERDIY_EP_CL": "display_cl",
            "PAPERDIY_EP_PWR": "display_pwr",
        }
        for ours, theirs in pairs.items():
            with self.subTest(pin=ours):
                self.assertEqual(self.ours[ours], self.wiring[theirs])

    def test_output_enable_is_not_connected(self):
        # M5GFX stopped driving GPIO45 as OE. Both sides must say "none".
        self.assertLess(self.wiring["display_oe"], 0)
        self.assertLess(self.ours["PAPERDIY_EP_OE"], 0)

    def test_bus_speed_and_padding(self):
        source = CONFIG_SOURCE.read_text()
        self.assertIn(f"{self.specs['bus_speed']},  // busHz", source)
        self.assertIn(f"{self.specs['line_padding']},         // linePadding", source)

    def test_panel_geometry(self):
        profile = BOARD_CONFIG.read_text()
        start = profile.index("constexpr BoardProfile PAPER_DIY")
        body = profile[start : profile.index("};", start)]
        numbers = re.findall(r"^\s*(\d+),\s*$", body, re.M)
        self.assertEqual((int(numbers[0]), int(numbers[1])), (self.specs["width"], self.specs["height"]))

    def test_pm1_bus_pins(self):
        header = PM1_HEADER.read_text()
        self.assertRegex(header, rf"#elif FREEINK_DEVICE_PAPERDIY\s+#define FREEINK_M5PM1_SDA {self.wiring['internal_i2c_sda']}\b")
        self.assertRegex(header, rf"#elif FREEINK_DEVICE_PAPERDIY\s+#define FREEINK_M5PM1_SCL {self.wiring['internal_i2c_scl']}\b")


class M5UnifiedParityTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.table = fetch("M5UNIFIED_DIR", "M5Unified", M5UNIFIED_TAG, M5UNIFIED_TABLE_PATH)

    def test_sd_card_pins(self):
        # Row: { board, sclk, mosi, miso, ?, ?, cs }
        row = re.search(r"board_M5PaperDIY\s*,\s*GPIO_NUM_(\d+)\s*,\s*GPIO_NUM_(\d+)\s*,\s*GPIO_NUM_(\d+)\s*,[^,]+,[^,]+,\s*GPIO_NUM_(\d+)", self.table)
        self.assertIsNotNone(row, "PaperDIY SD row not found in M5Unified")
        sclk, mosi, miso, cs = (int(v) for v in row.groups())

        profile = BOARD_CONFIG.read_text()
        start = profile.index("constexpr BoardProfile PAPER_DIY")
        match = re.search(r"\{(\d+), (\d+), (\d+), (\d+), PIN_UNASSIGNED, false, 0\},\s*//\s*SD", profile[start:])
        self.assertIsNotNone(match, "PaperDIY SD pins not found in the board profile")
        ours = tuple(int(v) for v in match.groups())  # sclk, miso, mosi, cs
        self.assertEqual(ours, (sclk, miso, mosi, cs))


if __name__ == "__main__":
    unittest.main()
