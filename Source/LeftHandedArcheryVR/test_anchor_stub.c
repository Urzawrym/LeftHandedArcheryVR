/* Execute the generated x64 stub with the Microsoft ABI on a Linux host. */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/mman.h>
#include <stdio.h>
#include "anchor_stub.h"
static unsigned calls;
static uintptr_t expected;
static bool allowed;
static bool __attribute__((ms_abi,noinline)) predicate(uintptr_t player) {
    assert(player==expected);
    calls++;
    return allowed;
}
typedef unsigned (__attribute__((ms_abi)) *Invoke)(void*);
int main(void) {
    uint8_t *mem=mmap(NULL,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(mem!=MAP_FAILED);
    size_t size=make_anchor_stub(mem+128,(uintptr_t)predicate);
    assert(size<192);
    static const uint8_t wrapper[]={
       0x48,0x89,0xC8,0x48,0x83,0xEC,0x28, /* mov rax,rcx; sub rsp,28 */
       0xE8,0,0,0,0, /* call stub */
       0x48,0x8D,0x64,0x24,0x28, /* restore stack without changing flags */
       0x0F,0x95,0xC2, /* setne dl */
       0x8B,0x80,0xD8,0x06,0,0, /* verify original rax preserved */
       0x0F,0xB6,0xD2,0x01,0xD0,0xC3
    };
    memcpy(mem,wrapper,sizeof wrapper);
    int32_t rel=128-12;memcpy(mem+8,&rel,4);
    assert(!mprotect(mem,4096,PROT_READ|PROT_EXEC));
    uint32_t player[0x700/4]={0};
    expected=(uintptr_t)player;
    player[0x6D8/4]=42;
    Invoke invoke=(Invoke)mem;
    allowed=false;assert(invoke(player)==42 && calls==1);
    allowed=true;assert(invoke(player)==43 && calls==2);
    player[0x6D4/4]=1;allowed=false;assert(invoke(player)==43 && calls==2);
    player[0x6D4/4]=2;assert(invoke(player)==43 && calls==2);
    munmap(mem,4096);
    puts("anchor stub: native branch, override, ABI and player register passed");
}
