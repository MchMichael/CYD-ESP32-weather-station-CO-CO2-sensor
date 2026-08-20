# Quickstart: Validating the Air Quality Alarm System

## Prerequisites

- Hardware: ESP32 WROOM dev board wired per `research.md` §3–5 — BME280 on I2C (existing pins 32/25), CO2 (MH-Z19-family) on hardware UART (`Serial2`), CO (ZE07-CO) on software-serial **RX only** (GPIO35), speaker/amp on the I2S output used for both tones and MP3 playback, SD card loaded with the notification files listed in `data-model.md` (`AudioNotification`).
- `.env` populated with `WIFI_SSID`, `WIFI_PASS`, `WEATHER_URL`, `WEATER_GEOCODE` (existing mechanism, unchanged — see `load_env.py`).
- PlatformIO CLI installed (`pio`).

## Build & flash

```bash
pio run -e upesy_wroom -t upload
pio device monitor -e upesy_wroom
```

Expected boot log: WiFi connecting on its own task, CO2 "warming up" indicator visible on-screen immediately, gas readings begin updating once per second.

## Native unit tests (AlarmController logic, no hardware)

```bash
pio test -e native
```

Expected: severity classification, hysteresis, CO-priority arbitration, silence-all + independent re-alert timing, and CO-vs-CO2 recovery-notification tests all pass.

## Scenario 1 — Danger alarm + auto-stop (US1, FR-003–FR-005, SC-001)

1. Expose the CO2 sensor to breath/CO2 source (or use a sensor test jig) until the reading exceeds 1500 ppm.
2. **Expect**: loud high-frequency tone starts within 5 seconds, measuring at least 85 dB(A) at 3 meters (SC-001); on-screen danger indicator appears for CO2.
3. Let the reading fall back below 1500 ppm.
4. **Expect**: tone stops automatically, no user action needed.
5. Repeat with the CO sensor above 25 ppm and confirm a tone distinguishable from the CO2 tone, with the display showing CO (not CO2) as the trigger.

## Scenario 2 — Graduated spoken notifications + recovery asymmetry (US2, FR-006/006a/006b)

1. Drive CO2 from Normal → Elevated → Danger, confirming the correct SD MP3 clip plays at each rising transition.
2. Let CO2 fall back to Normal. **Expect**: the distinct "all clear" clip plays.
3. Repeat rising transitions for CO. **Expect**: correct clips play for Elevated/Danger.
4. Let CO fall back to Normal. **Expect**: no spoken notification plays for CO's recovery (silence is correct here).
5. Remove the SD card (or rename a notification file) and re-trigger a transition. **Expect**: the tone alarm (Scenario 1 behavior) still fires; no crash/hang from the missing file.

## Scenario 3 — Simultaneous CO+CO2, priority, and shared silence (US3, FR-004a/007/008)

1. Drive both CO and CO2 to Danger simultaneously.
2. **Expect**: only the CO tone is audible (audio priority); on-screen indicator shows both gases are in Danger, not just CO.
3. Silence via the touchscreen (one action).
4. **Expect**: both alarms go silent immediately; danger indicators remain visible for both.
5. Let CO2 clear below Danger while CO stays at Danger; wait 5 minutes.
6. **Expect**: CO's tone resumes automatically at the 5-minute mark (CO2 does not, since it already cleared).
7. Re-trigger both to Danger, silence, then push CO2's reading higher (still Danger-range) before the 5 minutes elapse.
8. **Expect**: since CO already holds priority and is unaffected by CO2 worsening, CO's re-alert timing is unaffected; if CO clears first, confirm CO2 immediately takes over the speaker per FR-004a hand-off.

## Scenario 4 — Reliability during weather updates (US4, FR-014/015, SC-003)

1. With a gas alarm actively sounding, force a weather update (or wait for the ~15 min cycle) while simulating a slow/unreachable network (e.g., block the weather host at the router).
2. **Expect**: the tone is not interrupted, delayed, or cut short; touchscreen (including silence) stays responsive throughout; sensor readings keep updating on-screen.
3. Trigger a fresh Danger transition while the network is stalled.
4. **Expect**: alarm still starts within 5 seconds (SC-001 holds regardless of network state).

## Scenario 5 — Restart recovery (Edge Cases, FR-016, SC-006)

1. With a gas reading held at Danger, power-cycle the device.
2. **Expect**: on boot, once the CO2 warm-up period (3 minutes, if applicable) elapses and a live reading is available, the alarm re-evaluates and sounds again based on current readings — it must not assume a previously-silenced or previously-safe state.

## Scenario 6 — 24-hour continuous operation (SC-007)

1. Leave the station running for at least 24 continuous hours under normal conditions (no manual intervention), alternating network connectivity on and off for at least one extended period during the run.
2. **Expect**: gas monitoring, display updates, and touchscreen response continue normally throughout, with no restart, freeze, or manual recovery required, regardless of connectivity state during the window.
3. Spot-check at multiple points during the run (not just start/end) that the 1 Hz sensor cadence, alarm responsiveness, and touch responsiveness haven't degraded (e.g., from a slow memory leak in the audio or network tasks).
