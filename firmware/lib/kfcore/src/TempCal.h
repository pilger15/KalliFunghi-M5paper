/* Created by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
// SCD41 temperature offset per sampling mode, and calibration against a reference
// thermometer. Pure, unit tested.
//
// The SCD41 subtracts its offset inside the sensor, so a reading is
//   shown = true + self_heating - offset.
// With a reference thermometer next to it: new offset = old offset + (mean shown - ref).
// The mean comes from the last kTempCalWindowMs of readings of the mode running now; the
// window is cleared on every sensor restart, so a mode change, an offset change or a
// reinit inside it leaves too little data and the request is refused.
#pragma once

#include <stdint.h>
#include "Types.h"

namespace kf {

constexpr uint32_t kTempCalWindowMs = 180UL * 1000;   // readings older than this are not used
constexpr uint32_t kTempCalMinSpanMs = 120UL * 1000;  // oldest to newest reading at least
constexpr uint32_t kTempCalMaxAgeMs = 70UL * 1000;    // newest reading at most this old
constexpr float kTempCalMaxSpread = 0.3f;             // max - min in degC
constexpr int kTempCalMinEco = 5;                     // readings (30 s interval)
constexpr int kTempCalMinFast = 20;                   // readings (5 s interval)

enum class TempCalResult : uint8_t {
    Ok = 0,
    WrongMode = 1,       // Ultra: 5 min samples, too few for the window
    NotEnoughData = 2,   // sensor restarted or mode changed recently, or no data
    Unstable = 3,        // spread above kTempCalMaxSpread
    OutOfRange = 4,      // the new offset would be outside kTempOffsetMin..Max
    NotWarm = 5,         // the mode has not run long enough for its self-heating to settle
};
const char* tempCalResultText(TempCalResult r);

// Offset used in a mode: Fast has its own, Eco and Ultra share the Eco one.
inline bool usesFastOffset(SamplingMode m) { return m == SamplingMode::Fast; }

// Rounds to 0.1 degC.
float roundOffset(float c);
// True if c lies within kTempOffsetMin..kTempOffsetMax.
bool offsetInRange(float c);

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Last readings of the running mode (time in millis()).
class TempWindow {
public:
    struct Stats {
        int n = 0;
        float mean = 0.0f;
        float spread = 0.0f;     // max - min
        uint32_t span_ms = 0;    // newest - oldest
        uint32_t age_ms = 0;     // now - newest
    };

    void clear() { count_ = 0; }
    void add(uint32_t ms, float temp_c);
    // Readings within kTempCalWindowMs before now.
    Stats stats(uint32_t now) const;

private:
    static constexpr int kCap = 48;   // Fast: 36 readings in 3 min
    uint32_t ms_[kCap] = {};
    float t_[kCap] = {};
    int head_ = 0;    // next write
    int count_ = 0;
};

struct TempCalOutcome {
    TempCalResult result = TempCalResult::NotEnoughData;
    float old_offset = 0.0f;
    float new_offset = 0.0f;   // = old_offset unless Ok
    float mean = 0.0f;
    float spread = 0.0f;
    int n = 0;
};

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// After every start the SCD41 first reports the temperature without the offset; the
// offset then comes in with a time constant of about 1 min, the same in Eco and Fast
// (bench scd41_settle, 2026-11-30: 55 to 57 s). Readings are discarded until the
// remaining excess is below kScdSettleTargetC:
//   t = kScdSettleTauMs * ln(offset / target), at least kScdSettleMinMs.
uint32_t settleMsForOffset(float offset_c);

// running_ms: how long the mode has run since its last restart; min_running_ms 0 = no
// warm-up check.
TempCalOutcome evaluateTempCal(const TempWindow::Stats& st, SamplingMode mode, float current_offset,
                               float reference_c, uint32_t running_ms, uint32_t min_running_ms);

} // namespace kf
