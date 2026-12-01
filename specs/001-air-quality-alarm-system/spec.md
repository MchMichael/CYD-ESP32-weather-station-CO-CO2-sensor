# Feature Specification: Air Quality Alarm System

**Feature Branch**: `001-air-quality-alarm-system`

**Created**: 2026-08-15

**Status**: Draft

**Input**: User description: "This is a half way done project. You will have to start from existing code base. I develop a weather station using esp32 CYD 3.5 inch dev kit. This weather station features online update for the weather from the internet and a few sensors. BME280 for temperature, presure and humidity plus ZE07-CO and MH-z1911A for CO and CO2. It will also have speaker for alarms whn the CO or CO2 levels are too high. Alarms for CO2 should be loud and high frequency. Also it should have an mp3 notifications stored in sd card for different CO and CO2 levels. Wifi connection should run on a different core and all the data should be processed in queue."

## Clarifications

### Session 2026-08-20

- Q: How often should the station sample the CO and CO2 sensors? → A: Every 1 second
- Q: When both CO and CO2 alarms are active at once, and the single onboard speaker can only play one tone, which gas's alarm takes audio priority? → A: CO takes audio priority over CO2.
- Q: When silencing an alarm while both CO and CO2 are at Danger level, does silencing apply only to the alarm currently sounding, or to all active alarms at once? → A: Silencing applies to all currently-active alarms at once, regardless of audio priority.
- Q: When a gas reading drops back down to Normal, does the station play a spoken "all clear" notification? → A: No recovery notification for CO; CO2 plays a distinct "all clear" notification when it returns to Normal from Elevated or Danger.
- Q: How long is the CO2 sensor's post-power-on warm-up period, during which readings are suppressed? → A: 3 minutes.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Immediate alarm on dangerous gas levels (Priority: P1)

An occupant of the space where the weather station is placed needs to be alerted immediately, without having to be looking at the device, when carbon monoxide (CO) or carbon dioxide (CO2) reaches a dangerous concentration, so they can ventilate the room or evacuate before the gas affects their health.

**Why this priority**: This is the core safety purpose of the feature. Elevated CO is potentially life-threatening and elevated CO2 impairs alertness and judgment; a missed or delayed alarm defeats the purpose of adding gas sensing at all. Every other capability in this feature exists to support this one.

**Independent Test**: Can be fully tested by driving (or simulating) the CO and CO2 sensor readings up to the danger threshold and confirming a loud, distinctive tone starts playing from the speaker within a few seconds and continues until the condition is addressed.

**Acceptance Scenarios**:

1. **Given** the station is monitoring normally, **When** the CO2 reading crosses into the danger range, **Then** the speaker immediately plays a loud, high-frequency alarm tone and the display shows a visible danger indicator.
2. **Given** the station is monitoring normally, **When** the CO reading crosses into the danger range, **Then** the speaker immediately plays an audible alarm tone distinguishable from the CO2 alarm, and the display shows which gas triggered it.
3. **Given** an alarm tone is sounding, **When** the gas concentration drops back below the danger threshold, **Then** the tone stops automatically.

---

### User Story 2 - Graduated spoken notifications for gas levels (Priority: P2)

An occupant needs to understand *which* gas is elevated and *how severe* the situation is, not just that "something is wrong," so they can take the right action (crack a window vs. leave immediately) without needing to walk over and read the screen.

**Why this priority**: A single alarm tone tells the user something is wrong but not what or how bad. Spoken notifications turn the alarm into actionable information, which is the value the SD-card MP3 library adds on top of the basic tone alarm from User Story 1.

**Independent Test**: Can be fully tested by driving each gas reading through each defined severity level in turn and confirming the correct stored audio notification plays for that gas and level.

**Acceptance Scenarios**:

