# Architecture and injection roadmap

## Read-only baseline

`firmware/include/pins.def` is the common signal list used to build the C++ signal
enumeration and decoding logic, and to generate the documented harness. The
address and data octets each occupy a complete AVR port so their bits can be
read together. AVR port ordering differs from Mega header ordering, which is
why some groups run backwards along the headers.

`FALKEN_MONITOR_IRQ` in `config.h` defaults to 1: PL0-PL7 decode the eight
active-low IRQ sources and `Snapshot::address()` returns only A0-A15. Setting it
to 0 restores A16-A23 on PL and 24-bit address decoding. The physical port reads
and input configuration are identical; the harness, signal enumeration, decoder
and display interpretation change. The dashboard identifies the harness and
does not present unmonitored upper address bits as measured zeros. Individual
IRQs follow the same snapshot timing as other inputs; they do not trigger
capture or latch short pulses. Both modes retain 64 inputs and combined #IRQ.
Host tests and the wiring checker validate both configurations.

`analyzer.h` / `analyzer.cpp` contain the portable snapshot decoder, clock-change
filter, key parser and VT100 renderer. `main.cpp` owns AVR pin setup, Timer1,
UART, the RX queue and capture publication. Host tests exercise the portable
parts without AVR headers or an Arduino installation.

Timer1 calls the clock tracker every 100 us. It only reads all sense ports when
the phase has changed and remained at the new level for another tick. A sample
includes raw register values and a bracketing clock check. It is published to a
single latest-sample mailbox; high-phase samples also update a separate retained
mailbox. Manual requests read the same hardware path in a short atomic block.
There is no capture FIFO or timing trace.

The main loop copies the mailbox and counters with interrupts masked, then
formats and transmits with interrupts enabled. The timer remains active while
serial output blocks on transmit readiness. UART RX uses a 63-byte usable ring;
framing errors, hardware overruns and queue drops increment the RX error counter.
There is no heap allocation. The terminal renderer caches 22 rows of at most
78 visible characters, erases changed-row tails, and parks the cursor at row 23.
It never writes to the bottom/right margin or sends scrolling newlines.

The firmware uses only VT100-era cursor positioning, erase, ASCII designation,
origin/margin reset and normal rendition. It does not require ANSI color,
Unicode, an alternate screen, cursor-visibility extensions or terminal queries.
Arrow/function-key CSI and SS3 sequences are consumed without executing their
letter suffixes as commands. Settings and snapshots are RAM-only.

## Why v1 does not drive pins

The firmware initializes all bus-connected pins as inputs with pull-ups off;
only the selected console TX has an output peripheral enabled. None of the
commands can change bus pin direction. `#RESET`, `#HALT`, `#PSON` and all requests
are observed just like address/data. An injection feature is **not** safe to
implement by adding a command that changes these direction registers.

The repository currently describes five active-low bus requests and five grants.
The CPU card selects one grant, requires it to enable its bus interface, does
not implement a complete arbiter and relies on system coordination of READY/BE.
There is no generic `BUSACK` pin in the actual connector allocation. A future
injector must integrate with the installed arbiter and CPU design instead of
assuming that requesting or halting alone releases all address/data/control
drivers. See the [CPU card notes](../../modules/CPU/README.md).

## Proposed injection carrier (not implemented)

Separate the permanent receive path from a purpose-built drive path. Use latched
address/data outputs and externally controlled tri-state buffers/transceivers.
For wired-OR active-low controls, use suitable open-drain drivers rather than
push-pull outputs. Determine this per signal; the `#` prefix alone does not mean
that a line is electrically open-drain. Never directly drive power-control
signals as an accidental consequence of a generic GPIO command.

Output enables must default to **disabled through hardware pull resistors** during
reset, bootloader execution, disconnects and power faults. Add a physical ARM
switch and independent gating for valid ownership, power-good, and a watchdog
timeout. Losing ownership must disable outputs without waiting for terminal I/O
or firmware to notice. Receive buffers should also handle power sequencing.

A proposed controller sequence is:

1. **Observe:** all drive enables off, physical arm inactive; use the existing UI.
2. **Request:** with explicit arm and a selected requester slot, issue the proper
   bus request and wait for the matching grant with a bounded timeout. Coordinate
   CPU stop/release according to the actual system arbitration design.
3. **Verify isolation:** ensure other masters are disabled and ownership is
   stable before enabling any drivers. A sampled grant bit alone is insufficient.
4. **Drive cycle:** preload outputs while disabled, select direction, then enable
   the appropriate drivers and sequence PHI2/R#W/#VALID with defined timing. The
   external clock must not compete with an injector-generated clock.
5. **Release/fault:** disable drive hardware first, release the request, restore
   clock/CPU control under the agreed handshake, and return to observation.

Injecting one data byte into a running CPU read is a different operation from
becoming bus master: the selected memory/peripheral must also be disabled for
that cycle. It needs its own interlock and cannot be achieved by overriding the
data pins while the existing device still drives them.

The v1 Mega allocation leaves only D4 spare; it cannot also provide a complete
parallel drive interface. Plan a new carrier/harness using external latches,
serial register chains or a dedicated programmable logic device, reserving an
independent hardware inhibit. Register loading can be slow, but ownership and
output-enable gating must remain hardware controlled. Do not silently reuse
sense pins or sacrifice the serial ports. Keep `Snapshot`/display decoding
separate from the future controller state machine so monitoring stays available
while a drive transaction is pending or aborted.

## Possible next milestones

- Validate the 64-line passive harness on the bench and record reliable limits.
- Add a buffered carrier, optional population masks and the remaining ten sense
  channels through a documented expansion interface.
- Add triggered/history capture with explicit queue overflow reporting if needed.
- Design/review arbitration and drive hardware, then add simulated state-machine
  tests and fault-injection bench checks before exposing any drive command.
