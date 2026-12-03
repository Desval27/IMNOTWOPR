/** @file main.cpp
 * @brief ATmega2560 input setup, interrupt-driven acquisition and console loop.
 */
#include "analyzer.h"
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/wdt.h>
#include <string.h>
#include <util/atomic.h>

#ifndef FALKEN_UART
#define FALKEN_UART 0
#endif
#ifndef FALKEN_BAUD
#define FALKEN_BAUD 115200UL
#endif
#if F_CPU != 16000000UL
#error Falken currently requires a 16 MHz Mega 2560
#endif
#if FALKEN_UART == 0
#define UART_A UCSR0A
#define UART_B UCSR0B
#define UART_C UCSR0C
#define UART_DIV UBRR0
#define UART_DATA UDR0
#define UART_RX_VECTOR USART0_RX_vect
#elif FALKEN_UART == 1
#define UART_A UCSR1A
#define UART_B UCSR1B
#define UART_C UCSR1C
#define UART_DIV UBRR1
#define UART_DATA UDR1
#define UART_RX_VECTOR USART1_RX_vect
#else
#error Use UART 0 (USB) or UART 1 (RS-232 transceiver)
#endif

using namespace falken;
namespace
{
// Volatile byte storage keeps ISR publication explicit. Main copies it with
// interrupts masked; formatting and transmission always run with IRQs enabled.
volatile uint8_t latest_bytes[sizeof(Snapshot)] = {};
volatile uint8_t high_bytes[sizeof(Snapshot)] = {};
volatile uint32_t ticks = 0, samples = 0, rejected = 0;
volatile bool automatic = true, have_sample = false, have_high = false;
ClockTracker tracker; // ISR-owned, except during atomic mode changes.
volatile uint8_t rx[64], rx_head = 0, rx_tail = 0;
volatile uint16_t rx_errors = 0;

/**
 * @brief Read PHI2 directly from the Mega D2 / PE4 input.
 * @return True when the sampled pin level is high.
 */
bool clock_high()
{
    return (PINE & _BV(PE4)) != 0;
}

/**
 * @brief Read all sense ports sequentially and bracket the read with PHI2 checks.
 * @return Raw port values with clock_stable set when the bracketing levels agree.
 * @pre Call with interrupts disabled to avoid preemption between port reads.
 * @note Agreement does not prove simultaneous data or exclude missed clock edges.
 */
Snapshot read_bus()
{
    Snapshot s = {};
    // No writes to PINx: on AVR those would toggle output latches.
    s.ports[static_cast<uint8_t>(Port::E)] = PINE;
    s.ports[static_cast<uint8_t>(Port::A)] = PINA;
    s.ports[static_cast<uint8_t>(Port::C)] = PINC;
    s.ports[static_cast<uint8_t>(Port::L)] = PINL;
    s.ports[static_cast<uint8_t>(Port::F)] = PINF;
    s.ports[static_cast<uint8_t>(Port::K)] = PINK;
    s.ports[static_cast<uint8_t>(Port::B)] = PINB;
    s.ports[static_cast<uint8_t>(Port::D)] = PIND;
    s.ports[static_cast<uint8_t>(Port::G)] = PING;
    s.ports[static_cast<uint8_t>(Port::H)] = PINH;
    s.ports[static_cast<uint8_t>(Port::J)] = PINJ;
    s.clock_stable = s.high(Signal::PHI2) == clock_high();
    return s;
}

/**
 * @brief Publish an accepted sample, retaining high-phase samples separately.
 * @param s Snapshot to publish; an unstable one only increments rejected.
 * @pre Interrupts are disabled, either by ISR entry or an atomic block.
 * @details Updates the latest mailbox and sample count on acceptance. Also
 * updates the high-phase mailbox when PHI2 is high, regardless of #VALID.
 */
void publish(const Snapshot &s)
{
    if (!s.clock_stable)
    {
        ++rejected;
        return;
    }
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&s);
    for (uint8_t i = 0; i < sizeof(s); ++i)
        latest_bytes[i] = bytes[i];
    have_sample = true;
    if (s.high(Signal::PHI2))
    {
        for (uint8_t i = 0; i < sizeof(s); ++i)
            high_bytes[i] = bytes[i];
        have_high = true;
    }
    ++samples;
}

