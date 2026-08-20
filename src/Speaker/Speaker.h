#ifndef SPEAKER_H
#define SPEAKER_H

// AudioTask (research.md §2): a "dumb player" pinned to core 0 that owns no
// alarm business logic, just consumes AudioCommands from audioCommandQueue
// and drives the single shared I2S speaker output (tone synthesis + SD MP3
// playback — mutually exclusive per FR-004a). Created via
// xTaskCreatePinnedToCore(audioTaskFunction, ..., 0) in main.cpp (T006).
void audioTaskFunction(void* pvParameters);

#endif
