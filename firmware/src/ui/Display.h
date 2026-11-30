/* Edited by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
// E-ink power and refresh control around M5GFX's Panel_IT8951.
//
// Panel states:
//   Awake   - IT8951 running (during a refresh).
//   Standby - powerSaveOn() (TCON_STANDBY): no reset, frame buffer kept, SPI bus
//             usable. Used between interactive / USB refreshes.
//   Sleep   - sleep() (TCON_SLEEP), woken with SYS_RUN. Used between idle refreshes;
//             the next frame is a full GC16 redraw.
// GPIO23 (EPD_PWR_EN, M5GFX's "reset" pin) stays high the whole time: switching the
// panel power back on browns out the ESP32 (bench: 9 of 10 power-ons, logged as an
// interrupt-watchdog reset). The panel is therefore always powered and the shared
// SPI bus is usable for SD whenever no refresh is being pushed.
//
// Waveforms: GC16 (epd_quality) for full refreshes, DU (epd_fast) for partials.
// The mode is set before drawing: in epd_fast M5GFX writes 1-bit pixels.
#pragma once

#include <stdint.h>

namespace kf {

class Display {
public:
    void begin();
    // Wakes the panel if needed and selects the waveform. Draw after this.
    // full=false may still become a full refresh (every 10th partial, after sleep).
    void beginFrame(bool full);
    bool frameIsFull() const { return frame_full_; }
    // Pushes the drawn frame and waits until the panel is done.
    void endFrame();
    // After a frame: deep=true puts the controller to sleep, otherwise standby.
    void rest(bool deep);
    /* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
    // Small fast update (DU) of what the caller drew between beginPatch() and endPatch(),
    // e.g. the USB heartbeat dot. Not counted as a partial (no forced full refresh every
    // 10 dots). Only from Standby or Awake: beginPatch() returns false while the panel
    // sleeps (its next frame must be a full one), and then nothing may be drawn.
    bool beginPatch();
    void endPatch();
    // Alternates full black and full white with GC16 to clear ghosting and image
    // retention (M5GFX does not expose the IT8951 INIT waveform). ~1 s per cycle.
    void clean(int cycles);
    uint32_t fullCount() const { return full_count_; }
    uint32_t partialCount() const { return partial_count_; }

private:
    enum class State : uint8_t { Awake, Standby, Sleep };
    void wake();

    State state_ = State::Awake;
    bool frame_full_ = true;
    bool force_full_ = true;
    int partials_since_full_ = 0;
    uint32_t full_count_ = 0;
    uint32_t partial_count_ = 0;
};

} // namespace kf
