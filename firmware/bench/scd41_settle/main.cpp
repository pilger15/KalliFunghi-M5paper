/* Created by Claude Opus 5.5 | Owner: Julian Martus | Review priority: Medium | Reviewed by: None */
// Bench: how long SCD41 readings take to settle after a restart (stop -> set offset ->
// start), in Eco (low-power periodic, 30 s) and Fast (periodic, 5 s). Every reading,
// including the first after a restart, goes over UART0 (USB, 115200) as CSV:
//   R,t_s,phase,since_restart_s,mode,offset_set,temp_c,rh,co2
//   E,t_s,phase,event,mode,offset_set,offset_readback
// Schedule (about 95 min):
//   eco_warm   Eco 10 min after boot
//   eco_rN     3 restarts with the same offset, 10 min apart
//   fast_warm  switch to Fast (mode change, self-heating warm-up), 20 min
//   fast_rN    3 restarts with the same offset, 8 min apart
//   fast_up    offset 4.0 -> 4.5 (the change that showed a +2.5 degC jump), 8 min
//   fast_down  offset 4.5 -> 4.0, 8 min
// The offset is set to 4.0 at the start (Sensirion's factory value); the firmware writes
// its own value again at its next begin().

#include <Arduino.h>
#include <M5Unified.h>
#include <SensirionI2cScd4x.h>
#include <Wire.h>
#include "config.h"
#include "hw/Board.h"

namespace {

SensirionI2cScd4x g_scd;

struct Step {
    const char* phase;
    bool fast;
    float offset;
    uint32_t minutes;
};

#ifdef BENCH_OFFSETS
/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
// Follow-up (env scd41_offsets, about 22 min): is the jump after a restart as large as the
// offset? Fast restarts (5 s readings; the decay goes by time, same as Eco) with offsets
// 0, 8 and 0.7 degC, interleaved so a slow room drift does not line up with one offset.
// The first reading after each restart answers it; 3 min shows most of the decay.
constexpr Step kSteps[] = {
    {"fast_warm", true, 0.7f, 4},  {"fast_off0_a", true, 0.0f, 3}, {"fast_off8_a", true, 8.0f, 3},
    {"fast_off07_a", true, 0.7f, 3}, {"fast_off0_b", true, 0.0f, 3}, {"fast_off8_b", true, 8.0f, 3},
    {"fast_off07_b", true, 0.7f, 3},
};
#else
constexpr Step kSteps[] = {
    {"eco_warm", false, 4.0f, 10}, {"eco_r1", false, 4.0f, 10},  {"eco_r2", false, 4.0f, 10},
    {"eco_r3", false, 4.0f, 10},   {"fast_warm", true, 4.0f, 20}, {"fast_r1", true, 4.0f, 8},
    {"fast_r2", true, 4.0f, 8},    {"fast_r3", true, 4.0f, 8},    {"fast_up", true, 4.5f, 8},
    {"fast_down", true, 4.0f, 8},
};
#endif

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
// Stop, set the offset, start the mode; prints the event with the offset read back.
void restart(const Step& s)
{
    g_scd.stopPeriodicMeasurement();   // waits 500 ms
    int16_t e1 = g_scd.setTemperatureOffset(s.offset);
    float back = -1.0f;
    g_scd.getTemperatureOffset(back);
    int16_t e2 = s.fast ? g_scd.startPeriodicMeasurement() : g_scd.startLowPowerPeriodicMeasurement();
    Serial.printf("E,%.1f,%s,restart err %d/%d,%s,%.2f,%.2f\n", millis() / 1000.0, s.phase, e1, e2,
                  s.fast ? "fast" : "eco", s.offset, back);
}

} // namespace

/* Created by Claude Opus 5.5 | Review priority: Medium | Reviewed by: None */
void setup()
{
    kf::board::earlyInit();
    Serial.begin(115200);
    auto cfg = M5.config();
    cfg.serial_baudrate = 0;
    cfg.clear_display = false;
    cfg.output_power = true;   // EXT5V: SCD41
    M5.begin(cfg);
    Wire.begin(kf::kPinPortASda, kf::kPinPortAScl, kf::kPortAI2cHz);
    delay(1000);
    g_scd.begin(Wire, SCD41_I2C_ADDR_62);
    g_scd.stopPeriodicMeasurement();
    uint64_t serial = 0;
    int16_t err = g_scd.getSerialNumber(serial);
    Serial.printf("scd41_settle bench, serial err %d\n", err);
    g_scd.setSensorAltitude(kf::kSensorAltitudeM);
    Serial.println("R,t_s,phase,since_restart_s,mode,offset_set,temp_c,rh,co2");

    for (const Step& s : kSteps) {
        restart(s);
        uint32_t t0 = millis();
        while (millis() - t0 < s.minutes * 60UL * 1000) {
            bool ready = false;
            if (g_scd.getDataReadyStatus(ready) == 0 && ready) {
                uint16_t co2 = 0;
                float t = 0.0f;
                float rh = 0.0f;
                int16_t e = g_scd.readMeasurement(co2, t, rh);
                Serial.printf("R,%.1f,%s,%.1f,%s,%.2f,%.2f,%.2f,%u%s\n", millis() / 1000.0, s.phase,
                              (millis() - t0) / 1000.0, s.fast ? "fast" : "eco", s.offset, t, rh, (unsigned)co2,
                              e ? ",read error" : "");
            }
            delay(1000);
        }
    }
    g_scd.stopPeriodicMeasurement();
    Serial.println("done");
}

void loop() { delay(1000); }
