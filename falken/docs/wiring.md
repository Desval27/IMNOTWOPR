# Wiring Falken v1

Target: **Mega 2560 Rev3, ATmega2560 at 16 MHz and 5 V**. The full
[sense harness table](wiring-map.md) is the connection list. It follows the
repository's [bus allocation](../../doc/bus.md), not generic 6502 pin numbers.
Confirm a clone's header labels and MCU before wiring.

## Electrical hookup

For the first prototype, power the Mega from USB and IMNOTWOPR from its own
normal supply. With power removed, assemble and continuity-check the harness:

1. Wire Mega **GND** to DIN **b2**. Additional ground returns to documented GND
   contacts (such as c6, c12, c18, c24) help with a large harness. Keep it short,
   preferably about 15-20 cm, and route ground alongside signal groups.
2. Wire each selected DIN signal through its own **1 kohm series resistor** to
   the mapped Mega input. Place resistors near the Mega/harness entry. Use a
   labeled DIN breakout/prototype card and resistor networks with isolated
   resistors, not a commoned pull-up network. These resistors limit fault current
   and help damp wiring; they do not provide isolation or safe bus arbitration.
3. Leave backplane **+5 V, +5VSB, +12 V, -12 V and +12V2 completely disconnected
   from the Mega**. Do not connect them to GPIO, VIN, 5V, 3V3, IOREF or AREF. USB
   already supplies the Mega; do not parallel it with the bus supply.
4. Power both systems before joining their signal harness; disconnect signals
   before powering either one down. An unpowered Mega can be back-powered through
   its input protection diodes. The converse can happen with peripheral outputs.
   If independent power sequencing is needed, add a properly specified buffer
   stage with powered-off isolation; ordinary series resistors are insufficient.

The inputs require levels referenced to the Mega ground and within its powered
supply range. The ATmega2560's guaranteed ordinary digital-input high threshold
at 5 V is **3.0 V** (`0.6 * VCC`); a legacy TTL device guaranteed only to 2.4 V
does not guarantee a valid high here. Check the installed card drivers and
loading. For TTL-level sources, use 5 V **74HCT541/74AHCT541 receive buffers**
between the bus and Mega, with their inputs on the bus and outputs only toward
the Mega. Decouple each chip, fix enables to the receive state, and separately
verify powered-off behavior for the chosen part. This threshold comes from the
[Microchip datasheet, DC characteristics](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ProductDocuments/DataSheets/ATmega640-1280-1281-2560-2561-Datasheet-DS40002211A.pdf).

The firmware enables **no pull-ups** on bus inputs. Existing system termination
and card drivers must establish levels. Do not add analyzer pull-ups just to make
undriven signals look sensible: that changes the bus. The current CPU card leaves
A16-A23 unconnected; in the optional address harness, establish required levels
through the system configuration if a defined upper address is needed.
Optional unwired analyzer inputs float and
their displayed values are meaningless. There is no automatic connection sensing.

## Orientation and easily confused names

DIN names such as **b13** mean row b, contact 13. Component-side and mating-side
views are mirrored. Locate the connector's molded numbering/PCB pad labels and
confirm each signal by continuity to a known labeled point; do not count from
an assumed left edge or infer orientation from a photograph.

Bus `A0` connects to **Mega D22**, not Mega analog A0. Bus `D0` connects to
**Mega analog A0 / D54**, not Mega D0. Bus `#RESET` connects to **Mega A8 / D62**,
never to the Mega RESET pin. The analog headers are being used as digital inputs.

| Signal group | DIN contacts (in signal order) | Mega headers (in signal order) | AVR |
| --- | --- | --- | --- |
| A0-A7 | b4-b11 | D22-D29 | PA0-PA7 |
| A8-A15 | a4-a11 | D37 down to D30 | PC0-PC7 |
| #IRQ0-#IRQ7 (default) | b26-b29, a26-a29 | D49 down to D42 | PL0-PL7 |
| A16-A23 (alternative build only) | a12-a19 | D49 down to D42 | PL0-PL7 |
| D0-D7 | b16-b23 | analog A0-A7 / D54-D61 | PF0-PF7 |
| PHI2 | b13 | D2 | PE4 |
| #RESET, R#W, #VALID, #IRQ | b12, b14, b15, b24 | A8, A9, A10, A11 | PK0-PK3 |
| #NMI, #HALT, READY, SYNC | b25, a25, c25, c26 | A12, A13, A14, A15 | PK4-PK7 |

**Choose one PL0-PL7 row, matching the firmware.** The default USB/RS-232 builds
use `FALKEN_MONITOR_IRQ=1` for individual IRQ sources. The `_addr24` builds use
`FALKEN_MONITOR_IRQ=0` for the original upper-address harness. Combined `#IRQ`
on b24 / D65 is monitored in either build.

