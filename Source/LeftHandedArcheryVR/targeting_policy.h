#ifndef LHA_TARGETING_POLICY_H
#define LHA_TARGETING_POLICY_H
#include <stdint.h>
#include <stdbool.h>
/* Native converter returns 4 for non-hand input; scoped call only.
 * Never alter the left or invalid values. */
static inline uint32_t target_secondary_role(uint32_t native, bool enabled) {
    return enabled && native==1 ? 4 : native;
}
/* For scoped primary notification and target-reader call sites only. */
static inline uint32_t target_hud_role(uint32_t native, bool enabled) {
    return enabled && native==0 ? 1 : native;
}
#endif
