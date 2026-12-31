#include "spellwheel_policy.h"
#include "spellwheel_sites.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    assert(sw_effective_pair(3,7,false)==0x700000003ULL);
    assert(sw_effective_pair(3,7,true)==0x300000007ULL);
    assert(sw_effective_pair(0xffffffff,0,true)==0xffffffff00000000ULL);
    assert(!sw_should_swap(false,1) && !sw_should_swap(true,0));
    assert(sw_should_swap(true,1) && !sw_should_swap(true,2));
    /* Game switches bow -> sword but SpellWheel's cache stays left;
     * both active-session reads must use the same physical preference. */
    const int wheel_modes[]={0,1,1,1,0,1};
    const bool expected[]={false,true,true,true,false,true};
    for(size_t i=0;i<sizeof wheel_modes/sizeof wheel_modes[0];++i)
        assert(sw_should_swap(true,wheel_modes[i])==expected[i]);
    assert(!sw_should_swap(false,1)); /* reset / compatibility disabled */
    for(size_t i=0;i<SW_SITE_COUNT;++i) {
        const SwSite *s=&sw_sites[i];
        assert(s->pair<SW_PAIR_COUNT && s->side<=1 && s->len<=8 && s->disp+4<=s->len);
        int32_t d;memcpy(&d,s->signature+s->disp,4);
        assert((int64_t)s->rva+s->len+d==(s->side?sw_pairs[s->pair].secondary_rva:sw_pairs[s->pair].main_rva));
        if(i) assert(sw_sites[i-1].rva+sw_sites[i-1].len<=s->rva);
    }
    puts("SpellWheel: policy and 222 operand signatures OK");
}
