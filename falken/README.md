# Falken

Falken is an IMNOTWOPR bus analyzer for the **Arduino Mega 2560 Rev3 / ATmega2560,
16 MHz, 5 V**. It is a companion subproject to [Lightman](../lightman/README.md),
intended for manual clock pulses and the CLX slow test clock. "Mega250" is
interpreted as Mega 2560; verify the board and MCU markings before wiring.

The initial implementation is **read-only**, with 64 direct sense inputs and an
80-column by 24-row VT100 dashboard. It builds as ordinary C++11 with avr-libc
under PlatformIO: no `.ino`, Arduino IDE, Arduino core, or external firmware
libraries. The repository [MIT license](../LICENSE) applies.

**Status:** both AVR builds and host tests pass. Electrical operation, serial
interoperability and timing still require the [bench checks](tests/bringup.md).
There is no PCB design yet; the first version is a wired harness/prototype.

## Initial capabilities

- All 24 address bits and 8 data bits, displayed in hexadecimal and binary.
- Clock, direction, valid, reset, ready, halt, bus enable, sync, combined IRQ,
  NMI, abort, vector/memory lock and 65C816 status signals.
- All five bus requests and grants, three bank selects, PWROK and power request.
- Automatic sampling after an observed PHI2 change, or frozen manual sampling.
- Last stable PHI2-high address/data/control sample retained across a full pulse.
- Fixed screen positions and updates to changed rows; ASCII, no color required.
- USB console on USART0, or RS-232 through a transceiver on USART1.

The ten logic lines not connected in v1 are the eight individual `#IRQ0..7`
sources and `I2C_SCL/SDA`. The combined `#IRQ` remains visible. D4 is spare;
USB, the RS-232 UART and the bootloader LED pin are reserved. Digital inputs
cannot distinguish floating, driven-high, driven-low or contended electrical
conditions beyond the binary level they happen to read.

## Build and upload

Install PlatformIO Core (or its VS Code extension). From the repository root:

```sh
pio run -d falken -e mega2560_usb
pio run -d falken -e mega2560_usb -t upload --upload-port COM5
```

Replace `COM5` with the Mega USB port (for example `/dev/ttyACM0` on Linux).
Use the normal Mega USB bootloader. Disconnect the bus harness for the initial
flash and all ISP/JTAG programming; see the wiring guide for reset considerations.
Close terminal programs before uploading. Build output is under
`falken/.pio/build/<environment>/firmware.hex`.

| Build environment | Application console | Terminal settings |
| --- | --- | --- |
| `mega2560_usb` (default) | USART0 through onboard USB bridge | 115200 baud, 8N1 |
| `mega2560_rs232` | USART1: D18 TX1 / D19 RX1 through MAX3232 | 9600 baud, 8N1 |

For RS-232, substitute `mega2560_rs232` in both commands. Upload still uses USB;
application traffic then uses **USART1**, not the USB COM port. Only the selected
console is enabled. Baud and UART selection are build flags in `platformio.ini`.
The platform version is pinned to Atmel AVR 5.1.0.

Use a VT100 terminal emulator in **80x24 or larger**, local echo off, no hardware
or software flow control. Lightman in its default VT100/9600/80-column mode works
with the RS-232 build. A plain scrolling serial log viewer will show escape codes;
use an actual terminal emulator (for example an existing PuTTY/Tera Term session).
After connecting, press **R** to redraw if the initial screen was missed. Opening
the Mega USB COM port may reset it through DTR.

## Controls and display

| Key | Action |
| --- | --- |
| `A` | Toggle AUTO / MANUAL; boot default is AUTO |
| `Space`, `S`, `Enter` | Sample current levels immediately, in either mode |
| `R`, `Ctrl-L` | Redraw the saved display without taking a sample |

MANUAL freezes captured values and stops clock-edge counting. Returning to AUTO
waits for the next observed clock change; use Space to sample a stopped clock.
Settings are volatile and return to defaults on reset. No command drives the bus.
The screen identifies active-low signals with `#`, displays raw `0/1` levels,
and marks asserted low signals with `*`. `R#W=1` means read; `0` means write.

The current CPU card asserts `#VALID` only for an external cycle, including the
PHI2-high qualification; data shown outside that window is just raw bus state.
The `LAST HIGH` row is historical, not necessarily the current cycle or a valid
external transfer. A16-A23 and 65C816-only signals may float on a 65C02 system.
See [CPU integration notes](../modules/CPU/README.md) before interpreting them.

## Timing and limits

A timer checks PHI2 every **100 microseconds**. After observing a change, it
waits one more tick at the same level before sampling all ports. Nominal capture
is therefore roughly **100-200 microseconds after an edge**, plus interrupt
latency. A changed phase restarts that wait. Manual samples do not wait.

The design target is stopped/manual clocks and **up to 500 Hz with each phase
at least 1 ms**, covering the documented CLX test range of about 0.7-480 Hz.
This is a target pending bench validation, not a measured rating. Fast clocks
and short pulses can alias or disappear entirely; the firmware cannot detect
or reliably warn about them. **Do not interpret measurements at system speed.**

AVR ports are read sequentially, not simultaneously. PHI2 is checked before and
after the reads; if its levels differ, that snapshot is rejected and the previous
one retained. This cannot detect two transitions, changing data at a stable
PHI2 level, bus contention, or short asynchronous interrupt pulses. Changes with
no PHI2 edge need a manual sample. This is a slow bus-state monitor, not a timing
analyzer, instruction decoder, or lossless capture instrument.

Capture continues during serial output. The UI renders at most ten times per
second, with the UART imposing a lower limit at 9600 baud. The latest sample
replaces earlier ones; `Coalesced` counts accepted snapshots skipped between
render passes, not electrical edges missed by polling. `Observed edges` is only
the number seen in AUTO, not a frequency counter. `Rejected` counts snapshots
whose bracketing PHI2 levels differ (or whose phase changed after the settling
check). `RX errors` counts UART framing/parity/overrun
errors and full input queue drops. Counters wrap at their unsigned integer width.

## Wiring and future development

- [Electrical hookups and RS-232 cable](docs/wiring.md)
- [Complete 64-line DIN / Mega / AVR pin table](docs/wiring-map.md)
- [Architecture and future injection hardware](docs/architecture.md)
- [Bench bring-up](tests/bringup.md)

The initial direct hookup uses one 1 kohm series resistor per signal and a shared
ground, with both systems powered. Review the electrical guide before connecting
it, especially power sequencing, JTAG/bootloader behavior and RS-232 levels.

## Verification

Portable tests need CMake and a host C++ compiler. Wiring checks need Python 3:

```sh
cmake -S falken -B falken/build/host
cmake --build falken/build/host
ctest --test-dir falken/build/host --output-on-failure
python falken/tools/wiring.py
pio run -d falken -e mega2560_usb -e mega2560_rs232
```

Tests cover signal decoding and polarity, phase settling and manual freeze,
terminal commands/escape sequences, fixed screen bounds, stale-field clearing,
and updates to changed rows. The wiring checker compares every sense connection
with `doc/bus.md` and the Mega pin mapping, rejects duplicate/reserved pins and
checks that the generated hookup table is current.
