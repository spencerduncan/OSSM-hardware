#ifndef OSSM_COMMUNICATION_QUEUE_H
#define OSSM_COMMUNICATION_QUEUE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <queue>

// A streaming waypoint: target position + time to arrive
struct StreamWaypoint {
    float position;        // 0.0 - 1.0 (normalized, high precision)
    uint16_t durationMs;   // time to reach this position (from when it was sent)
    uint32_t receivedAt;   // millis() when enqueued — for deadline calculation
};

// Capacity of the streaming command queue
static constexpr size_t STREAM_QUEUE_SIZE = 12;

// FreeRTOS queue for streaming waypoints (thread-safe between BLE and motor tasks)
extern QueueHandle_t streamQueue;

// Initialize the streaming queue. Call once at startup before BLE starts.
void initStreamQueue();

// Enqueue a waypoint from a BLE callback (never blocks).
// If the queue is full, drops the oldest entry to make room.
bool enqueueStreamWaypoint(float position, uint16_t durationMs);

// Legacy text command queue (unchanged)
extern std::queue<String> messageQueue;

#endif  // OSSM_COMMUNICATION_QUEUE_H