/**
 * @brief Disable peripheral pin drivers and configure sense pins as inputs.
 * @pre Call during startup with interrupts disabled, before init_uart().
 * @details Disables JTAG, clears direction/output latches and enables digital
 * input buffers. No internal bus pull-ups are enabled.
 * @note Cannot control pin behavior during reset or bootloader execution.
 */
void init_inputs()
{
    // Disable alternate-function outputs before touching direction registers.
    UCSR0B = UCSR1B = UCSR2B = UCSR3B = 0;
    SPCR = 0;
    TWCR = 0;
    ADCSRA = 0;
    XMCRA = 0;
    XMCRB = 0;
    TCCR0A = TCCR0B = TCCR1A = TCCR1B = TCCR2A = TCCR2B = 0;
    TCCR3A = TCCR3B = TCCR4A = TCCR4B = TCCR5A = TCCR5B = 0;
    TIMSK0 = TIMSK1 = TIMSK2 = TIMSK3 = TIMSK4 = TIMSK5 = 0;
    EIMSK = 0;
    PCICR = 0;
    // Disable JTAG with two consecutive writes (within the four-cycle window).
    const uint8_t jtd = MCUCR | _BV(JTD);
    MCUCR = jtd;
    MCUCR = jtd;
    DDRA = DDRB = DDRC = DDRD = DDRE = DDRF = DDRG = DDRH = DDRJ = DDRK = DDRL = 0;
    PORTA = PORTB = PORTC = PORTD = PORTE = PORTF = PORTG = PORTH = PORTJ = PORTK = PORTL = 0;
    DIDR0 = DIDR1 = DIDR2 = 0; // Analog-header pins are digital inputs here.
}

/**
 * @brief Configure the selected console UART for 8N1 with receive interrupts.
 * @pre init_inputs() has run and global interrupts remain disabled.
 * @details Uses FALKEN_UART and FALKEN_BAUD, enabling double-speed mode and the
 * selected TX output. Does not enable hardware or software flow control.
 */
void init_uart()
{
    // UART0/1 control bit positions are identical on ATmega2560. U2X mode.
    UART_A = _BV(U2X0);
    UART_DIV = (F_CPU + 4UL * FALKEN_BAUD) / (8UL * FALKEN_BAUD) - 1;
    UART_C = _BV(UCSZ01) | _BV(UCSZ00); // 8N1
    UART_B = _BV(RXEN0) | _BV(TXEN0) | _BV(RXCIE0);
}

/**
 * @brief Queue a string to the selected UART, waiting for each transmit slot.
 * @param text Null-terminated string to transmit verbatim.
 * @pre UART is initialized; call from the main loop with interrupts enabled.
 * @note Blocks on UART readiness but allows capture/RX interrupts to run. May
 * return before the final byte has physically finished transmitting.
 */
void write_serial(const char *text)
{
    while (*text)
    {
        while (!(UART_A & _BV(UDRE0)))
        {
        }
        UART_DATA = *text++;
    }
}

/**
 * @brief Remove one byte from the single-producer/single-consumer RX queue.
 * @param[out] ch Received byte; unchanged if the queue is empty.
 * @return True if a byte was removed, otherwise false.
 * @pre Only the main loop consumes bytes; only the UART RX ISR produces them.
 */
bool read_key(uint8_t &ch)
{
    if (rx_tail == rx_head)
        return false;
    ch = rx[rx_tail];
    rx_tail = (rx_tail + 1) & 63;
    return true;
}

/**
 * @brief Copy capture mailboxes and diagnostics with interrupts briefly masked.
 * @param[out] now Timer tick count at the copy, in 100 us units modulo 2^32.
 * @return Consistent display view; coalesced is left zero for the caller to fill.
 * @note Restores the caller's previous interrupt state before returning.
 */