1. **Given** the station is monitoring normally, **When** a gas reading transitions into a new, more severe level, **Then** the station plays the stored spoken notification associated with that specific gas and severity level.
2. **Given** a gas reading transitions back down to a less severe level, **Then** the station plays a spoken "all clear" notification only when CO2 returns to Normal (CO returning to Normal plays no recovery notification), and no notification repeats for a reading hovering at a boundary.
3. **Given** the SD card is missing or the specific audio file for a level is missing, **When** that level is reached, **Then** the station still raises the appropriate tone alarm (from User Story 1) even though the spoken notification cannot play.

---

### User Story 3 - Silence an active alarm (Priority: P3)

An occupant who has already noticed and is responding to an alarm needs to silence the loud tone from the touchscreen so they can think and act without the noise, while trusting that the alarm will come back if the danger is not actually resolved.

**Why this priority**: Without a way to silence it, a sustained gas event becomes an unusable, disruptive alarm that people are tempted to disable entirely (defeating the safety purpose). This is important but depends on User Story 1 existing first.

**Independent Test**: Can be fully tested by triggering an alarm, silencing it via the touchscreen, and confirming both that the tone stops immediately and that it correctly resumes per the defined re-alert behavior if the dangerous condition persists.

**Acceptance Scenarios**:

1. **Given** an alarm tone is sounding, **When** the user silences it from the touchscreen, **Then** the tone stops immediately while the on-screen danger indicator remains visible.
2. **Given** a silenced alarm and the dangerous condition is still present, **When** 5 minutes have passed since it was silenced, **Then** the tone resumes automatically.
3. **Given** a silenced alarm, **When** the gas level increases to a more severe level than when it was silenced, **Then** the tone resumes immediately regardless of the re-alert timing.

---

### User Story 4 - Alarms stay reliable during weather updates (Priority: P4)

An occupant needs the gas monitoring and alarm to keep working normally at all times, including the moments the station is fetching the latest weather forecast from the internet, so a slow or failed network request never delays a safety alarm or freezes the screen.

**Why this priority**: This protects the reliability of User Stories 1-3. The online weather feature already exists in the codebase and is valuable, but it must never be allowed to interfere with the safety-critical gas monitoring, which is why it is called out as its own testable outcome.

**Independent Test**: Can be fully tested by simulating a slow or unreachable internet connection while a gas alarm condition is active, and confirming the alarm still triggers/continues on time and the touchscreen stays responsive.

**Acceptance Scenarios**:

1. **Given** the station is in the middle of fetching an online weather update, **When** a gas reading crosses into the danger range, **Then** the alarm tone starts within the same time window as when no update is in progress.
2. **Given** the internet connection is slow or unreachable, **When** this happens, **Then** sensor readings, on-screen indicators, and alarm silencing continue to respond normally.
3. **Given** an alarm is already sounding, **When** a scheduled weather update runs, **Then** the alarm tone is not interrupted, delayed, or cut short by the update.

---

### Edge Cases

