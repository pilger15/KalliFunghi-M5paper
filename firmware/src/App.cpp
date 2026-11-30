/* Edited by Claude Opus 5.5 | Owner: Julian Martus | Review priority: High | Reviewed by: None */
#include "App.h"

#include <M5Unified.h>
#include <SPI.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <new>
#include <stdio.h>
#include <string.h>
#include "BleProto.h"
#include "CsvFormat.h"
#include "config.h"
#include "hw/Board.h"
#include "hw/DebugTrace.h"
#include "time/TimeSync.h"

namespace kf {

namespace {

const PowerStateMachine::Params kPsmParams{
    kInteractiveTimeoutMs, kRefreshIdleMs, kRefreshInteractiveFastMs, kRefreshInteractiveEcoMs,
};

constexpr uint32_t kMessageMs = 2UL * 60 * 1000;
constexpr uint32_t kAutoSyncFirstMs = 5UL * 60 * 1000;
constexpr uint32_t kMaxSleepMs = 60UL * 60 * 1000;
constexpr uint32_t kScdReinitLogMs = 60UL * 60 * 1000;   // repeat interval of the "still no data" line

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
// Signed difference a - b for wrapping millis() values.
inline int32_t diff(uint32_t a, uint32_t b) { return (int32_t)(a - b); }

/* Created by Claude Sonnet 5.5 | Review priority: Low | Reviewed by: None */
const char* resetReasonText(esp_reset_reason_t r)
{
    switch (r) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "PANIC (crash)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT: return "BROWN-OUT (supply dip)";
    case ESP_RST_EXT: return "external pin";
    default: return "unknown";
    }
}

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
template <typename T>
T* allocPsram(size_t count)
{
    void* p = heap_caps_malloc(sizeof(T) * count, MALLOC_CAP_SPIRAM);
    if (!p) { p = malloc(sizeof(T) * count); }
    return static_cast<T*>(p);
}

} // namespace

App::App()
    : battery_(kBatteryLowMv, kBatteryLowCount, kBatteryEmptyMv, kBatteryFullMv),
      psm_(kPsmParams),
      taps_(kDoubleTapWindowMs)
{
    snprintf(wifi_.ssid, sizeof(wifi_.ssid), "%s", kDefaultSsid);
    snprintf(wifi_.password, sizeof(wifi_.password), "%s", kDefaultPassword);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::setup()
{
    board::earlyInit();
    KF_TRACE_BEGIN();

    auto cfg = M5.config();
    cfg.serial_baudrate = 0;     // UART0 pins belong to USB detection
    cfg.clear_display = false;   // keep the last image (low-battery screen) until we draw
    cfg.output_power = true;     // EXT5V on: SCD41 and VEML7700 run from it
    cfg.internal_imu = false;
    cfg.internal_mic = false;
    cfg.internal_spk = false;
    cfg.external_imu = false;
    cfg.external_rtc = false;
    M5.begin(cfg);
    usb_.begin();

    settings_.load();
    setClockDrift();
    clock_.begin();
    rtc_utc_ = clock_.utc();
    rtc_ms_ = millis();

    // After a low-battery power-off, only start once the cell has recovered (hysteresis).
    int mv = M5.Power.getBatteryVoltage();
    if (settings_.low_batt_off) {
        if (mv < kBatteryBootMinMv) {
            KF_TRACE("boot: battery %d mV still low, off", mv);
            board::powerOff();
        }
        settings_.low_batt_off = false;
        settings_.save();
    }

    display_.begin();
    // After the low-battery check, so a too-low restart keeps the "Battery low" screen.
    display_.clean(kBootCleanCycles);
    SPI.begin(kPinSpiSck, kPinSpiMiso, kPinSpiMosi, kPinSdCs);
    sd_.setTime(rtc_utc_, clockValid());
    sd_.mount();
    sd_.loadConfig(wifi_);
    // Why the previous run ended: a brown-out, panic or watchdog here explains a series
    // that stops; a plain power-on does not.
    sd_.event("boot, reset reason %s, battery %d mV, sd %d, rtc rate %+.2f ppm (%.1f d)",
              resetReasonText(esp_reset_reason()), mv, (int)sd_.mounted(), settings_.drift.ppb / 1000.0,
              settings_.drift.weight_s / 86400.0);
    if (settings_.sync_running) {
        // Wi-Fi start draws current peaks that can brown out a part-charged cell. Without
        // this, a never-synced clock retries 5 min after every boot: a reset loop.
        sd_.event("previous run was reset during wifi sync, no auto-sync on battery until next boot");
        sync_reset_ = true;
        settings_.sync_running = false;
        settings_.save();
    }
    if (settings_.cal_migrated) {
        // Older firmware stored the first boot time as the calibration time.
        if (settings_.cal.base_utc != 0) { sd_.event("calibration state migrated: no calibration on record"); }
        settings_.save();
    }
    // Write the boot line now: the reset reason must not wait 5 min in the RAM ring,
    // where another reset or an event burst would lose it.
    sd_.flushEvents();

    ring_storage_ = allocPsram<Sample>(kRingCapacity);
    ring_ = new SampleRing(ring_storage_, ring_storage_ ? kRingCapacity : 0);
    for (int f = 0; f < kFieldCount; ++f) {
        bins_[f] = new (allocPsram<ColumnBins>(1)) ColumnBins();
    }
    if (settings_.run_no > 0) { sd_.setRun(runFromSettings()); }
    else { startRun(millis(), true); }   // first boot with runs; flush() retries without a card
    if (clockValid()) { sd_.loadRing(*ring_, rtc_utc_, kRingSeconds); }
    if (!ring_->empty()) {
        latest_ = ring_->newest();
        have_latest_ = true;
    }

    Wire.begin(kPinPortASda, kPinPortAScl, kPortAI2cHz);
    delay(50);   // SCD41 power-up time after EXT5V
#if KF_TRACE_ENABLED
    KF_TRACE("ext5v %d, port A SDA %d SCL %d", (int)M5.Power.getExtOutput(), digitalRead(kPinPortASda),
             digitalRead(kPinPortAScl));
    for (uint8_t a = 1; a < 127; ++a) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) { KF_TRACE("i2c port A: 0x%02x", a); }
    }
