/* Created by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
#include "RtcDrift.h"

#include "config.h"

namespace kf {

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// int64 only: elapsed up to ~2.9e3 years at 100 ppm stays far from overflow.
// Rounding half away from zero is monotonic in elapsed for either sign of ppb.
int64_t driftOffsetS(int64_t raw, int64_t anchor, int32_t ppb)
{
    if (ppb == 0 || raw <= anchor) { return 0; }
    int64_t num = (raw - anchor) * (int64_t)ppb;
    const int64_t half = 500000000LL;
    return (num >= 0 ? num + half : num - half) / 1000000000LL;
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
DriftUpdate RtcDrift::onSync(int64_t prev_sync_utc, int64_t utc, int64_t raw_err_s, bool was_valid)
{
    DriftUpdate u;
    if (was_valid && prev_sync_utc > 0 && win_start <= 0) {
        win_start = prev_sync_utc;   // first sync on this firmware: window from the last one
        win_err_s = 0;
    }
    if (!was_valid || prev_sync_utc <= 0 || win_start <= 0 || utc <= win_start) {
        win_start = utc;
        win_err_s = 0;
        u.outcome = DriftOutcome::Started;
        return u;
    }
    win_err_s += raw_err_s;
    u.span_s = utc - win_start;
    u.err_s = win_err_s;
    // Checked at every sync, so a reset in a short window cannot spoil the next one:
    // more than kDriftMaxPpb plus the whole-second resolution is an RTC reset. This also
    // keeps err * 1e9 below in int64.
    int64_t abs_err = u.err_s < 0 ? -u.err_s : u.err_s;
    if (abs_err > u.span_s / (1000000000LL / kDriftMaxPpb) + kDriftSlackS) {
        win_start = utc;
        win_err_s = 0;
        u.outcome = DriftOutcome::Rejected;
        return u;
    }
    if (u.span_s < kDriftMinSpanS) {
        u.outcome = DriftOutcome::Waiting;
        return u;
    }
    win_start = utc;
    win_err_s = 0;
    int64_t measured = u.err_s * 1000000000LL / u.span_s;
    if (measured > kDriftMaxPpb || measured < -kDriftMaxPpb) {
        u.outcome = DriftOutcome::Rejected;
        u.measured_ppb = (int32_t)measured;
        return u;
    }
    u.measured_ppb = (int32_t)measured;
    int64_t w = weight_s < kDriftMaxWeightS ? weight_s : kDriftMaxWeightS;
    if (w <= 0) { w = 0; }
    ppb = (int32_t)(((int64_t)ppb * w + measured * u.span_s) / (w + u.span_s));
    int64_t nw = w + u.span_s;
    weight_s = (int32_t)(nw < kDriftMaxWeightS ? nw : kDriftMaxWeightS);
    u.outcome = DriftOutcome::Learned;
    return u;
}

} // namespace kf
