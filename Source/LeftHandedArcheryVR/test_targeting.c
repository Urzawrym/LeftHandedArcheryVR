#include <assert.h>
#include "targeting_policy.h"
int main(void) {
    assert(target_secondary_role(1,true)==4);
    assert(target_secondary_role(1,false)==1);
    assert(target_secondary_role(0,true)==0);
    assert(target_secondary_role(4,true)==4);
    assert(target_hud_role(0,true)==1);
    assert(target_hud_role(0,false)==0);
    assert(target_hud_role(1,true)==1);
    assert(target_hud_role(4,true)==4);
    return 0;
}