To convert the original harness, disconnect it with power removed and move only
the DIN ends of the D49-D42 wires: a12-a15 become b26-b29 (#IRQ0-#IRQ3), and
a16-a19 become a26-a29 (#IRQ4-#IRQ7), respectively. Retain the series resistors.
Never connect both groups to these inputs. Continuity-check against the selected
table before reconnecting; switching firmware alone does not switch the wiring.

The [complete tables](wiring-map.md) include all remaining controls. `R#W` is a
direction bit (1 read / 0 write); it is not an active-low enable. The three
`#BANK` levels are shown independently without imposing a bank-number encoding.

## Reserved and omitted connections

- **D0/PE0 and D1/PE1:** USB bridge / USART0. Never attach bus signals here.
- **D18/PD3 and D19/PD2:** USART1 for the RS-232 console.
- **D13/PB7:** reserved because the onboard LED and bootloader may drive it.
- **D4/PG5:** spare, left as an input; no v1 injection enable is assigned.
- **A16-A23:** a12-a19 are omitted in the default IRQ harness. The optional
  address harness connects these and omits #IRQ0-#IRQ7 at b26-b29 and a26-a29.
- **I2C_SCL/SDA:** c22/c23 are omitted. Mega D20/D21 already sense PWROK/BE;
  do not connect their SDA/SCL aliases to the backplane I2C bus or use an I2C shield.

All assigned sense pins become inputs before console startup. SPI, I2C,
USART2/3, external memory and timer pin outputs are disabled. Firmware also
disables JTAG to release PF4-PF7. **Firmware cannot protect the bus before it
runs.** Use a known stock Mega serial bootloader and verify JTAG is disabled in
the board's fuse configuration; if JTAG is enabled, its pins can interfere
during reset/boot. Do not change fuses blindly. Disconnect the harness for ISP
or JTAG programming, which uses pins assigned to bus sensing. Modified
bootloaders, shields and other firmware need a new pin-drive audit. For robust
reset/power isolation, use receive buffers rather than direct connections.

## USB console

Load `mega2560_usb` (or `mega2560_usb_addr24` for the address harness) and connect
through the onboard USB port at **115200, 8N1**.
The USB bridge already connects to USART0, so no UART jumper wires are required.
Do not connect an external RS-232 receiver output to D0: it would share the line
with the onboard USB bridge. The dedicated USART1 build avoids that contention.

## RS-232 console (including Lightman)

Load `mega2560_rs232` (or `mega2560_rs232_addr24` for the address harness).
Use a **MAX3232 transceiver/module powered from the Mega's
5 V**, with its logic ground connected to Mega GND. Select a module explicitly
supporting a 5 V supply and follow its capacitor/decoupling requirements. A raw
MAX3232 needs its charge-pump capacitors, not just VCC/GND connections. RS-232
voltages must never reach Mega GPIO. See the
[TI MAX3232 datasheet](https://www.ti.com/lit/ds/symlink/max3232.pdf).

Falken uses a **DTE male DE-9** connector, matching the BLX schematic and
Lightman's connector convention: pin 2 is RX, pin 3 is TX, and pin 5 is ground.
Connect it to Lightman or another DTE terminal through an explicit **null-modem
cable or adapter**. The TX/RX crossover belongs in that external cable/adapter;
the board and connector harness retain standard DTE wiring.

| Connection | Route |
| --- | --- |
| Mega D18 / PD3 / TX1 | MAX3232 T1IN (pin 11) |
| MAX3232 T1OUT (pin 14) | Falken DE-9 pin 3, TX output |
| Falken DE-9 pin 2, RX input | MAX3232 R1IN (pin 13) |
| MAX3232 R1OUT (pin 12) | Mega D19 / PD2 / RX1 |
| Mega GND / transceiver GND (pin 15) | Falken DE-9 pin 5 |
| Mega 5 V | MAX3232 VCC (pin 16) |

The three-wire null-modem connection is:

| Falken DTE male DE-9 | Terminal DTE DE-9 |
| --- | --- |
| Pin 3, TX output | Pin 2, RX input |
| Pin 2, RX input | Pin 3, TX output |
| Pin 5, ground | Pin 5, ground |

For Lightman's male DE-9, use female connectors at both cable ends. Use one
TX/RX crossover in the complete connection; a null-modem adapter plus a
straight-through cable is equivalent to a null-modem cable.

Pin numbers above refer to the standard 16-pin MAX3232 package; module silkscreen
may name signals from the opposite endpoint's perspective. Check its schematic
or continuity rather than relying on TX/RX labels. Tie unused logic driver inputs
to a defined level per the selected transceiver's instructions. Leave unused
RS-232 channels and DE-9 pins unconnected for this three-wire, no-handshake link.

Set the terminal to **9600 baud, 8 data bits, no parity, 1 stop bit, no flow
control, local echo off, VT100, 80 columns**. Configure any terminal that requires
modem-control inputs for a local/no-handshake connection; no RTS/CTS, DTR/DSR or
XON/XOFF protocol is implemented. A terminal with a different connector needs
an adapter preserving the routes above; a DCE endpoint instead uses a
straight-through connection. Verify DE-9 molded pin numbers
from the actual mating side; solder-side drawings are mirrored.

## Sources and maintenance

Arduino's [official Mega pinout](https://docs.arduino.cc/resources/pinouts/A000067-full-pinout.pdf)
defines the header-to-port mapping. The [PlatformIO board definition](https://docs.platformio.org/en/latest/boards/atmelavr/megaatmega2560.html)
identifies the `megaatmega2560` target. Bus assignments come from this repository's
`doc/bus.md`; the firmware's `pins.def` defines the selected harness. Regenerate
both full tables with `python falken/tools/wiring.py --write`, and run without
`--write` to validate them. This is a wiring specification, not a reviewed PCB.
