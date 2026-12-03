/** @file analyzer.h
 * @brief Portable bus snapshots, clock tracking, console input and VT100 display.
 */
#pragma once
#include <stdint.h>

namespace falken
{
enum class Port : uint8_t
{
    A,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    J,
    K,
    L,
    Count
};
enum class Signal : uint8_t
{
#define PIN(id, label, contact, port, bit, digital, low) id,
#include "pins.def"
#undef PIN
    Count
};

/** @brief Raw port levels from one sequential bus read. */
struct Snapshot
{
    uint8_t ports[static_cast<uint8_t>(Port::Count)];
    bool clock_stable;

    /**
     * @brief Read a signal's sampled electrical level without polarity conversion.
     * @param signal Bus signal to inspect.
     * @return True for a high level; false for a low level or invalid signal ID.
     */
    bool high(Signal signal) const;

    /**
     * @brief Interpret a sampled signal using its pins.def polarity.
     * @param signal Bus signal to inspect.
     * @return True when asserted; false when inactive or the signal ID is invalid.
     * @note For raw status/direction bits, assertion means a high level.
     */
    bool asserted(Signal signal) const;

    /**
     * @brief Assemble the monitored address bits (PA/PC, plus PL in address mode).
     * @return Raw 16-bit (IRQ mode) or 24-bit address, zero-extended to 32 bits.
     * @note In IRQ mode the upper address is unmonitored, not known to be zero.
     */
    uint32_t address() const;

    /**
     * @brief Read D0-D7 from the sampled PF octet.
     * @return Raw data byte, irrespective of clock phase or #VALID.
     */
    uint8_t data() const;
};

/**
 * @brief Detect clock changes and wait one polling interval before capture.
 * @details Called every 100 us. Polling bounds CPU load even at unsupported clock
 * rates, but can miss short pulses or alias fast clocks.
 */
class ClockTracker
{
  public:
    /**
     * @brief Set the reference phase and cancel any pending capture.
     * @param high Current PHI2 level.
     * @note Preserves the observed-edge count.
     */
    void reset(bool high);

    /**
     * @brief Advance the phase tracker by one 100 us polling interval.
     * @param high Current PHI2 level.
     * @param automatic Enable edge counting and capture requests when true.
     * @return True once after a changed phase persists through the next tick.
     * @details In manual mode, follows the phase and cancels pending capture
     * without counting edges. A further phase change restarts the settling wait.
     */
    bool tick(bool high, bool automatic);

    /**
     * @brief Read the number of phase changes observed in automatic mode.
     * @return Edge count modulo 2^32; not a count of undetected physical edges.
     * @pre Synchronize with tick() when accessed outside the timer ISR.
     */
    uint32_t edges() const
    {
        return edges_;
    }

  private:
    bool phase_ = false;
    bool pending_ = false;
    uint32_t edges_ = 0;
};

/** @brief Captured values and diagnostics passed together to the renderer. */
struct View
{
    Snapshot latest;
    Snapshot last_high;
    uint32_t samples;
    uint32_t edges;
    uint32_t rejected;
    uint32_t coalesced;
    uint16_t rx_errors;
    bool have_sample;
    bool have_high;
    bool automatic;
};

enum class Command : uint8_t
{
    None,
    ToggleAuto,
    Sample,
    Redraw
};
/** @brief Decode console keys while consuming CSI and SS3 escape sequences. */
class Keys
{
  public:
    /**
     * @brief Consume one received terminal byte.
     * @param ch Raw input byte; parser state is retained between calls.
     * @return Requested action, or Command::None for ignored/escape-sequence bytes.
     * @note Carriage return requests a sample; line feed is ignored so CR/LF
     * produces a single request.
     */
    Command feed(uint8_t ch);

  private:
    uint8_t escape_ = 0;
};

/** @brief Callback that consumes a null-terminated string before returning. */
using Write = void (*)(const char *);

/** @brief Render a fixed VT100 dashboard, transmitting only changed rows. */
class Display
{
  public:
    /**
     * @brief Construct a renderer with an empty row cache.
     * @param write Non-null output callback; may block while transmitting.
     * @note Construction does not send terminal commands.
     */
    explicit Display(Write write) : write_(write)
    {
    }
    /**
     * @brief Initialize terminal modes, clear the screen and invalidate the cache.
     * @details The next render() repaints the dashboard. Does not sample the bus.
     */
    void redraw();

    /**
     * @brief Render a consistent captured view and park the cursor at row 23.
     * @param view Snapshot and diagnostic values to display.
     * @pre The terminal supports VT100 controls and at least 80 columns/24 rows.
     * @note Does not acquire samples or modify the supplied view. Call outside
     * interrupt context because the output callback may block.
     */
    void render(const View &view);

  private:
    /**
     * @brief Replace a changed row and erase any old trailing characters.
     * @param number One-based screen row, in the range 1-22.
     * @param value Null-terminated ASCII text, at most 78 visible characters.
     * @pre Text contains no terminal control sequences; bounds are caller-owned.
     */
    void row(uint8_t number, const char *value);
    Write write_;
    char previous_[22][79] = {};
};
} // namespace falken
