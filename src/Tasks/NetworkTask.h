#ifndef NETWORK_TASK_H
#define NETWORK_TASK_H

// Wraps connectWiFi() + the weather fetch cycle, pinned to core 0 so it can
// never block the core-1 sensor/alarm/UI loop (FR-014, FR-015; research.md
// §1). Publishes results into weatherQueue via xQueueOverwrite(); never
// touches LVGL or AlarmController directly. Created via
// xTaskCreatePinnedToCore(networkTaskFunction, ..., 0) in main.cpp (T006).
void networkTaskFunction(void* pvParameters);

#endif
