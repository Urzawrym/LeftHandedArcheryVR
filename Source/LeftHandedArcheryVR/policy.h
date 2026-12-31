#ifndef LHA_POLICY_H
#define LHA_POLICY_H
#include <stdbool.h>
/* Explicit right-handed baseline. Ownership is derived from the desired
 * equipment state, not from whether a native switch was needed.
 * Commit proposed state only after successful verification. */
typedef struct { bool seen, bow, owns; } Policy;
typedef enum { NoChange, SetLeft, RestoreRight } Decision;
static inline Decision decide(Policy *p, bool bow, bool left, bool enabled) {
    p->seen = true;
    p->bow = bow;
    p->owns = enabled && bow;
    if (!enabled) return NoChange;
    if (bow == left) return NoChange;
    return bow ? SetLeft : RestoreRight;
}
#endif
