#ifndef LHA_GLYPH_STUB_H
#define LHA_GLYPH_STUB_H
#include <stdint.h>
#include <string.h>
/* Called instead of a seven-byte CMP of the native handedness byte.
 * Preserves volatile GPRs/XMMs and supplies ZF for the original CMOVE.
 * Windows x64 ABI: original RSP aligned at call sites, 32-byte shadow.
 * Callback gets the native byte (not a changed global). */
static size_t make_glyph_stub(uint8_t out[192], uintptr_t setting, uintptr_t predicate) {
    static const uint8_t prefix[]={
        0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,
        0x48,0x81,0xEC,0x80,0,0,0
    };
    size_t n=sizeof prefix;memcpy(out,prefix,n);
    for(unsigned i=0;i<6;i++) {
        uint8_t save[]={0xF3,0x0F,0x7F,(uint8_t)(0x44+i*8),0x24,(uint8_t)(0x20+i*16)};
        memcpy(out+n,save,sizeof save);n+=sizeof save;
    }
    out[n++]=0x48;out[n++]=0xB8;memcpy(out+n,&setting,8);n+=8;
    out[n++]=0x0F;out[n++]=0xB6;out[n++]=0x08; /* movzx ecx,byte [rax] */
    out[n++]=0x48;out[n++]=0xB8;memcpy(out+n,&predicate,8);n+=8;
    out[n++]=0xFF;out[n++]=0xD0; /* call rax */
    out[n++]=0x84;out[n++]=0xC0; /* test al,al */
    for(unsigned i=0;i<6;i++) {
        uint8_t restore[]={0xF3,0x0F,0x6F,(uint8_t)(0x44+i*8),0x24,(uint8_t)(0x20+i*16)};
        memcpy(out+n,restore,sizeof restore);n+=sizeof restore;
    }
    static const uint8_t tail[]={0x48,0x8D,0xA4,0x24,0x80,0,0,0,
        0x41,0x5B,0x41,0x5A,0x41,0x59,0x41,0x58,0x5A,0x59,0x58,0xC3};
    memcpy(out+n,tail,sizeof tail);return n+sizeof tail;
}
#endif
