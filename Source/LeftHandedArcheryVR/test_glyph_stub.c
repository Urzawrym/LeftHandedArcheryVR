#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/mman.h>
#include <stdio.h>
#include "glyph_stub.h"
static bool override;
static uint8_t native_mode;
static unsigned calls;
static bool __attribute__((ms_abi,noinline)) predicate(uint32_t native) {
    assert(native==native_mode);calls++;
    return native!=0 && !(native==1 && override);
}
typedef unsigned (__attribute__((ms_abi)) *Invoke)(const uint32_t*,const uint32_t*);
int main(void) {
    uint8_t *mem=mmap(NULL,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(mem!=MAP_FAILED);
    size_t size=make_glyph_stub(mem+128,(uintptr_t)&native_mode,(uintptr_t)predicate);
    assert(size<192);
    static const uint8_t wrapper[]={
       0x48,0x89,0xC8,0x48,0x83,0xEC,0x28, /* right candidate in rax; left in rdx */
       0xE8,0,0,0,0,
       0x48,0x8D,0x64,0x24,0x28,
       0x48,0x0F,0x44,0xD0, /* native cmove rdx,rax */
       0x8B,0x02,0xC3      /* returned glyph value */
    };
    memcpy(mem,wrapper,sizeof wrapper);
    int32_t rel=128-12;memcpy(mem+8,&rel,4);
    assert(!mprotect(mem,4096,PROT_READ|PROT_EXEC));
    const uint32_t right=65,left=88;
    Invoke invoke=(Invoke)mem;
    native_mode=0;override=false;assert(invoke(&right,&left)==65);
    native_mode=1;override=false;assert(invoke(&right,&left)==88);
    native_mode=1;override=true;assert(invoke(&right,&left)==65);
    native_mode=0;override=true;assert(invoke(&right,&left)==65);
    native_mode=2;override=true;assert(invoke(&right,&left)==88);
    assert(calls==5);
    munmap(mem,4096);
    puts("glyph stub: native and overridden CMOVE, ABI, candidate registers passed");
}
