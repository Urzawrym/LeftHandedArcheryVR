#ifndef LHA_SW_POLICY_H
#define LHA_SW_POLICY_H
#include <stdint.h>
#include <stdbool.h>
typedef struct { uint32_t main_rva, secondary_rva; const char *name; } SwPair;
typedef struct { uint32_t rva; uint8_t pair,side,len,disp; uint8_t signature[8]; } SwSite;
/* SpellWheelVR's role cache can lag the engine's mode across weapon
 * switches. Its own physical-controller -> logical-role assignment,
 * not the equipped weapon, determines which preference pair to read. */
static inline bool sw_should_swap(bool session_enabled, int native_sw_left) {
    return session_enabled && native_sw_left==1;
}
static inline uint64_t sw_effective_pair(uint32_t main, uint32_t secondary, bool swap) {
    return swap ? ((uint64_t)main<<32)|secondary : ((uint64_t)secondary<<32)|main;
}
#endif
