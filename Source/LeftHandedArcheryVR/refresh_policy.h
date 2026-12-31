#ifndef LHA_REFRESH_POLICY_H
#define LHA_REFRESH_POLICY_H
#include <stdbool.h>
/* One optional native refresh per loaded session, exclusively for an
 * initially adopted left-mode bow with right physical interaction. */
static inline bool needs_loaded_bow_refresh(bool enabled, bool attempted,
    bool policySeen, bool bow, bool nativeLeft, bool ready, bool requirePause) {
    return enabled && !attempted && !policySeen && bow && nativeLeft &&
           ready && !requirePause;
}
#endif
