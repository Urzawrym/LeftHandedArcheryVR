#ifndef LHA_MENU_INPUT_POLICY_H
#define LHA_MENU_INPUT_POLICY_H
#include <stdbool.h>
#include <stdint.h>
/* Physical face pairs observed in the Quest/Oculus input path.
 * Only the existing pre-mapper's validated controller button events.
 * Never compensate triggers, grips, axes or stick clicks in paused menus.
 * Grips are separately enabled only in validated gameplay bindings. */
static inline bool premap_key_allowed(bool paused, bool gameFace, bool menuFace,
                                      bool stickClick, bool grip, uint32_t key) {
    bool face=key==1 || key==7;
    if(paused) return menuFace && face;
    return (gameFace && face) || (stickClick && key==0x20) || (grip && key==0x02);
}
/* These are the only native grip bindings this feature supports.
 * Reversed custom pairs remain equally safe; unknown actions fail closed. */
typedef enum { GripUnknown=0, GripReadyWeapon=1, GripShout=2 } GripAction;
static inline bool grip_pair_allowed(GripAction a,GripAction b) {
    return (a==GripReadyWeapon && b==GripShout) ||
           (a==GripShout && b==GripReadyWeapon);
}
static inline unsigned premap_key_index(uint32_t key) {
    return key==1?0:key==7?1:key==0x20?2:3;
}
#endif
