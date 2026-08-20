#ifndef QUEUES_H
#define QUEUES_H

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// See contracts/task-queues.md for the full contract (direction, semantics,
// failure modes) for each of these.

// NetworkTask (core 0) -> MainTask (core 1). Mailbox: length 1, overwritten
// on every successful weather fetch, peeked non-blockingly once per 1 Hz tick.
extern QueueHandle_t weatherQueue;

// MainTask/AlarmController (core 1) -> AudioTask (core 0). Length 8.
extern QueueHandle_t audioCommandQueue;

#endif