#endif
    scd_.begin(Wire, settings_.temp_offset_eco, !settings_.asc_off_persisted);   // setMode below sets the mode's
    if (scd_.ascPersistedNow() && !settings_.asc_off_persisted) {
        settings_.asc_off_persisted = true;
        settings_.save();
    }
    light_.begin(Wire);

    if (settings_.cal.intervalStart() == 0) {
        // No reminder on day one. Not a calibration: the sidebar still says "never".
        settings_.cal.base_utc = rtc_utc_;
        settings_.save();
    }

    uint32_t now = millis();
    psm_.begin(now, settings_.mode, false);
    last_state_ = psm_.state();
    scd_.setMode(psm_.samplingMode(), settings_.offsetFor(psm_.samplingMode()), now);
    next_sample_ms_ = now + 1000;
    next_refresh_ms_ = now;
    last_flush_ms_ = now;
    next_autosync_ms_ = now + kAutoSyncFirstMs;
    // On USB the radio advertises all the time: first 10 s after boot, but not right after a
    // brown-out (radio start peaks on a weak supply would otherwise make a reset loop).
    next_ble_ms_ = now + (esp_reset_reason() == ESP_RST_BROWNOUT ? kBleBrownoutDelayMs : kBleFirstWindowMs);
    markDirty(true, now);
    KF_TRACE("boot ok, utc %lld, valid %d, scd %d, veml %d, sd %d", (long long)rtc_utc_,
             (int)clockValid(), (int)scd_.present(), (int)light_.present(), (int)sd_.mounted());
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::loop()
{
    uint32_t now = millis();
    ++wakes_;

    // Fixed load point: radio off, EPD in standby or off, before any work.
    int mv = M5.Power.getBatteryVoltage();
    // With the radio on battery the voltage sags and ticks are milliseconds apart: no USB
    // guess and no low-battery count from it (Bluetooth stops on a low reading). On USB
    // the heuristic keeps running, so an unplug ends the always-on advertising.
    bool radio_on_batt = ble_.on() && !psm_.usb();
    bool usb = radio_on_batt ? false : usb_.update(now, mv);
#ifdef KF_FORCE_BATTERY
    usb = false;   // bench: battery behaviour (idle, panel off) while powered over USB
#endif
    if (!radio_on_batt && battery_.feed(mv, usb)) { lowBatteryShutdown(); }
    if (radio_on_batt && mv < kBatteryLowMv) { stopBle("Bluetooth off: battery low", now); }

    rtc_utc_ = clock_.readRtc();
    rtc_ms_ = millis();
    sd_.setTime(utcNow(), clockValid());

    psm_.onUsb(now, usb);
    psm_.update(now);
    if (psm_.state() != last_state_) {
        // Interactive marker, mode or plug mark changed: show it now.
        KF_TRACE("state %d -> %d", (int)last_state_, (int)psm_.state());
        last_state_ = psm_.state();
        markDirty(false, now);
    }
    if (message_[0] && diff(now, message_until_) >= 0) {
        message_[0] = '\0';
        markDirty(false, now);
    }

    handleTouch(now);
    bleTick(now);
    clearTick(now);
    applySensorMode(now);
    sample(now);
    // "settling N min" on the tiles: one refresh per minute step and at the end (also on
    // battery, where the next routine refresh may be 5 min away). Samples wake the loop at
    // least every 30 s, so a step shows within 30 s.
    int settle_min = settleMinutes(millis());
    if (settle_min != settling_shown_) {
        settling_shown_ = settle_min;
        markDirty(false, now);
    }
    calibration(now);
    autoSync(now);
    refresh(now);
    flush(now, false);
    sleep(now);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::handleTouch(uint32_t now)
{
    M5.update();
    UiModel shape_model;
    shape_model.view = view_;
    shape_model.ask = ask_;
    shape_model.box = ask_ != Ask::None || calBoxVisible(utcNow()) || (message_[0] != '\0');
    shape_model.box_buttons = ask_ != Ask::None || calBoxVisible(utcNow());
    shape_model.cal_manual = cal_manual_open_;
    shape_model.calibrating = calibrating_;
    UiShape shape = Ui::shape(shape_model);

    for (int i = 0; i < M5.Touch.getCount(); ++i) {
        const auto& t = M5.Touch.getDetail(i);
        if (t.wasPressed()) { psm_.onTouch(now); }
        if (t.wasClicked()) {
            Hit h = layout::hitTest(shape, t.x, t.y);
            TapEvent ev = taps_.onTap(now, t.x, t.y, layout::actionable(h));
            if (ev.kind == TapEvent::DoubleTap) {
                KF_TRACE("double tap");
                if (view_ != View::Home) {
                    view_ = View::Home;
                    markDirty(true, now);
                }
            }
        }
    }
    TapEvent ev = taps_.poll(now);
    if (ev.kind == TapEvent::Tap) {
        act(layout::hitTest(shape, ev.x, ev.y), now);
    }
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::act(const Hit& h, uint32_t now)
{
    KF_TRACE("tap target %d/%d", (int)h.target, h.index);
    switch (h.target) {
    case Target::PlotTile:
        view_ = View::Plot;
        plot_ = h.index;
        markDirty(true, now);
        break;
    case Target::Sync:
        // Bluetooth for the page. Already on (USB, or a second tap): just show its box.
        if (!ble_.on()) { startBle(now, true); }
        if (ble_.on()) {
            ble_user_ = true;
            ask_ = Ask::Ble;
            cal_manual_open_ = false;
            message_[0] = '\0';
        }
        view_ = View::Home;
        markDirty(true, now);
        break;
    case Target::Settings:
        view_ = (view_ == View::Settings) ? View::Home : View::Settings;
        markDirty(true, now);
        break;
    case Target::Range:
        settings_.range = (PlotRange)h.index;
        settings_.save();
        bins_cached_ = false;
        markDirty(false, now);
        break;
    case Target::Mode:
        settings_.mode = (SamplingMode)h.index;
        settings_.save();
        psm_.setUserMode(settings_.mode);
        markDirty(false, now);
        break;
    case Target::AutoSync:
        settings_.auto_sync = !settings_.auto_sync;
        settings_.save();
        markDirty(false, now);
        break;
    case Target::OffsetMinus:
    case Target::OffsetPlus: {
        // The offset of the mode running now (Eco also serves Ultra).
        float cur = settings_.offsetFor(scd_.mode());
        float o = roundOffset(cur + (h.target == Target::OffsetPlus ? kTempOffsetStep : -kTempOffsetStep));
        if (o < kTempOffsetMin) { o = kTempOffsetMin; }
        if (o > kTempOffsetMax) { o = kTempOffsetMax; }
        if (o != cur) { changeOffset(scd_.mode(), o, "device", now); }
        markDirty(false, now);
        break;
    }
    case Target::CalibrateNow:
        if (!calibrating_) {
            cal_manual_open_ = true;
            message_[0] = '\0';
            view_ = View::Home;
            markDirty(true, now);
        }
        break;
    case Target::CalConfirm:
        if (!calibrating_) {
            calibrating_ = true;
            cal_start_ms_ = now;
            message_[0] = '\0';
            if (scd_.mode() == SamplingMode::Ultra) { next_sample_ms_ = now; }
            KF_TRACE("calibration started");
            markDirty(false, now);
        }
        break;
    case Target::CalPostpone:
        settings_.cal.postpone(utcNow(), kCalSnoozeS);
        settings_.save();
        markDirty(false, now);
        break;
    case Target::CalCancel:
        cal_manual_open_ = false;
        calibrating_ = false;
        markDirty(false, now);
        break;
    case Target::NewRun:
        if (!calibrating_) {
            ask_ = Ask::NewRun;
            cal_manual_open_ = false;
            message_[0] = '\0';
            view_ = View::Home;
            markDirty(true, now);
        }
        break;
    case Target::AskYes:
        if (ask_ == Ask::NewRun) {
            ask_ = Ask::None;
            // The old run's rows go into its folder first. If that fails they would end up
            // in the new run, so the run is not switched.
            bool flushed = settings_.run_no == 0 || (sd_.flush() && sd_.queued() == 0);
            if (!flushed) {
                setMessage("SD not ready, new measurement not started", now, kMessageMs);
            } else if (!startRun(now, false)) {
                setMessage("SD error, new measurement not started", now, kMessageMs);
            } else {
                ask_ = Ask::CalNow;
            }
        } else if (ask_ == Ask::CalNow) {
            ask_ = Ask::None;
            if (!calibrating_) { cal_manual_open_ = true; }
        }
        markDirty(false, now);
        break;
    case Target::AskNo:
        if (ask_ == Ask::Ble) { stopBle("Bluetooth off", now); }
        else { ask_ = Ask::None; }
        markDirty(false, now);
        break;
    default:
        break;
    }
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::applySensorMode(uint32_t now)
{
    SamplingMode want = psm_.samplingMode();
    if (want == scd_.mode()) { return; }
    // Never switch during a calibration: it would reset the 3 min warm-up.
    if (calibrating_) { return; }
    KF_TRACE("sensor mode %d -> %d", (int)scd_.mode(), (int)want);
    flush(now, true);
    scd_.setMode(want, settings_.offsetFor(want), now);
    waiting_for_scd_ = false;
    shot_pending_ = false;
    scd_missed_ = 0;
    // Readings of the settle time after the change are discarded inside Scd41Sensor.
    next_sample_ms_ = now + ((want == SamplingMode::Ultra) ? 0 : sampleIntervalMs());
    markDirty(false, now);
}

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
uint32_t App::sampleIntervalMs() const
{
    switch (scd_.mode()) {
    case SamplingMode::Fast: return kSampleFastMs;
    case SamplingMode::Ultra: return calibrating_ ? kScdSingleShotMs : kSampleUltraMs;
    default: return kSampleEcoMs;
    }
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Light sleep is not allowed while Wi-Fi or Bluetooth is up; plain delay then.
void App::napOrDelay(uint32_t ms)
{
    if (in_sync_ || ble_.on()) { delay(ms); }
    else { board::nap(ms); }
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::sample(uint32_t now)
{
    Scd41Sensor::Reading r{};

    if (scd_.mode() == SamplingMode::Ultra) {
        if (shot_pending_) {
            if (diff(now, shot_ready_ms_) < 0) { return; }
            shot_pending_ = false;
            bool ok = scd_.readShot(r);
            light_.start();
            napOrDelay(kVemlSettleMs);
            float lux = 0.0f;
            bool lux_ok = light_.read(lux);
            recordSample(ok, r, lux_ok, lux);
            return;
        }
        if (diff(now, next_sample_ms_) < 0) { return; }
        next_sample_ms_ = now + sampleIntervalMs();
        if (!scd_.present() && !scd_.reinit(now)) {
            // Sensor missing: still log light on the Ultra cycle.
            light_.start();
            napOrDelay(kVemlSettleMs);
            float lux = 0.0f;
            bool lux_ok = light_.read(lux);
            recordSample(false, r, lux_ok, lux);
            return;
        }
        if (scd_.triggerShot()) {
            shot_pending_ = true;
            shot_ready_ms_ = now + kScdSingleShotMs;
        }
        return;
    }

    if (diff(now, next_sample_ms_) < 0) { return; }
    if (!waiting_for_scd_) {
        waiting_for_scd_ = true;
        sample_wait_since_ = now;
    }
    bool ok = scd_.poll(r);
    // While the sensor settles after a restart its readings are dropped: no waiting for
    // them, the light value is still logged.
    bool settling = scd_.settleLeftMs(now) > 0;
    if (!ok && !settling && scd_.present() && !scd_.error()
        && diff(now, sample_wait_since_) < (int32_t)kScdDataReadyMaxWaitMs) {
        // Sensor cycle not done yet: come back in a second.
        next_sample_ms_ = now + kScdDataReadyRetryMs;
        return;
    }
    waiting_for_scd_ = false;
    next_sample_ms_ = now + sampleIntervalMs();
    light_.start();
    napOrDelay(kVemlSettleMs);
    float lux = 0.0f;
    bool lux_ok = light_.read(lux);
    recordSample(ok, r, lux_ok, lux);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::recordSample(bool scd_ok, const Scd41Sensor::Reading& r, bool lux_ok, float lux)
{
    uint32_t now = millis();
    // One blink per sample cycle, kept or not: the loop is alive and polling. The tiles
    // say why there is no value ("settling N min", "no sensor").
    heartbeat();
    // Settle time after a restart: no data on purpose, not a missing sensor.
    bool settling = !scd_ok && scd_.settleLeftMs(now) > 0;
    syncTempWindow();
    if (scd_ok) {
        scd_missed_ = 0;
        temp_win_.add(now, r.temp_c);
        if (scd_reinits_ > 0) {
            sd_.event("scd41 data back after %lu reinits", (unsigned long)scd_reinits_);
            scd_reinits_ = 0;
        }
    } else if (settling) {
        // nothing: counted neither as missed nor as "no sensor data"
    } else if (++scd_missed_ >= kScdMissedIntervalsReinit) {
        // No data for 3 intervals (unplugged, brown-out, I2C error): re-init, which also
        // re-applies ASC off and the offset a brown-out would have lost.
        // Logs the first reinit, then a count once per hour: with no sensor, Fast mode
        // reinits every 15 s and would flood the error log.
        scd_missed_ = 0;
        if (scd_reinits_++ == 0) {
            sd_.event("scd41 gave no data for %d intervals, reinit (present %d)", kScdMissedIntervalsReinit,
                      (int)scd_.present());
            scd_reinit_logged_ms_ = now;
        } else if (diff(now, scd_reinit_logged_ms_) >= (int32_t)kScdReinitLogMs) {
            sd_.event("scd41 still no data, %lu reinits so far", (unsigned long)scd_reinits_);
            scd_reinit_logged_ms_ = now;
        }
        if (!calibrating_) { scd_.reinit(now); }
        next_sample_ms_ = now + sampleIntervalMs();
    }
    // A sample with no sensor value is not logged to the CSV; the error log notes when
    // that starts and stops (once each, not every interval).
    if (!scd_ok && !lux_ok) {
        if (!no_data_reported_ && !settling) {
            sd_.event("no sensor data (scd41 %d, veml7700 %d), samples not logged", (int)scd_.present(),
                      (int)light_.present());
            no_data_reported_ = true;
        }
        return;
    }
    if (no_data_reported_) {
        sd_.event("sensor data back (scd41 %d, veml7700 %d), logging resumed", (int)scd_ok, (int)lux_ok);
        no_data_reported_ = false;
    }

    Sample s;
    s.utc = (uint32_t)utcNow();
    s.mode = (uint8_t)scd_.mode();
    if (!clockValid()) { s.flags |= Sample::kUnsynced; }
    if (scd_ok) {
        s.flags |= Sample::kScdValid;
        s.co2 = r.co2;
        s.temp_c100 = (int16_t)(r.temp_c * 100.0f);
        s.rh_c100 = (uint16_t)(r.rh * 100.0f);
    }
    if (lux_ok) {
        s.flags |= Sample::kLuxValid;
        s.lux = lux;
    }
    ring_->push(s);
    sd_.queue(s);
    ble_.notifyLive(s);
    latest_ = s;
    have_latest_ = true;
    ++samples_;
    if (bins_cached_) {
        for (int f = 0; f < kFieldCount; ++f) {
            float v;
            if (sampleValue(s, (PlotField)f, v)) { bins_[f]->add(s.utc, v); }
        }
    }
    ++data_version_;
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::calibration(uint32_t now)
{
    if (!calibrating_) { return; }
    uint32_t warm = (scd_.mode() == SamplingMode::Ultra) ? (now - cal_start_ms_) : scd_.runningMs(now);
    if (warm < kScdFrcWarmupMs || shot_pending_) { return; }
    int corr = 0;
    bool ok = scd_.forcedRecalibration(kFrcTargetPpm, corr, now);
    calibrating_ = false;
    // An offset changed on the device during the warm-up was stored, not yet sent.
    float want = settings_.offsetFor(scd_.mode());
    if (want != scd_.temperatureOffset()) { scd_.setTemperatureOffset(want, now); }
    waiting_for_scd_ = false;
    next_sample_ms_ = now + sampleIntervalMs();
    char msg[64];
    if (ok) {
        settings_.cal.calibrated(utcNow());
        settings_.save();
        cal_manual_open_ = false;
        char iso[24];
        formatIsoUtc(utcNow(), iso, sizeof(iso));
        sd_.event("co2 calibration ok, correction %+d ppm", corr);
        sd_.runInfo("calibration=%s,%+d", iso, corr);
        snprintf(msg, sizeof(msg), "Calibrated to %u ppm, correction %+d ppm", (unsigned)kFrcTargetPpm, corr);
    } else {
        snprintf(msg, sizeof(msg), "Calibration failed, try again");
        sd_.event("co2 calibration failed");
    }
    KF_TRACE("%s", msg);
    setMessage(msg, now, kMessageMs);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::autoSync(uint32_t now)
{
    if (diff(now, next_autosync_ms_) < 0) { return; }
    next_autosync_ms_ = now + kAutoSyncCheckMs;
    if (!kWifiSync || !settings_.auto_sync || ble_.on()) { return; }
    if (sync_reset_ && !psm_.usb()) { return; }
    int64_t age = settings_.last_sync_utc ? utcNow() - settings_.last_sync_utc : INT64_MAX;
    if (age < kAutoSyncAgeS) { return; }
    runSync(false, now);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Also rebases the calibration and run start after the first sync.
void App::runSync(bool manual, uint32_t now)
{
    if (!psm_.usb() && battery_.mv() < kBatterySyncMinMv) {
        if (manual) { setMessage("Battery too low for Wi-Fi", now, kMessageMs); }
        return;
    }
    if (calibrating_) {
        if (manual) { setMessage("Busy calibrating, sync later", now, kMessageMs); }
        return;
    }
    // Marker in NVS and a line on the card before the radio starts: if Wi-Fi resets the
    // board, the next boot sees it (the queued RAM log would be lost).
    settings_.sync_running = true;
    settings_.save();
    sd_.event("wifi sync start (%s), battery %d mV", manual ? "manual" : "auto", battery_.mv());
    flush(now, true);
    if (manual) {
        char msg[64];
        snprintf(msg, sizeof(msg), "Connecting to %s ...", wifi_.ssid);
        setMessage(msg, now, kSyncManualTimeoutMs + 1000);
        refresh(now);
    }
    bool was_valid = clockValid();
    psm_.onSyncStart();
    in_sync_ = true;
    SyncResult res = runTimeSync(clock_, wifi_.ssid, wifi_.password,
                                 manual ? kSyncManualTimeoutMs : kSyncAutoTimeoutMs,
                                 [this]() { sample(millis()); });
    in_sync_ = false;
    settings_.sync_running = false;
    settings_.save();
    now = millis();
    psm_.onSyncEnd(now);

    char msg[64];
    if (res.code == SyncResult::Ok) {
        applySync(res.utc, res.correction_s, was_valid, now);
        snprintf(msg, sizeof(msg), "Sync ok, clock corrected by %+lld s", (long long)res.correction_s);
    } else {
        snprintf(msg, sizeof(msg), "Sync failed: %s", syncResultText(res.code));
    }
    if (manual || res.code == SyncResult::Ok) { setMessage(msg, now, kMessageMs); }
    else { message_[0] = '\0'; }
    markDirty(false, now);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Bookkeeping of a successful clock sync (Wi-Fi or Bluetooth); the RTC is already set.
// Also rebases the calibration and run start after the first sync, and learns the RTC rate.
void App::applySync(int64_t utc, int64_t correction_s, bool was_valid, uint32_t now)
{
    rtc_utc_ = utc;
    rtc_ms_ = now;
    if (!was_valid) {
        // Data and timers recorded on the unsynced clock move to the real time line.
        ring_->rebaseUnsynced(correction_s);
        settings_.cal.rebase(correction_s);
        // A run started on the unsynced clock: its start moves too. The folder name
        // (m001_unsynced) stays; run.txt notes the shift for unsynced.csv.
        if (strstr(settings_.run_dir, "unsynced")) { settings_.run_start_utc += correction_s; }
        if (settings_.run_no > 0) {
            char iso[24];
            formatIsoUtc(utc, iso, sizeof(iso));
            sd_.runInfo("clock_synced=%s,%+lld", iso, (long long)correction_s);
        }
        bins_cached_ = false;
    }
    learnDrift(utc, correction_s, was_valid);
    settings_.last_sync_utc = utc;
    setClockDrift();
    settings_.save();
    sd_.logSync(utc, correction_s);
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Clock correction from the learned rate, counted from the last sync (where the RTC
// was written). Never synced: none.
void App::setClockDrift()
{
    bool synced = settings_.last_sync_utc > 0;
    clock_.setDrift(settings_.last_sync_utc, synced ? settings_.drift.ppb : 0);
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Called by applySync before last_sync_utc moves on. The correction was measured against
// the corrected time, so the raw RTC error is correction + the offset in use then.
void App::learnDrift(int64_t utc, int64_t correction_s, bool was_valid)
{
    int64_t raw_err = correction_s + clock_.offset();
    DriftUpdate u = settings_.drift.onSync(settings_.last_sync_utc, utc, raw_err, was_valid);
    double days = u.span_s / 86400.0;
    switch (u.outcome) {
    case DriftOutcome::Started:
        sd_.event("rtc drift: new window (clock was not valid), rate stays %+.2f ppm", settings_.drift.ppb / 1000.0);
        break;
    case DriftOutcome::Waiting:
        sd_.event("rtc drift: raw error %+lld s over %.1f d, waiting for %.0f d", (long long)u.err_s, days,
                  kDriftMinSpanS / 86400.0);
        break;
    case DriftOutcome::Rejected:
        sd_.event("rtc drift: raw error %+lld s over %.1f d is out of range (RTC reset?), ignored", (long long)u.err_s,
                  days);
        break;
    case DriftOutcome::Learned:
        sd_.event("rtc drift: raw error %+lld s over %.1f d = %+.2f ppm, rate now %+.2f ppm (%.1f d)",
                  (long long)u.err_s, days, u.measured_ppb / 1000.0, settings_.drift.ppb / 1000.0,
                  settings_.drift.weight_s / 86400.0);
        break;
    }
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Starts advertising: user = tap on Sync (kBleUserWindowMs, or no limit on USB), else
// the silent always-on advertising on USB. Same guards for both; a tap reports why not.
bool App::startBle(uint32_t now, bool user)
{
    if (!psm_.usb() && battery_.mv() < kBatteryBleMinMv) {   // lower peaks than Wi-Fi
        if (user) { setMessage("Battery too low for Bluetooth, charge first", now, kMessageMs); }
        return false;
    }
    // NimBLE leaks 48 B per session (config.h). Restart to get it back, but only on USB:
    // on battery a reset relies on the unverified GPIO2 power hold. On battery Bluetooth
    // stops at the floor until USB comes.
    uint32_t heap = ESP.getFreeHeap();
    if (psm_.usb() && heap < kBleRestartHeapBytes) { plannedRestart(heap); }
    if (heap < kBleFloorHeapBytes) {
        if (!ble_heap_reported_) { sd_.event("bluetooth paused: free heap %u B, waiting for usb", (unsigned)heap); }
        ble_heap_reported_ = true;
        if (user) { setMessage("Bluetooth needs a restart: connect USB", now, kMessageMs); }
        return false;
    }
    usb_window_ = psm_.usb();
    if (!ble_.start(now, usb_window_ ? 0 : kBleUserWindowMs)) {
        if (!ble_failed_reported_) { sd_.event("bluetooth start failed, heap %u", (unsigned)heap); }
        ble_failed_reported_ = true;
        if (user) { setMessage("Bluetooth start failed", now, kMessageMs); }
        return false;
    }
    ble_failed_reported_ = false;
    ble_user_ = user;
    ble_was_connected_ = false;
    return true;
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Ends the session. A session the user started or a page used leaves a message; only a
// used one an error.log line. On USB the silent advertising starts again shortly.
void App::stopBle(const char* why, uint32_t now)
{
    if (!ble_.on()) { return; }
    bool had = ble_.hadConnection();
    uint32_t rate = ble_.lastRate();
    ble_.stop();
    if (ble_fast_) {
        ble_fast_ = false;
        psm_.setUserMode(settings_.mode);
    }
    next_ble_ms_ = now + kBleUsbRestartMs;
    if (ask_ == Ask::Ble) { ask_ = Ask::None; }
    if (had) { sd_.event("bluetooth session end: %s, last transfer %lu B/s", why, (unsigned long)rate); }
    // The result of the session stays readable in the strip.
    if (had || ble_user_) { setMessage(ble_note_[0] ? ble_note_ : why, now, kMessageMs); }
    else { markDirty(false, now); }
    ble_note_[0] = '\0';
    ble_user_ = false;
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::bleTick(uint32_t now)
{
    if (!ble_.on()) {
        // Only on USB the radio comes on by itself; on battery only after a tap on Sync.
        if (!psm_.usb() || diff(now, next_ble_ms_) < 0) { return; }
        next_ble_ms_ = now + kBleUsbRestartMs;
        startBle(now, false);
        return;
    }
    // USB went away while advertising without a limit: off, unless a page is connected
    // (then the disconnect or the idle timeout ends it). A tap on Sync starts a 2 min one.
    if (usb_window_ && !psm_.usb() && !ble_.connected()) {
        stopBle("Bluetooth off: USB unplugged", now);
        return;
    }
    // The box is up while the user's window or a connection lasts: keep the screen live.
    if (ble_user_ || ble_.connected()) { psm_.onTouch(now); }
    if (ble_.connected() && !ble_was_connected_) {
        ble_was_connected_ = true;
        sd_.event("bluetooth: page connected");
        if (ask_ == Ask::None) {
            ask_ = Ask::Ble;
            message_[0] = '\0';
        }
        markDirty(false, now);
    }
    ble_.setStatus(bleStatus(), rtc_utc_, rtc_ms_);
    ble_.tick(now, sd_);

    int64_t utc_ms;
    uint32_t rx_ms;
    if (ble_.takeTime(utc_ms, rx_ms)) { applyBleTime(utc_ms, rx_ms); }
    bleproto::Request cmd;
    if (ble_.takeCommand(cmd)) { bleCommand(cmd, now); }

    bool fast = ble_.fastWanted() && !calibrating_;
    if (fast != ble_fast_) {
        ble_fast_ = fast;
        psm_.setUserMode(fast ? SamplingMode::Fast : settings_.mode);
        sd_.event("bluetooth: fast sampling %s", fast ? "on" : "off");
    }
    // Plain advertising windows never redraw the screen.
    if (ble_.takeChanged() && ask_ == Ask::Ble) { markDirty(false, now); }

    switch (ble_.ended()) {
    case BleSync::End::Timeout: stopBle("Bluetooth off: no connection", now); break;
    case BleSync::End::Disconnected: stopBle("Bluetooth off: disconnected", now); break;
    case BleSync::End::Idle: stopBle("Bluetooth off: page idle 10 min", now); break;
    case BleSync::End::ByPage: stopBle("Bluetooth off: closed by the page", now); break;
    case BleSync::End::Failed: stopBle("Bluetooth off: error", now); break;
    default: break;
    }
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Restart to recover heap lost by NimBLE. Rows and events are written first; the run,
// settings and clock live in NVS and the RTC, the plot ring is reloaded from the card.
void App::plannedRestart(uint32_t heap)
{
    sd_.event("planned restart: free heap %u B after bluetooth windows", (unsigned)heap);
    sd_.flush();
    sd_.flushEvents();
    KF_TRACE("planned restart, heap %u", (unsigned)heap);
    delay(50);
    esp_restart();
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// The BM8563 counts whole seconds: wait for the next full second of the page's time,
// then write it, so the error stays well below a second.
void App::applyBleTime(int64_t utc_ms, uint32_t rx_ms)
{
    if (calibrating_) {
        snprintf(ble_note_, sizeof(ble_note_), "Time not set: calibrating");
        return;
    }
    int64_t page_ms = utc_ms + (int64_t)(millis() - rx_ms);
    uint32_t wait = (uint32_t)((1000 - (page_ms % 1000 + 1000) % 1000) % 1000);
    delay(wait);
    int64_t utc = (page_ms + wait) / 1000;
    bool was_valid = clockValid();
    int64_t correction = utc - utcNow();
    clock_.setUtc(utc);
    uint32_t now = millis();
    applySync(utc, correction, was_valid, now);
    sd_.event("bluetooth time sync, correction %+lld s", (long long)correction);
    snprintf(ble_note_, sizeof(ble_note_), "Time set, clock corrected by %+lld s", (long long)correction);
    KF_TRACE("ble: time set, correction %lld s", (long long)correction);
    markDirty(false, now);
}

/* Edited by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
bleproto::StatusInfo App::bleStatus() const
{
    bleproto::StatusInfo s;
    s.fw = kFirmwareVersion;
    s.clock_valid = clockValid();
    s.last_sync = settings_.last_sync_utc;
    s.bat_pct = battery_.percent();
    s.bat_mv = battery_.mv();
    s.usb = psm_.usb();
    s.mode = settings_.mode;
    s.eff_mode = scd_.mode();
    s.sd = !sd_.mounted() ? "missing" : sd_.full() ? "full" : sd_.problem() ? "error" : "ok";
    s.free_kb = (uint32_t)(sd_.freeBytes() / 1024);
    s.run_no = settings_.run_no;
    s.run_dir = settings_.run_dir;
    s.run_start = settings_.run_start_utc;
    s.last_cal = settings_.cal.last_cal_utc;
    s.window_s = ble_.windowLeftS(millis());
    s.live_fast = ble_fast_;
    s.rtc_ppb = settings_.drift.ppb;
    s.rtc_weight_s = settings_.drift.weight_s;
    uint32_t now = millis();
    s.toff_eco = settings_.temp_offset_eco;
    s.toff_fast = settings_.temp_offset_fast;
    s.toff_mode = usesFastOffset(scd_.mode()) ? SamplingMode::Fast : SamplingMode::Eco;
    s.settle_s = (int)((scd_.settleLeftMs(now) + 999) / 1000);
    // A restart not yet seen by recordSample() still empties the window here.
    if (scd_.restarts() == temp_win_restarts_) {
        TempWindow::Stats st = temp_win_.stats(now);
        s.cal_n = st.n;
        s.cal_mean = st.mean;
        s.cal_spread = st.spread;
        s.cal_span_s = (int)(st.span_ms / 1000);
    }
    s.clearing = clearing_;
    return s;
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// The dot right of the mode line shows the device has not crashed. With heartbeatFast()
// it toggles every sample cycle as one tiny DU patch (no full refresh; refresh() keeps
// the panel in standby). Otherwise the panel sleeps between idle refreshes and any
// update after sleep is a full GC16, so refresh() toggles it with each frame instead.
// Runs in the loop like every other SD/SPI user, never during a frame push.
void App::heartbeat()
{
    if (!heartbeatFast()) { return; }
    heartbeat_ = !heartbeat_;
    if (dirty_ || ui_.heartbeatRect().w == 0) {   // a pending frame draws it
        KF_TRACE("heartbeat %d skipped: dirty %d rect %d", (int)heartbeat_, (int)dirty_, ui_.heartbeatRect().w);
        return;
    }
    if (!display_.beginPatch()) {
        KF_TRACE("heartbeat %d skipped: panel asleep or full refresh due", (int)heartbeat_);
        return;
    }
    KF_TRACE("heartbeat %d patch", (int)heartbeat_);
    ui_.drawHeartbeat(heartbeat_);
    display_.endPatch();
    display_.rest(false);
}

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
void App::syncTempWindow()
{
    if (scd_.restarts() != temp_win_restarts_) {
        temp_win_.clear();
        temp_win_restarts_ = scd_.restarts();
    }
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::changeOffset(SamplingMode which, float value, const char* source, uint32_t now)
{
    SamplingMode key = usesFastOffset(which) ? SamplingMode::Fast : SamplingMode::Eco;
    float& slot = settings_.offsetFor(key);
    float old = slot;
    slot = value;
    settings_.save();
    // Written to the sensor only if this offset is in use; the other one goes in at the
    // next mode change. Not during an FRC: it would reset the warm-up (written after it).
    if (usesFastOffset(scd_.mode()) == usesFastOffset(key) && !calibrating_) {
        scd_.setTemperatureOffset(value, now);
        waiting_for_scd_ = false;
        next_sample_ms_ = now + sampleIntervalMs();
    }
    char iso[24];
    formatIsoUtc(utcNow(), iso, sizeof(iso));
    sd_.event("temp offset %s %.1f -> %.1f degC (%s)", modeName(key), (double)old, (double)value, source);
    sd_.runInfo("temp_offset=%s,%s,%.1f,%.1f,%s", iso, modeName(key), (double)old, (double)value, source);
    KF_TRACE("temp offset %s %.2f -> %.2f (%s)", modeName(key), (double)old, (double)value, source);
    markDirty(false, now);
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::bleCommand(const bleproto::Request& c, uint32_t now)
{
    using namespace bleproto;
    uint8_t out[kCalTempEndSize];
    switch (c.op) {
    case kOpSetOffset: {
        float old = settings_.offsetFor(c.mode);
        float v = c.value_c100 / 100.0f;
        if (!offsetInRange(v)) {
            ble_.reply(out, encodeSetOffsetEnd(kOutOfRange, c.mode, old, old, out));
            return;
        }
        if (calibrating_) {
            ble_.reply(out, encodeSetOffsetEnd(kBusy, c.mode, old, old, out));
            return;
        }
        if (v != old) { changeOffset(c.mode, v, "app", now); }
        ble_.reply(out, encodeSetOffsetEnd(kOk, c.mode, old, v, out));
        break;
    }
    case kOpCalTemp: {
        syncTempWindow();
        SamplingMode m = scd_.mode();
        float cur = settings_.offsetFor(m);
        float ref = c.value_c100 / 100.0f;
        TempCalOutcome o = evaluateTempCal(temp_win_.stats(now), m, cur, ref, scd_.runningMs(now), kTempCalMinRunMs);
        if (o.result == TempCalResult::Ok && calibrating_) {
            ble_.reply(out, encodeCalTempEnd(kBusy, 0, m, cur, cur, o.mean, o.spread, o.n, out));
            return;
        }
        Status st = (o.result == TempCalResult::Ok) ? kOk : kRefused;
        sd_.event("temp calibration %s: reference %.2f, mean %.2f, spread %.2f, n %d: %s", modeName(m), (double)ref,
                  (double)o.mean, (double)o.spread, o.n, tempCalResultText(o.result));
        if (o.result == TempCalResult::Ok && o.new_offset != cur) { changeOffset(m, o.new_offset, "reference", now); }
        ble_.reply(out, encodeCalTempEnd(st, (uint8_t)o.result, m, cur, o.new_offset, o.mean, o.spread, o.n, out));
        break;
    }
    case kOpClearSd: {
        if (clearing_ || calibrating_) {
            ble_.reply(out, encodeClearEnd(kBusy, 0, 0, 0, out));
            return;
        }
        // Rows and events go to the card first; if that fails nothing is deleted.
        ble_.abortRead();
        bool flushed = sd_.flush() && sd_.queued() == 0 && sd_.flushEvents();
        if (!flushed || !sd_.beginClear()) {
            sd_.event("sd clear over bluetooth refused: card not ready");
            ble_.reply(out, encodeClearEnd(kSdError, 0, 0, 0, out));
            return;
        }
        sd_.event("sd clear over bluetooth started");
        clearing_ = true;
        clear_sent_ = 0;
        clear_progress_ms_ = now;
        ble_.setBusy(true);
        KF_TRACE("sd clear started");
        break;
    }
    default:
        break;
    }
}

/* Created by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Deletes for at most 40 ms per loop pass, reports progress every second, then starts
// the new run. Sampling continues in between; rows stay queued in RAM meanwhile
// (flush() holds them back) and go into the new run.
void App::clearTick(uint32_t now)
{
    using namespace bleproto;
    if (!clearing_) { return; }
    bool finished = sd_.clearStep(40);
    const SdStore::ClearStats& st = sd_.clearStats();
    uint16_t deleted = (uint16_t)(st.files + st.dirs);
    if (!finished) {
        if (deleted != clear_sent_ && diff(now, clear_progress_ms_) >= 1000) {
            uint8_t p[kClearProgressSize];
            ble_.reply(p, encodeClearProgress(deleted, p));
            clear_sent_ = deleted;
            clear_progress_ms_ = now;
        }
        return;
    }
    clearing_ = false;
    ble_.setBusy(false);
    uint32_t kb = (uint32_t)(st.bytes / 1024);
    sd_.event("sd cleared over bluetooth: %u files, %u folders, %lu KB freed%s", (unsigned)st.files,
              (unsigned)st.dirs, (unsigned long)kb, st.failed ? ", STOPPED ON AN ERROR" : "");
    // The current run's folder is gone. After a complete clear the card holds no run,
    // so numbering starts again at 1 (nextRunNumber then has nothing to stay above).
    // After a partial clear old folders remain: keep counting past them.
    int old_run = settings_.run_no;
    if (!st.failed) { settings_.run_no = 0; }
    bool run_ok = startRun(now, false);
    if (!run_ok) { settings_.run_no = old_run; }
    if (!run_ok) { sd_.event("no new measurement after sd clear: card not ready"); }
    sd_.flushEvents();
    uint8_t out[kClearEndSize];
    ble_.reply(out, encodeClearEnd(st.failed ? kSdError : kOk, st.files, st.dirs, kb, out));
    setMessage(st.failed ? "SD clear stopped on an error" : "SD card cleared, new measurement started", now,
               kMessageMs);
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// New measurement run: folder mNNN_<local date> (or mNNN_unsynced) with run.txt, number
// one above both NVS and the card. Then the plots start empty. The caller has flushed
// the old run's rows.
bool App::startRun(uint32_t now, bool automatic)
{
    if (!sd_.ready()) { return false; }
    int64_t utc = utcNow();
    RunInfo r;
    r.run = nextRunNumber(settings_.run_no, sd_.maxRunOnCard());
    if (clockValid()) {
        struct tm lt;
        clock_.local(utc, lt);
        Civil c{lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, 0, 0, 0};
        runDirName(r.run, &c, r.dir, sizeof(r.dir));
    } else {
        runDirName(r.run, nullptr, r.dir, sizeof(r.dir));
    }
    r.start_utc = utc;
    r.last_cal_utc = settings_.cal.last_cal_utc;
    r.temp_offset_eco = settings_.temp_offset_eco;
    r.temp_offset_fast = settings_.temp_offset_fast;
    if (!sd_.startRun(r)) { return false; }
    settings_.run_no = r.run;
    snprintf(settings_.run_dir, sizeof(settings_.run_dir), "%s", r.dir);
    settings_.run_start_utc = utc;
    settings_.save();
    sd_.event("new measurement %s%s", r.dir, automatic ? " (first run on this device)" : "");
    sd_.flushEvents();
    ring_->clear();
    bins_cached_ = false;
    ++data_version_;
    markDirty(false, now);
    KF_TRACE("run %d started, %s", r.run, r.dir);
    return true;
}

/* Edited by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
// The current run as kept in NVS. Calibration and offset are today's values: only used
// when run.txt must be recreated on another card.
RunInfo App::runFromSettings() const
{
    RunInfo r;
    r.run = settings_.run_no;
    snprintf(r.dir, sizeof(r.dir), "%s", settings_.run_dir);
    r.start_utc = settings_.run_start_utc;
    r.last_cal_utc = settings_.cal.last_cal_utc;
    r.temp_offset_eco = settings_.temp_offset_eco;
    r.temp_offset_fast = settings_.temp_offset_fast;
    return r;
}

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
void App::setMessage(const char* msg, uint32_t now, uint32_t duration_ms)
{
    strncpy(message_, msg, sizeof(message_) - 1);
    message_[sizeof(message_) - 1] = '\0';
    message_until_ = now + duration_ms;
    markDirty(false, now);
}

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
void App::markDirty(bool full, uint32_t now)
{
    dirty_ = true;
    dirty_full_ = dirty_full_ || full;
    next_refresh_ms_ = now;
}

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
int64_t App::utcNow() const
{
    return rtc_utc_ + (int64_t)(millis() - rtc_ms_) / 1000;
}

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
bool App::clockValid() const
{
    return settings_.last_sync_utc > 0 && !clock_.voltLow();
}

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
bool App::calBoxVisible(int64_t utc) const
{
    return cal_manual_open_ || calibrating_ || settings_.cal.due(utc, kCalIntervalS);
}

/* Created by Claude Opus 5.5 | Review priority: Low | Reviewed by: None */
int App::graphCols() const
{
    Rect tile = (view_ == View::Plot) ? layout::plotArea(false) : layout::homeTile(0, false);
    return Ui::graphRect(tile).w;
}

/* Edited by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
// Up to 6 h the bins are rebuilt from the RAM ring on every refresh (cheap). Longer
// ranges stream the SD files once and then get new samples added as they come;
// the window reaches 2 % into the future and is rebuilt when now passes it.
void App::prepareBins(uint32_t now)
{
    (void)now;
    int cols = graphCols();
    int64_t utc = utcNow();
    uint32_t range = rangeSeconds(settings_.range);

    if (range <= kRingSeconds) {
        bins_cached_ = false;
        int64_t t1 = utc + 1;
        for (int f = 0; f < kFieldCount; ++f) { bins_[f]->begin(t1 - range, t1, cols); }
        for (size_t i = 0; i < ring_->size(); ++i) {
            const Sample& s = ring_->at(i);
            for (int f = 0; f < kFieldCount; ++f) {
                float v;
                if (sampleValue(s, (PlotField)f, v)) { bins_[f]->add(s.utc, v); }
            }
        }
        return;
    }

    if (bins_cached_ && bins_range_ == settings_.range && bins_cols_ == cols && utc < bins_t1_) { return; }
    if (clearing_) { return; }   // the day files are being deleted; rebuilt after the new run starts
    int64_t t1 = utc + range / 48;
    int64_t t0 = t1 - range;
    for (int f = 0; f < kFieldCount; ++f) { bins_[f]->begin(t0, t1, cols); }
    flush(now, true);
    int64_t newest = sd_.loadHistory(bins_, t0, t1);
    for (size_t i = 0; i < ring_->size(); ++i) {
        const Sample& s = ring_->at(i);
        if ((int64_t)s.utc <= newest) { continue; }
        for (int f = 0; f < kFieldCount; ++f) {
            float v;
            if (sampleValue(s, (PlotField)f, v)) { bins_[f]->add(s.utc, v); }
        }
    }
    bins_cached_ = true;
    bins_range_ = settings_.range;
    bins_cols_ = cols;
    bins_t1_ = t1;
    ++data_version_;
    KF_TRACE("history rebuilt, range %lu s, newest %lld", (unsigned long)range, (long long)newest);
}

/* Edited by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
void App::buildModel(UiModel& m, uint32_t now)
{
    int64_t utc = utcNow();
    m.view = view_;
    m.plot = plot_;
    m.range = settings_.range;
    m.user_mode = settings_.mode;
    m.eff_mode = scd_.mode();
    m.interactive = psm_.interactiveRefresh();
    m.usb = psm_.usb();
    m.utc = utc;
    m.clock_valid = clockValid();
    m.last_sync_utc = settings_.last_sync_utc;
    m.battery_pct = battery_.percent();
    m.sd_problem = sd_.problem();
    bool cal_box = calBoxVisible(utc);
    m.cal_due_mark = cal_box;
    if (message_[0] && diff(now, message_until_) >= 0) { message_[0] = '\0'; }
    m.ask = ask_;
    m.box = ask_ != Ask::None || cal_box || message_[0] != '\0';
    m.box_buttons = ask_ != Ask::None || cal_box;
    m.cal_manual = cal_manual_open_;
    m.calibrating = calibrating_;
    if (calibrating_) {
        uint32_t warm = (scd_.mode() == SamplingMode::Ultra) ? (now - cal_start_ms_) : scd_.runningMs(now);
        m.cal_countdown_s = (warm >= kScdFrcWarmupMs) ? 0 : (int)((kScdFrcWarmupMs - warm + 999) / 1000);
    }
    strncpy(m.message, message_, sizeof(m.message) - 1);
    switch (ble_.state()) {
    case BleSync::State::Advertising: m.ble = BleUi::Advertising; break;
    case BleSync::State::Connected: m.ble = BleUi::Connected; break;
    case BleSync::State::Sending: m.ble = BleUi::Sending; break;
    default: m.ble = BleUi::Off; break;
    }
    m.ble_left_min = (ble_.windowLeftS(now) + 59) / 60;
    if (m.ble == BleUi::Sending) {
        snprintf(m.ble_file, sizeof(m.ble_file), "%s", ble_.fileName());
        m.ble_pct = ble_.filePercent() / 10 * 10;   // 10 % steps: fewer redraws
    }
    snprintf(m.ble_note, sizeof(m.ble_note), "%s", ble_note_);
    m.auto_sync = settings_.auto_sync;
    m.temp_offset = settings_.offsetFor(scd_.mode());
    m.temp_offset_fast = usesFastOffset(scd_.mode());
    m.last_cal_utc = settings_.cal.last_cal_utc;
    m.run_no = settings_.run_no;
    m.run_start_utc = settings_.run_start_utc;

    bool scd_ok = scd_.present() && scd_missed_ < kScdMissedIntervalsReinit;
    m.sensor_ok[0] = m.sensor_ok[1] = m.sensor_ok[2] = scd_ok;
    m.sensor_ok[3] = light_.present();
    m.scd_settle_min = scd_ok ? settleMinutes(now) : 0;
    m.heartbeat_shown = true;
    m.heartbeat = heartbeat_;
    if (view_ != View::Settings) { prepareBins(now); }
    for (int f = 0; f < kFieldCount; ++f) {
        m.bins[f] = bins_[f];
        float v;
        m.has_current[f] = have_latest_ && sampleValue(latest_, (PlotField)f, v);
        if (m.has_current[f]) { m.current[f] = v; }
    }
    uint32_t interval_s = sampleIntervalMs() / 1000;
    int cols = graphCols();
    uint32_t range = rangeSeconds(settings_.range);
    int gap = (int)((2ULL * interval_s * cols + range - 1) / range) + 1;
    m.max_gap_cols = gap < 2 ? 2 : gap;
    m.data_version = data_version_;
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::refresh(uint32_t now)
{
    if (!dirty_ && diff(now, next_refresh_ms_) < 0) { return; }
    next_refresh_ms_ = now + psm_.refreshIntervalMs();

    UiModel m;
    buildModel(m, now);
    uint32_t sig = Ui::signature(m);
    bool interactive = psm_.interactiveRefresh();
    if (sig != last_signature_ || dirty_full_) {
        // Without patches the heartbeat dot toggles with each drawn frame.
        if (!heartbeatFast()) {
            heartbeat_ = !heartbeat_;
            m.heartbeat = heartbeat_;
        }
        uint32_t t0 = millis();
        display_.beginFrame(dirty_full_ || !interactive);
        ui_.draw(m);
        display_.endFrame();
        last_signature_ = sig;
        KF_TRACE("refresh %s %lu ms", display_.frameIsFull() ? "GC16" : "DU", (unsigned long)(millis() - t0));
    }
    dirty_ = false;
    dirty_full_ = false;
    // SD writes ride on the powered panel.
    flush(now, false);
    // With the heartbeat dot the panel stays in standby, so its patches stay possible.
    display_.rest(!interactive && !in_sync_ && !heartbeatFast());
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
// Also called with force from prepareBins and mode changes.
void App::flush(uint32_t now, bool force)
{
    // Clear SD running: rows wait in RAM (256 rows, 21 min in Fast) for the new run.
    if (clearing_) { return; }
    if (sd_.queued() == 0 && sd_.pendingEvents() == 0) { return; }
    // After a failed write, retry sooner so a re-inserted card is picked up quickly.
    uint32_t interval = sd_.problem() ? kSdRetryMs : kSdFlushMs;
    bool nearly_full = sd_.bufferNearlyFull() || sd_.eventsNearlyFull();
    bool due = force || diff(now, last_flush_ms_) >= (int32_t)interval || nearly_full;
    // A Bluetooth download holds routine writes back (rows stay queued in RAM), so the
    // file being read does not change under the transfer; they are written after it.
    if (!due || (!force && !nearly_full && ble_.transferring())) { return; }
    if (settings_.run_no == 0) { startRun(now, true); }   // first boot had no usable card
    bool ok = sd_.flush();
    KF_TRACE("flush %d, %u rows left, problem %d", (int)ok, (unsigned)sd_.queued(), (int)sd_.problem());
    last_flush_ms_ = now;
}

/* Edited by Claude Sonnet 5.5 | Review priority: High | Reviewed by: None */
void App::lowBatteryShutdown()
{
    KF_TRACE("low battery: %d mV, shutting down", battery_.mv());
    psm_.onLowBattery();
    char last[32] = "-";
    if (have_latest_) {
        struct tm lt;
        clock_.local(latest_.utc, lt);
        snprintf(last, sizeof(last), "%02d.%02d. %02d:%02d", lt.tm_mday, lt.tm_mon + 1, lt.tm_hour, lt.tm_min);
    }
    display_.beginFrame(true);
    ui_.drawLowBattery(last);
    display_.endFrame();
    sd_.event("low battery shutdown at %d mV, %u rows queued", battery_.mv(), (unsigned)sd_.queued());
    sd_.flush();
    settings_.low_batt_off = true;
    settings_.save();
    display_.rest(true);
    board::powerOff();
}

/* Edited by Claude Opus 5.5 | Review priority: High | Reviewed by: None */
void App::sleep(uint32_t now)
{
    // Stay awake while a finger is down or a double-tap window is open: M5Unified's
    // lightSleep waits for INT release and drops GT911 data, which would lose taps.
    bool touching = false;
    for (int i = 0; i < M5.Touch.getCount(); ++i) {
        if (M5.Touch.getDetail(i).isPressed()) { touching = true; }
    }
    if (touching || taps_.windowOpen()) {
        delay(10);
        return;
    }
    if (clearing_) {   // Clear SD continues on the next pass
        delay(1);
        return;
    }
    // Bluetooth: no light sleep (the controller has no sleep clock configured, the link
    // would drop). Short polls while a transfer runs, slower ones otherwise.
    if (ble_.on()) {
        delay(ble_.transferring() ? 1 : 20);
        return;
    }

    uint32_t wake = now + kMaxSleepMs;
    auto earliest = [&](uint32_t t) { if (diff(t, wake) < 0) { wake = t; } };
    earliest(shot_pending_ ? shot_ready_ms_ : next_sample_ms_);
    earliest(next_refresh_ms_);
    earliest(next_autosync_ms_);
    if (psm_.state() == PowerStateMachine::State::Interactive) { earliest(psm_.interactiveDeadline()); }
    if (message_[0]) { earliest(message_until_); }
    if (calibrating_) {
        // Only a future deadline: once warm, an Ultra FRC waits for the pending shot
        // (already a deadline above), so a past time here would spin.
        uint32_t base = (scd_.mode() == SamplingMode::Ultra) ? cal_start_ms_ : now - scd_.runningMs(now);
        if (diff(base + kScdFrcWarmupMs, now) > 0) { earliest(base + kScdFrcWarmupMs); }
    }

    uint32_t after = millis();
    int32_t ms = diff(wake, after);
    KF_TRACE("wake %lu awake %lu ms, sleep %ld ms, samples %lu, GC16 %lu, DU %lu, state %d, %d mV",
             (unsigned long)wakes_, (unsigned long)(after - now), (long)ms, (unsigned long)samples_,
             (unsigned long)display_.fullCount(), (unsigned long)display_.partialCount(),
             (int)psm_.state(), battery_.mv());
    if (ms <= 0) { return; }
    if (ms < 20) {
        delay(ms);
        return;
    }
    board::sleepUntil((uint32_t)ms);
}

} // namespace kf