- What happens when the CO or CO2 sensor is disconnected, faulty, or returns an invalid reading? The station must show a distinct "sensor fault" status rather than silently displaying a stale or zero reading, and must not use a fault reading to falsely trigger or falsely suppress an alarm.
- The CO2 sensor requires a 3-minute warm-up period after power-on before its readings are valid; readings during warm-up must not trigger false alarms, and the display should indicate the sensor is warming up.
- A reading that hovers right at a severity boundary must not rapidly flip the alarm and notifications on and off.
- What happens if both CO and CO2 reach dangerous levels at the same time? The station must make clear to the user that both conditions exist (not just the most recent one). Since both tones share a single speaker, the CO tone takes audio priority (FR-004a) while the CO2 alarm state remains active in the background; silencing (FR-007) clears both at once, but each resumes independently per its own re-alert timer (FR-008).
- What happens if the SD card is missing entirely, unreadable, or a specific level's audio file is missing? The tone alarm (User Story 1) must still function.
- What happens if the device loses power and restarts while a dangerous condition is present? On restart, the station must re-evaluate current live sensor readings and alarm accordingly, rather than assuming a safe state. Until each gas's first valid post-restart reading arrives, the display shows that gas as sensor-fault (FR-016a), not a blank, zero, or stale value.
- What happens to the alarm and notifications if the internet/weather service is completely unreachable for an extended period? Gas monitoring and alarming must be fully independent of internet availability.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: System MUST continuously read CO concentration from the CO sensor and CO2 concentration from the CO2 sensor at a regular interval of 1 second.
- **FR-002**: System MUST classify each CO and CO2 reading into one of three severity levels using the following early-warning thresholds, tuned for at-risk occupants: CO — Normal <9 ppm, Elevated 9-25 ppm, Danger >25 ppm; CO2 — Normal <800 ppm, Elevated 800-1500 ppm, Danger >1500 ppm.
- **FR-003**: System MUST sound a loud, high-frequency audible alarm tone through the speaker whenever CO2 reaches the Danger level.
- **FR-004**: System MUST sound an audible alarm tone through the speaker, distinguishable from the CO2 alarm tone, whenever CO reaches the Danger level.
- **FR-004a**: Because both alarm tones share a single onboard speaker, when CO and CO2 are simultaneously at Danger level, the CO alarm tone MUST take audio priority and be the tone heard; the CO2 alarm state remains active (not cleared) and MUST take over the speaker as soon as the CO alarm is silenced or its condition clears, if CO2 is still at Danger level.
- **FR-005**: System MUST stop an alarm tone automatically once the triggering gas reading drops back below the Danger level.
- **FR-006**: System MUST play a stored spoken audio notification from the SD card that corresponds to the specific gas and severity level whenever a reading transitions into that level (Normal→Elevated, Elevated→Danger, or directly Normal→Danger).
- **FR-006a**: System MUST NOT play a spoken notification when a CO reading transitions back down to Normal; only rising CO transitions are announced.
- **FR-006b**: System MUST play a distinct spoken "all clear" notification when a CO2 reading transitions back down to Normal from Elevated or Danger. For CO2 this downward transition happens only below 500 ppm (end of ventilation), not when the reading merely drops under 800 ppm.
- **FR-007**: System MUST allow the user to silence active alarm tones via the touchscreen. A single silence action MUST silence all currently-active alarms at once (both CO and CO2, if both are active), regardless of which one currently has audio priority.
- **FR-008**: System MUST automatically resume each silenced alarm tone 5 minutes after it was silenced if that gas's reading is still at the Danger level at that time, and MUST resume that gas's alarm immediately, without waiting for the delay, if its reading worsens beyond the level it was at when silenced. Each gas's silence and re-alert timer is tracked independently, even though a single silence action clears both at once.
- **FR-009**: System MUST continuously display the current CO and CO2 readings and their severity level on-screen.
- **FR-010**: System MUST visually distinguish, on-screen, a sensor fault/invalid-reading condition from a normal reading of any severity.
- **FR-011**: System MUST suppress alarm and notification evaluation for the CO2 sensor during its post-power-on warm-up period of 3 minutes, while indicating on-screen that the sensor is warming up.
- **FR-012**: System MUST apply hysteresis (a buffer between rising and falling thresholds) so that a reading fluctuating near a severity boundary does not repeatedly re-trigger the alarm tone or spoken notification.
- **FR-013**: System MUST fall back to the tone alarm alone, without failing or blocking, when the SD card is unavailable or the specific spoken notification file for a level is missing.
- **FR-014**: System MUST continue reading gas sensors, updating the display, evaluating severity levels, and sounding/resuming alarms without being delayed, blocked, or interrupted by an in-progress or stalled online weather update.
- **FR-015**: System MUST keep the touchscreen (including the alarm-silence control) responsive at all times, independent of the state or speed of the internet connection.
- **FR-016**: System MUST re-evaluate current live sensor readings after any restart or power loss and alarm accordingly, without assuming a previously-silenced or previously-safe state carried over.
- **FR-016a**: System MUST display the same sensor-fault/invalid-reading indicator defined in FR-010 for a gas from boot until that gas's first valid post-restart reading is obtained, rather than showing a blank, zero, or stale value during that window.
- **FR-017**: System MUST indicate on-screen when both CO and CO2 are simultaneously at an elevated or danger level, so neither condition is hidden by the other.

