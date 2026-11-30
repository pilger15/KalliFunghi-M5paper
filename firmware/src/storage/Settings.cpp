/* Edited by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
#include "Settings.h"

#include <Preferences.h>
#include "config.h"

namespace kf {

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void Settings::load()
{
    Preferences p;
    p.begin("kf", true);
    uint8_t r = p.getUChar("range", (uint8_t)PlotRange::H6);
    range = (r <= (uint8_t)PlotRange::D7) ? (PlotRange)r : PlotRange::H6;
    uint8_t m = p.getUChar("mode", (uint8_t)SamplingMode::Eco);
    mode = (m <= (uint8_t)SamplingMode::Fast) ? (SamplingMode)m : SamplingMode::Eco;
    auto_sync = p.getBool("autosync", true);
    // One offset before 2026-11-30 ("toffset"): it becomes the start value of both modes.
    float legacy = p.getFloat("toffset", 0.0f);
    temp_offset_eco = p.isKey("toffEco") ? p.getFloat("toffEco", legacy) : legacy;
    temp_offset_fast = p.isKey("toffFast") ? p.getFloat("toffFast", legacy) : legacy;
    last_sync_utc = p.getLong64("lastsync", 0);
    cal.last_cal_utc = p.getLong64("calLast", 0);
    cal.snooze_until_utc = p.getLong64("calSnooze", 0);
    // calBase is new: without it, calLast may be the faked first-boot time (see CalReminder).
    if (p.isKey("calBase")) {
        cal.base_utc = p.getLong64("calBase", 0);
    } else {
        cal.migrateLegacy();
        cal_migrated = true;
    }
    run_no = p.getInt("runNo", 0);
    p.getString("runDir", run_dir, sizeof(run_dir));
    run_start_utc = p.getLong64("runStart", 0);
    if (run_no <= 0 || run_dir[0] == '\0') {
        run_no = 0;
        run_dir[0] = '\0';
    }
    asc_off_persisted = p.getBool("ascOff", false);
    low_batt_off = p.getBool("lowBatt", false);
    sync_running = p.getBool("syncRun", false);
    drift.ppb = p.getInt("rtcPpb", 0);
    drift.weight_s = p.getInt("rtcWeight", 0);
    drift.win_start = p.getLong64("rtcWinStart", 0);
    drift.win_err_s = p.getLong64("rtcWinErr", 0);
    if (drift.ppb > kDriftMaxPpb || drift.ppb < -kDriftMaxPpb) { drift = RtcDrift(); }
    p.end();
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Preferences only writes keys whose value changed, so a full save is cheap on flash.
void Settings::save() const
{
    Preferences p;
    p.begin("kf", false);
    p.putUChar("range", (uint8_t)range);
    p.putUChar("mode", (uint8_t)mode);
    p.putBool("autosync", auto_sync);
    p.putFloat("toffEco", temp_offset_eco);
    p.putFloat("toffFast", temp_offset_fast);
    p.putFloat("toffset", temp_offset_eco);   // for older firmware after a downgrade
    p.putLong64("lastsync", last_sync_utc);
    p.putLong64("calLast", cal.last_cal_utc);
    p.putLong64("calSnooze", cal.snooze_until_utc);
    p.putLong64("calBase", cal.base_utc);
    p.putInt("runNo", run_no);
    p.putString("runDir", run_dir);
    p.putLong64("runStart", run_start_utc);
    p.putBool("ascOff", asc_off_persisted);
    p.putBool("lowBatt", low_batt_off);
    p.putBool("syncRun", sync_running);
    p.putInt("rtcPpb", drift.ppb);
    p.putInt("rtcWeight", drift.weight_s);
    p.putLong64("rtcWinStart", drift.win_start);
    p.putLong64("rtcWinErr", drift.win_err_s);
    p.end();
}

} // namespace kf
