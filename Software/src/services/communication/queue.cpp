#include "queue.h"

std::queue<String> messageQueue = {};

QueueHandle_t streamQueue = nullptr;

void initStreamQueue() {
    if (streamQueue == nullptr) {
        streamQueue =
            xQueueCreate(STREAM_QUEUE_SIZE, sizeof(StreamWaypoint));
    }
}

bool enqueueStreamWaypoint(float position, uint16_t durationMs) {
    if (streamQueue == nullptr) return false;

    StreamWaypoint wp;
    wp.position = constrain(position, 0.0f, 1.0f);
    wp.durationMs = durationMs;
    wp.receivedAt = millis();

    // Non-blocking send (timeout 0 — never blocks the BLE callback)
    BaseType_t result = xQueueSend(streamQueue, &wp, 0);
    if (result != pdTRUE) {
        // Queue full: drop the oldest waypoint and retry
        StreamWaypoint discard;
        xQueueReceive(streamQueue, &discard, 0);
        result = xQueueSend(streamQueue, &wp, 0);
        ESP_LOGW("QUEUE", "Stream queue full, dropped oldest waypoint");
    }
    return result == pdTRUE;
}
