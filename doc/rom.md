# Typical ROM Address Arrangement

For simplicity and availability typical 32k parallel EEPROM is used. All designs so far use the [AT28C256](https://ww1.microchip.com/downloads/aemDocuments/documents/MPD/ProductDocuments/DataSheets/AT28C256-Industrial-Grade-256-Kbit-Paged-Parallel-EEPROM-Data-Sheet-DS20006386.pdf) from Microchip.  It is fairly cheap and has a simple hookup.

Multiple ROM modules are permitted as long as their memory ranges do not overlap.

Bank selection is currently not implemented but will later be tied into the decoding logic.

Currently no ROM modules support in-circuit programming.  This may change in the future.  ZIF sockets are recommended.

The default ROM module for IMNOTWOPR allows both the size and location of the ROM to be configured.  The full 32k does not have to be used.  To keep the decoding logic straightforward the allowed memory locations for the ROM are based on the alignment determined by the size.  For example a full 32k can only appear at addresses $0000 and $8000 (with the former not being especially useful since that conflicts with the 6502's stack & zero page area...but this is not limited to just the 6502), and a 16k window of that ROM can appear at addresses $0000, $4000, $8000, $C000.  Arbitrary locations are not allowed.

## Example Configurations

| ROM Size     | Address Bits                    | Alignment | Permitted Locations                |
| :---         | :---:                           | :---: | :---                                   |
| 0k, Disabled | <hr/>                           | <hr/> | <hr/>                                  |
| 1k           | A<sub>15</sub> - A<sub>10</sub> | $0400 | $0000, $0400, $0800, $0C00, $1000, ... |
| 2k           | A<sub>15</sub> - A<sub>11</sub> | $0800 | $0000, $0800, $1000, $1800, $2000, ... |
| 4k           | A<sub>15</sub> - A<sub>12</sub> | $1000 | $0000, $1000, $2000, $3000, $4000, ... |
| 8k           | A<sub>15</sub> - A<sub>13</sub> | $2000 | $0000, $2000, $4000, $6000, $8000, ... |
| 16k          | A<sub>15</sub> - A<sub>14</sub> | $4000 | $0000, $4000, $8000, $C000             |
| 32k          | A<sub>15</sub> Only             | $8000 | $0000, $8000                           |


