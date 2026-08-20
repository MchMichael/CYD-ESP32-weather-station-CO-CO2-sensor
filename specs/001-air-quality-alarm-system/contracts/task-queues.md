# Contract: Inter-Task Queues

This firmware has no external API/network-facing interface of its own; the meaningful "contract" boundary is between the three FreeRTOS tasks introduced/kept by this feature. All queues are created in `main.cpp` `setup()` before the tasks start, and handles are exposed via `src/DataObjects/Queues.h` (`extern QueueHandle_t ...`) so each module includes only the queue(s) it needs.

```
                 ┌──────────────────┐
                 │   NetworkTask     │  core 0
                 │ (WiFi + weather)  │
                 └─────────┬─────────┘
                           │ weatherQueue (mailbox, len 1, overwrite)
                           ▼
┌───────────────────────────────────────────┐        audioCommandQueue (len 8)      ┌──────────────┐
│              MainTask (core 1)             │ ─────────────────────────────────▶   │  AudioTask    │  core 0
│  loop(): 1 Hz gas+env sample → classify →  │                                       │ (tone + MP3   │
│  AlarmController state machine → LVGL/UI   │                                       │  playback)    │
│  touch handling incl. silence button       │                                       └──────────────┘
└───────────────────────────────────────────┘
```

## `weatherQueue`

- **Direction**: `NetworkTask` → `MainTask`
- **Type**: `QueueHandle_t`, length 1, element type `WeatherData` (existing struct, unchanged)
- **Semantics**: Mailbox — `NetworkTask` calls `xQueueOverwrite()` after each successful fetch (existing ~15 min cadence, unchanged); `MainTask` calls `xQueuePeek()` (non-blocking, 0 timeout) once per 1 Hz tick and applies whatever is currently there to the outdoor-weather display fields. Never blocks `MainTask` even if `NetworkTask` is mid-fetch or the network is down — `MainTask` just keeps rendering the last known value.
- **Failure mode**: If `NetworkTask` has never successfully populated the queue (e.g., no WiFi yet), `xQueuePeek` returns `pdFALSE` and `MainTask` leaves outdoor fields at their existing values — no blocking, no crash.

## `audioCommandQueue`

- **Direction**: `MainTask` (specifically `AlarmController`) → `AudioTask`
- **Type**: `QueueHandle_t`, length 8, element type `AudioCommand` (see `data-model.md`)
- **Semantics**: `AlarmController` is the sole owner of alarm decision logic and sends fire-and-forget commands; `AudioTask` has no alarm business logic of its own, it just executes the most recent relevant command:
  - `PLAY_TONE(gas)` — start (or switch to) that gas's distinct tone. Only ever issued for the gas currently holding audio priority (FR-004a: CO wins if both are `SOUNDING`).
  - `STOP_TONE` — stop whatever tone is currently playing (FR-005, or FR-004a hand-off when the priority gas clears/silences and no other gas needs the speaker).
  - `PLAY_NOTIFICATION(gas, level)` — play the SD MP3 clip for that transition (FR-006/006a/006b); if a tone is currently sounding, `AudioTask` queues the notification to play immediately after the tone segment yields (implementation detail; tone resumes after, since notifications don't clear the underlying alarm) — see Complexity/Task notes for exact arbitration if tone and notification collide.
  - `SILENCE_ALL` — stop whatever is currently sounding; `AlarmController` has already updated both `AlarmState`s before sending this (FR-007).
- **Failure mode**: If the queue is full (`AudioTask` wedged), `AlarmController` uses a short non-blocking `xQueueSend` timeout and logs rather than blocking `MainTask`'s 1 Hz cadence — SC-003/FR-014 must hold even in this degraded case.

## Ownership rules (so the contract stays enforceable)

1. `AlarmState` (per gas) is owned only by `AlarmController`, which runs synchronously inside `MainTask`. `AudioTask` never reads or writes `AlarmState` — it only receives `AudioCommand`s.
2. `AudioTask` never blocks longer than the duration of the audio it's actually playing; it must remain responsive to a `SILENCE_ALL`/`STOP_TONE` command arriving mid-playback (i.e., poll the queue between I2S buffer writes rather than a single blocking play-to-completion call).
3. Neither `NetworkTask` nor `AudioTask` ever touches LVGL objects directly (LVGL is not thread-safe) — only `MainTask` updates the UI, using data it already owns or has peeked from `weatherQueue`.
