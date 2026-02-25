#include "simple_penetration.h"

#include <queue>

#include "constants/Config.h"
#include "ossm/state/calibration.h"
#include "ossm/state/session.h"
#include "ossm/state/settings.h"
#include "ossm/state/state.h"
#include "services/communication/nimble.h"
#include "services/communication/queue.h"
#include "services/stepper.h"
#include "services/tasks.h"

namespace sml = boost::sml;
using namespace sml;

namespace simple_penetration {

static void startSimplePenetrationTask(void *pvParameters) {
    int fullStrokeCount = 0;
    static int32_t targetPosition = 0;

    auto isInCorrectState = []() {
        // Add any states that you want to support here.
        return stateMachine->is("simplePenetration"_s) ||
               stateMachine->is("simplePenetration.idle"_s);
    };

    double lastSpeed = 0;

    bool stopped = false;

    while (isInCorrectState()) {
        auto speed =
            (1_mm) * Config::Driver::maxSpeedMmPerSecond * settings.speed / 100.0;
        auto acceleration = (1_mm) * Config::Driver::maxSpeedMmPerSecond *
                            settings.speed * settings.speed /
                            Config::Advanced::accelerationScaling;

        bool isSpeedZero =
            settings.speedKnob < Config::Advanced::commandDeadZonePercentage;
        bool isSpeedChanged =
            !isSpeedZero && abs(speed - lastSpeed) >
                                5 * Config::Advanced::commandDeadZonePercentage;
        bool isAtTarget =
            abs(targetPosition - stepper->getCurrentPosition()) == 0;

        // If the speed is zero, then stop the stepper and wait for the next
        if (isSpeedZero) {
            stepper->stopMove();
            stopped = true;
            vTaskDelay(100);
            continue;
        } else if (stopped) {
            stepper->moveTo(targetPosition, false);
            stopped = false;
        }

        // If the speed is greater than the dead-zone, and the speed has changed
        // by more than the dead-zone, then update the stepper.
        // This must be done in the same task that the stepper is running in.
        if (isSpeedChanged) {
            lastSpeed = speed;
            stepper->setAcceleration(acceleration);
            stepper->setSpeedInHz(speed);
        }

        // If the stepper is not at the target, then wait for the next loop
        if (!isAtTarget) {
            vTaskDelay(1);
            // more than zero
            continue;
        }

        bool nextDirection = !calibration.isForward;
        calibration.isForward = nextDirection;

        if (calibration.isForward) {
            targetPosition = -abs(((float)settings.stroke / 100.0) *
                                  calibration.measuredStrokeSteps);
        } else {
            targetPosition = 0;
        }

        ESP_LOGV("SimplePenetration", "target: %f,\tspeed: %f,\tacc: %f",
                 targetPosition, speed, acceleration);

        stepper->moveTo(targetPosition, false);

        if (settings.speed > Config::Advanced::commandDeadZonePercentage &&
            settings.stroke >
                (long)Config::Advanced::commandDeadZonePercentage) {
            fullStrokeCount++;
            session.strokeCount = floor(fullStrokeCount / 2);

            // This calculation assumes that at the end of every stroke you have
            // a whole positive distance, equal to maximum target position.
            session.distanceMeters +=
                (((float)settings.stroke / 100.0) *
                 calibration.measuredStrokeSteps / (1_mm)) /
                1000.0;
        }

        vTaskDelay(1);
    }

    vTaskDelete(nullptr);
}

void startSimplePenetration() {
    int stackSize = 10 * configMINIMAL_STACK_SIZE;

    xTaskCreatePinnedToCore(startSimplePenetrationTask,
                            "startSimplePenetrationTask", stackSize, nullptr,
                            configMAX_PRIORITIES - 1,
                            &Tasks::runSimplePenetrationTaskH,
                            Tasks::operationTaskCore);
}

// Streaming state machine for gap handling
enum class StreamState {
    WAITING,      // No waypoints received yet; motor idle at home
    RUNNING,      // Actively interpolating between waypoints
    GAP_DECEL,    // Gap detected; decelerating to stop
    GAP_STOPPED   // Fully stopped, waiting for new waypoints
};

// Streaming timing constants
static constexpr uint32_t STREAM_TICK_MS = 5;          // 200Hz interpolation
static constexpr uint32_t STREAM_GAP_TIMEOUT_MS = 500;  // Time before gap decel
static constexpr uint32_t STREAM_DECEL_TIME_MS = 300;   // Deceleration duration
static constexpr uint32_t STREAM_STALE_MS = 2000;       // Discard waypoints older than this

// Calculate stepper speed using trapezoidal-profile-aware math.
// Adapts the speed multiplier based on whether the move is short
// (triangle profile) or long (mostly constant velocity).
static void updateStepperSpeed(float distSteps, float timeSeconds,
                               float maxSpeed, float maxAccel) {
    if (timeSeconds < 0.01f || distSteps < 1.0f) {
        stepper->setSpeedInHz(static_cast<uint32_t>(maxSpeed));
        stepper->applySpeedAcceleration();
        return;
    }

    float avgSpeed = distSteps / timeSeconds;

    // Time the motor spends accelerating to avgSpeed
    float accelTime = avgSpeed / maxAccel;

    // Fraction of total time spent in accel + decel phases
    float accelFraction = (2.0f * accelTime) / timeSeconds;

    float multiplier;
    if (accelFraction < 0.1f) {
        // Nearly all constant velocity — minimal correction needed
        multiplier = 1.05f;
    } else if (accelFraction < 0.5f) {
        // Trapezoidal profile — scale with accel fraction
        multiplier = 1.0f + accelFraction;
    } else {
        // Triangle profile — never reaches cruise speed
        multiplier = 2.0f;
    }

    float requiredSpeed = constrain(avgSpeed * multiplier, 100.0f, maxSpeed);
    stepper->setSpeedInHz(static_cast<uint32_t>(requiredSpeed));
    stepper->applySpeedAcceleration();
}

static void startStreamingTask(void *pvParameters) {
    auto isInCorrectState = []() {
        return stateMachine->is("streaming"_s) ||
               stateMachine->is("streaming.preflight"_s) ||
               stateMachine->is("streaming.idle"_s);
    };

    // Reset to home position
    stepper->moveTo(0, true);
    vTaskDelay(pdMS_TO_TICKS(1000));

    // Physical limits (in steps)
    const float maxSpeed =
        Config::Driver::maxSpeedMmPerSecond * (1_mm);
    const float maxAccel =
        Config::Driver::maxAcceleration * (1_mm);
    const float strokeSteps = calibration.measuredStrokeSteps;

    stepper->setSpeedInHz(static_cast<uint32_t>(maxSpeed));
    stepper->setAcceleration(static_cast<uint32_t>(maxAccel));

    // Segment state: current motion segment being interpolated
    float segmentStartPos = 0.0f;   // Normalized 0.0-1.0
    float segmentEndPos = 0.0f;     // Normalized 0.0-1.0
    uint32_t segmentStartTime = 0;  // millis() when segment started
    uint32_t segmentDeadline = 0;   // millis() when segment should finish
    bool hasActiveSegment = false;

    // Current interpolated position (normalized 0.0-1.0)
    float currentPos = 0.0f;

    // Gap handling state
    StreamState state = StreamState::WAITING;
    uint32_t lastWaypointTime = millis();
    uint32_t gapStartTime = 0;

    while (isInCorrectState()) {
        uint32_t now = millis();

        // ---- Try to start a new segment if we don't have one ----
        if (!hasActiveSegment && streamQueue != nullptr) {
            StreamWaypoint wp;
            while (xQueueReceive(streamQueue, &wp, 0) == pdTRUE) {
                lastWaypointTime = now;

                // Discard stale waypoints (network backlog)
                if ((now - wp.receivedAt) > STREAM_STALE_MS) {
                    ESP_LOGW("Streaming", "Discarded stale waypoint (age=%lums)",
                             now - wp.receivedAt);
                    continue;
                }

                // Found a valid waypoint — create a new segment
                segmentStartPos = currentPos;
                segmentEndPos = wp.position;
                segmentStartTime = now;

                // Deadline = when it was received + its duration.
                // This accounts for time already spent in the queue.
                uint32_t deadline = wp.receivedAt + wp.durationMs;
                // Ensure at least 10ms of travel time remaining
                if (deadline <= now + 10) {
                    deadline = now + 10;
                }
                segmentDeadline = deadline;
                hasActiveSegment = true;

                // Calculate and set speed for this segment
                float distSteps =
                    fabsf(segmentEndPos - segmentStartPos) * strokeSteps;
                float timeS = (segmentDeadline - segmentStartTime) / 1000.0f;
                updateStepperSpeed(distSteps, timeS, maxSpeed, maxAccel);

                // Transition to RUNNING if we were in a gap state
                if (state != StreamState::RUNNING) {
                    state = StreamState::RUNNING;
                    ESP_LOGI("Streaming", "Motion started/resumed");
                }

                break;  // Got a segment, stop draining
            }
        }

        // ---- State machine ----
        switch (state) {
            case StreamState::WAITING:
                // Idle at home, waiting for first waypoint
                vTaskDelay(pdMS_TO_TICKS(STREAM_TICK_MS));
                continue;

            case StreamState::RUNNING: {
                if (hasActiveSegment) {
                    // Interpolate within the current segment
                    uint32_t segmentDuration =
                        segmentDeadline - segmentStartTime;
                    uint32_t elapsed = now - segmentStartTime;
                    float progress = (segmentDuration > 0)
                        ? constrain(static_cast<float>(elapsed) /
                                    static_cast<float>(segmentDuration),
                                    0.0f, 1.0f)
                        : 1.0f;

                    // Linear interpolation between start and end
                    currentPos = segmentStartPos +
                                 (segmentEndPos - segmentStartPos) * progress;

                    // Convert normalized position to stepper steps
                    // 0.0 = retracted (home), 1.0 = fully extended (negative)
                    int32_t stepperTarget =
                        -static_cast<int32_t>(currentPos * strokeSteps);
                    stepper->moveTo(stepperTarget, false);

                    // Segment complete?
                    if (progress >= 1.0f) {
                        currentPos = segmentEndPos;
                        hasActiveSegment = false;
                        // Don't delay — immediately try to pop next segment
                        continue;
                    }
                } else {
                    // No active segment and no new waypoints available
                    uint32_t timeSinceData = now - lastWaypointTime;
                    if (timeSinceData > STREAM_GAP_TIMEOUT_MS) {
                        state = StreamState::GAP_DECEL;
                        gapStartTime = now;
                        ESP_LOGW("Streaming",
                                 "Gap detected (%lums since last data), "
                                 "decelerating",
                                 timeSinceData);
                        continue;
                    }
                    // Brief gap — hold current position, wait for more data
                }
                break;
            }

            case StreamState::GAP_DECEL: {
                uint32_t elapsed = now - gapStartTime;

                // Check if new data arrived during deceleration
                if (hasActiveSegment) {
                    // New segment was loaded at top of loop
                    state = StreamState::RUNNING;
                    ESP_LOGI("Streaming", "Data resumed during deceleration");
                    continue;
                }

                if (elapsed >= STREAM_DECEL_TIME_MS) {
                    stepper->stopMove();
                    state = StreamState::GAP_STOPPED;
                    ESP_LOGI("Streaming", "Gap deceleration complete, stopped");
                } else {
                    // Ramp speed down linearly over the decel period
                    float decelProgress =
                        static_cast<float>(elapsed) / STREAM_DECEL_TIME_MS;
                    float speed = maxSpeed * (1.0f - decelProgress);
                    speed = fmaxf(speed, 10.0f);
                    stepper->setSpeedInHz(static_cast<uint32_t>(speed));
                    stepper->applySpeedAcceleration();
                }
                break;
            }

            case StreamState::GAP_STOPPED:
                // Fully stopped — waiting for new waypoints
                if (hasActiveSegment) {
                    state = StreamState::RUNNING;
                    ESP_LOGI("Streaming",
                             "Data resumed after gap, restarting motion");
                    continue;
                }
                break;
        }

        vTaskDelay(pdMS_TO_TICKS(STREAM_TICK_MS));
    }

    // Clean stop when exiting streaming mode
    stepper->stopMove();

    // Flush stale waypoints so they don't affect the next streaming session
    if (streamQueue != nullptr) {
        xQueueReset(streamQueue);
    }

    vTaskDelete(nullptr);
}

void startStreaming() {
    int stackSize = 10 * configMINIMAL_STACK_SIZE;

    xTaskCreatePinnedToCore(startStreamingTask, "startStreamingTask", stackSize,
                            nullptr, configMAX_PRIORITIES - 1, nullptr,
                            Tasks::operationTaskCore);
}

}  // namespace simple_penetration
