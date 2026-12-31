#ifndef LHA_SW_COMPAT_H
#define LHA_SW_COMPAT_H
/* At PostLoad (before SpellWheel's DataLoaded callback) redirect only known
 * read operands to a paired shadow table. Native MCM/global settings, vectors,
 * input, equipment tasks and controller roles remain untouched.
 * No changes to SpellWheelVR.dll on disk. No writes to its config globals. */
#include "spellwheel_policy.h"
#include "spellwheel_sites.h"
static bool sw_enabled;
static uintptr_t sw_base;
static volatile LONG64 *sw_shadow;
static bool sw_last_known,sw_last_swap,sw_last_enabled,sw_last_owned,sw_last_game_left;
static volatile LONG sw_sync_busy;
static int sw_last_mode=-1,sw_last_wheels=-1;
static uint32_t sw_prev_main[SW_PAIR_COUNT],sw_prev_secondary[SW_PAIR_COUNT];
enum { SW_MODE_RVA=0x13BF00, SW_LEFT_HOLD=0x13D5EB, SW_RIGHT_HOLD=0x13D607,
       SW_IMAGE_SIZE=0x151000, SW_TIMESTAMP=0x67C452E9, SW_PAGE_COUNT=222*2 };
static bool sw_identity(uintptr_t b) {
    if(!readable(b,sizeof(IMAGE_DOS_HEADER),false)) return false;
    const IMAGE_DOS_HEADER *dos=(const void*)b;
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0 || dos->e_lfanew>0x1000) return false;
    uintptr_t p=b+(uint32_t)dos->e_lfanew;
    if(!readable(p,sizeof(IMAGE_NT_HEADERS64),false)) return false;
    const IMAGE_NT_HEADERS64 *nt=(const void*)p;
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
       nt->FileHeader.TimeDateStamp!=SW_TIMESTAMP || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt->OptionalHeader.SizeOfImage!=SW_IMAGE_SIZE ||
       nt->OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_DEBUG) return false;
    IMAGE_DATA_DIRECTORY debug=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if(!debug.VirtualAddress || debug.Size<sizeof(IMAGE_DEBUG_DIRECTORY) ||
       debug.VirtualAddress>=SW_IMAGE_SIZE || debug.Size>SW_IMAGE_SIZE-debug.VirtualAddress ||
       !readable(b+debug.VirtualAddress,debug.Size,false)) return false;
    static const uint8_t cv[24]={0x52,0x53,0x44,0x53,0x26,0xE1,0xC1,0x5D,0x3E,0xAA,0xE5,0x43,0x94,0x26,0xCC,0x9B,0x26,0x84,0x7C,0xE3,4,0,0,0};
    const IMAGE_DEBUG_DIRECTORY *entry=(const void*)(b+debug.VirtualAddress);
    for(size_t i=0;i<debug.Size/sizeof(*entry);++i) {
        uint32_t rva=entry[i].AddressOfRawData;
        if(entry[i].Type==IMAGE_DEBUG_TYPE_CODEVIEW && entry[i].SizeOfData>=sizeof cv &&
           rva<=SW_IMAGE_SIZE-sizeof cv && readable(b+rva,sizeof cv,false) &&
           !memcmp((const void*)(b+rva),cv,sizeof cv)) return true;
    }
    return false;
}
static void sw_sync(bool session_enabled,bool owned_bow,bool game_left) {
    if(!sw_shadow || !sw_base || InterlockedCompareExchange(&sw_sync_busy,1,0)) return;
    int mode=*(volatile const int32_t*)(sw_base+SW_MODE_RVA);
    bool swap=sw_should_swap(session_enabled,mode);
    unsigned changed=0,order_diff=0,filter_diff=0;
    for(size_t i=0;i<SW_PAIR_COUNT;++i) {
        uint32_t m=*(volatile const uint32_t*)(sw_base+sw_pairs[i].main_rva);
        uint32_t s=*(volatile const uint32_t*)(sw_base+sw_pairs[i].secondary_rva);
        if(!sw_last_known || sw_prev_main[i]!=m || sw_prev_secondary[i]!=s) {
            if(m!=s)
                logline("SPELLWHEEL config %s main=%u secondary=%u",sw_pairs[i].name,m,s);
            ++changed;
            sw_prev_main[i]=m;sw_prev_secondary[i]=s;
        }
        if(m!=s) {
            if(!strncmp(sw_pairs[i].name,"order",5)) ++order_diff;
            else ++filter_diff;
        }
        uint64_t value=sw_effective_pair(m,s,swap);
        if((uint64_t)InterlockedCompareExchange64(&sw_shadow[i],0,0)!=value)
            InterlockedExchange64(&sw_shadow[i],(LONG64)value);
    }
    /* Normal wheels use the physical button-hold flags. The previous
     * spellWheelShown flags are only used by OStim's special wheel. */
    int wheels=(*(volatile const uint8_t*)(sw_base+SW_LEFT_HOLD)!=0?1:0) |
               (*(volatile const uint8_t*)(sw_base+SW_RIGHT_HOLD)!=0?2:0);
    if(!sw_last_known || mode!=sw_last_mode || swap!=sw_last_swap ||
       session_enabled!=sw_last_enabled || owned_bow!=sw_last_owned ||
       game_left!=sw_last_game_left || changed)
        logline("SPELLWHEEL synchronize wheelLeft=%d gameLeft=%d ownedBow=%d session=%d compensated=%d orderDiff=%u filterDiff=%u",
                mode,game_left,owned_bow,session_enabled,swap,order_diff,filter_diff);
    if(wheels!=sw_last_wheels && session_enabled)
        logline("SPELLWHEEL holds physicalLeft=%d physicalRight=%d wheelLeft=%d gameLeft=%d compensated=%d",
                !!(wheels&1),!!(wheels&2),mode,game_left,swap);
    sw_last_known=true;sw_last_mode=mode;sw_last_swap=swap;sw_last_wheels=wheels;
    sw_last_enabled=session_enabled;sw_last_owned=owned_bow;sw_last_game_left=game_left;
    InterlockedExchange(&sw_sync_busy,0);
}
static bool sw_rel32(uintptr_t target,uintptr_t next,int32_t *out) {
    int64_t d=(int64_t)target-(int64_t)next;
    if(d<INT32_MIN || d>INT32_MAX) return false;
    *out=(int32_t)d;return true;
}
static void sw_install(void) {
    if(!sw_enabled) return;
    uintptr_t b=(uintptr_t)GetModuleHandleW(L"SpellWheelVR.dll");
    if(!b) {logline("SPELLWHEEL not installed; optional fix skipped");return;}
    if(!sw_identity(b)) {logline("SPELLWHEEL unsupported DLL identity; no patch");return;}
    for(size_t i=0;i<SW_PAIR_COUNT;++i) {
        if(!readable(b+sw_pairs[i].main_rva,4,false) ||
           !readable(b+sw_pairs[i].secondary_rva,4,false) ||
           ((sw_pairs[i].main_rva|sw_pairs[i].secondary_rva)&3)) {
            logline("SPELLWHEEL configuration preflight failed; no patch");return;
        }
    }
    if(!readable(b+SW_MODE_RVA,4,false) || !readable(b+SW_LEFT_HOLD,1,false) ||
       !readable(b+SW_RIGHT_HOLD,1,false)) {
        logline("SPELLWHEEL role preflight failed; no patch");return;
    }
    for(size_t i=0;i<SW_SITE_COUNT;++i) {
        const SwSite *s=&sw_sites[i];
        if(s->pair>=SW_PAIR_COUNT || s->side>1 || s->len>sizeof s->signature ||
           s->disp+4>s->len || !readable(b+s->rva,s->len,false) ||
           !executable(b+s->rva) || memcmp((const void*)(b+s->rva),s->signature,s->len)) {
            logline("SPELLWHEEL signature mismatch RVA=%08X; no patch",s->rva);return;
        }
    }
    SYSTEM_INFO si;GetSystemInfo(&si);
    uintptr_t gran=si.dwAllocationGranularity,pg=si.dwPageSize;
    if(!gran || !pg || (gran&(gran-1)) || (pg&(pg-1))) return;
    uintptr_t start=(b+SW_IMAGE_SIZE+gran-1)&~(gran-1);
    volatile LONG64 *shadow=NULL;
    for(uintptr_t delta=0;delta<0x20000000u;delta+=gran) {
        shadow=(volatile LONG64*)VirtualAlloc((void*)(start+delta),SW_PAIR_COUNT*sizeof(*shadow),
                            MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(shadow) break;
    }
    if(!shadow) {logline("SPELLWHEEL no nearby data page; no patch");return;}
    int32_t replacement[SW_SITE_COUNT];
    uintptr_t pages[SW_PAGE_COUNT];DWORD prot[SW_PAGE_COUNT];size_t page_count=0,opened=0;
    for(size_t i=0;i<SW_SITE_COUNT;++i) {
        const SwSite *s=&sw_sites[i];
        uintptr_t dest=(uintptr_t)&shadow[s->pair]+4*s->side;
        if(!sw_rel32(dest,b+s->rva+s->len,&replacement[i])) goto fail;
        uintptr_t first=(b+s->rva+s->disp)&~(pg-1);
        uintptr_t last=(b+s->rva+s->disp+3)&~(pg-1);
        for(uintptr_t page=first;page<=last;page+=pg) {
            bool found=false;
            for(size_t j=0;j<page_count;++j) if(pages[j]==page) found=true;
            if(!found) {if(page_count>=SW_PAGE_COUNT)goto fail;pages[page_count++]=page;}
        }
    }
    /* Prepopulate native values before making any new operand visible. */
    for(size_t i=0;i<SW_PAIR_COUNT;++i)
        shadow[i]=(LONG64)sw_effective_pair(*(volatile const uint32_t*)(b+sw_pairs[i].main_rva),
                                           *(volatile const uint32_t*)(b+sw_pairs[i].secondary_rva),false);
    for(;opened<page_count;++opened)
        if(!VirtualProtect((void*)pages[opened],pg,PAGE_EXECUTE_READWRITE,&prot[opened])) goto fail;
    /* Recheck after permissions have been obtained; no partial writes. */
    for(size_t i=0;i<SW_SITE_COUNT;++i)
        if(memcmp((const void*)(b+sw_sites[i].rva),sw_sites[i].signature,sw_sites[i].len)) goto fail;
    for(size_t i=0;i<SW_SITE_COUNT;++i)
        memcpy((void*)(b+sw_sites[i].rva+sw_sites[i].disp),&replacement[i],4);
    if(!FlushInstructionCache(GetCurrentProcess(),(const void*)b,SW_IMAGE_SIZE)) {
        for(size_t i=0;i<SW_SITE_COUNT;++i)
            memcpy((void*)(b+sw_sites[i].rva+sw_sites[i].disp),sw_sites[i].signature+sw_sites[i].disp,4);
        FlushInstructionCache(GetCurrentProcess(),(const void*)b,SW_IMAGE_SIZE);
        goto fail;
    }
    for(size_t i=0;i<opened;++i) {
        DWORD ignored;
        if(!VirtualProtect((void*)pages[i],pg,prot[i],&ignored))
            logline("SPELLWHEEL warning: page protection restore failed");
    }
    sw_base=b;sw_shadow=shadow;
    logline("SPELLWHEEL installed 1.5.5plus3: %u scalar read sites, %u pairs; native config untouched",
            SW_SITE_COUNT,SW_PAIR_COUNT);
    sw_sync(false,false,false);
    return;
fail:
    for(size_t i=0;i<opened;++i) {
        DWORD ignored;
        if(!VirtualProtect((void*)pages[i],pg,prot[i],&ignored))
            logline("SPELLWHEEL warning: page protection restore failed");
    }
    VirtualFree((void*)shadow,0,MEM_RELEASE);
    logline("SPELLWHEEL installation refused; native configuration retained");
}
#endif
