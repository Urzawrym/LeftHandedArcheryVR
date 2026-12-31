#include <assert.h>
#include "policy.h"
int main(void) {
    Policy p={0};
    /* All four fresh-load combinations, with no prior ownership. */
    assert(decide(&p,false,false,true)==NoChange && !p.owns);
    p=(Policy){0};
    assert(decide(&p,false,true,true)==RestoreRight && !p.owns);
    p=(Policy){0};
    assert(decide(&p,true,false,true)==SetLeft && p.owns);
    p=(Policy){0};
    assert(decide(&p,true,true,true)==NoChange && p.owns);
    /* Successful adoption must restore right mode on subsequent exit. */
    assert(decide(&p,true,true,true)==NoChange && p.owns);
    assert(decide(&p,false,true,true)==RestoreRight && !p.owns);
    assert(decide(&p,false,false,true)==NoChange && !p.owns);
    /* Ordinary transitions remain symmetric. */
    assert(decide(&p,true,false,true)==SetLeft && p.owns);
    assert(decide(&p,true,true,true)==NoChange && p.owns);
    assert(decide(&p,false,true,true)==RestoreRight && !p.owns);
    /* External changes while equipped must be reconciled, not ignored. */
    assert(decide(&p,true,false,true)==SetLeft && p.owns);
    assert(decide(&p,true,false,true)==SetLeft && p.owns);
    assert(decide(&p,false,true,true)==RestoreRight && !p.owns);
    assert(decide(&p,false,true,true)==RestoreRight && !p.owns);
    /* Reset on death/load never needs previous ownership. */
    p=(Policy){0};
    assert(decide(&p,true,true,true)==NoChange && p.owns);
    p=(Policy){0};
    assert(decide(&p,false,true,true)==RestoreRight && !p.owns);
    /* Disabled policy is always pass-through. */
    for(int bow=0;bow<2;bow++) for(int left=0;left<2;left++) {
        p=(Policy){.owns=true};
        assert(decide(&p,bow,left,false)==NoChange && !p.owns);
    }
    return 0;
}
