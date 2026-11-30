/* Created by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
#include "TempCal.h"

#include <math.h>
#include "config.h"

namespace kf {

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
const char* tempCalResultText(TempCalResult r)
{
    switch (r) {
    case TempCalResult::Ok: return "ok";
    case TempCalResult::WrongMode: return "not in Ultra mode";
    case TempCalResult::NotEnoughData: return "not enough readings since the last sensor restart";
    case TempCalResult::Unstable: return "readings not stable";
    case TempCalResult::OutOfRange: return "result outside 0 to 10 degC";
    case TempCalResult::NotWarm: return "mode not warmed up yet";
    }
    return "?";
}

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
float roundOffset(float c)
{
    return roundf(c * 10.0f) / 10.0f;
}

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
bool offsetInRange(float c)
{
    // 1e-4 tolerance: 10.0 read back from a float sum must still count.
    return c >= kTempOffsetMin - 1e-4f && c <= kTempOffsetMax + 1e-4f;
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
uint32_t settleMsForOffset(float offset_c)
{
    float ms = 0.0f;
    if (offset_c > kScdSettleTargetC) { ms = (float)kScdSettleTauMs * logf(offset_c / kScdSettleTargetC); }
    if (ms < (float)kScdSettleMinMs) { ms = (float)kScdSettleMinMs; }
    return (uint32_t)ms;
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void TempWindow::add(uint32_t ms, float temp_c)
{
    ms_[head_] = ms;
    t_[head_] = temp_c;
    head_ = (head_ + 1) % kCap;
    if (count_ < kCap) { ++count_; }
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
TempWindow::Stats TempWindow::stats(uint32_t now) const
{
    Stats s;
    float lo = 0.0f;
    float hi = 0.0f;
    double sum = 0.0;
    uint32_t oldest = 0;
    uint32_t newest = 0;
    for (int i = 0; i < count_; ++i) {
        int k = (head_ - 1 - i + kCap) % kCap;   // newest first
        uint32_t age = now - ms_[k];
        if ((int32_t)age < 0 || age > kTempCalWindowMs) { break; }   // older ones are older still
        float t = t_[k];
        if (s.n == 0) {
            lo = hi = t;
            newest = ms_[k];
        }
        if (t < lo) { lo = t; }
        if (t > hi) { hi = t; }
        sum += t;
        oldest = ms_[k];
        ++s.n;
    }
    if (s.n == 0) { return s; }
    s.mean = (float)(sum / s.n);
    s.spread = hi - lo;
    s.span_ms = newest - oldest;
    s.age_ms = now - newest;
    return s;
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
TempCalOutcome evaluateTempCal(const TempWindow::Stats& st, SamplingMode mode, float current_offset,
                               float reference_c, uint32_t running_ms, uint32_t min_running_ms)
{
    TempCalOutcome o;
    o.old_offset = current_offset;
    o.new_offset = current_offset;
    o.mean = st.mean;
    o.spread = st.spread;
    o.n = st.n;
    if (mode == SamplingMode::Ultra) {
        o.result = TempCalResult::WrongMode;
        return o;
    }
    int need = (mode == SamplingMode::Fast) ? kTempCalMinFast : kTempCalMinEco;
    if (st.n < need || st.span_ms < kTempCalMinSpanMs || st.age_ms > kTempCalMaxAgeMs) {
        o.result = TempCalResult::NotEnoughData;
        return o;
    }
    if (min_running_ms && running_ms < min_running_ms) {
        o.result = TempCalResult::NotWarm;
        return o;
    }
    if (st.spread > kTempCalMaxSpread) {
        o.result = TempCalResult::Unstable;
        return o;
    }
    float next = roundOffset(current_offset + (st.mean - reference_c));
    if (!offsetInRange(next)) {
        o.result = TempCalResult::OutOfRange;
        o.new_offset = next;   // reported, not applied
        return o;
    }
    o.result = TempCalResult::Ok;
    o.new_offset = next;
    return o;
}

} // namespace kf
