#ifndef LHA_ANCHOR_STUB_H
#define LHA_ANCHOR_STUB_H
#include <stdint.h>
#include <string.h>
/* Called instead of the seven-byte CMP in SetTransform. RAX holds the
 * PlayerCharacter. The original JNE consumes ZF. Preserve all volatile
 * GPRs and XMMs; Windows x64 shadow space and 16-byte alignment.
 * Nonzero native role returns with original flags, without callback.
 * Zero native role returns ZF=0 only if callback approves right node. */
static size_t make_anchor_stub(uint8_t out[192], uintptr_t predicate) {
    static const uint8_t prefix[]={
        0x83,0xB8,0xD4,0x06,0,0,0,       /* cmp dword [rax+6d4],0 */
        0x0F,0x85,0,0,0,0,             /* jne ret */
        0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,
        0x48,0x81,0xEC,0x80,0,0,0      /* sub rsp,80h */
    };
    size_t n=sizeof prefix; memcpy(out,prefix,n);
    for(unsigned i=0;i<6;i++) {
        uint8_t save[]={0xF3,0x0F,0x7F,(uint8_t)(0x44+i*8),0x24,(uint8_t)(0x20+i*16)};
        memcpy(out+n,save,sizeof save); n+=sizeof save;
    }
    /* mov rcx,rax: pass the player pointer */
    out[n++]=0x48;out[n++]=0x89;out[n++]=0xC1;
    out[n++]=0x48;out[n++]=0xB8;
    memcpy(out+n,&predicate,8);n+=8;
    out[n++]=0xFF;out[n++]=0xD0; /* call rax */
    out[n++]=0x84;out[n++]=0xC0; /* test al,al */
    for(unsigned i=0;i<6;i++) {
        uint8_t restore[]={0xF3,0x0F,0x6F,(uint8_t)(0x44+i*8),0x24,(uint8_t)(0x20+i*16)};
        memcpy(out+n,restore,sizeof restore);n+=sizeof restore;
    }
    static const uint8_t tail[]={0x48,0x8D,0xA4,0x24,0x80,0,0,0,
        0x41,0x5B,0x41,0x5A,0x41,0x59,0x41,0x58,0x5A,0x59,0x58,0xC3};
    memcpy(out+n,tail,sizeof tail);n+=sizeof tail;
    int32_t rel=(int32_t)(n-1-13);memcpy(out+9,&rel,4);
    return n;
}
#endif