View get_view(uint32_t &now)
{
    View v = {};
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
    {
        uint8_t *latest = reinterpret_cast<uint8_t *>(&v.latest);
        uint8_t *high = reinterpret_cast<uint8_t *>(&v.last_high);
        for (uint8_t i = 0; i < sizeof(Snapshot); ++i)
        {
            latest[i] = latest_bytes[i];
            high[i] = high_bytes[i];
        }
        now = ticks;
        v.samples = samples;
        v.edges = tracker.edges();
        v.rejected = rejected;
        v.rx_errors = rx_errors;
        v.automatic = automatic;
        v.have_sample = have_sample;
        v.have_high = have_high;
    }
    return v;
}
Display display(write_serial);
Keys keys;
} // namespace

/**
 * @brief Service the 100 us timer tick and capture a settled clock phase.
 * @details Runs with interrupts masked. Rejects a sample if PHI2 changes between
 * the settling decision and the read, or during the bracketing check.
 */
ISR(TIMER1_COMPA_vect)
{
    ++ticks;
    const bool phase = clock_high();
    if (tracker.tick(phase, automatic))
    {
        Snapshot s = read_bus();
        // A change between the poll and first port read has not settled either.
        if (s.high(Signal::PHI2) != phase)
            s.clock_stable = false;
        publish(s);
    }
}

/**
 * @brief Receive one console byte or account for an error/drop.
 * @details Reads UART status before data, discards bytes with framing/parity/
 * overrun errors, and enqueues good bytes unless the RX queue is full.
 */
ISR(UART_RX_VECTOR)
{
    const uint8_t status = UART_A;
    const uint8_t ch = UART_DATA;
    const uint8_t next = (rx_head + 1) & 63;
    if ((status & (_BV(FE0) | _BV(DOR0) | _BV(UPE0))) || next == rx_tail)
    {
        ++rx_errors;
    }
    else
    {
        rx[rx_head] = ch;
        rx_head = next;
    }
}

/**
 * @brief Initialize read-only hardware and run the console/render loop forever.
 * @details Captures initial bus state, starts polling, handles console commands
 * and limits routine rendering to ten passes per second or UART throughput.
 * @note Never returns; all bus sensing remains input-only.
 */
int main()
{
    cli();
    MCUSR = 0;
    wdt_disable();
    init_inputs();
    init_uart();
    tracker.reset(clock_high());
    publish(read_bus());
    // 16 MHz / 8 / 200 = 10 kHz. Compare outputs remain disconnected.
    TCNT1 = 0;
    OCR1A = 199;
    TIFR1 = _BV(OCF1A);
    TCCR1B = _BV(WGM12) | _BV(CS11);
    TIMSK1 = _BV(OCIE1A);
    sei();
    display.redraw();
    bool force = true;
    uint32_t last_draw = 0, displayed_samples = 0, coalesced = 0;
    uint32_t displayed_rejected = 0;
    uint16_t displayed_errors = 0;
    for (;;)
    {
        uint8_t ch;
        // Bound command draining so a pasted stream cannot starve rendering.
        for (uint8_t count = 0; count < 16 && read_key(ch); ++count)
        {
            switch (keys.feed(ch))
            {
            case Command::ToggleAuto:
                ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
                {
                    automatic = !automatic;
                    tracker.reset(clock_high());
                }
                force = true;
                break;
            case Command::Sample:
                ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
                {
                    publish(read_bus());
                }
                force = true;
                break;
            case Command::Redraw:
                display.redraw();
                force = true;
                break;
            case Command::None:
                break;
            }
        }
        uint32_t now;
        View v = get_view(now);
        const bool changed =
            v.samples != displayed_samples || v.rejected != displayed_rejected || v.rx_errors != displayed_errors;
        // At most 10 render passes/sec; at low baud the UART sets a lower limit.
        if (force || (changed && uint32_t(now - last_draw) >= 1000))
        {
            const uint32_t delta = v.samples - displayed_samples;
            if (delta > 1)
                coalesced += delta - 1;
            v.coalesced = coalesced;
            display.render(v);
            displayed_samples = v.samples;
            displayed_rejected = v.rejected;
            displayed_errors = v.rx_errors;
            last_draw = now;
            force = false;
        }
    }
}
