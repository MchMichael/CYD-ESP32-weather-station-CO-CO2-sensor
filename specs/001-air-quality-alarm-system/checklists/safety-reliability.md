# Safety & Reliability Requirements Checklist: Air Quality Alarm System

**Purpose**: Author self-review of requirement quality (completeness, clarity, consistency, measurability, coverage) for the alarm/safety decision logic, sensor-fault/edge-case handling, and non-blocking/reliability requirements, before proceeding to `/speckit-tasks`.
**Created**: 2026-08-20
**Feature**: [spec.md](../spec.md)

**Note**: This checklist tests whether the *requirements* in spec.md/plan.md are complete, unambiguous, and consistent — it is not a test plan for the implementation.

## Requirement Completeness

- [x] CHK001 Are requirements defined for what happens if the CO and CO2 samples don't both succeed within the same 1-second tick (e.g., one sensor read fails while the other succeeds)? [Gap, Spec §FR-001]
- [x] CHK002 Is the hysteresis buffer specified as a concrete value (percentage or ppm), or only qualitatively as "a buffer between rising and falling thresholds"? [Gap, Spec §FR-012]
- [x] CHK003 Are requirements defined for how the "both gases active" on-screen indicator (FR-017) updates or clears as each gas's severity changes independently of the other? [Gap, Spec §FR-017]
- [x] CHK004 Are requirements defined for what the display shows in the window between a restart and the first live sensor reading becoming available (FR-016)? [Gap, Spec §FR-016]
- [ ] CHK005 Is a maximum acceptable weather-update fetch duration specified, so "in-progress or stalled" (FR-014) has a concrete boundary rather than being open-ended? [Gap, Spec §FR-014, SC-003]

## Requirement Clarity

- [x] CHK006 Is FR-001's "at a regular interval of 1 second" clear about whether CO and CO2 are sampled simultaneously or sequentially within that second? [Clarity, Spec §FR-001]
- [x] CHK007 Is FR-004a's "take over the speaker as soon as the CO alarm is silenced or its condition clears" clear about the maximum allowed hand-off latency, or is "as soon as" left to interpretation? [Clarity, Spec §FR-004a]
- [ ] CHK008 Does FR-014's "delayed, blocked, or interrupted" read as the same tolerance as SC-003's explicit 1-second bound, or could a reader treat them as two different, unreconciled thresholds? [Clarity, Spec §FR-014, SC-003]
- [x] CHK009 Is FR-016's "re-evaluate current live sensor readings after any restart" clear about how quickly after boot re-evaluation must occur, relative to CO2's 3-minute warm-up (FR-011)? [Clarity, Spec §FR-016, FR-011]
- [x] CHK010 Is the "sensor fault" status (FR-010) specified distinctly enough from the "warming up" status (FR-011) that the two can't be visually conflated? [Ambiguity, Spec §FR-010, FR-011]

## Requirement Consistency

- [x] CHK011 Do FR-004a's audio-priority hand-off rule and FR-008's independently-tracked re-alert timers agree on what happens if CO2's re-alert timer elapses while CO still holds audio priority? [Consistency, Spec §FR-004a, FR-008]
- [ ] CHK012 Are the restart-recovery requirement (FR-016) and the warm-up suppression requirement (FR-011) consistent about CO2 alarm behavior during the first 3 minutes after a restart? [Consistency, Spec §FR-011, FR-016]
- [ ] CHK013 Does the Edge Cases entry for simultaneous CO+CO2 match FR-004a/FR-007/FR-008 exactly, or does it imply any behavior not captured in those functional requirements? [Consistency, Spec §Edge Cases, FR-004a, FR-007, FR-008]

## Acceptance Criteria Quality

- [x] CHK014 Can SC-001's "clearly audible from an adjacent room" be objectively verified, or does it need a quantified sound-pressure-level/distance criterion? [Measurability, Spec §SC-001]
- [ ] CHK015 Can SC-003's "never delayed by more than 1 second... in all tested update cycles" be verified without a defined set of what constitutes a "tested update cycle"? [Measurability, Spec §SC-003]
- [ ] CHK016 Is there a measurable acceptance criterion for the FR-004a audio hand-off latency (CO clearing → CO2 taking the speaker), or only the qualitative "as soon as"? [Gap, Measurability, Spec §FR-004a]
- [ ] CHK017 Does SC-006's "every tested restart" define how many/which restart conditions constitute sufficient coverage? [Measurability, Spec §SC-006]

## Scenario Coverage

- [ ] CHK018 Are requirements defined for a sensor fault occurring *while* that gas's alarm is already sounding, not only a fault starting from a normal reading? [Coverage, Gap, Spec §FR-010]
- [ ] CHK019 Are requirements defined for the CO2 warm-up period beginning (post-restart) while CO is already at Danger level? [Coverage, Gap, Spec §FR-011]
- [ ] CHK020 Are requirements defined for a weather update stalling longer than the CO2 warm-up period or longer than a full 5-minute silence window, to confirm no cumulative timer drift? [Coverage, Gap, Spec §FR-008, FR-011, FR-014]
- [ ] CHK021 Are requirements defined for touchscreen unresponsiveness caused by something other than network state (distinguishing that failure mode from FR-015's network-independence guarantee)? [Coverage, Gap, Spec §FR-015]

## Edge Case Coverage

- [ ] CHK022 Is behavior specified for a restart occurring *during* an active silence-pending window (interaction between FR-016 and FR-008)? [Edge Case, Gap, Spec §FR-016, FR-008]
- [ ] CHK023 Is it specified whether a sensor fault (FR-010) on the gas currently holding audio priority (FR-004a) triggers an immediate hand-off to the other gas or leaves the speaker silent? [Edge Case, Gap, Spec §FR-004a, FR-010]
- [ ] CHK024 Is there any tie-breaking nuance specified for CO and CO2 crossing into Danger on the exact same sample tick, beyond "CO takes priority"? [Edge Case, Spec §FR-004a]

## Non-Functional Requirements

- [ ] CHK025 Do the 1 Hz sampling interval (FR-001), the ≤5s alarm-start bound (SC-001), and the ≤1s network-impact bound (SC-003) together specify a clear worst-case end-to-end latency budget, or is one left to be inferred? [Completeness, Spec §FR-001, SC-001, SC-003]
- [ ] CHK026 Is tolerable sensor-loop jitter/timing variance specified for the non-blocking requirements (FR-014/FR-015), or only the qualitative "not delayed/blocked"? [Gap, Spec §FR-014, FR-015]
- [ ] CHK027 Is a requirement defined for the gas-monitoring loop itself stalling or crashing (a software fault), distinct from sensor hardware faults (FR-010) and network stalls (FR-014)? [Gap, Coverage]

## Dependencies & Assumptions

- [ ] CHK028 Is the "device runs on continuous power" assumption reconciled with FR-016's restart-recovery requirement — is a restart assumed to always be brief, or could it be an extended outage? [Assumption, Spec §Assumptions, FR-016]
- [ ] CHK029 Is there a requirement covering a single shared failure (e.g., a power-rail fault) invalidating both gas sensors at once, or is independent sensor reliability an unstated assumption? [Assumption, Gap]

## Notes

- Focus areas: alarm/safety logic, sensor fault & edge-case coverage, non-blocking/reliability requirements (audio/notification-content requirements were explicitly out of scope for this pass — see `checklists/requirements.md` for general spec quality).
- Depth: standard pre-`/speckit-tasks` gate (~20-30 items).
- Audience/timing: author self-review before generating tasks.
- Check items off as resolved (either by editing spec.md, or by confirming the gap is an intentional, acceptable omission).
