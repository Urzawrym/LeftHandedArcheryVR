#include <assert.h>
#include "controller_policy.h"
int main(void) {
    assert(classify_controller(false,false,false,0)==ControllerUnknown);
    assert(classify_controller(true,false,true,1)==ControllerNoMotion);
    assert(classify_controller(true,true,false,1)==ControllerUnknown);
    assert(classify_controller(true,true,true,0)==ControllerVive);
    assert(classify_controller(true,true,true,1)==ControllerOculus);
    assert(classify_controller(true,true,true,2)==ControllerWMR);
    assert(classify_controller(true,true,true,3)==ControllerOther);
    assert(classify_controller(true,true,true,UINT32_MAX)==ControllerOther);
    assert(controller_with_hooks(ControllerOculus,false)==ControllerHooksUnavailable);
    assert(controller_with_hooks(ControllerOculus,true)==ControllerOculus);
    assert(controller_with_hooks(ControllerVive,false)==ControllerVive);
    assert(controller_with_hooks(ControllerUnknown,true)==ControllerUnknown);
    assert(controller_with_hooks(ControllerWMR,true)==ControllerWMR);
    for(int p=ControllerUnknown;p<=ControllerHooksUnavailable;p++) {
        for(int owned=0;owned<2;owned++) for(int left=0;left<2;left++) {
            ControllerDecision expected=p==ControllerOculus?ControllerAllow:
                (p!=ControllerUnknown && owned && left)?ControllerRestoreOwned:ControllerHold;
            assert(controller_decision((ControllerProfile)p,owned,left)==expected);
        }
        for(int owned=0;owned<2;owned++) for(int target=0;target<2;target++) {
            bool expected=p==ControllerOculus || (p!=ControllerUnknown && owned && !target);
            assert(controller_command_allowed((ControllerProfile)p,owned,target)==expected);
        }
    }
    return 0;
}
