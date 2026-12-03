# Falken bench acceptance

Software builds and host tests do not establish electrical correctness. These
checks remain **pending on physical hardware**. Record board revision, firmware
revision, harness mode/build environment, harness length, bus card revisions,
terminal and observed clock limits
when performing them.

## Without the IMNOTWOPR bus

1. Confirm a 5 V, 16 MHz ATmega2560 Mega board and stock serial bootloader. Check
   JTAG fuse state and any shields/modifications against the wiring guide.
2. Build/flash the USB profile with the bus disconnected. Open a VT100 emulator
   at 115200/8N1/no flow control, 80x24. Press R; verify the title, no scrolling,
   and readable controls. Confirm the displayed harness mode matches the wiring.
   Floating inputs will display arbitrary levels.
3. Keep the bus disconnected. Through the harness resistors, apply known 0 V/5 V
   test levels to each input from the powered Mega's own supply. Walk a single
   high bit through all 16 address and 8 data inputs in IRQ mode. Verify $0001
   through $8000 and $01 through $80, including the reversed PC header order.
   Hold all eight IRQ inputs high, then walk a low through D49 down to D42;
   verify only the corresponding #IRQ0-#IRQ7 source reads 0* and the address
   stays unchanged. Verify LAST HIGH labels only A0-15. For the `_addr24` build
   and matching harness, instead walk all 24 address bits ($000001 through
   $800000), including reversed PL order, and verify six-digit LAST HIGH values.
4. Hold the clock low. In MANUAL, vary inputs and verify the displayed sample
   stays fixed until Space/S/Enter. Verify A only changes mode and R only redraws.
   CR/LF from Enter should cause one sample. Arrow/function keys should not
   toggle AUTO or take samples.
5. Walk each control input, verify its literal 0/1 value, and check active-low
   `*` marks. In particular #VALID=0 must read VALID and R#W=1 must read READ.
6. With a slow, clean logic clock on D2, confirm each phase settles before capture
   and that returning low preserves LAST HIGH. Change data with PHI2 stopped;
   confirm AUTO does not refresh until another edge or a manual sample.
7. Check that attached probe inputs have no active output drive or pull-ups in
   the application. Observe reset/startup too. A scope or suitable resistive
   test load is needed; a floating digital reading alone does not prove high-Z.
8. Build/flash the RS-232 profile. Test D18/D19 through the transceiver at 9600
   baud using the defined DTE male DE-9 connector and an explicit null-modem
   cable/adapter to the DTE terminal, preferably Lightman. With the cable
   disconnected, continuity-check 2 to 3, 3 to 2 and 5 to 5; the board connector
   itself must remain pin 2 RX, pin 3 TX, pin 5 ground. Confirm both display
   output and keyboard commands. USB remains the upload path.

## With the bus

1. Inspect DIN row/contact orientation and continuity, including all grounds.
   Check for shorts to power rails. Follow the power sequencing in the wiring
   guide; do not leave an unpowered device attached to driven bus lines.
2. Start IMNOTWOPR with PHI2 stopped in the CLX TEST setting. Connect the powered
   harness and compare manual samples with a logic probe/meter. Verify address
   and data groups separately before trusting the entire readout.
3. Establish what terminates IRQ sources (or upper address in address mode), request/grant, bank and 65C816
   signals. Mark unwired/undriven signals in the bench record; arbitrary readings
   on these are expected and do not prove a CPU or firmware fault.
4. Step PHI2 high and low. Check #VALID against the CPU external/local-RAM cycle
   behavior, and compare LAST HIGH with a known external read/write value.
5. Increase the slow clock from about 1 Hz toward the CLX maximum. Compare
   observed edges with a reference instrument over a fixed interval, allowing
   for entering/leaving AUTO. Verify sampling delay and both phase durations.
   Confirm the bus still operates with the analyzer attached.
6. At rates above screen throughput, confirm Coalesced grows, captures continue,
   and the A/Space/R commands remain usable. The screen should recover after
   stopping the clock. Check both 115200 USB and 9600 RS-232.
7. If testing the normal fast clock, treat all measurements as invalid; check
   only that the console stays responsive. Polling can alias silently and there
   is no fast-clock alarm. Return to TEST before interpreting values.
8. Test a full redraw after a terminal reconnect and manual freeze while the
   bus continues changing. Verify no bus behavior changes when pressing keys.

Acceptance requires no electrical interference, correct sense mapping/polarity,
reliable readings in the measured slow-clock range and stable terminal behavior.
Any future injection carrier requires an additional hardware ownership/reset/
watchdog fault-test plan before being allowed to drive the bus.
