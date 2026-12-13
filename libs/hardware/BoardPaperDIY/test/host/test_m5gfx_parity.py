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
M5UNIFIED_PM1_PATH = "src/utility/power/M5PM1_Class.inl"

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


def hex_constants(text, prefix):
    """NAME -> value for `constexpr ... PREFIXNAME = 0x..;` or `= 1 << n;` lines."""
    found = {}
    for name, value in re.findall(rf"constexpr\s+(?:const\s+)?\w+\s+{prefix}(\w+)\s*=\s*([^;]+);", text):
        value = value.strip()
        shift = re.fullmatch(r"1\s*<<\s*(\d+)", value)
        if shift:
            found[name] = 1 << int(shift.group(1))
        elif re.fullmatch(r"0[xX][0-9A-Fa-f]+|\d+", value):
            found[name] = int(value, 0)
    return found


class M5Pm1RegisterParityTest(unittest.TestCase):
    """The PM1 registers and bits we use must be the ones M5Unified uses (tag 0.3.1)."""

    @classmethod
    def setUpClass(cls):
        text = fetch("M5UNIFIED_DIR", "M5Unified", M5UNIFIED_TAG, M5UNIFIED_PM1_PATH)
        cls.theirs_regs = hex_constants(text, "M5PM1_REG_")
        cls.theirs_cfg = hex_constants(text, "M5PM1_PWR_CFG_")
        cls.theirs_cmd = hex_constants(text, "M5PM1_SYS_CMD_")
        ours = PM1_HEADER.read_text()
        cls.ours_regs = hex_constants(ours, "REG_")
        cls.ours_bits = hex_constants(ours, "")

    # our name -> M5Unified's name
    REGISTERS = {
        "WAKE_SRC": "WAKE_SRC",
        "PWR_CFG": "PWR_CFG",
        "I2C_CFG": "I2C_CFG",
        "WDT_CNT": "WDT_CNT",
        "SYS_CMD": "SYS_CMD",
        "GPIO_MODE": "GPIO_MODE",
        "GPIO_OUT": "GPIO_OUT",
        "GPIO_IN": "GPIO_IN",
        "GPIO_DRV": "GPIO_DRV",
        "GPIO_PULL0": "GPIO_PUPD0",
        "GPIO_FUNC0": "GPIO_FUNC0",
        "PWM0_DUTY_L": "PWM0_L",
        "PWM_FREQ_L": "PWM_FREQ_L",
        "PWR_SRC": "PWR_SRC",
    }

    def test_register_addresses(self):
        for ours, theirs in self.REGISTERS.items():
            with self.subTest(register=ours):
                self.assertEqual(self.ours_regs[ours], self.theirs_regs[theirs])

    def test_power_config_bits(self):
        for name in ("CHG_EN", "DCDC_EN", "LDO_EN", "BOOST_EN"):
            with self.subTest(bit=name):
                self.assertEqual(self.ours_bits[name], self.theirs_cfg[name])
        # Bit 4: M5Unified calls it LED_EN. M5Pm1.h names it LED_R_EN and aliases LED_EN to it for the PaperDIY.
        self.assertEqual(self.ours_bits["LED_R_EN"], self.theirs_cfg["LED_EN"])

    def test_shutdown_command(self):
        self.assertEqual(self.ours_bits["SYS_CMD_SHUTDOWN"], self.theirs_cmd["SHUTDOWN"])


if __name__ == "__main__":
    unittest.main()