### Key Entities

- **Gas Reading**: A single measurement of CO or CO2 concentration, including which gas it is, its value, when it was taken, and its current severity level (including a fault/invalid state).
- **Severity Level**: A named tier (e.g., Normal, Elevated, Danger) defined per gas, with the concentration boundaries that place a reading into it and the tone/notification behavior associated with entering it.
- **Alarm State**: The current status of the audible tone alarm for each gas — inactive, sounding, or silenced-and-pending re-alert — plus when it started and whether the user has silenced it. Tracked independently per gas; when both are active, CO holds audio priority for the shared speaker while CO2's state continues in the background, and a single silence action updates both gases' states at once.
- **Audio Notification**: A stored spoken audio file on the SD card, associated with one specific gas and severity level, played when a reading transitions into that level. CO2 additionally has a dedicated "all clear" notification played on transition back down to Normal; CO has no recovery notification.
- **Indoor Environment Reading**: The existing temperature, pressure, and humidity data already captured for the space (unchanged by this feature, but sharing the same display and sensor-loop timing).
- **Outdoor Weather Data**: The existing forecast data fetched from the internet (unchanged by this feature, except that its fetching must never block gas monitoring).

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: When CO or CO2 reaches a dangerous level, an audible alarm begins within 5 seconds, at a volume of at least 85 dB(A) measured 3 meters from the speaker (comparable to a UL-listed CO/smoke alarm) — clearly audible from an adjacent room.
- **SC-002**: A person in the room can correctly identify, from the audio alone, which gas triggered the alert and how severe it is, without looking at the screen.
- **SC-003**: Gas monitoring and alarm response are never delayed by more than 1 second as a result of a concurrent or stalled internet weather update, in all tested update cycles.
- **SC-004**: A reading held steady within 5% of a severity boundary does not cause more than one alarm/notification re-trigger per minute.
- **SC-005**: A user can silence an active alarm in two touchscreen actions or fewer.
- **SC-006**: The station correctly resumes gas monitoring and alarming after a power interruption, reflecting the live sensor state, on every tested restart.
- **SC-007**: The station continues normal gas monitoring, display updates, and touchscreen response through at least 24 hours of continuous operation with no manual intervention required, regardless of internet connectivity.

## Assumptions

- The weather station is stationary in the space it monitors; it is not designed to meet portable/vehicle carbon monoxide detector standards.
- The SD card is provisioned in advance with the required spoken audio notification files, in a known set covering each gas and severity level; how those files are created or loaded onto the card is out of scope for this feature.
- The existing outdoor weather retrieval and indoor temperature/pressure/humidity display already implemented in the project are not changed in behavior by this feature, beyond no longer being able to block gas monitoring or the touchscreen.
- The device runs on continuous power (mains/USB); battery backup and behavior during a power outage beyond restart recovery are out of scope.
- A single set of severity thresholds applies to the whole station; per-user or per-room customization of thresholds is out of scope for this feature.
- Alarm tones and spoken notifications both play through the station's single onboard speaker; remote/mobile notification (e.g., push alerts to a phone) is out of scope.
- The CO2 sensor (MH-Z19-family) requires a 3-minute warm-up period after power-on before its readings are considered valid.
- Severity thresholds (FR-002) and the 5-minute alarm re-alert delay (FR-008) were chosen as early-warning, safety-conservative defaults appropriate for occupants who may include children, elderly, or people with pre-existing conditions; they are configuration values, not hard-coded assumptions, so they can be tuned later without re-scoping the feature.
- The SC-001 volume target (85 dB(A) at 3 meters) is modeled on UL-listed CO/smoke alarm audibility requirements; it constrains speaker/amplifier hardware selection rather than being a software-tunable value.
