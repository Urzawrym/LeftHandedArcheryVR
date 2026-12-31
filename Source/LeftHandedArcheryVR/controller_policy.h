#ifndef LHA_CONTROLLER_POLICY_H
#define LHA_CONTROLLER_POLICY_H
#include <stdbool.h>
#include <stdint.h>

/* BSOpenVR::ControllerTypes in SKSEVR 2.0.12, GameVR.h.
 * This is Skyrim's effective input family, not the physical headset model.
 * SKSE itself may map WMR to Oculus logical device IDs, but WMR has not
 * been validated with our fixed physical button/stick compensation. */
typedef enum {
    ControllerUnknown=-1, ControllerVive=0, ControllerOculus=1,
    ControllerWMR=2, ControllerOther=3, ControllerNoMotion=4,
    ControllerHooksUnavailable=5
} ControllerProfile;
typedef enum { ControllerHold, ControllerAllow, ControllerRestoreOwned } ControllerDecision;

static inline ControllerProfile classify_controller(bool motionKnown,bool motion,
                                                     bool typeKnown,uint32_t type) {
    if(!motionKnown) return ControllerUnknown;
    if(!motion) return ControllerNoMotion;
    if(!typeKnown) return ControllerUnknown;
    switch(type) {
        case 0: return ControllerVive;
        case 1: return ControllerOculus;
        case 2: return ControllerWMR;
        default: return ControllerOther;
    }
}
static inline ControllerProfile controller_with_hooks(ControllerProfile p,bool ready) {
    return p==ControllerOculus && !ready ? ControllerHooksUnavailable : p;
}
/* Never adopt or change an unsupported user's native mode. If a known
 * unsupported profile appears during an owned left mode, allow only a
 * controlled right-mode restoration. An unreadable/transient VR state
 * must never be used as a reason to invoke the native command. */
static inline ControllerDecision controller_decision(ControllerProfile p,bool owned,bool left) {
    if(p==ControllerOculus) return ControllerAllow;
    if(p!=ControllerUnknown && owned && left) return ControllerRestoreOwned;
    return ControllerHold;
}
static inline bool controller_command_allowed(ControllerProfile p,bool owned,bool targetLeft) {
    return p==ControllerOculus || (!targetLeft && controller_decision(p,owned,true)==ControllerRestoreOwned);
}
#endif
