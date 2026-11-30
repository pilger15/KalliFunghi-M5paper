/* Created by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
// Rate correction of the BM8563 (it has no trim register). Pure, unit tested.
//
// The RTC is never nudged: Clock adds offsetS() to every reading, counted from the last
// sync (the anchor, where the RTC was written with true time). Each sync measures the
// raw RTC error (correction + the offset applied at that moment). Errors are summed over
// a window of syncs; once the window spans kDriftMinSpanS, the rate error / span is a
// measurement. Out of kDriftMaxPpb it is rejected (an RTC reset, not drift), else it is
// blended into the learned rate, weighted by span (old data counts at most
// kDriftMaxWeightS). Rates are in ppb; positive = the RTC runs slow.
#pragma once

#include <stdint.h>

namespace kf {

// Seconds to add to a raw RTC reading taken raw - anchor seconds after the last sync.
// Rounded to the nearest second; 0 before the anchor. raw + offsetS() never decreases
// as raw grows (|ppb| < 1e9).
int64_t driftOffsetS(int64_t raw, int64_t anchor, int32_t ppb);

enum class DriftOutcome : uint8_t {
    Started,    // new window opened at this sync (clock was not valid, or time went back)
    Waiting,    // added to the window, span still below kDriftMinSpanS
    Learned,    // measurement blended into the rate, new window
    Rejected,   // error beyond kDriftMaxPpb (an RTC reset, not drift): ignored, new window
};

struct DriftUpdate {
    DriftOutcome outcome = DriftOutcome::Started;
    int64_t span_s = 0;        // window span at this sync
    int64_t err_s = 0;         // raw RTC error summed over the window
    int32_t measured_ppb = 0;  // Learned only
};

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
struct RtcDrift {
    int32_t ppb = 0;           // learned rate, 0 = none
    int32_t weight_s = 0;      // seconds of data behind ppb (capped), 0 = not learned yet
    int64_t win_start = 0;     // UTC of the sync that opened the window, 0 = none
    int64_t win_err_s = 0;     // raw RTC error summed since win_start

    bool learned() const { return weight_s > 0; }

    // A sync set the clock to utc. prev_sync_utc: the sync before (0 = never), raw_err_s:
    // true time minus raw RTC time just before it, was_valid: the clock was valid then.
    // With no window yet (first sync on this firmware) the window starts at prev_sync_utc.
    DriftUpdate onSync(int64_t prev_sync_utc, int64_t utc, int64_t raw_err_s, bool was_valid);
};

} // namespace kf
