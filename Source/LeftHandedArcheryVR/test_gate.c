#include <assert.h>
#include "transition_gate.h"
int main(void) {
    assert(!transition_allowed(true,false,true,5000,5000,1500));
    assert(!transition_allowed(true,true,false,5000,2000,1500));
    assert(!transition_allowed(true,true,true,1499,500,1500));
    assert(!transition_allowed(true,true,true,5000,499,1500));
    assert(transition_allowed(true,true,true,1500,500,1500));
    assert(!transition_allowed(false,true,false,5000,5000,1500));
    assert(!transition_allowed(false,false,false,1499,5000,1500));
    assert(!transition_allowed(false,false,false,5000,1499,1500));
    assert(transition_allowed(false,false,false,1500,1500,1500));
    assert(!transition_allowed(false,false,false,3000,3000,5000));
    assert(transition_allowed(false,false,false,5000,5000,5000));
    assert(!transition_allowed(false,false,false,249,500,250));
    assert(!transition_allowed(false,false,false,500,249,250));
    assert(transition_allowed(false,false,false,250,250,250));
    assert(transition_allowed(false,false,false,750,750,750));
    assert(!transition_allowed(false,false,false,99,100,100));
    assert(!transition_allowed(false,false,false,100,99,100));
    assert(!transition_allowed(false,true,false,100,100,100));
    assert(transition_allowed(false,false,false,100,100,100));
    assert(!transition_allowed(false,false,false,49,50,50));
    assert(transition_allowed(false,false,false,50,50,50));
    assert(!transition_allowed(true,true,true,100,499,100));
    assert(transition_allowed(true,true,true,100,500,100));
    /* Fast settings must preserve both the equipment and pause guards. */
    assert(!transition_allowed(false,false,false,24,25,25));
    assert(!transition_allowed(false,false,false,25,24,25));
    assert(!transition_allowed(false,true,false,25,25,25));
    assert(transition_allowed(false,false,false,25,25,25));
    assert(!transition_allowed(false,false,false,14,15,15));
    assert(transition_allowed(false,false,false,15,15,15));
    assert(!transition_allowed(false,false,false,9,10,10));
    assert(transition_allowed(false,false,false,10,10,10));
    assert(!transition_allowed(true,true,true,25,499,25));
    assert(transition_allowed(true,true,true,25,500,25));

    assert(validated_switch_delay(DefaultSwitchDelayMs)==25);
    assert(validated_switch_delay(50)==50);
    assert(validated_switch_delay(10)==10);
    assert(validated_switch_delay(15)==15);
    assert(validated_switch_delay(9)==50);
    assert(validated_switch_delay(0)==50);
    assert(validated_switch_delay(30000)==30000);
    assert(validated_switch_delay(30001)==50);
    assert(validated_switch_delay(UINT32_MAX)==50);
    assert(validated_poll_interval(DefaultPollIntervalMs)==10);
    assert(validated_poll_interval(25)==25);
    assert(validated_poll_interval(5)==5);
    assert(validated_poll_interval(4)==25);
    assert(validated_poll_interval(0)==25);
    assert(validated_poll_interval(1000)==1000);
    assert(validated_poll_interval(1001)==25);
    assert(validated_poll_interval(UINT32_MAX)==25);
    return 0;
}
