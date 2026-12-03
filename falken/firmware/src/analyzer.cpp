/** @file analyzer.cpp
 * @brief Implement portable signal decoding and the terminal dashboard.
 */
#include "analyzer.h"
#include <stdio.h>
#include <string.h>
#ifdef __AVR__
#include <avr/pgmspace.h>
#define FORMAT(buffer, ...) snprintf_P(buffer, sizeof(buffer), __VA_ARGS__)
#define TEXT(s) PSTR(s)
#else
#define FORMAT(buffer, ...) snprintf(buffer, sizeof(buffer), __VA_ARGS__)
#define TEXT(s) s
#endif

namespace falken
{
bool Snapshot::high(Signal signal) const
{
    switch (signal)
    {
#define PIN(id, label, contact, port, bit, digital, low)                                                               \
    case Signal::id:                                                                                                   \
        return (ports[static_cast<uint8_t>(Port::port)] & (1U << bit)) != 0;
#include "pins.def"
#undef PIN
    default:
        return false;
    }
}
bool Snapshot::asserted(Signal signal) const
{
    switch (signal)
    {
#define PIN(id, label, contact, port, bit, digital, low)                                                               \
    case Signal::id:                                                                                                   \
        return high(signal) != low;
#include "pins.def"
#undef PIN
    default:
        return false;
    }
}
uint32_t Snapshot::address() const
{
    return uint32_t(ports[static_cast<uint8_t>(Port::A)]) | (uint32_t(ports[static_cast<uint8_t>(Port::C)]) << 8)
#if !FALKEN_MONITOR_IRQ
           | (uint32_t(ports[static_cast<uint8_t>(Port::L)]) << 16)
#endif
        ;
}
uint8_t Snapshot::data() const
{
    return ports[static_cast<uint8_t>(Port::F)];
}

void ClockTracker::reset(bool high)
{
    phase_ = high;
    pending_ = false;
}
bool ClockTracker::tick(bool high, bool automatic)
{
    if (!automatic)
    {
        reset(high);
        return false;
    }
    if (high != phase_)
    {
        phase_ = high;
        pending_ = true;
        ++edges_;
        return false;
    }
    if (!pending_)
        return false;
    pending_ = false;
    return true;
}

Command Keys::feed(uint8_t ch)
{
    // Swallow CSI/SS3 sequences so arrow/function keys cannot trigger commands.
    if (ch == 27)
    {
        escape_ = 1;
        return Command::None;
    }
    if (escape_ == 1)
    {
        escape_ = (ch == '[' || ch == 'O') ? 2 : 0;
        return Command::None;
    }
    if (escape_ == 2)
    {
        if (ch >= 0x40 && ch <= 0x7e)
            escape_ = 0;
        return Command::None;
    }
    switch (ch)
    {
    case 'a':
    case 'A':
        return Command::ToggleAuto;
    case ' ':
    case 's':
    case 'S':
    case '\r':
        return Command::Sample;
    case 'r':
    case 'R':
    case 12:
        return Command::Redraw;
    default:
        return Command::None;
    }
}

/**
 * @brief Format the low bits of an integer as a binary string, MSB first.
 * @param value Integer whose low @p count bits are formatted.
 * @param count Number of bits to write, in the range 0-32.
 * @param[out] output Buffer with room for count + 1 bytes, including the terminator.
 */
static void bits(uint32_t value, uint8_t count, char *output)
{
    for (uint8_t i = 0; i < count; ++i)
        output[i] = (value & (uint32_t(1) << (count - i - 1))) ? '1' : '0';
    output[count] = 0;
}
/**
 * @brief Convert a sampled level to an unsigned value for numeric formatting.
 * @param s Snapshot to inspect.
 * @param signal Signal whose raw level is requested.
 * @return 1 for high, or 0 for low or an invalid signal ID.
 */
static unsigned level(const Snapshot &s, Signal signal)
{
    return s.high(signal) ? 1U : 0U;
}
/**
 * @brief Select the display marker for a signal's polarity-adjusted state.
 * @param s Snapshot to inspect.
 * @param signal Signal whose assertion state is requested.
 * @return '*' when asserted, otherwise '-'.
 */
static char active(const Snapshot &s, Signal signal)
{
    return s.asserted(signal) ? '*' : '-';
}

void Display::redraw()
{
    // ANSI mode, ASCII G0, normal origin/margins/attributes; no color extensions.
    write_("\x1b<\x1b(B\x0f\x1b[?6l\x1b[r\x1b[0m\x1b[2J\x1b[H");
    memset(previous_, 0, sizeof(previous_));
}
void Display::row(uint8_t number, const char *value)
{
    if (strcmp(previous_[number - 1], value) == 0)
        return;
    char cursor[16];
    FORMAT(cursor, TEXT("\x1b[%u;1H"), unsigned(number));
    write_(cursor);
    write_(value);
    write_("\x1b[K");
    strncpy(previous_[number - 1], value, sizeof(previous_[0]) - 1);
    previous_[number - 1][sizeof(previous_[0]) - 1] = 0;
}

void Display::render(const View &v)
{
    char line[79], address_bits[25], data_bits[9];
    const Snapshot &s = v.latest;
    FORMAT(line, TEXT("FALKEN / IMNOTWOPR bus analyzer                         READ ONLY"));
    row(1, line);
    if (v.have_sample)
    {
        FORMAT(line, TEXT("Mode: %-6s   PHI2: %u   R/W: %-5s   external cycle: %s"), v.automatic ? "AUTO" : "MANUAL",
               level(s, Signal::PHI2), s.high(Signal::RW) ? "READ" : "WRITE",
               s.asserted(Signal::VALID) ? "VALID" : "inactive");
    }
    else
    {
        FORMAT(line, TEXT("Mode: %-6s   No stable sample yet; stop PHI2 and press Space."),
               v.automatic ? "AUTO" : "MANUAL");
    }
    row(2, line);
    FORMAT(line, TEXT("Samples: %lu  Observed edges: %lu"), (unsigned long)v.samples, (unsigned long)v.edges);
    row(3, line);
#if FALKEN_MONITOR_IRQ
    row(4, "Harness: IRQ0-IRQ7 + A0-A15; A16-A23 not monitored");
#else
    row(4, "Harness: A0-A23; #IRQ0-#IRQ7 not monitored");
#endif
    if (v.have_sample)
    {
#if FALKEN_MONITOR_IRQ
        FORMAT(line, TEXT("ADDRESS  A15............A0"));
        row(5, line);
        bits(s.address(), 16, address_bits);
        FORMAT(line, TEXT("  $%04lX   %s"), (unsigned long)s.address(), address_bits);
#else
        FORMAT(line, TEXT("ADDRESS  A23................................A0"));
        row(5, line);
        bits(s.address(), 24, address_bits);
        FORMAT(line, TEXT("  $%06lX   %s"), (unsigned long)s.address(), address_bits);
#endif
        row(6, line);
        bits(s.data(), 8, data_bits);
        FORMAT(line, TEXT("DATA     D7......D0   $%02X   %s  (raw bus levels)"), unsigned(s.data()), data_bits);
        row(7, line);
#if FALKEN_MONITOR_IRQ
        FORMAT(line, TEXT("#IRQ0-7  0=%u%c 1=%u%c 2=%u%c 3=%u%c 4=%u%c 5=%u%c 6=%u%c 7=%u%c"),
               level(s, Signal::IRQ0), active(s, Signal::IRQ0), level(s, Signal::IRQ1), active(s, Signal::IRQ1),
               level(s, Signal::IRQ2), active(s, Signal::IRQ2), level(s, Signal::IRQ3), active(s, Signal::IRQ3),
               level(s, Signal::IRQ4), active(s, Signal::IRQ4), level(s, Signal::IRQ5), active(s, Signal::IRQ5),
               level(s, Signal::IRQ6), active(s, Signal::IRQ6), level(s, Signal::IRQ7), active(s, Signal::IRQ7));
        row(8, line);
#endif
        FORMAT(line, TEXT("CONTROL  #VALID=%u%c #RESET=%u%c #HALT=%u%c READY=%u BE=%u SYNC=%u"),
               level(s, Signal::VALID), active(s, Signal::VALID), level(s, Signal::RESET), active(s, Signal::RESET),
               level(s, Signal::HALT), active(s, Signal::HALT), level(s, Signal::READY), level(s, Signal::BE),
               level(s, Signal::SYNC));
        row(9, line);
        FORMAT(line, TEXT("IRQ      #IRQ=%u%c #NMI=%u%c #ABORT=%u%c  #VP=%u%c #ML=%u%c"), level(s, Signal::IRQ),
               active(s, Signal::IRQ), level(s, Signal::NMI), active(s, Signal::NMI), level(s, Signal::ABORT),
               active(s, Signal::ABORT), level(s, Signal::VP), active(s, Signal::VP), level(s, Signal::ML),
               active(s, Signal::ML));
        row(10, line);
        FORMAT(line, TEXT("65C816   VPA=%u VDA=%u E=%u MX=%u   (unconnected lines may float)"), level(s, Signal::VPA),
               level(s, Signal::VDA), level(s, Signal::E), level(s, Signal::MX));
        row(11, line);
        FORMAT(line, TEXT("#BUSREQ  0=%u%c 1=%u%c 2=%u%c 3=%u%c 4=%u%c"), level(s, Signal::BUSREQ0),
               active(s, Signal::BUSREQ0), level(s, Signal::BUSREQ1), active(s, Signal::BUSREQ1),
               level(s, Signal::BUSREQ2), active(s, Signal::BUSREQ2), level(s, Signal::BUSREQ3),
               active(s, Signal::BUSREQ3), level(s, Signal::BUSREQ4), active(s, Signal::BUSREQ4));
        row(12, line);
        FORMAT(line, TEXT("#BUSGNT  0=%u%c 1=%u%c 2=%u%c 3=%u%c 4=%u%c"), level(s, Signal::BUSGNT0),
               active(s, Signal::BUSGNT0), level(s, Signal::BUSGNT1), active(s, Signal::BUSGNT1),
               level(s, Signal::BUSGNT2), active(s, Signal::BUSGNT2), level(s, Signal::BUSGNT3),
               active(s, Signal::BUSGNT3), level(s, Signal::BUSGNT4), active(s, Signal::BUSGNT4));
        row(13, line);
        FORMAT(line, TEXT("#BANK    0=%u%c 1=%u%c 2=%u%c    POWER  PWROK=%u #PSON=%u%c"), level(s, Signal::BANK0),
               active(s, Signal::BANK0), level(s, Signal::BANK1), active(s, Signal::BANK1), level(s, Signal::BANK2),
               active(s, Signal::BANK2), level(s, Signal::PWROK), level(s, Signal::PSON), active(s, Signal::PSON));
        row(14, line);
        if (v.have_high)
        {
#if FALKEN_MONITOR_IRQ
            FORMAT(line, TEXT("LAST HIGH  A0-15=$%04lX D=$%02X R/W=%u #VALID=%u  (historical sample)"),
#else
            FORMAT(line, TEXT("LAST HIGH  A=$%06lX D=$%02X R/W=%u #VALID=%u  (historical sample)"),
#endif
                   (unsigned long)v.last_high.address(), unsigned(v.last_high.data()), level(v.last_high, Signal::RW),
                   level(v.last_high, Signal::VALID));
        }
        else
        {
            FORMAT(line, TEXT("LAST HIGH  -- no stable high-phase sample yet --"));
        }
        row(16, line);
    }
    else
    {
        for (uint8_t number = 5; number <= 16; ++number)
            row(number, "");
    }
    FORMAT(line, TEXT("Coalesced: %lu  Rejected: %lu  RX errors: %u"), (unsigned long)v.coalesced,
           (unsigned long)v.rejected, unsigned(v.rx_errors));
    row(17, line);
    FORMAT(line, TEXT("# = active low; 0/1 = voltage level; * = asserted; - = inactive"));
    row(19, line);
    FORMAT(line, TEXT("100us polling; slow clocks only. No Z/contention detection or trace."));
    row(20, line);
    FORMAT(line, TEXT("A auto/manual | Space/S/Enter sample | R/Ctrl-L redraw"));
    row(22, line);
    write_("\x1b[23;1H");
}
} // namespace falken
