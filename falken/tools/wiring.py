#!/usr/bin/env python3
## @file wiring.py
# @brief Validate the sense harness and generate its documented hookup table.
"""Validate the harness against doc/bus.md and regenerate its Markdown table."""
import argparse
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
PIN = re.compile(r'PIN\((\w+), "([^"]+)", "([abc]\d+)", ([A-L]), (\d), (\d+), (true|false)\)')


## @brief Enforce a wiring or documentation validation condition.
# @param condition Truth-valued condition that must hold.
# @param message Error description used if the condition fails.
# @exception ValueError Raised when condition is false.
def require(condition, message):
    if not condition:
        raise ValueError(message)


## @brief Select one of the two conditional harnesses in pins.def.
def read_pins(monitor_irq):
    pins = []
    active = True
    conditional = False
    for line in (ROOT / "firmware/include/pins.def").read_text().splitlines():
        if line == '#include "config.h"':
            continue
        if line == "#if FALKEN_MONITOR_IRQ":
            require(not conditional, "Nested pin conditionals are unsupported")
            conditional = True
            active = monitor_irq
        elif line == "#else":
            require(conditional, "Unexpected #else")
            active = not active
        elif line == "#endif":
            require(conditional, "Unexpected #endif")
            conditional = False
            active = True
        elif line.startswith("#"):
            raise ValueError(f"Unsupported pin directive: {line}")
        elif active and line.startswith("PIN("):
            match = PIN.fullmatch(line)
            require(match is not None, f"Invalid pin definition: {line}")
            pins.append(match.groups())
    require(not conditional, "Unclosed pin conditional")
    return pins


## @brief Validate a sense mapping and assemble its Markdown hookup table.
# @param monitor_irq True for IRQ0-IRQ7, False for A16-A23.
# @return Complete table text, including a trailing newline.
# @exception ValueError Raised for invalid counts, duplicate/reserved pins,
# mismatched bus assignments or polarity, or unexpected omitted signals.
# @exception OSError Raised if a required source file cannot be read.
# @note Reads pins.def and doc/bus.md but does not modify either file.
def generate(monitor_irq):
    pins = read_pins(monitor_irq)
    require(len(pins) == 64, "Expected 64 sense pins")
    bus = {}
    for line in (ROOT.parent / "doc/bus.md").read_text(encoding="utf-8").splitlines():
        cells = [cell.strip() for cell in line.split("|")]
        if len(cells) == 6 and cells[1].isdigit():
            for row, signal in zip("abc", cells[2:5]):
                bus[row + cells[1]] = signal

    # Official Mega 2560 header -> AVR mapping (see docs/wiring.md references).
    mega = {
        0: "E0", 1: "E1", 2: "E4", 3: "E5", 4: "G5", 5: "E3",
        6: "H3", 7: "H4", 8: "H5", 9: "H6", 10: "B4", 11: "B5",
        12: "B6", 13: "B7", 14: "J1", 15: "J0", 16: "H1", 17: "H0",
        18: "D3", 19: "D2", 20: "D1", 21: "D0", 38: "D7",
        39: "G2", 40: "G1", 41: "G0", 50: "B3", 51: "B2", 52: "B1", 53: "B0",
    }
    for bit in range(8):
        mega[22 + bit] = f"A{bit}"
        mega[37 - bit] = f"C{bit}"
        mega[49 - bit] = f"L{bit}"
        mega[54 + bit] = f"F{bit}"
        mega[62 + bit] = f"K{bit}"
    require(len({p[0] for p in pins}) == 64, "Duplicate signal ID")
    require(len({p[2] for p in pins}) == 64, "Duplicate DIN contact")
    require(len({p[5] for p in pins}) == 64, "Duplicate Mega pin")
    require(len({p[3:5] for p in pins}) == 64, "Duplicate AVR port bit")
    lines = [
        "## IRQ harness (default, FALKEN_MONITOR_IRQ=1)" if monitor_irq
        else "## 24-bit address harness (FALKEN_MONITOR_IRQ=0)", "",
        "| IMNOTWOPR signal | DIN contact | Mega header | ATmega2560 port bit | Asserted level |",
        "| --- | --- | --- | --- | --- |",
    ]
    for _, label, contact, port, bit, digital, low in pins:
        digital = int(digital)
        require(bus.get(contact) == label, f"{contact}: {label} disagrees with doc/bus.md")
        require(mega[digital] == port + bit, f"D{digital} is not P{port}{bit}")
        require(digital not in {0, 1, 13, 18, 19}, f"Reserved D{digital} used")
        require((low == "true") == label.startswith("#"), f"Wrong polarity: {label}")
        header = f"D{digital}" if digital < 54 else f"A{digital - 54} / D{digital}"
        level = "low" if low == "true" else "high / raw"
        lines.append(f"| `{label}` | {contact} | {header} | P{port}{bit} | {level} |")
    omitted = {label for contact, label in bus.items()
               if contact not in {p[2] for p in pins} and label != "GND"
               and not label.startswith(("+", "-"))}
    unmonitored = {f"A{i}" for i in range(16, 24)} if monitor_irq else {f"#IRQ{i}" for i in range(8)}
    require(omitted == unmonitored | {"I2C_SCL", "I2C_SDA"},
            f"Unexpected omitted signals: {omitted}")
    lines += [""]
    return "\n".join(lines)


## @brief Check the generated wiring table or regenerate it with --write.
# @details Parses command-line arguments and prints a success message after
# validating the harness and checking/writing docs/wiring-map.md.
# @exception ValueError Raised for invalid wiring or a stale table in check mode.
# @exception OSError Raised when a required file cannot be read or written.
def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true", help="Regenerate docs/wiring-map.md")
    args = parser.parse_args()
    expected = "\n".join([
        "# Falken sense harness", "",
        "Generated by `python falken/tools/wiring.py --write` from `pins.def`.",
        "Read [electrical hookup instructions](wiring.md) before connecting anything.", "",
        "Use exactly one table matching the firmware build. The eight PL connections differ;",
        "never connect both signal groups to the same inputs. Switching builds requires rewiring.", "",
        "DIN contacts are identified by row letter and contact number, not a viewing direction.",
        "`Dnn` and `Ann` in the Mega column are board header labels, not bus signal names.", "",
        generate(True), generate(False),
        "Also connect Mega **GND** to bus **b2** (or another documented GND contact).",
        "Do not connect any backplane power rail to the Mega in the USB-powered hookup.", "",
    ])
    target = ROOT / "docs/wiring-map.md"
    if args.write:
        with target.open("w", encoding="utf-8", newline="\n") as output:
            output.write(expected)
    else:
        require(target.read_text(encoding="utf-8") == expected,
                "Wiring table is stale; run with --write")
    print("Both 64-line harnesses match bus allocation, Mega ports, polarity and documentation.")


if __name__ == "__main__":
    main()
