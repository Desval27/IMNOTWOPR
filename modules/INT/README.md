# INT PCB

Prioritized Interrupt Controller

Status: Untested

The **INT** module combines the backplane's eight active-low interrupt requests, **#IRQ0-#IRQ7**, into the CPU's **#IRQ** signal. It provides two memory-mapped, read-only registers: a bitmap of all active requests and a priority vector identifying the highest-priority active source. The board operates from the backplane's **+5 V** supply.

U1 buffers the interrupt inputs, and U3, a **74HC148**, assigns fixed priority: **IRQ7 is highest; IRQ0 is lowest**. Any active source asserts the open-drain master interrupt output, labelled **#MIRQ** on the schematic and connected to **#IRQ** on the bus. D1 indicates an active master interrupt. Priority determines the source reported by the vector register; it does not suppress other requests in the status register. See the [74HC148 datasheet](https://www.ti.com/lit/ds/symlink/sn74hc148.pdf) for the encoder's truth table.

## Registers

The following values are those seen by the CPU, after inversion by U4. Although the interrupt wires are active-low, the software-visible status bits are **active-high**.

| Address | Register | Read value |
| --- | --- | --- |
| `BASE` | Status | Bit *n* is 1 while #IRQ*n* is asserted. `$00` means no active sources. |
| `BASE + 1` | Vector | Bit 7 is 1 if any source is active; bits 2-0 contain the highest-priority source number (0-7). Bits 6-3 are zero. |

With no requests, the vector reads **`$00`**. With a request, it reads **`$80-$87`**: IRQ0 produces `$80`, IRQ7 produces `$87`. Check bit 7 before using the source number. For example, simultaneous IRQ2 and IRQ5 requests produce status `$24` and vector `$85`.

These registers report **live input levels**. U9 and U12 are 74HCT573 latches with their latch-enable inputs tied high, so they remain transparent; the board does not capture or queue interrupt events. Reading either register does not acknowledge or clear an interrupt. Software must service and clear the condition at the originating peripheral, then check for remaining requests. There are no programmable masks, priority settings, or writeable registers on this revision, and writes do not enable the card's data-bus outputs.

The vector is a source number for software dispatch, not a handler address or a replacement for the CPU's interrupt vector. Sources sharing one IRQ line must be distinguished by polling those peripherals. Status and vector reads are separate observations and can differ if requests change between reads.

## Address configuration

**SW1 (ADDRESS HIGH)** sets A15-A8, and **SW2 (ADDRESS LOW)** sets A7-A1. The card occupies **two consecutive bytes**, starting at an **even base address**. A0 selects status (`0`) or vector (`1`), rather than participating in the base-address comparison.

**OFF = 0; ON = 1.** Closing a used switch contact connects its comparator input to +5 V; RN1 and RN2 provide 10 kOhm pull-downs when contacts are open. Change settings with system power off. The contact pairs below are electrical pin numbers, not a left-to-right view of the assembled board.

| Switch position | Contact pair | SW1 address bit / weight | SW2 address bit / weight |
| :---: | :---: | --- | --- |
| 1 | 1-16 | A8 / `$0100` | Unused; leave OFF |
| 2 | 2-15 | A9 / `$0200` | A1 / `$0002` |
| 3 | 3-14 | A10 / `$0400` | A2 / `$0004` |
| 4 | 4-13 | A11 / `$0800` | A3 / `$0008` |
| 5 | 5-12 | A12 / `$1000` | A4 / `$0010` |
| 6 | 6-11 | A13 / `$2000` | A5 / `$0020` |
| 7 | 7-10 | A14 / `$4000` | A6 / `$0040` |
| 8 | 8-9 | A15 / `$8000` | A7 / `$0080` |

Add the weights of the enabled contacts to obtain `BASE`. **SW2 position 1 has no effect**: its supply-side pin is unconnected, and the corresponding comparator inputs remain low. It cannot select an odd base address or disable the card.

Example configurations are shown below; these are choices, not reserved system addresses. Binary codes are written **most significant bit first**, corresponding to switch positions **8 through 1**. `1` means ON.

| Status address | Vector address | SW1 (A15 ... A8) | SW2 (A7 ... A1, unused) |
| --- | --- | :---: | :---: |
| `$C000` | `$C001` | `11000000` | `00000000` |
| `$C080` | `$C081` | `11000000` | `10000000` |
| `$DFE0` | `$DFE1` | `11011111` | `11100000` |

For example, `$C080` requires SW1 positions **7 and 8** and SW2 position **8** ON, with all other positions OFF. All switches OFF selects **`$0000-$0001`**; it does **not** disable the module. Address selection controls register access only: interrupt aggregation remains active regardless of whether the CPU reads the card.

### System integration

- Reserve both register addresses without overlapping enabled RAM, ROM, or other I/O. Account for the CPU card's local RAM, which can prevent accesses from reaching the external bus.
- Only **A0-A15** are decoded. **A16-A23 and BANK0-BANK2 are unused**, so the register pair repeats in every 64 KiB address bank on a system using upper address bits. The switches do not select a 65C816 bank.
- Register reads require **#VALID low** and **R/W high**. There is no separate PHI2 gate on this card; the bus master must qualify external cycles correctly.
- The schematic requires the bus terminator to provide pull-ups on **all IRQ lines**, including unused source lines and the shared master #IRQ. INT does not provide those pull-ups. See the [bus assignment](../../doc/bus.md) and [terminator card](../XXX/README.md).
- This description follows the current schematic and component logic. The board remains **untested**; electrical timing and operation still require hardware validation.

## Documents

- [Schematic](schematic.pdf)
- [Assembly](assembly.pdf)
- [Bill of Materials](bom.csv)
- [Interactive Bill of Materials](ibom.html)

## Gerber To Order

- [Default](gerber_to_order/INT_160.0x100.0mm_for_Default.zip)
- [Elecrow](gerber_to_order/INT_160.0x100.0mm_for_Elecrow.zip)
- [FusionPCB](gerber_to_order/INT_160.0x100.0mm_for_FusionPCB.zip)
- [JLCPCB](gerber_to_order/INT_160.0x100.0mm_for_JLCPCB.zip)
- [PCBWay](gerber_to_order/INT_160.0x100.0mm_for_PCBWay.zip)

## Rendered Images

### Top 3D

![PCB Top 3D Render](top_3d.png)

### Top

![PCB Top Render](top.png)

### Bottom

![PCB Bottom Render](bottom.png)
