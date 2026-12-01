# ROM PCB

32KiB ROM Module PCB

Status: Untested

The ROM module provides up to **32 KiB of read-only storage** on the IMNOTWOPR system bus. U1 is a **28C256 parallel EEPROM** in a 28-pin ZIF socket. The card uses the backplane's **+5 V** supply and the standard **160 mm x 100 mm Eurocard** format with a **96-pin DIN 41612 connector**.

Two DIP switches select the visible ROM window: **SW1 (ROM LOCATION)** sets its address, and **SW2 (ROM SIZE)** selects how much of the chip is accessible. The window can be disabled or set to 1, 2, 4, 8, 16, or 32 KiB. A smaller window does not change the chip's capacity or move the selected contents to the beginning of the chip.

U3 and U4 buffer address bits A0-A15. The address comparison logic and U8 select the configured window when **#VALID is low**. On a selected read (**R/W high**), U6 enables the EEPROM outputs and U5's data buffer. The card does not drive the data bus on writes. Here, **#** denotes an active-low signal; see the [bus assignment](../../doc/bus.md) for connector details.

The EEPROM's **#WE pin is tied to +5 V**, so this revision does **not support in-circuit programming**. Program the chip in an external EEPROM programmer, then install it in the ZIF socket with system power off. Device details are available in the [Microchip AT28C256 datasheet](https://ww1.microchip.com/downloads/aemDocuments/documents/MPD/ProductDocuments/DataSheets/AT28C256-Industrial-Grade-256-Kbit-Paged-Parallel-EEPROM-Data-Sheet-DS20006386.pdf).

## Configuration

The settings below follow the current schematic. **OFF = 0; ON = 1** on both switches: closing a contact connects its input to +5 V, while RN1 and RN2 provide 10 kOhm pull-downs when contacts are open. Contact pairs below are electrical pin numbers, not a left-to-right view of the assembled board. Change settings with system power off.

### SW2 - ROM size

SW2 contact pair **1-6** selects S0, **2-5** selects S1, and **3-4** selects S2. Selection codes are written **S2 S1 S0**, most significant bit first. For example, `100` means S2 ON, S1 OFF, and S0 OFF.

| Selection (S2 S1 S0) | Visible ROM | Required base alignment | SW1 bits used for decoding |
| :---: | ---: | --- | --- |
| `000` | Disabled | Not applicable | None |
| `001` | 1 KiB | `$0400` | A15-A10 |
| `010` | 2 KiB | `$0800` | A15-A11 |
| `011` | 4 KiB | `$1000` | A15-A12 |
| `100` | 8 KiB | `$2000` | A15-A13 |
| `101` | 16 KiB | `$4000` | A15-A14 |
| `110` | 32 KiB | `$8000` | A15 only |
| `111` | Reserved; currently disabled | Not applicable | None |

Use `000` to disable the module. Both unused multiplexer inputs (`000` and `111`) are tied low in this revision. All switches OFF therefore leaves the ROM disabled.

### SW1 - ROM location

Each contact selects the required value of one address bit. Combine the hexadecimal weights of the enabled bits to obtain the base address, leaving bits unused by the selected size OFF for clarity.

| SW1 contact pair | Address bit | Hexadecimal weight |
| :---: | :---: | --- |
| 1-12 | A10 | `$0400` |
| 2-11 | A11 | `$0800` |
| 3-10 | A12 | `$1000` |
| 4-9 | A13 | `$2000` |
| 5-8 | A14 | `$4000` |
| 6-7 | A15 | `$8000` |

The window must start at a multiple of its size, and ends at **base + size - 1**. Lower SW1 bits omitted from the size table are ignored by the decoder; setting them does not shift the window. For example, an 8 KiB window can start at `$0000`, `$2000`, `$4000`, `$6000`, `$8000`, `$A000`, `$C000`, or `$E000`, but not at `$E400`.

Common configurations at the top of the 6502 address space are shown below. SW1 codes are written **A15 A14 A13 A12 A11 A10**, in descending bit order, rather than contact-pair order. `1` means ON.

| Visible ROM | CPU address range | SW2 (S2 S1 S0) | SW1 (A15 ... A10) | Chip offset for the first byte |
| ---: | --- | :---: | :---: | --- |
| 1 KiB | `$FC00-$FFFF` | `001` | `111111` | `$7C00` |
| 2 KiB | `$F800-$FFFF` | `010` | `111110` | `$7800` |
| 4 KiB | `$F000-$FFFF` | `011` | `111100` | `$7000` |
| 8 KiB | `$E000-$FFFF` | `100` | `111000` | `$6000` |
| 16 KiB | `$C000-$FFFF` | `101` | `110000` | `$4000` |
| 32 KiB | `$8000-$FFFF` | `110` | `100000` | `$0000` |

For example, to select 8 KiB at `$E000`, turn ON SW1's A15, A14, and A13 contacts (pairs 6-7, 5-8, and 4-9), leave its other contacts OFF, and set SW2 to `100`.

### System integration

