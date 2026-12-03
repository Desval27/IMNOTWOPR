/** @file test_analyzer.cpp
 * @brief Host-side checks for the portable analyzer and terminal renderer.
 */
#include "analyzer.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>

using namespace falken;
#define CHECK(expr)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(expr))                                                                                                   \
        {                                                                                                              \
            std::cerr << __LINE__ << ": " #expr "\n";                                                                  \
            std::exit(1);                                                                                              \
        }                                                                                                              \
    } while (0)
static std::string output;
/**
 * @brief Append renderer output to the test capture buffer.
 * @param text Null-terminated terminal output to append.
 */
static void write_output(const char *text)
{
    output += text;
}
/**
 * @brief Set one emulated port byte in a test snapshot.
 * @param[in,out] s Snapshot to modify.
 * @param port Valid port index, excluding Port::Count.
 * @param value Raw eight-bit input pattern.
 */
static void set(Snapshot &s, Port port, uint8_t value)
{
    s.ports[static_cast<uint8_t>(port)] = value;
}

// Minimal screen receiver: rejects scrolling, invalid coordinates and overflow.
static char screen[24][80];
/**
 * @brief Apply a renderer output fragment to the simulated 80x24 screen.
 * @param data ASCII text and supported CUP/EL sequences; excludes redraw setup.
 * @details Checks coordinates and rejects scrolling, unsupported controls and
 * right-margin writes. Screen contents persist; the local cursor starts at home.
 * @note Terminates the test process on a failed CHECK.
 */
static void receive(const std::string &data)
{
    unsigned row = 0, column = 0;
    for (size_t i = 0; i < data.size();)
    {
        if (data[i] == '\x1b')
        {
            CHECK(++i < data.size());
            CHECK(data[i++] == '[');
            unsigned a = 0, b = 0;
            while (i < data.size() && data[i] >= '0' && data[i] <= '9')
                a = a * 10 + data[i++] - '0';
            if (i < data.size() && data[i] == ';')
            {
                ++i;
                while (i < data.size() && data[i] >= '0' && data[i] <= '9')
                    b = b * 10 + data[i++] - '0';
            }
            CHECK(i < data.size());
            const char command = data[i++];
            if (command == 'H')
            {
                CHECK(a >= 1 && a <= 24 && b >= 1 && b <= 80);
                row = a - 1;
                column = b - 1;
            }
            else if (command == 'K')
            {
                CHECK(a == 0);
                for (unsigned x = column; x < 80; ++x)
                    screen[row][x] = ' ';
            }
            else
                CHECK(false);
        }
        else
        {
            CHECK(data[i] >= 32 && data[i] < 127);
            CHECK(column < 79); // Leave rightmost column untouched, including row 24.
            screen[row][column++] = data[i++];
        }
    }
}

/**
 * @brief Run decoding, clock tracking, key parsing and terminal rendering tests.
 * @return Zero if all checks pass; failed checks terminate the process with 1.
 */
