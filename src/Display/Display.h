#ifndef DISPLAY_H
#define DISPLAY_H
#include <map>
#include <string>
#include <Arduino.h>
#include <DataObjects/WeatherData.h>
#include <DataObjects/GasReading.h>
#include <DataObjects/AlarmTypes.h>

void display_init();
void setWeatherData(const WeatherData& weatherData);

// FR-009/010/011/016a/017: continuous CO/CO2 reading + severity display,
// independent of whether an alarm is currently active. Also drives the
// sensor-fault (FR-010/016a), CO2 warm-up (FR-011), and dual-elevated
// (FR-017) indicators.
void setGasStatus(const GasReading& co, const GasReading& co2);

// FR-003/004/004a: on-screen danger indicator + "which gas triggered" text
// (Acceptance Scenario 1.2), driven from AlarmController's per-gas AlarmState.
// Stays visible through AlarmPhase::SILENCED_PENDING (US3 Acceptance Scenario
// 1: silencing stops the tone but the indicator remains visible).
void setAlarmDisplay(const AlarmState& coState, const AlarmState& co2State);

// Shows SILENCE only while pressing it would do something
// (AlarmController::canSilence()).
void setSilenceButtonVisible(bool visible);

// FR-007/SC-005: touchscreen silence control. Edge-triggered — returns true
// at most once per press, then clears itself. Call once per 1 Hz tick.
bool consumeSilenceRequest();

#endif
