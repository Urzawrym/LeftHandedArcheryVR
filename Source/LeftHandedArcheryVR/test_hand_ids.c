#include <assert.h>
#include "hand_ids.h"
int main(void) {
    uint32_t to=0;
    HandIds h={{1,2}};
    assert(hand_redirect(&h,2,&to) && to==1);
    assert(!hand_redirect(&h,1,&to));
    h=(HandIds){{2,1}};
    assert(hand_redirect(&h,1,&to) && to==2);
    assert(!hand_redirect(&h,2,&to));
    h=(HandIds){{23,12}};
    assert(hand_redirect(&h,12,&to) && to==23);
    assert(!hand_redirect(&h,1,&to));
    h=(HandIds){{UINT32_MAX,1}};
    assert(!hand_redirect(&h,1,&to));
    h=(HandIds){{2,UINT32_MAX}};
    assert(!hand_redirect(&h,UINT32_MAX,&to));
    h=(HandIds){{0,1}};
    assert(!hand_redirect(&h,1,&to));
    h=(HandIds){{64,1}};
    assert(!hand_redirect(&h,1,&to));
    h=(HandIds){{1,1}};
    assert(!hand_redirect(&h,1,&to));
    return 0;
}
