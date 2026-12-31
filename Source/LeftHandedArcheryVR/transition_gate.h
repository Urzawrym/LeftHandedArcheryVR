#ifndef LHA_TRANSITION_GATE_H
#define LHA_TRANSITION_GATE_H
#include <stdbool.h>
#include <stdint.h>

/* Experimental fast timing with a proven fallback for invalid INI values. */
enum { DefaultSwitchDelayMs=25, MinSwitchDelayMs=10, MaxSwitchDelayMs=30000,
       SafeSwitchDelayMs=50, DefaultPollIntervalMs=10, MinPollIntervalMs=5,
       MaxPollIntervalMs=1000, SafePollIntervalMs=25 };
static inline uint32_t validated_switch_delay(uint32_t value) {
    return value>=MinSwitchDelayMs && value<=MaxSwitchDelayMs ? value : SafeSwitchDelayMs;
}
static inline uint32_t validated_poll_interval(uint32_t value) {
    return value>=MinPollIntervalMs && value<=MaxPollIntervalMs ? value : SafePollIntervalMs;
}
static inline bool transition_allowed(bool requirePause,bool paused,bool armed,
                                       uint64_t stableMs,uint64_t pauseStateMs,
                                       uint32_t delayMs) {
    if(stableMs<delayMs) return false;
    if(requirePause) return paused && armed && pauseStateMs>=500;
    return !paused && pauseStateMs>=delayMs;
}
#endif
