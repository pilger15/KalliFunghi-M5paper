/* Edited by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
// Wires the modules together and owns the tick loop.
//
// One tick per wake:
//   battery at the fixed load point -> USB -> low battery -> RTC -> state machine
//   -> touch -> Bluetooth -> sensor mode -> sampling -> calibration -> auto-sync
//   -> display -> SD flush -> light sleep until the next deadline (no light sleep
//   while Bluetooth is on: it would drop the link).
// All deadlines are millis() (esp_timer based, keeps running in light sleep).
// The RTC is only used for timestamps.
#pragma once

#include <stdint.h>
#include "BatteryMonitor.h"
#include "ColumnBins.h"
#include "Layout.h"
#include "PowerStateMachine.h"
#include "SampleRing.h"
#include "TapClassifier.h"
#include "TempCal.h"
#include "Types.h"
#include "ble/BleSync.h"
#include "power/UsbDetect.h"
#include "sensors/LightSensor.h"
#include "sensors/Scd41Sensor.h"
#include "storage/SdStore.h"
#include "storage/Settings.h"
#include "time/Clock.h"
#include "ui/Display.h"
#include "ui/Ui.h"

namespace kf {

class App {
public:
    App();
    void setup();
    void loop();

private:
    // Tick steps
    void handleTouch(uint32_t now);
    void act(const Hit& h, uint32_t now);
    void applySensorMode(uint32_t now);
    void sample(uint32_t now);
    void recordSample(bool scd_ok, const Scd41Sensor::Reading& r, bool lux_ok, float lux);
    void calibration(uint32_t now);
    void autoSync(uint32_t now);
    void refresh(uint32_t now);
    void flush(uint32_t now, bool force);
    void sleep(uint32_t now);

    // Helpers
    void runSync(bool manual, uint32_t now);
    void applySync(int64_t utc, int64_t correction_s, bool was_valid, uint32_t now);
    void setClockDrift();
    void learnDrift(int64_t utc, int64_t correction_s, bool was_valid);
    bool startBle(uint32_t now, bool user);
    void stopBle(const char* why, uint32_t now);
    void bleTick(uint32_t now);
    void applyBleTime(int64_t utc_ms, uint32_t rx_ms);
    void plannedRestart(uint32_t heap);
    bleproto::StatusInfo bleStatus() const;
    bool startRun(uint32_t now, bool automatic);
    RunInfo runFromSettings() const;
    void lowBatteryShutdown();
    void setMessage(const char* msg, uint32_t now, uint32_t duration_ms);
    void markDirty(bool full, uint32_t now);
    void buildModel(UiModel& m, uint32_t now);
    void prepareBins(uint32_t now);
    int graphCols() const;
    int64_t utcNow() const;
    bool clockValid() const;
    bool calBoxVisible(int64_t utc) const;
    uint32_t sampleIntervalMs() const;
    void napOrDelay(uint32_t ms);

    /* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
    // Temperature offset of one mode (Eco also serves Ultra): NVS, the sensor if that
    // offset is in use now, error.log and run.txt. source: "device", "app", "reference".
    void changeOffset(SamplingMode which, float value, const char* source, uint32_t now);
    // Protocol 2 command from the page (BleSync::takeCommand).
    void bleCommand(const bleproto::Request& c, uint32_t now);
    void clearTick(uint32_t now);
    // Empties the calibration window after a sensor restart.
    void syncTempWindow();
    // Toggles the heartbeat dot after a recorded sample.
    void heartbeat();
    /* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
    // The dot is always shown. It is patched every sample cycle on USB and at 100 %
    // battery (a charging cell reads full, the USB heuristic can miss it): then the panel
    // stays in standby, on a real full battery until the cell drops below kBatteryFullMv.
    // Otherwise the panel sleeps, and the dot toggles with each refresh instead.
    bool heartbeatFast() const { return psm_.usb() || battery_.percent() >= 100; }
    /* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
    // Minutes of SCD41 discard time left, rounded up; 0 = not settling.
    int settleMinutes(uint32_t now) const { return (int)((scd_.settleLeftMs(now) + 59999) / 60000); }

    Clock clock_;
    Settings settings_;
    SdStore sd_;
    Scd41Sensor scd_;
    LightSensor light_;
    UsbDetect usb_;
    BatteryMonitor battery_;
    PowerStateMachine psm_;
    TapClassifier taps_;
    Display display_;
    Ui ui_;
    WifiConfig wifi_;

    Sample* ring_storage_ = nullptr;
    SampleRing* ring_ = nullptr;
    ColumnBins* bins_[kFieldCount] = {nullptr, nullptr, nullptr, nullptr};

    // View
    View view_ = View::Home;
    int plot_ = 0;
    bool dirty_ = true;
    bool dirty_full_ = true;
    uint32_t last_signature_ = 0;
    uint32_t data_version_ = 0;
    PowerStateMachine::State last_state_ = PowerStateMachine::State::Boot;
    char message_[64] = "";
    uint32_t message_until_ = 0;

    // Bins cache for ranges longer than the RAM ring
    bool bins_cached_ = false;
    PlotRange bins_range_ = PlotRange::H6;
    int bins_cols_ = 0;
    int64_t bins_t1_ = 0;

    // Question in the bottom strip (new measurement, calibrate now)
    Ask ask_ = Ask::None;

    // Calibration
    bool cal_manual_open_ = false;
    bool calibrating_ = false;
    uint32_t cal_start_ms_ = 0;

    // Sampling
    uint32_t next_sample_ms_ = 0;
    uint32_t sample_wait_since_ = 0;
    bool waiting_for_scd_ = false;
    bool shot_pending_ = false;
    uint32_t shot_ready_ms_ = 0;
    int scd_missed_ = 0;
    uint32_t scd_reinits_ = 0;          // reinits since the last good reading
    uint32_t scd_reinit_logged_ms_ = 0;
    bool no_data_reported_ = false;   // "no sensor data" is in the error log already
    bool have_latest_ = false;
    Sample latest_;
    int settling_shown_ = 0;            // minutes shown as "settling N min" (0 = none)
    bool heartbeat_ = false;            // USB heartbeat dot filled
    TempWindow temp_win_;               // last readings, for calibration from a reference
    uint32_t temp_win_restarts_ = 0;    // scd_.restarts() the window belongs to

    // Clear SD over Bluetooth (step by step in the loop)
    bool clearing_ = false;
    uint16_t clear_sent_ = 0;           // deletions last reported to the page
    uint32_t clear_progress_ms_ = 0;

    // Time and sync
    int64_t rtc_utc_ = 0;
    uint32_t rtc_ms_ = 0;
    uint32_t next_refresh_ms_ = 0;
    uint32_t last_flush_ms_ = 0;
    uint32_t next_autosync_ms_ = 0;
    bool in_sync_ = false;
    bool sync_reset_ = false;   // last run was reset during Wi-Fi: no auto-sync on battery this run

    // Bluetooth sync
    BleSync ble_;
    bool ble_fast_ = false;     // page asked for Fast sampling while connected
    uint32_t next_ble_ms_ = 0;  // on USB: next start of the always-on advertising
    bool usb_window_ = false;   // the current window has no limit (started on USB)
    bool ble_failed_reported_ = false;
    bool ble_heap_reported_ = false;   // "paused for low heap" is in error.log already
    bool ble_user_ = false;            // the session was started by a tap on Sync
    bool ble_was_connected_ = false;   // "page connected" handled for this session
    char ble_note_[48] = "";    // last result in the Bluetooth box ("Time set, ...")

    // Debug counters
    uint32_t wakes_ = 0;
    uint32_t samples_ = 0;
};

} // namespace kf
