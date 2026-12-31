#ifndef LHA_ACTIVATION_POLICY_H
#define LHA_ACTIVATION_POLICY_H
#include <stdbool.h>
/* Never introduce a rejection. Only the caller's fully validated
 * mapped-bow-A exception can suppress the hand-role comparison. */
static inline bool activation_reject(bool native_reject, bool eligible) {
    return native_reject && !eligible;
}
#endif