int main()
{
    CHECK(static_cast<unsigned>(Signal::Count) == 64);
    Snapshot s = {};
    set(s, Port::A, 0x56);
    set(s, Port::C, 0x34);
    set(s, Port::L, 0x12);
    set(s, Port::F, 0xa5);
    CHECK(s.data() == 0xa5);
#if FALKEN_MONITOR_IRQ
    CHECK(s.address() == 0x3456);
    const Signal irqs[] = {Signal::IRQ0, Signal::IRQ1, Signal::IRQ2, Signal::IRQ3,
                           Signal::IRQ4, Signal::IRQ5, Signal::IRQ6, Signal::IRQ7};
    for (unsigned bit = 0; bit < 8; ++bit)
    {
        set(s, Port::L, uint8_t(~(1U << bit)));
        for (unsigned i = 0; i < 8; ++i)
        {
            CHECK(s.asserted(irqs[i]) == (i == bit));
            CHECK(s.high(irqs[i]) == (i != bit));
        }
        CHECK(s.address() == 0x3456); // IRQ levels never become address bits.
    }
    set(s, Port::L, 0x12);
#else
    CHECK(s.address() == 0x123456);
#endif
    CHECK(s.asserted(Signal::VALID));
    CHECK(!s.high(Signal::VALID));
    set(s, Port::K, 0x06);
    CHECK(!s.asserted(Signal::VALID));
    CHECK(s.high(Signal::RW));

    // Every sense bit must decode independently; no swapped/aliased pins.
#define PIN(id, label, contact, port, bit, digital, low)                                                               \
    {                                                                                                                  \
        Snapshot one = {};                                                                                             \
        set(one, Port::port, uint8_t(1U << bit));                                                                      \
        for (unsigned i = 0; i < 64; ++i)                                                                              \
            CHECK(one.high(static_cast<Signal>(i)) == (static_cast<Signal>(i) == Signal::id));                         \
        CHECK(one.asserted(Signal::id) == !low);                                                                       \
    }
#include "pins.def"
#undef PIN

    ClockTracker tracker;
    tracker.reset(false);
    CHECK(!tracker.tick(false, true));
    CHECK(!tracker.tick(true, true));
    CHECK(tracker.edges() == 1);
    CHECK(tracker.tick(true, true));
    CHECK(!tracker.tick(true, true));
    CHECK(!tracker.tick(false, true));
    CHECK(tracker.tick(false, true));
    CHECK(!tracker.tick(true, false));
    CHECK(!tracker.tick(true, true));
    CHECK(tracker.edges() == 2); // Manual mode tracks phase but does not count.
    CHECK(!tracker.tick(false, true));
    CHECK(!tracker.tick(true, true));
    CHECK(tracker.tick(true, true)); // Bounce postponed the snapshot.
    CHECK(!tracker.tick(false, true));
    tracker.reset(false);
    CHECK(!tracker.tick(false, true)); // Cancel pending.

    Keys keys;
    CHECK(keys.feed('a') == Command::ToggleAuto);
    CHECK(keys.feed(' ') == Command::Sample);
    CHECK(keys.feed('\r') == Command::Sample);
    CHECK(keys.feed('\n') == Command::None);
    CHECK(keys.feed(12) == Command::Redraw);
    for (char ch : std::string("\x1b[A\x1bOB\x1b[1;2R"))
        CHECK(keys.feed(ch) == Command::None);
    CHECK(keys.feed('S') == Command::Sample);

    Display display(write_output);
    View v = {};
    display.render(v);
    receive(output);
    CHECK(output.find("No stable sample") != std::string::npos);
    CHECK(output.find("$000000") == std::string::npos);
    output.clear();
    v.latest = s;
    v.last_high = s;
    v.have_sample = true;
    v.have_high = true;
    v.automatic = true;
    v.samples = v.edges = v.rejected = v.coalesced = std::numeric_limits<uint32_t>::max();
    v.rx_errors = 65535;
    display.redraw();
    CHECK(output.find("\x1b[2J") != std::string::npos);
    output.clear();
    std::memset(screen, ' ', sizeof(screen));
    display.render(v);
    receive(output);
#if FALKEN_MONITOR_IRQ
    CHECK(std::string(screen[3], 80).find("A16-A23 not monitored") != std::string::npos);
    CHECK(std::string(screen[5], 80).find("$3456   0011010001010110") != std::string::npos);
    CHECK(std::string(screen[7], 80).find("#IRQ0-7  0=0* 1=1- 2=0* 3=0* 4=1- 5=0* 6=0* 7=0*") != std::string::npos);
    CHECK(std::string(screen[15], 80).find("A0-15=$3456") != std::string::npos);
    CHECK(output.find("$123456") == std::string::npos);
#else
    CHECK(output.find("$123456") != std::string::npos);
    CHECK(std::string(screen[3], 80).find("#IRQ0-#IRQ7 not monitored") != std::string::npos);
    CHECK(std::string(screen[5], 80).find("000100100011010001010110") != std::string::npos);
    CHECK(std::string(screen[7], 80) == std::string(80, ' '));
    CHECK(std::string(screen[15], 80).find("A=$123456") != std::string::npos);
#endif
    CHECK(output.find("#VALID=1-") != std::string::npos);
    CHECK(output.find("LAST HIGH") != std::string::npos);
    output.clear();
    display.render(v);
    CHECK(output == "\x1b[23;1H");
    output.clear();
    v.automatic = false;
    set(v.latest, Port::K, 0);
    display.render(v);
    receive(output);
    CHECK(output.find("#VALID=0*") != std::string::npos);
    CHECK(output.find("MANUAL") != std::string::npos);
    CHECK(output.find("#BUSREQ") == std::string::npos); // Only changed rows sent.
    CHECK(std::string(screen[1], 80).find("external cycle: VALID") != std::string::npos);
    CHECK(std::string(screen[15], 80).find("historical sample") != std::string::npos);
#if FALKEN_MONITOR_IRQ
    output.clear();
    set(v.latest, Port::L, 0xff);
    display.render(v);
    receive(output);
    CHECK(std::string(screen[7], 80).find("0=1- 1=1- 2=1- 3=1- 4=1- 5=1- 6=1- 7=1-") != std::string::npos);
    CHECK(output.find("$3456") == std::string::npos); // Address/history rows unchanged.
#endif
    output.clear();
    v.have_sample = false;
    display.render(v);
    receive(output);
    for (unsigned row = 4; row < 16; ++row)
        CHECK(std::string(screen[row], 80) == std::string(80, ' '));
    std::cout << "Falken host tests passed\n";
}