- Select a window that does not overlap another enabled ROM, RAM, or I/O device on the same bus. Multiple ROM cards are possible with non-overlapping windows. Also account for the CPU card's local RAM: accesses handled locally do not select this external ROM.
- This revision decodes only **A0-A15**. **A16-A23 and the BANK selection signals are not decoded**, so the configured window repeats in every 64 KiB address bank on a system that uses upper address bits. Bank-specific ROM selection requires additional decoding; the switches do not select a 65C816 bank.
- For a 6502 boot ROM, include the vector addresses `$FFFA-$FFFF` in the visible window and supply valid vectors in the image. The top-of-memory configurations above include them.
- The card relies on the bus master's **#VALID** signal for cycle qualification; there is no separate PHI2 gate on this card. The board remains untested, so these settings describe the design rather than hardware validation.

See [Typical ROM Address Arrangement](../../doc/rom.md) for the general alignment scheme.

## Programming the ROM image

### CPU addresses and chip offsets

**The programmer's chip address is not necessarily the CPU address or the offset within the visible window.** The EEPROM has 15 address inputs, A0-A14, connected to the corresponding buffered bus signals. A15 participates in chip selection but is not an EEPROM address input. Consequently, for any selected CPU address:

```text
chip offset = CPU address & $7FFF
```

The size and location switches control chip selection only; they do not subtract the configured base address from the address presented to the EEPROM. In particular, a smaller ROM window often uses a region partway through the 32 KiB chip.

For a raw binary whose first byte belongs at CPU address `B`, load that first byte at **chip offset `B & $7FFF`**. The file must fit within the selected window. Examples:

- A 32 KiB image for `$8000-$FFFF` starts at chip offset `$0000`.
- A 16 KiB image for `$C000-$FFFF` starts at chip offset `$4000`.
- An 8 KiB image for `$E000-$FFFF` starts at chip offset `$6000`, occupying `$6000-$7FFF`. Writing it at chip offset `$0000` would put it outside the selected window.
- A 4 KiB image for `$9000-$9FFF` starts at chip offset `$1000`. Offsets are needed for some windows away from the top of memory, too.

CPU addresses that differ only in A15 use the same physical chip offsets. For example, windows at `$6000-$7FFF` and `$E000-$FFFF` both access chip offsets `$6000-$7FFF`; SW1 determines which CPU window selects the card. Moving the window does not relocate absolute addresses or vectors embedded in the program, so assemble/link the firmware for its intended **CPU address**.

### Preparing and writing the file

1. Choose the CPU window and build the firmware for that address range. Determine whether the output is a window-sized raw binary, an already padded 32 KiB chip image, or an address-bearing format such as Intel HEX. Raw binaries do not contain a load address.
2. For a window-sized binary, either load it into the programmer's buffer at the calculated destination offset, or prepare a full **32,768-byte** image with the firmware at that offset. A typical fill value for unused bytes is `$FF`. For the 8 KiB `$E000` example, prepend `$6000` bytes (24 KiB) of fill to the 8 KiB binary.
3. If the file is already a full chip image with the correct padding, load it at offset **zero**; do not apply the offset a second time. For Intel HEX or another address-bearing format, confirm that the imported addresses refer to chip offsets, or configure the importer's address translation explicitly.
4. Select the exact EEPROM device in the programmer. Check its distinction between **source file offset**, **buffer destination address**, and **device programming address**. The desired result is that file byte zero of an unpadded image reaches the calculated chip offset; a source offset would instead skip bytes in the file.
5. Inspect the buffer at the expected chip addresses, program the device, and run the programmer's read-back/verify operation. With power off, install the chip in the correct orientation and set SW1/SW2 to match the firmware's CPU window.

For a 6502 image, the NMI, RESET, and IRQ/BRK vectors at CPU addresses `$FFFA`, `$FFFC`, and `$FFFE` must appear at chip offsets **`$7FFA`, `$7FFC`, and `$7FFE`** respectively. Each is a two-byte CPU address, low byte first. In an unpadded 8 KiB image starting at `$E000`, those words are at file offsets `$1FFA`, `$1FFC`, and `$1FFE`; loading the file at chip offset `$6000` puts them in the correct locations. Their stored values remain CPU addresses, not chip offsets.

## Documents

- [Schematic](schematic.pdf)
- [Assembly](assembly.pdf)
- [Bill of Materials](bom.csv)
- [Interactive Bill of Materials](ibom.html)

## Gerber To Order

- [Default](gerber_to_order/ROM_160.0x100.0mm_for_Default.zip)
- [Elecrow](gerber_to_order/ROM_160.0x100.0mm_for_Elecrow.zip)
- [FusionPCB](gerber_to_order/ROM_160.0x100.0mm_for_FusionPCB.zip)
- [JLCPCB](gerber_to_order/ROM_160.0x100.0mm_for_JLCPCB.zip)
- [PCBWay](gerber_to_order/ROM_160.0x100.0mm_for_PCBWay.zip)

## Rendered Images

### Top 3D

![PCB Top 3D Render](top_3d.png)

### Top

![PCB Top Render](top.png)

### Bottom

![PCB Bottom Render](bottom.png)
