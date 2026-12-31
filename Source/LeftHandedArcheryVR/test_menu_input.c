#include <assert.h>
#include "menu_input_policy.h"
int main(void) {
    /* Enumerate all flags and keys; no leakage across paused/game scopes. */
    for(unsigned f=0;f<16;f++) {
        bool game=(f&1)!=0,menu=(f&2)!=0,click=(f&4)!=0,grip=(f&8)!=0;
        for(uint32_t k=0;k<256;k++) {
            bool face=k==1||k==7;
            assert(premap_key_allowed(true,game,menu,click,grip,k)==(menu&&face));
            assert(premap_key_allowed(false,game,menu,click,grip,k)==
                   ((game&&face)||(click&&k==0x20)||(grip&&k==2)));
        }
    }
    for(int a=0;a<3;++a) for(int b=0;b<3;++b)
        assert(grip_pair_allowed((GripAction)a,(GripAction)b)==
               ((a==1&&b==2)||(a==2&&b==1)));
    assert(premap_key_index(1)==0 && premap_key_index(7)==1 &&
           premap_key_index(0x20)==2 && premap_key_index(2)==3);
    return 0;
}
