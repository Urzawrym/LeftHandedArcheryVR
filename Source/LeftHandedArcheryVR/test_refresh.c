#include <assert.h>
#include "refresh_policy.h"
#include "policy.h"
int main(void) {
    assert(needs_loaded_bow_refresh(true,false,false,true,true,true,false));
    /* Exhaustively exclude every single disqualifying state. */
    assert(!needs_loaded_bow_refresh(false,false,false,true,true,true,false));
    assert(!needs_loaded_bow_refresh(true,true,false,true,true,true,false));
    assert(!needs_loaded_bow_refresh(true,false,true,true,true,true,false));
    assert(!needs_loaded_bow_refresh(true,false,false,false,true,true,false));
    assert(!needs_loaded_bow_refresh(true,false,false,true,false,true,false));
    assert(!needs_loaded_bow_refresh(true,false,false,true,true,false,false));
    assert(!needs_loaded_bow_refresh(true,false,false,true,true,true,true));
    /* Normal policy reconciles the live equipment after stage one. */
    Policy p={0};
    assert(decide(&p,true,false,true)==SetLeft && p.owns);
    p=(Policy){0};
    assert(decide(&p,false,false,true)==NoChange && !p.owns);
    p=(Policy){0};
    assert(decide(&p,true,true,true)==NoChange && p.owns);
    return 0;
}
