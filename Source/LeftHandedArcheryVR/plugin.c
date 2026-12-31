/* Original test plugin for SKSE VR 2.0.12 / Skyrim VR 1.4.15.
 * ABI and offsets checked against official SKSE VR source:
 * PluginAPI.h, gamethreads.h, GameAPI.cpp, GameInput.cpp,
 * GameReferences.h/.cpp, GameFormComponents.h, GameForms.h, GameObjects.h.
 * No Bethesda executable code or SKSE binary is bundled.
 * Windows x64 ABI: the SKSE TaskDelegate has exactly Run, Dispose virtual slots.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <wchar.h>
#include <stdarg.h>
#include <string.h>
#include "policy.h"
#include "refresh_policy.h"
#include "menu_input_policy.h"
#include "transition_gate.h"
#include "controller_policy.h"
#include "activation_policy.h"
#include "hand_ids.h"
#include "targeting_policy.h"
#include "anchor_stub.h"
#include "glyph_stub.h"

enum { RuntimeVR = 0x010400F1, InterfaceTask = 4, InterfaceMessaging = 5, InterfaceTrampoline = 7 };
enum { PostLoad=0, PreLoadGame=2, PostLoadGame=3, InputLoaded=6, NewGame=7 };
enum { PlayerRVA=0x02FEB9F0, LeftHandedRVA=0x01E71778,
       ProcessManagerOffset=0xF0, EquippedOffset=0xF0,
       FormIDOffset=0x14, FormTypeOffset=0x1A, WeaponTypeOffset=0x19D,
       WEAP=0x29, Bow=7, BowAlt=16 };
typedef struct { uint32_t infoVersion; const char *name; uint32_t version; } PluginInfo;
typedef struct {
    uint32_t skseVersion, runtimeVersion, editorVersion, isEditor;
    void *(*QueryInterface)(uint32_t);
    uint32_t (*GetPluginHandle)(void);
    uint32_t (*GetReleaseIndex)(void);
    const PluginInfo *(*GetPluginInfo)(const char *);
} SKSEInterface;
typedef struct Task Task;
typedef struct { void (*Run)(Task *); void (*Dispose)(Task *); } TaskVtable;
struct Task { const TaskVtable *vtable; };
typedef struct { uint32_t interfaceVersion; void (*AddTask)(Task *); void (*AddUITask)(Task *); } TaskInterface;
typedef struct { const char *sender; uint32_t type, dataLen; void *data; } Message;
typedef struct {
    uint32_t interfaceVersion;
    bool (*RegisterListener)(uint32_t, const char *, void (*)(Message *));
} MessagingInterface;
typedef struct {
    uint32_t interfaceVersion;
    void *(*AllocateFromBranchPool)(uint32_t,size_t);
    void *(*AllocateFromLocalPool)(uint32_t,size_t);
} TrampolineInterface;
_Static_assert(sizeof(void*)==8, "Windows x64 only");
_Static_assert(sizeof(Task)==8, "Task ABI");

static HMODULE module;
static uintptr_t image;
static TaskInterface *tasks;
static TrampolineInterface *trampoline;
static uint32_t pluginHandle;
static bool premapButtons,premapMenuButtons,premapStickClick,premapGrip,premapAttempted,premapInstalled;
static bool traceActivate,fixActivate,activateRoleFix,activateRoleReady,activateHookAttempted,activateHandlerVerified;
static uintptr_t mappedActivateEvents[32];
static size_t mappedActivateCount;
static DWORD mappedActivateThread;
static volatile LONG premapBusy;
static volatile LONG active, pending;
static bool autoSwitch, requirePause, baselineRight, threadStarted, baselineKnown, traceEnabled, traceRegistered;
static bool remapSticks, hookAttempted, hookInstalled, probeInputPipeline, pipelineProbed;
static bool probeHUD,hudProbed,probeInteraction,probeTargeting,targetingProbed;
static volatile LONG stickOwned, stickBusy;
static uint32_t switchDelay,pollInterval;
static bool pauseKnown, lastPaused, armed, snapshotKnown, uiSeen;
static ULONGLONG stableSince, pauseSince;
static uint32_t stableID[2];
static bool stableBow;
enum { UIRVA=0x01F83200, PauseCountOffset=0x160,
       FactoriesRVA=0x01F88B40, FactoriesReadyRVA=0x01F88B13,
       CompileRVA=0x002F8AF0, HeapSingletonRVA=0x0010D590,
       HeapAllocateRVA=0x00C3D0E0, HeapFreeRVA=0x00C3D3E0,
       ScriptForm=0x13, ScriptTextOffset=0x38, ScriptSize=0x80 };
static Policy policy;
static ControllerProfile lastController=ControllerUnknown;
static bool controllerKnown;
static bool refreshLoadedBow,refreshAttempted,refreshPending;
static wchar_t iniPath[MAX_PATH], logPath[MAX_PATH];
static uint32_t lastID[2];
static bool lastLeft, logged, lastBow;

BOOL WINAPI DllMain(HINSTANCE dll,DWORD reason,LPVOID reserved) {
    (void)reserved;
    if(reason==DLL_PROCESS_ATTACH) module=dll;
    return TRUE;
}
static void path_init(void) {
    wchar_t dir[MAX_PATH]={0};
    DWORD n=GetModuleFileNameW(module,dir,MAX_PATH);
    if(n && n<MAX_PATH) {
        wchar_t *slash=wcsrchr(dir,L'\\');
        if(slash) *slash=0;
        swprintf(iniPath,MAX_PATH,L"%ls\\LeftHandedArcheryVR.ini",dir);
        swprintf(logPath,MAX_PATH,L"%ls\\LeftHandedArcheryVR.log",dir);
    }
    wchar_t docs[MAX_PATH]={0}, path[MAX_PATH]={0};
    if(SUCCEEDED(SHGetFolderPathW(NULL,CSIDL_PERSONAL,NULL,SHGFP_TYPE_CURRENT,docs))) {
        swprintf(path,MAX_PATH,L"%ls\\My Games",docs); CreateDirectoryW(path,NULL);
        swprintf(path,MAX_PATH,L"%ls\\My Games\\Skyrim VR",docs); CreateDirectoryW(path,NULL);
        swprintf(path,MAX_PATH,L"%ls\\My Games\\Skyrim VR\\SKSE",docs); CreateDirectoryW(path,NULL);
        swprintf(logPath,MAX_PATH,L"%ls\\My Games\\Skyrim VR\\SKSE\\LeftHandedArcheryVR.log",docs);
    }
}
static void logline(const char *fmt,...) {
    FILE *f=_wfopen(logPath,L"a");
    if(!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f,"%02u:%02u:%02u ",t.wHour,t.wMinute,t.wSecond);
    va_list ap; va_start(ap,fmt); vfprintf(f,fmt,ap); va_end(ap);
    fputc('\n',f); fclose(f);
}
static bool readable(uintptr_t addr, size_t len, bool write) {
    MEMORY_BASIC_INFORMATION m;
    if(!addr || !VirtualQuery((void*)addr,&m,sizeof(m)) || m.State!=MEM_COMMIT ||
       (m.Protect & (PAGE_GUARD|PAGE_NOACCESS))) return false;
    DWORD p=m.Protect & 0xff;
    if(write && p!=PAGE_READWRITE && p!=PAGE_EXECUTE_READWRITE &&
        p!=PAGE_WRITECOPY && p!=PAGE_EXECUTE_WRITECOPY) return false;
    if(!write && p==PAGE_EXECUTE) return false;
    uintptr_t start=(uintptr_t)m.BaseAddress;
    return addr>=start && addr-start<=m.RegionSize && len<=m.RegionSize-(addr-start);
}
static bool readptr(uintptr_t p,uintptr_t *out) {
    if(!readable(p,sizeof(*out),false)) return false;
    *out=*(uintptr_t*)p; return true;
}
static bool readmode(bool *left) {
    uintptr_t a=image+LeftHandedRVA;
    if(!readable(a,1,false) || *(volatile uint8_t*)a>1) return false;
    *left=*(volatile uint8_t*)a!=0; return true;
}
/* Native console path based on public lfrazer/CommonLibVR (MIT),
 * Script.cpp, IFormFactory.cpp, MemoryManager.cpp, Offsets.h.
 * No raw writes to bLeftHandedMode; only use the game's own temporary script.
 * The global setini command does not need a selected reference. */
static bool executable(uintptr_t addr) {
    MEMORY_BASIC_INFORMATION m;
    if (!addr || !VirtualQuery((void*)addr,&m,sizeof(m)) || m.State!=MEM_COMMIT ||
        (m.Protect & (PAGE_GUARD|PAGE_NOACCESS))) return false;
    DWORD p=m.Protect & 0xff;
    return p==PAGE_EXECUTE || p==PAGE_EXECUTE_READ || p==PAGE_EXECUTE_READWRITE || p==PAGE_EXECUTE_WRITECOPY;
}
static bool game_executable(uintptr_t addr) {
    MEMORY_BASIC_INFORMATION m;
    return executable(addr) && VirtualQuery((void*)addr,&m,sizeof m) &&
           (uintptr_t)m.AllocationBase==image;
}
#include "spellwheel_compat.h"
static bool paused(bool *out) {
    uintptr_t ui;
    if(!readptr(image+UIRVA,&ui) || !ui || !readable(ui+PauseCountOffset,4,false)) return false;
    uint32_t n=*(uint32_t*)(ui+PauseCountOffset);
    if(n>64) return false;
    *out=n!=0;
    return true;
}
/* Input observer; public SKSE VR 2.0.12 GameInput.h / GameEvents.h.
 * Registers an ordinary sink on InputLoaded; no patch, no event mutations.
 * Avoid logging keyboard/mouse/character input. */
enum { InputDispatcherRVA=0x02FEA520, AddInputSinkRVA=0x00571C00 };
typedef struct {
    uint32_t device,type,key;
    uintptr_t action;
    bool left,used;
    int state;
} TraceState;
static TraceState traceStates[256];
static unsigned traceCursor;
static volatile LONG traceBusy;
typedef struct InputSink InputSink;
typedef struct {
    void (*Destroy)(InputSink*,uint32_t);
    uint32_t (*Receive)(InputSink*,void**,void*);
} InputSinkVtable;
struct InputSink { const InputSinkVtable *vtable; };

static void action_name(uintptr_t name,char out[81]) {
    if(!name) { strcpy(out,"-"); return; }
    for(size_t i=0;i<80;i++) {
        if(!readable(name+i,1,false)) {out[i]=0; break;}
        unsigned char c=*(unsigned char*)(name+i);
        if(!c) {out[i]=0; break;}
        out[i]=(c>=32 && c<127)?(char)c:'?';
        out[i+1]=0;
    }
}
static bool changed_trace(uint32_t dev,uint32_t typ,uint32_t key,uintptr_t action,bool left,int state) {
    for(size_t i=0;i<256;i++) {
        TraceState *p=&traceStates[i];
        if(p->used && p->device==dev && p->type==typ && p->key==key && p->action==action && p->left==left) {
            if(p->state==state) return false;
            p->state=state; return true;
        }
    }
    TraceState *p=&traceStates[traceCursor++%256];
    *p=(TraceState){dev,typ,key,action,left,true,state};
    return state!=0;
}
static int axis_bucket(float x,float y) {
    /* Eight coarse directions plus neutral; one record per change. */
    int a=x>0.45f?1:x< -0.45f?-1:0;
    int b=y>0.45f?1:y< -0.45f?-1:0;
    return a+3*b;
}
static void trace_destroy(InputSink *sink,uint32_t flags) { (void)sink; (void)flags; }
static uint32_t trace_receive(InputSink *sink,void **head,void *dispatcher) {
    (void)sink; (void)dispatcher;
    if(!traceEnabled || !InterlockedCompareExchange(&active,0,0) ||
       InterlockedCompareExchange(&traceBusy,1,0)) return 0;
    bool left=false,isPaused=false;
    uintptr_t event=0;
    if(readmode(&left) && paused(&isPaused) && readptr((uintptr_t)head,&event)) {
        for(unsigned i=0;event && i<128;i++) {
            uintptr_t next=0,action=0;
            if(!readable(event,0x18,false)) break;
            uint32_t dev=*(uint32_t*)(event+8), typ=*(uint32_t*)(event+12);
            if(!readptr(event+0x10,&next)) break;
            if(dev>=2 && dev<=8 && (typ==0 || typ==3) &&
               readable(event,typ==0?0x38:0x30,false) && readptr(event+0x18,&action)) {
                uint32_t key=*(uint32_t*)(event+0x20);
                if(typ==3) {
                    float x=*(float*)(event+0x28), y=*(float*)(event+0x2C);
                    if(x>=-1.1f && x<=1.1f && y>=-1.1f && y<=1.1f &&
                       changed_trace(dev,typ,key,action,left,axis_bucket(x,y))) {
                        char name[81]={0}; action_name(action,name);
                        logline("INPUT axis left=%d paused=%d dev=%u key=%08X action=%s x=%.3f y=%.3f",
                                left,isPaused,dev,key,name,x,y);
                    }
                } else {
                    float value=*(float*)(event+0x30), timer=*(float*)(event+0x34);
                    int state=value>0.05f?1:0;
                    if(value>=0.0f && value<=1.1f && changed_trace(dev,typ,key,action,left,state)) {
                        char name[81]={0}; action_name(action,name);
                        logline("INPUT button left=%d paused=%d dev=%u key=%08X action=%s down=%d value=%.3f timer=%.3f",
                                left,isPaused,dev,key,name,state,value,timer);
                    }
                }
            }
            if(next==event) break;
            event=next;
        }
    }
    InterlockedExchange(&traceBusy,0);
    return 0; /* kEvent_Continue */
}
static const InputSinkVtable inputVtable={trace_destroy,trace_receive};
static InputSink inputSink={&inputVtable};
static void register_input_trace(void) {
    uintptr_t dispatcher=0;
    if(!traceEnabled || traceRegistered) return;
    if(!readptr(image+InputDispatcherRVA,&dispatcher) || !readable(dispatcher,0x58,false) ||
       !game_executable(image+AddInputSinkRVA)) {
        logline("INPUT observer registration unavailable"); return;
    }
    logline("INPUT registering observer via SKSE SDK RVA=%08X",AddInputSinkRVA);
    ((void(*)(void*,void*))(image+AddInputSinkRVA))((void*)dispatcher,&inputSink);
    traceRegistered=true;
    logline("INPUT observer registered; no event mutation");
}
/* Scope compensation to PlayerControls::ReceiveEvent; dispatcher and
 * raw OpenVR consumers see the original event after the call returns.
 * Public SKSE VR GameInput.h/GameRTTI.inl and VR Address Library.
 * Only Oculus-role Move/Look thumbstick events are eligible. */
enum { PlayerControlsRVA=0x02F8AAA8, UserEventsRVA=0x02FEA140,
       PlayerControlsRTTI=0x01F0B2D0, ThumbstickRTTI=0x01F47608 };
typedef uint32_t (*PlayerReceive)(void*,void**,void*);
static PlayerReceive oldPlayerReceive;
static uintptr_t moveAction,lookAction;
static ULONGLONG stickLogTime[2];
static bool stickEntered,stickRejected;
typedef struct { uintptr_t event,action; uint32_t device,key; } StickChange;

static bool object_type(uintptr_t object,uint32_t expectedRVA) {
    uintptr_t vt,col;
    if(!readptr(object,&vt) || vt<8 || !readptr(vt-8,&col) ||
       !readable(col,24,false)) return false;
    const uint32_t *c=(const uint32_t*)col;
    return c[0]==1 && c[1]==0 && c[3]==expectedRVA &&
           c[5]<0x10000000 && image+c[5]==col;
}
/* SKSEVR 2.0.12 GameVR.cpp/GameVR.h and GameInput.cpp:
 * g_openVR (02FEB9B0), BSOpenVR RTTI (01F5FC78), controller type
 * field 398 (GetControllerType returns it), motion-controller flag
 * 01E717A8. Read only after the game has an active session. No VR API
 * call, guessed headset name, external runtime dependency or new hook. */
static ControllerProfile controller_profile(void) {
    uintptr_t vr=0,system=0;
    uintptr_t motion=image+0x01E717A8;
    if(!readable(motion,1,false)) return ControllerUnknown;
    uint8_t usingMotion=*(volatile const uint8_t*)motion;
    if(usingMotion>1) return ControllerUnknown;
    if(!usingMotion) return ControllerNoMotion;
    if(!readptr(image+0x02FEB9B0,&vr) || !vr ||
       !object_type(vr,0x01F5FC78) ||
       !readptr(vr+0x208,&system) || !system ||
       !readable(vr+0x398,sizeof(uint32_t),false)) return ControllerUnknown;
    uint32_t type=*(volatile const uint32_t*)(vr+0x398);
    ControllerProfile p=classify_controller(true,true,true,type);
    /* Only require hooks that the user has actually enabled. */
    bool hooksReady=(!remapSticks || hookInstalled) &&
        (!(premapButtons || premapMenuButtons || premapStickClick || premapGrip) || premapInstalled);
    return controller_with_hooks(p,hooksReady);
}
static const char *controller_name(ControllerProfile p) {
    switch(p) {
        case ControllerOculus: return "Oculus";
        case ControllerVive: return "Vive";
        case ControllerWMR: return "WindowsMR";
        case ControllerOther: return "Other";
        case ControllerNoMotion: return "NoMotionControllers";
        case ControllerHooksUnavailable: return "OculusHooksUnavailable";
        default: return "Unknown";
    }
}
/* Read-only runtime probe for input pipeline. No new hooks or calls to game
 * functions here. The v0.1.6 stick hook and existing observer remain separate. */
static void pipe_owner(const char *label,uintptr_t ptr) {
    MEMORY_BASIC_INFORMATION m;
    if(!ptr || !VirtualQuery((void*)ptr,&m,sizeof m)) {
        logline("PIPE %s unavailable",label);return;
    }
    char name[MAX_PATH]={0};
    GetModuleFileNameA((HMODULE)m.AllocationBase,name,MAX_PATH);
    const char *base=strrchr(name,'\\');
    logline("PIPE %s owner=%s rva=%08llX exec=%d",label,
        name[0]?(base?base+1:name):"(anonymous)",(unsigned long long)(ptr-(uintptr_t)m.AllocationBase),executable(ptr));
}
static void pipe_code(const char *label,uint32_t rva,size_t size) {
    uintptr_t ptr=image+rva;
    logline("PIPE code %s RVA=%08X size=%u",label,rva,(unsigned)size);
    if(!game_executable(ptr) || !readable(ptr,size,false)) {
        logline("PIPE code unavailable %s",label);return;
    }
    for(size_t i=0;i<size;i+=16) {
        char line[16*3+1]={0};
        size_t n=size-i<16?size-i:16;
        for(size_t j=0;j<n;j++) snprintf(line+j*3,4,"%02X ",((const uint8_t*)ptr)[i+j]);
        logline("PIPE bytes %08X %s",rva+(uint32_t)i,line);
    }
}
static void pipeline_probe(void) {
    if(!probeInputPipeline || pipelineProbed) return;
    pipelineProbed=true;
    logline("PIPE start; read only");
    uintptr_t obj=0,vt=0,fn=0,col=0;
    bool present=readptr(image+0x02FC52E8,&obj) && obj;
    bool vtOK=present && readptr(obj,&vt) && vt==image+0x0173C548;
    bool rtti=present && object_type(obj,0x01F47220);
    bool slot=vtOK && readptr(vt+8,&fn);
    logline("PIPE MenuControls obj=%d vtable=%d rtti=%d slot=%d game_exec=%d",present,vtOK,rtti,slot,slot&&game_executable(fn));
    if(vt>=8 && readptr(vt-8,&col) && readable(col,24,false)) {
        const uint32_t *c=(const uint32_t*)col;
        logline("PIPE MenuControls COL sig=%08X offset=%08X type=%08X self=%08X",c[0],c[1],c[3],c[5]);
    }
    if(slot) pipe_owner("MenuControls::ReceiveEvent",fn);
    uintptr_t dispatcher=0,entries=0;
    if(readptr(image+InputDispatcherRVA,&dispatcher) && readable(dispatcher,0x58,false)) {
        uint32_t capacity=*(uint32_t*)(dispatcher+8),count=*(uint32_t*)(dispatcher+0x10);
        logline("PIPE dispatcher sinks=%u capacity=%u",count,capacity);
        if(count && count<=capacity && count<=64 && readptr(dispatcher,&entries) && readable(entries,count*8,false)) {
            for(uint32_t i=0;i<count;i++) {
                uintptr_t sink=0,table=0,cb=0;
                if(!readptr(entries+i*8,&sink) || !readptr(sink,&table) || !readptr(table+8,&cb)) continue;
                char label[60];
                snprintf(label,sizeof label,"sink[%u] vtable",i);pipe_owner(label,table);
                snprintf(label,sizeof label,"sink[%u] callback",i);pipe_owner(label,cb);
            }
        }
    }
    /* VR Address Library 67315, 67242; SKSE SDK generic SendEvent_Internal.
     * PollInputDevices is bounded by the next known entry (67316). */
    pipe_code("PollInputDevices",0x00C519E0,0xE0);
    pipe_code("ControlMap::ProcessButtonEvent",0x00C4DF50,0x80);
    pipe_code("SDK SendEvent_Internal",0x00187CD0,0x80);
    logline("PIPE complete");
}
/* Input pipeline from the live v0.1.9 probe:
 * PollInputDevices loads the queued InputEvent* in RDX, ControlMap* in RCX,
 * calls ProcessButtonEvent, emits the same queue, then resets it.
 * Swap ONLY selected button device IDs before native action resolution.
 * The native mapper owns BSFixedString assignment; no manual string edits.
 * Event queue owns these transient objects and resets them after dispatch.
 * Install at SKSE InputLoaded (PlayerControls ctor), not on the UI worker.
 */
enum { MapCallRVA=0x00C51A39, MapFuncRVA=0x00C4DF50,
       ControlMapRVA=0x02F8AAA0, QueueRVA=0x030A8BB8, RawButtonRTTI=0x01F0B280 };
typedef void (*MapInput)(void*,void*);
static MapInput nativeMap;
typedef struct { uintptr_t event; uint32_t dev,key; bool edge,down; char before[81]; } PreChange;
static bool premapDown[2][4],premapRejected,premapEntered,menuPremapEntered;
static bool player_has_bow(uintptr_t expectedPlayer);
static int gripLastMap=-1;
/* SKSEVR 2.0.12 GameInput.h InputManager::context at 0x60;
 * InputContext::deviceMap has 0x18-byte tArrays of 0x18-byte Mapping
 * records. Read only the gameplay context, Oculus devices 5/6.
 * Never redirect an unfamiliar binding or a grip-touch event. */
static GripAction grip_action(uintptr_t context,uint32_t dev) {
    uintptr_t array=context+0x18u*dev,entries=0;
    if(!readable(array,0x18,false) || !readptr(array,&entries) || !entries) return GripUnknown;
    uint32_t capacity=*(uint32_t*)(array+8),count=*(uint32_t*)(array+0x10);
    if(!count || count>capacity || count>256 || !readable(entries,(size_t)count*0x18,false))
        return GripUnknown;
    GripAction action=GripUnknown;
    for(uint32_t i=0;i<count;++i) {
        uintptr_t entry=entries+(size_t)i*0x18;
        if(*(uint32_t*)(entry+8)!=2) continue;
        char name[81]={0};
        action_name(*(uintptr_t*)entry,name);
        GripAction candidate=!strcmp(name,"Ready Weapon")?GripReadyWeapon:
                             !strcmp(name,"Shout")?GripShout:GripUnknown;
        if(candidate==GripUnknown || (action!=GripUnknown && action!=candidate)) return GripUnknown;
        action=candidate;
    }
    return action;
}
static bool grip_binding_ready(uintptr_t manager) {
    uintptr_t context=0,player=0;
    if(!readptr(image+PlayerRVA,&player) || !player || !player_has_bow(player)) return false;
    GripAction a=GripUnknown,b=GripUnknown;
    if(readptr(manager+0x60,&context) && context) {
        a=grip_action(context,5);b=grip_action(context,6);
    }
    bool ready=grip_pair_allowed(a,b);
    int state=(int)a*3+(int)b;
    if(gripLastMap!=state) {
        logline("GRIPMAP preflight dev5=%d dev6=%d ready=%d (1=Ready Weapon 2=Shout)",a,b,ready);
        gripLastMap=state;
    }
    return ready;
}
static void premap_input(void *self,void *first) {
    if(!nativeMap) return;
    mappedActivateCount=0;
    mappedActivateThread=GetCurrentThreadId();
    bool left,pause;
    uintptr_t manager=0,queue=0,head=0;
    if(!first || !InterlockedCompareExchange(&stickOwned,0,0) ||
       !InterlockedCompareExchange(&active,0,0) || !readmode(&left) || !left ||
       !paused(&pause) || (pause && !premapMenuButtons) ||
       (!pause && !premapButtons && !premapStickClick && !premapGrip) ||
       !readptr(image+ControlMapRVA,&manager) || manager!=(uintptr_t)self ||
       !readptr(image+QueueRVA,&queue) || !queue ||
       !readptr(queue+0x570,&head) || head!=(uintptr_t)first ||
       InterlockedCompareExchange(&premapBusy,1,0)) {
        nativeMap(self,first);return;
    }
    if(pause) {
        if(!menuPremapEntered) {menuPremapEntered=true;logline("MENUMAP active before ControlMap; face buttons only");}
    } else if(!premapEntered) {premapEntered=true;logline("PREMAP active before ControlMap");}
    PreChange changes[32];
    size_t n=0;
    uintptr_t event=(uintptr_t)first;
    bool valid=true;
    for(unsigned i=0;event && i<128;i++) {
        uintptr_t next=0;
        if(!readable(event,0x18,false) || !readptr(event+0x10,&next) || next==event) {
            valid=false;break;
        }
        uint32_t dev=*(uint32_t*)(event+8),type=*(uint32_t*)(event+12);
        if(type==0 && (dev==5 || dev==6) && readable(event,0x38,true)) {
            uint32_t key=*(uint32_t*)(event+0x20);
            if(premap_key_allowed(pause,premapButtons,premapMenuButtons,premapStickClick,premapGrip,key) &&
               (key!=2 || grip_binding_ready(manager))) {
                float value=*(float*)(event+0x30),timer=*(float*)(event+0x34);
                if(!object_type(event,RawButtonRTTI) || !(value>=0.0f && value<=1.1f) || !(timer>=0.0f)) {
                    valid=false;break;
                }
                if(n>=32) {valid=false;break;}
                for(size_t j=0;j<n;j++) if(changes[j].event==event) valid=false;
                if(!valid) break;
                unsigned k=premap_key_index(key),d=dev-5;
                bool down=value>0.05f;
                PreChange c={0};
                c.event=event;c.dev=dev;c.key=key;c.down=down;
                c.edge=down!=premapDown[d][k] || (down && timer==0.0f);
                if(c.edge) action_name(*(uintptr_t*)(event+0x18),c.before);
                changes[n++]=c;
            }
        }
        event=next;
    }
    if(event) valid=false;
    if(!valid) {
        if(!premapRejected) {premapRejected=true;logline("PREMAP rejected event layout/list; no mutation");}
        n=0;
    }
    for(size_t i=0;i<n;i++) {
        PreChange *c=&changes[i];
        unsigned k=premap_key_index(c->key);
        premapDown[c->dev-5][k]=c->down;
        *(uint32_t*)(c->event+8)=c->dev==5?6:5;
    }
    nativeMap(self,first);
    for(size_t i=0;i<n;i++) {
        PreChange *c=&changes[i];
        if(readable(c->event,0x38,false) && object_type(c->event,RawButtonRTTI)) {
            char after[81]={0};action_name(*(uintptr_t*)(c->event+0x18),after);
            if(!pause && c->key==7 && c->dev==6 && *(uint32_t*)(c->event+8)==5 &&
               !strcmp(after,"Activate") && mappedActivateCount<32) {
                mappedActivateEvents[mappedActivateCount++]=c->event;
            }
            if(c->edge) logline("%s key=%02X dev=%u>%u mapped=%s>%s %s",
                    pause?"MENUMAP":c->key==2?"GRIPMAP":"PREMAP",c->key,c->dev,*(uint32_t*)(c->event+8),c->before,after,c->down?"down":"up");
        }
    }
    InterlockedExchange(&premapBusy,0);
}
static void install_premap(void) {
    if(premapAttempted || (!premapButtons && !premapMenuButtons && !premapStickClick && !premapGrip)) return;
    premapAttempted=true;
    /* Compare exact surrounding instructions from the live probe, including
     * original call and callee prologue. Refuse a previously patched call. */
    static const uint8_t context[]={0x48,0x8B,0x15,0x8D,0x71,0x45,0x02,
        0x48,0x8B,0x0D,0x6E,0x90,0x33,0x02,0x48,0x8B,0x92,0x70,0x05,0x00,0x00,
        0xE8,0x12,0xC5,0xFF,0xFF,0x0F,0x28,0xC6};
    static const uint8_t mapPrefix[]={0x48,0x89,0x4C,0x24,0x08,0x53,0x55,0x56,
        0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xEC,0x88,0,0,0};
    uintptr_t site=image+MapCallRVA,target=image+MapFuncRVA,begin=image+0x00C51A24;
    if(!game_executable(site) || !game_executable(target) ||
       !readable(begin,sizeof context,false) || memcmp((void*)begin,context,sizeof context) ||
       !readable(target,sizeof mapPrefix,false) || memcmp((void*)target,mapPrefix,sizeof mapPrefix)) {
        logline("PREMAP signature mismatch; no patch");return;
    }
    if(!trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("PREMAP SKSE branch trampoline unavailable; no patch");return;
    }
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,16);
    if(!stub || !readable((uintptr_t)stub,14,true) || !executable((uintptr_t)stub)) {
        logline("PREMAP executable branch allocation unavailable; no patch");return;
    }
    intptr_t displacement=(intptr_t)stub-(intptr_t)(site+5);
    if(displacement<INT32_MIN || displacement>INT32_MAX) {
        logline("PREMAP branch trampoline out of range; no patch");return;
    }
    /* Absolute indirect JMP (no register clobber); original CALL supplies return address. */
    uint8_t jump[14]={0xFF,0x25,0,0,0,0};
    uintptr_t hook=(uintptr_t)premap_input;
    memcpy(jump+6,&hook,8);memcpy(stub,jump,sizeof jump);
    FlushInstructionCache(GetCurrentProcess(),stub,sizeof jump);
    DWORD prot;
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("PREMAP VirtualProtect failed; no patch");return;
    }
    DWORD ignored;
    if(memcmp((void*)begin,context,sizeof context)) {
        VirtualProtect((void*)site,5,prot,&ignored);
        logline("PREMAP call changed; no patch");return;
    }
    nativeMap=(MapInput)target;
    int32_t rel=(int32_t)displacement;
    memcpy((void*)(site+1),&rel,4);
    FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    if(!VirtualProtect((void*)site,5,prot,&ignored)) logline("PREMAP warning: page protection not restored");
    premapInstalled=true;
    logline("PREMAP installed at PollInputDevices call RVA=%08X; face=%d clicks=%d menuFace=%d grip=%d",MapCallRVA,premapButtons,premapStickClick,premapMenuButtons,premapGrip);
}
/* VR ActivateHandler diagnosis. Slot 4 was a no-op and swapping the
 * physical device in CanProcess caused rejection in v0.2.1.
 * Keep the v0.2.0 mapped event unchanged; trace native eligibility and
 * inspect remaining virtual functions without invoking unknown ABIs.
 */
enum { ActivateRTTI=0x01F0B5E0, ActivateVtable=0x016F22E8 };
typedef bool (*ActivateCan)(void*,void*);
typedef void (*ActivateProcess)(void*,void*,void*);
static ActivateProcess nativeActivateProcess;
static ActivateCan nativeActivateCan;
static uintptr_t activateAction;
static bool actGateAttempted;
static bool interactionRight, targetHookAttempted,fixInteractionHUD,hudRoleAttempted,probeInteractionHUD,interactionHUDProbed,probeHUDTargetReaders,hudTargetReadersProbed;
static volatile LONG targetHookInstalled,targetHookSeen,hudRoleSeen,hudTextSeen;
static bool fixHUDTargetReader,hudTextAttempted;
static bool probeHUDPlacement,hudPlacementProbed;
static bool fixHUDAnchor,hudAnchorAttempted,probeHUDGlyph,hudGlyphProbed;
static volatile LONG hudAnchorPending,hudAnchorSeen,hudAnchorSkipped;
static bool fixHUDGlyph,hudGlyphAttempted;
static volatile LONG hudGlyphSeen,hudGlyphSkipped;
/* Only the auto-owned bow mode; preserve native role fields globally.
 * Role fields were observed as main=0/offhand=1 with bow, 1/0 with sword. */
static bool right_pointing_active_for(bool anchor) {
    bool left=false,pause=true;
    uintptr_t player=0;
    uint32_t roles[2];
    if(!interactionRight || !InterlockedCompareExchange(&targetHookInstalled,0,0) ||
       !activateRoleReady || !activateHandlerVerified || !premapInstalled ||
       !InterlockedCompareExchange(&active,0,0) ||
       (!InterlockedCompareExchange(&stickOwned,0,0) &&
        !(anchor && InterlockedCompareExchange(&hudAnchorPending,0,0))) ||
       !readmode(&left) || !left || !paused(&pause) || pause ||
       !readptr(image+PlayerRVA,&player) || !player || !player_has_bow(player) ||
       !readable(player+0x6D4,sizeof roles,false)) return false;
    memcpy(roles,(void*)(player+0x6D4),sizeof roles);
    return roles[0]==0 && roles[1]==1;
}
static bool right_pointing_active(void) {return right_pointing_active_for(false);}
typedef uint32_t (*DeviceRoleConvert)(uint32_t);
static DeviceRoleConvert nativeSecondaryRole;
/* The native PickCrosshairReference loop skips an offhand raycast
 * unless a separate eligibility test succeeds. Return the native
 * non-hand sentinel only at this call site to allow BOTH hand rays.
 * Do not patch the eligibility function or change player role fields. */
static uint32_t target_secondary_hook(uint32_t role) {
    uint32_t original=nativeSecondaryRole(role);
    bool enabled=right_pointing_active();
    uint32_t result=target_secondary_role(original,enabled);
    if(result!=original && !InterlockedExchange(&targetHookSeen,1))
        logline("TARGETFIX secondary ray enabled; native=%u returned=%u",original,result);
    return result;
}
static void install_target_hook(void) {
    if(!interactionRight || targetHookAttempted) return;
    targetHookAttempted=true;
    const uintptr_t begin=image+0x006D2D71,site=image+0x006D2D84,target=image+0x00C4C340;
    static const uint8_t context[]={
        0x83,0xFF,0x01,0x76,0x05,0x45,0x32,0xED,0xEB,0x18,0x41,0xB5,0x01,0x8B,0x8E,0xD8,
        0x06,0x00,0x00,0xE8,0xB7,0x95,0x57,0x00,0x3B,0xF8,0x75,0x06,0x41,0x0F,0xB6,0xDD,
        0xEB,0x02,0x32,0xDB,0x8B,0xCF,0xE8,0x34,0x72,0x01,0x00,0x84,0xDB,0x74,0x08,0x84,
        0xC0,0x0F,0x84,0x45,0x03,0x00,0x00};
    static const uint8_t converter[]={
        0x85,0xC9,0x74,0x11,0x83,0xF9,0x01,0x74,0x06,0xB8,0x04,0x00,0x00,0x00,0xC3,0xB8,
        0x01,0x00,0x00,0x00,0xC3,0x33,0xC0,0xC3};
    if(!game_executable(begin) || !game_executable(target) ||
       !readable(begin,sizeof context,false) || memcmp((void*)begin,context,sizeof context) ||
       !readable(target,sizeof converter,false) || memcmp((void*)target,converter,sizeof converter) ||
       !trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("TARGETFIX preflight failed; native interaction retained");return;
    }
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,16);
    if(!stub || !readable((uintptr_t)stub,14,true) || !executable((uintptr_t)stub)) {
        logline("TARGETFIX branch allocation failed; no patch");return;
    }
    intptr_t displacement=(intptr_t)stub-(intptr_t)(site+5);
    if(displacement<INT32_MIN || displacement>INT32_MAX) {
        logline("TARGETFIX branch out of range; no patch");return;
    }
    uint8_t jump[14]={0xFF,0x25,0,0,0,0};
    uintptr_t hook=(uintptr_t)target_secondary_hook;
    memcpy(jump+6,&hook,8);memcpy(stub,jump,sizeof jump);
    FlushInstructionCache(GetCurrentProcess(),stub,sizeof jump);
    DWORD prot,ignored;
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("TARGETFIX VirtualProtect failed; no patch");return;
    }
    if(memcmp((void*)begin,context,sizeof context)) {
        VirtualProtect((void*)site,5,prot,&ignored);
        logline("TARGETFIX call changed; no patch");return;
    }
    nativeSecondaryRole=(DeviceRoleConvert)target;
    int32_t rel=(int32_t)displacement;
    memcpy((void*)(site+1),&rel,4);
    FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    if(!VirtualProtect((void*)site,5,prot,&ignored)) logline("TARGETFIX protection restore warning");
    InterlockedExchange(&targetHookInstalled,1);
    logline("TARGETFIX installed on secondary ray call 006D2D84");
}
/* Same converter, separate call site. Only the primary-device
 * comparison that governs crosshair notifications is redirected.
 * No global role field, HUD string or target handle is modified. */
static DeviceRoleConvert nativeHUDRole;
static uint32_t hud_primary_hook(uint32_t role) {
    uint32_t original=nativeHUDRole(role);
    uint32_t result=target_hud_role(original,right_pointing_active());
    if(result!=original && !InterlockedExchange(&hudRoleSeen,1))
        logline("HUDFIX primary notification role %u>%u",original,result);
    return result;
}
static void install_hud_role_hook(void) {
    if(!fixInteractionHUD || !interactionRight || hudRoleAttempted) return;
    hudRoleAttempted=true;
    if(!InterlockedCompareExchange(&targetHookInstalled,0,0)) {
        logline("HUDFIX skipped: targeting hook unavailable");return;
    }
    const uintptr_t begin=image+0x006D2FDC,site=image+0x006D2FEB,target=image+0x00C4C340;
    static const uint8_t context[]={
        0xE8,0x3F,0x97,0x57,0x00,0x84,0xC0,0x74,0x0F,0x8B,0x8E,0xD4,0x06,0x00,0x00,0xE8,
        0x50,0x93,0x57,0x00,0x3B,0xF8,0xEB,0x03,0x83,0xFF,0x02,0x0F,0x94,0xC0,0x48,0x63,
        0xCF,0x42,0x0F,0xB6,0x8C,0x31,0x84,0x00,0x00,0x00,0x84,0xC0,0x74,0x68};
    static const uint8_t converter[]={
        0x85,0xC9,0x74,0x11,0x83,0xF9,0x01,0x74,0x06,0xB8,0x04,0x00,0x00,0x00,0xC3,0xB8,
        0x01,0x00,0x00,0x00,0xC3,0x33,0xC0,0xC3};
    if(!game_executable(begin) || !game_executable(target) ||
       !readable(begin,sizeof context,false) || memcmp((void*)begin,context,sizeof context) ||
       !readable(target,sizeof converter,false) || memcmp((void*)target,converter,sizeof converter) ||
       !trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("HUDFIX preflight failed; existing HUD retained");return;
    }
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,16);
    if(!stub || !readable((uintptr_t)stub,14,true) || !executable((uintptr_t)stub)) {
        logline("HUDFIX branch allocation failed; no patch");return;
    }
    intptr_t displacement=(intptr_t)stub-(intptr_t)(site+5);
    if(displacement<INT32_MIN || displacement>INT32_MAX) {
        logline("HUDFIX branch out of range; no patch");return;
    }
    uint8_t jump[14]={0xFF,0x25,0,0,0,0};
    uintptr_t hook=(uintptr_t)hud_primary_hook;
    memcpy(jump+6,&hook,8);memcpy(stub,jump,sizeof jump);
    FlushInstructionCache(GetCurrentProcess(),stub,sizeof jump);
    DWORD prot,ignored;
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("HUDFIX VirtualProtect failed; no patch");return;
    }
    if(memcmp((void*)begin,context,sizeof context)) {
        VirtualProtect((void*)site,5,prot,&ignored);
        logline("HUDFIX call changed; no patch");return;
    }
    nativeHUDRole=(DeviceRoleConvert)target;
    int32_t rel=(int32_t)displacement;
    memcpy((void*)(site+1),&rel,4);
    FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    if(!VirtualProtect((void*)site,5,prot,&ignored)) logline("HUDFIX protection restore warning");
    logline("HUDFIX installed at 006D2FEB");
}
/* Separate target reader: the selected device indexes CrosshairPickData
 * handles before resolving a reference and allocating an interface message.
 * Redirect only this call and leave the headset path and global roles alone. */
static DeviceRoleConvert nativeHUDTextRole;
static uint32_t hud_text_hook(uint32_t role) {
    uint32_t original=nativeHUDTextRole(role);
    uint32_t result=target_hud_role(original,right_pointing_active());
    if(result!=original && !InterlockedExchange(&hudTextSeen,1))
        logline("HUDTEXT target reader role %u>%u",original,result);
    return result;
}
static void install_hud_text_hook(void) {
    if(!fixHUDTargetReader || !interactionRight || hudTextAttempted) return;
    hudTextAttempted=true;
    if(!InterlockedCompareExchange(&targetHookInstalled,0,0)) {
        logline("HUDTEXT skipped: targeting hook unavailable");return;
    }
    const uintptr_t begin=image+0x006D3213,site=image+0x006D3222,target=image+0x00C4C340;
    static const uint8_t context[]={
        0xE8,0x08,0x95,0x57,0x00,0x84,0xC0,0x74,0x0D,0x8B,0x8F,0xD4,0x06,0x00,0x00,0xE8,
        0x19,0x91,0x57,0x00,0xEB,0x05,0xB8,0x02,0x00,0x00,0x00,0x48,0x63,0xF0,0x48,0x8B,
        0x05,0x88,0x2E,0x8F,0x02,0x8B,0x4C,0xB0,0x04,0x89,0x4D,0x50,0x45,0x33,0xFF,0x4C,
        0x89,0x7D,0xB8,0x48,0x8D,0x55,0xB8,0x48,0x8D,0x4D,0x50,0xE8,0xFD,0xFD,0xA6,0xFF,
        0x90};
    static const uint8_t converter[]={
        0x85,0xC9,0x74,0x11,0x83,0xF9,0x01,0x74,0x06,0xB8,0x04,0x00,0x00,0x00,0xC3,0xB8,
        0x01,0x00,0x00,0x00,0xC3,0x33,0xC0,0xC3};
    if(!game_executable(begin) || !game_executable(target) ||
       !readable(begin,sizeof context,false) || memcmp((void*)begin,context,sizeof context) ||
       !readable(target,sizeof converter,false) || memcmp((void*)target,converter,sizeof converter) ||
       !trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("HUDTEXT preflight failed; existing HUD retained");return;
    }
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,16);
    if(!stub || !readable((uintptr_t)stub,14,true) || !executable((uintptr_t)stub)) {
        logline("HUDTEXT branch allocation failed; no patch");return;
    }
    intptr_t displacement=(intptr_t)stub-(intptr_t)(site+5);
    if(displacement<INT32_MIN || displacement>INT32_MAX) {
        logline("HUDTEXT branch out of range; no patch");return;
    }
    uint8_t jump[14]={0xFF,0x25,0,0,0,0};
    uintptr_t hook=(uintptr_t)hud_text_hook;
    memcpy(jump+6,&hook,8);memcpy(stub,jump,sizeof jump);
    FlushInstructionCache(GetCurrentProcess(),stub,sizeof jump);
    DWORD prot,ignored;
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("HUDTEXT VirtualProtect failed; no patch");return;
    }
    if(memcmp((void*)begin,context,sizeof context)) {
        VirtualProtect((void*)site,5,prot,&ignored);
        logline("HUDTEXT call changed; no patch");return;
    }
    nativeHUDTextRole=(DeviceRoleConvert)target;
    int32_t rel=(int32_t)displacement;
    memcpy((void*)(site+1),&rel,4);
    FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    if(!VirtualProtect((void*)site,5,prot,&ignored)) logline("HUDTEXT protection restore warning");
    logline("HUDTEXT installed at 006D3222");
}
/* Scoped extension of SetTransform's native comparison. No global
 * role writes or manual scene graph mutation. Original native code
 * performs attachment and transform using the selected node. */
static bool hud_anchor_right(uintptr_t expectedPlayer) {
    uintptr_t player=0,node=0;
    bool enabled=right_pointing_active_for(true) &&
        readptr(image+PlayerRVA,&player) && player==expectedPlayer &&
        readptr(player+0x4F8,&node) && node && readable(node,0x38,false);
    if(enabled) {
        if(!InterlockedExchange(&hudAnchorSeen,1))
            logline("HUDANCHOR native left branch redirected to right node");
    } else if(!InterlockedExchange(&hudAnchorSkipped,1)) {
        logline("HUDANCHOR native left branch retained (conditions not met)");
    }
    return enabled;
}
static void install_hud_anchor_hook(void) {
    if(!fixHUDAnchor || !fixHUDTargetReader || !interactionRight || hudAnchorAttempted) return;
    hudAnchorAttempted=true;
    if(!InterlockedCompareExchange(&targetHookInstalled,0,0) || !nativeHUDTextRole) {
        logline("HUDANCHOR skipped: target reader unavailable");return;
    }
    const uintptr_t begin=image+0x0053EA60,site=image+0x0053EA70;
    static const uint8_t context[]={
        0xE8,0xBB,0xDC,0x70,0x00,0x84,0xC0,0x48,0x8B,0x05,0x82,0xCF,0xAA,0x02,0x74,0x1B,
        0x83,0xB8,0xD4,0x06,0x00,0x00,0x00,0x75,0x09,0x48,0x8B,0x88,0x90,0x04,0x00,0x00,
        0xEB,0x10,0x48,0x8B,0x88,0xF8,0x04,0x00,0x00,0xEB,0x07,0x48,0x8B,0x88,0x70,0x05,
        0x00,0x00,0x48,0x85,0xC9,0x0F,0x84,0x6A,0x01,0x00,0x00};
    uintptr_t fn=0,col=0;
    if(!readptr(image+0x016AD650+0x0D*8,&fn) || fn!=image+0x0053EA10 ||
       !readptr(image+0x016AD650-8,&col) || col!=image+0x0195D690 ||
       !readable(col,24,false) || ((uint32_t*)col)[3]!=0x01EFE408 ||
       !game_executable(begin) || !readable(begin,sizeof context,false) ||
       memcmp((void*)begin,context,sizeof context) ||
       !trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("HUDANCHOR preflight failed; native placement retained");return;
    }
    uint8_t body[192];size_t size=make_anchor_stub(body,(uintptr_t)hud_anchor_right);
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,(size+15)&~(size_t)15);
    if(!stub || !readable((uintptr_t)stub,size,true) || !executable((uintptr_t)stub)) {
        logline("HUDANCHOR branch allocation failed");return;
    }
    intptr_t delta=(intptr_t)stub-(intptr_t)(site+5);
    if(delta<INT32_MIN || delta>INT32_MAX) {logline("HUDANCHOR branch out of range");return;}
    memcpy(stub,body,size);FlushInstructionCache(GetCurrentProcess(),stub,size);
    uint8_t patch[7]={0xE8,0,0,0,0,0x90,0x90};
    int32_t rel=(int32_t)delta;memcpy(patch+1,&rel,4);
    DWORD prot,ignored;
    if(!VirtualProtect((void*)site,sizeof patch,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("HUDANCHOR VirtualProtect failed");return;
    }
    if(memcmp((void*)begin,context,sizeof context)) {
        VirtualProtect((void*)site,sizeof patch,prot,&ignored);
        logline("HUDANCHOR code changed; no patch");return;
    }
    memcpy((void*)site,patch,sizeof patch);
    FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof patch);
    if(!VirtualProtect((void*)site,sizeof patch,prot,&ignored)) logline("HUDANCHOR protection restore warning");
    logline("HUDANCHOR installed at 0053EA70");
}
/* The WSActivateRollover show handler has three controller-specific
 * string pairs. Each chooses the right/dominant glyph on ZF=1.
 * Retain its strings and native SWF call; only supply the effective
 * handedness for these three comparisons. */
static bool hud_glyph_left(uint32_t native) {
    if(native==0) return false;
    if(native==1 && right_pointing_active_for(true)) {
        if(!InterlockedExchange(&hudGlyphSeen,1))
            logline("HUDGLYPHFIX native left glyph redirected to right");
        return false;
    }
    if(native==1 && !InterlockedExchange(&hudGlyphSkipped,1))
        logline("HUDGLYPHFIX left glyph retained (conditions not met)");
    return true;
}
static void install_hud_glyph_hook(void) {
    if(!fixHUDGlyph || !interactionRight || !fixHUDTargetReader || hudGlyphAttempted) return;
    hudGlyphAttempted=true;
    if(!InterlockedCompareExchange(&targetHookInstalled,0,0) || !nativeHUDTextRole) {
        logline("HUDGLYPHFIX skipped: target reader unavailable");return;
    }
    static const uint32_t sites[]={0x0053F057,0x0053F0BA,0x0053F101};
    static const uint8_t contexts[3][28]={
        {0x48,0x8D,0x55,0x28,0x48,0x8D,0x45,0x30,0x40,0x38,0x35,0x1A,0x27,0x93,0x01,0x48,0x0F,0x44,0xD0,0x48,0x8D,0x4D,0x20,0xE8,0xE5,0xEC,0x72,0x00},
        {0x48,0x8D,0x55,0x28,0x48,0x8D,0x45,0x30,0x80,0x3D,0xB7,0x26,0x93,0x01,0x00,0x48,0x0F,0x44,0xD0,0x48,0x8D,0x4D,0x20,0xE8,0x82,0xEC,0x72,0x00},
        {0x48,0x8D,0x55,0x28,0x48,0x8D,0x45,0x30,0x80,0x3D,0x70,0x26,0x93,0x01,0x00,0x48,0x0F,0x44,0xD0,0x48,0x8D,0x4D,0x20,0xE8,0x3B,0xEC,0x72,0x00}};
    if(!trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("HUDGLYPHFIX trampoline unavailable");return;
    }
    for(unsigned i=0;i<3;i++) {
        uintptr_t begin=image+sites[i]-8;
        if(!game_executable(begin) || !readable(begin,sizeof contexts[i],false) ||
           memcmp((void*)begin,contexts[i],sizeof contexts[i])) {
            logline("HUDGLYPHFIX signature mismatch at %08X; none patched",sites[i]);return;
        }
    }
    uint8_t body[192];size_t size=make_glyph_stub(body,image+LeftHandedRVA,(uintptr_t)hud_glyph_left);
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,(size+15)&~(size_t)15);
    if(!stub || !readable((uintptr_t)stub,size,true) || !executable((uintptr_t)stub)) {
        logline("HUDGLYPHFIX branch allocation failed");return;
    }
    uint8_t patches[3][7];
    for(unsigned i=0;i<3;i++) {
        intptr_t delta=(intptr_t)stub-(intptr_t)(image+sites[i]+5);
        if(delta<INT32_MIN || delta>INT32_MAX) {logline("HUDGLYPHFIX branch out of range");return;}
        int32_t rel=(int32_t)delta;
        patches[i][0]=0xE8;memcpy(patches[i]+1,&rel,4);
        patches[i][5]=0x90;patches[i][6]=0x90;
    }
    memcpy(stub,body,size);FlushInstructionCache(GetCurrentProcess(),stub,size);
    uintptr_t first=image+sites[0];size_t span=sites[2]-sites[0]+7;
    DWORD prot,ignored;
    if(!VirtualProtect((void*)first,span,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("HUDGLYPHFIX VirtualProtect failed");return;
    }
    for(unsigned i=0;i<3;i++) {
        if(memcmp((void*)(image+sites[i]-8),contexts[i],sizeof contexts[i])) {
            VirtualProtect((void*)first,span,prot,&ignored);
            logline("HUDGLYPHFIX context changed; none patched");return;
        }
    }
    for(unsigned i=0;i<3;i++) memcpy((void*)(image+sites[i]),patches[i],7);
    FlushInstructionCache(GetCurrentProcess(),(void*)first,span);
    if(!VirtualProtect((void*)first,span,prot,&ignored)) logline("HUDGLYPHFIX protection restore warning");
    logline("HUDGLYPHFIX installed at 0053F057/0053F0BA/0053F101");
}
/* Full observed native function, not merely the caller. Fail closed if
 * another plugin changes the body. This comparator reads PlayerCharacter
 * +0x6D8 (hand role per CommonLibSSE-NG VR PlayerCharacter.h) and compares
 * the result of its input hand helper. */
static const uint8_t activationBlockerBytes[]={
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0x05,0xA3,0x2B,0x94,0x02,0x48,0x8B,0xCA,
    0x8B,0x98,0xD8,0x06,0x00,0x00,0xE8,0x25,0x35,0x5A,0x00,0x3B,0xD8,0x0F,0x94,0xC0,
    0x48,0x83,0xC4,0x20,0x5B,0xC3};
static bool activation_blocker_verified(void) {
    uintptr_t at=image+0x006A8E40;
    return game_executable(at) && readable(at,sizeof activationBlockerBytes,false) &&
           !memcmp((void*)at,activationBlockerBytes,sizeof activationBlockerBytes);
}
static bool activation_hand_helper_verified(void) {
    static const uint8_t bytes[]={
        0x8B,0x41,0x08,0x48,0x8B,0xD1,0x83,0xE8,0x03,0x83,0xF8,0x05,0x77,0x11,0x48,0x8B,
        0x0D,0x1B,0xF6,0x39,0x02,0x8B,0x52,0x28,0x48,0x8B,0x01,0x48,0xFF,0x60,0x78,0xB8,
        0x03,0x00,0x00,0x00,0xC3};
    uintptr_t at=image+0x00C4C380;
    return game_executable(at) && readable(at,sizeof bytes,false) && !memcmp((void*)at,bytes,sizeof bytes);
}
static bool mapped_activation(uintptr_t event) {
    if(mappedActivateThread!=GetCurrentThreadId() || mappedActivateCount>32) return false;
    for(size_t i=0;i<mappedActivateCount;i++) if(mappedActivateEvents[i]==event) return true;
    return false;
}
typedef bool (*ActivateGate)(void*,void*);
static ActivateGate nativeActivateGate;
static bool activate_gate_probe(void *player,void *ev) {
    /* Native result is evaluated once. We override only the confirmed
     * hand-role rejection at this call site; CanProcess continues its
     * native action checks, and all other callers remain unchanged. */
    bool result=nativeActivateGate(player,ev);
    uintptr_t event=(uintptr_t)ev;
    bool left=false;
    if((traceActivate || fixActivate) && activateAction && InterlockedCompareExchange(&active,0,0) &&
       readable(event,0x38,false) && *(uint32_t*)(event+12)==0 &&
       *(uintptr_t*)(event+0x18)==activateAction && object_type(event,RawButtonRTTI) &&
       readmode(&left)) {
        uint32_t dev=*(uint32_t*)(event+8),key=*(uint32_t*)(event+0x20);
        float value=*(float*)(event+0x30),timer=*(float*)(event+0x34);
        bool tracked=(dev==5 || dev==6) && key==7;
        bool edge=tracked && ((value>0.05f && timer==0.0f) || value==0.0f);
        bool mapped=tracked && mapped_activation(event);
        bool pause=true;
        bool eligible=fixActivate && result && left && dev==5 && key==7 && mapped &&
            activateHandlerVerified && premapInstalled && InterlockedCompareExchange(&stickOwned,0,0) &&
            paused(&pause) && !pause && value>=0.0f && value<=1.1f && timer>=0.0f &&
            activation_blocker_verified() && player_has_bow((uintptr_t)player);
        bool adjusted=activation_reject(result,eligible);
        if(edge && (traceActivate || result!=adjusted)) {
            logline("ACTGATE native blocker left=%d dev=%u key=%02X value=%.3f timer=%.3f reject=%d",
                    left,dev,key,value,timer,result);
            if(result!=adjusted)
                logline("ACTFIX mapped A hand-role check native=%d returned=%d",result,adjusted);
        }
        return adjusted;
    }
    return result;
}
static void install_act_gate_probe(void) {
    if((!traceActivate && !fixActivate) || actGateAttempted) return;
    actGateAttempted=true;
    /* Runtime bytes captured by v0.2.1: two conditional checks followed
     * by a direct call to the PlayerCharacter method; true => reject. */
    static const uint8_t context[]={
        0x40,0x57,0x48,0x83,0xEC,0x20,0x48,0x8B,0xFA,0xE8,0x72,0x8B,0x51,0x00,0x84,0xC0,
        0x74,0x24,0x80,0x3D,0x07,0x1E,0x79,0x01,0x00,0x75,0x1B,0x48,0x8B,0x0D,0x2E,0x7E,
        0x8B,0x02,0x48,0x8B,0xD7,0xE8,0x76,0x52,0xF7,0xFF,0x84,0xC0,0x74,0x08,0x32,0xC0};
    uintptr_t begin=image+0x00733BA0,site=image+0x00733BC5,target=image+0x006A8E40;
    if(!game_executable(begin) || !game_executable(target) ||
       !readable(begin,sizeof context,false) || memcmp((void*)begin,context,sizeof context)) {
        logline("ACTGATE signature mismatch; no patch");return;
    }
    if(!trampoline || trampoline->interfaceVersion<1 || !trampoline->AllocateFromBranchPool) {
        logline("ACTGATE no SKSE branch trampoline; no patch");return;
    }
    void *stub=trampoline->AllocateFromBranchPool(pluginHandle,16);
    if(!stub || !readable((uintptr_t)stub,14,true) || !executable((uintptr_t)stub)) {
        logline("ACTGATE no executable branch allocation; no patch");return;
    }
    intptr_t displacement=(intptr_t)stub-(intptr_t)(site+5);
    if(displacement<INT32_MIN || displacement>INT32_MAX) {
        logline("ACTGATE branch out of range; no patch");return;
    }
    uint8_t jump[14]={0xFF,0x25,0,0,0,0};
    uintptr_t hook=(uintptr_t)activate_gate_probe;
    memcpy(jump+6,&hook,8);memcpy(stub,jump,sizeof jump);
    FlushInstructionCache(GetCurrentProcess(),stub,sizeof jump);
    DWORD prot,ignored;
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&prot)) {
        logline("ACTGATE VirtualProtect failed; no patch");return;
    }
    if(memcmp((void*)begin,context,sizeof context)) {
        VirtualProtect((void*)site,5,prot,&ignored);
        logline("ACTGATE call changed; no patch");return;
    }
    nativeActivateGate=(ActivateGate)target;
    int32_t rel=(int32_t)displacement;
    memcpy((void*)(site+1),&rel,4);
    FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    if(!VirtualProtect((void*)site,5,prot,&ignored)) logline("ACTGATE warning page protection not restored");
    logline("ACTGATE installed; call=00733BC5 target=006A8E40; FixActivate=%d; blocker verified=%d",fixActivate,activation_blocker_verified());
}
/* Scope the experimental hand/role flag correction to the two
 * validated ActivateHandler functions. Do not touch shared device IDs,
 * raw input, global handedness, or other handlers. */
typedef struct {bool changed; uint32_t original,target;} RoleChange;
/* BSOpenVR virtual slot 0D: GetTrackedDeviceIndexForHand.
 * Validate the exact live Skyrim VR 1.4.15 wrapper from v027 before
 * calling it. It tail-calls IVRSystem's controller-role index query.
 * Query current IDs on the input thread; no cross-frame calibration. */
typedef uint32_t (*TrackedHandIndex)(void *,uint32_t);
static bool query_hand_ids(HandIds *out) {
    static const uint8_t signature[]={
        0x48,0x8B,0x89,0x08,0x02,0x00,0x00,0x85,0xD2,0x74,0x20,0x83,0xFA,0x01,0x74,0x0C,
        0x48,0x8B,0x01,0x33,0xD2,0x48,0xFF,0xA0,0x90,0x00,0x00,0x00,0x48,0x8B,0x01,0xBA,
        0x02,0x00,0x00,0x00,0x48,0xFF,0xA0,0x90,0x00,0x00,0x00,0x48,0x8B,0x01,0xBA,0x01,
        0x00,0x00,0x00,0x48,0xFF,0xA0,0x90,0x00,0x00,0x00
    };
    uintptr_t vr=0,vt=0,fn=0,system=0,sysvt=0,method=0,check=0;
    *out=(HandIds){{UINT32_MAX,UINT32_MAX}};
    if(!readptr(image+0x02FEB9B0,&vr) || !vr || !readptr(vr,&vt) ||
       !readptr(vt+0x68,&fn) || fn!=image+0x00C53DF0 ||
       !game_executable(fn) || !readable(fn,sizeof signature,false) ||
       memcmp((void*)fn,signature,sizeof signature) ||
       !readptr(vr+0x208,&system) || !system || !readptr(system,&sysvt) ||
       !readptr(sysvt+0x90,&method) || !executable(method)) return false;
    TrackedHandIndex get=(TrackedHandIndex)fn;
    out->id[HandLeft]=get((void*)vr,0);
    if(!readptr(vr+0x208,&check) || check!=system ||
       !readptr(system,&check) || check!=sysvt ||
       !readptr(sysvt+0x90,&check) || check!=method) return false;
    out->id[HandRight]=get((void*)vr,1);
    return hand_valid(out);
}
static RoleChange activation_role_prepare(uintptr_t event,bool forProcess) {
    RoleChange c={0};
    bool left=false,pause=true;
    uintptr_t player=0;
    if(!activateRoleFix || !activateRoleReady || !activateHandlerVerified ||
       !premapInstalled || !InterlockedCompareExchange(&active,0,0) ||
       !InterlockedCompareExchange(&stickOwned,0,0) ||
       !readmode(&left) || !left || !paused(&pause) || pause ||
       !mapped_activation(event) || !readable(event,0x38,true) ||
       !object_type(event,RawButtonRTTI) ||
       *(uint32_t*)(event+12)!=0 || *(uint32_t*)(event+8)!=5 ||
       *(uint32_t*)(event+0x20)!=7 || *(uintptr_t*)(event+0x18)!=activateAction ||
       *(uint32_t*)(event+0x2C)!=0 ||
       !activation_hand_helper_verified() || !activation_blocker_verified() ||
       !readptr(image+PlayerRVA,&player) || !player_has_bow(player)) return c;
    float value=*(float*)(event+0x30),timer=*(float*)(event+0x34);
    if(!(value>=0.0f && value<=1.1f && timer>=0.0f)) return c;
    c.original=*(uint32_t*)(event+0x28);
    HandIds ids;
    bool queried=query_hand_ids(&ids);
    bool redirect=queried && hand_redirect(&ids,c.original,&c.target);
    if((value>0.05f && timer==0.0f) || value==0.0f)
        logline("ACTID native left=%u right=%u event=%u valid=%d redirect=%d",
                ids.id[HandLeft],ids.id[HandRight],c.original,queried,redirect);
    if(!redirect) return c;
    if(forProcess && right_pointing_active()) {
        if((value>0.05f && timer==0.0f) || value==0.0f)
            logline("TARGETFIX ProcessButton uses physical right=%u; CanProcess remains compensated",c.original);
        return c;
    }
    *(uint32_t*)(event+0x28)=c.target;
    c.changed=true;return c;
}
static void activation_role_restore(uintptr_t event,RoleChange c) {
    if(c.changed) *(uint32_t*)(event+0x28)=c.original;
}
/* Read-only observation. CommonLibSSE-NG VR CrosshairPickData:
 * target[3] at +04, targetActor[3] at +10, grabPickRef[3] at +1C.
 * VR Address Library ID 515446 -> 02FC60C0. Never resolve or write
 * handles; they are only logged on the input edge before processing. */
static void interaction_snapshot(bool left,uint32_t role,float value,float timer) {
    uintptr_t pick=0;
    uint32_t refs[9];
    if(!readptr(image+0x02FC60C0,&pick) || !pick ||
       !readable(pick+4,sizeof refs,false)) {
        logline("PICKPROBE unavailable; leftMode=%d",left);return;
    }
    memcpy(refs,(void*)(pick+4),sizeof refs);
    uintptr_t player=0;
    uint32_t roles[2]={UINT32_MAX,UINT32_MAX};
    if(readptr(image+PlayerRVA,&player) && player && readable(player+0x6D4,sizeof roles,false))
        memcpy(roles,(void*)(player+0x6D4),sizeof roles);
    logline("TARGETSTATE mode=%d tracked=%u role6D4=%u role6D8=%u value=%.3f",left,role,roles[0],roles[1],value);
    logline("PICKPROBE leftMode=%d tracked=%u value=%.3f timer=%.3f target L=%08X R=%08X H=%08X actor L=%08X R=%08X H=%08X grab L=%08X R=%08X H=%08X",
            left,role,value,timer,refs[0],refs[1],refs[2],refs[3],refs[4],refs[5],refs[6],refs[7],refs[8]);
}
static void activate_process_hook(void *self,void *ev,void *data) {
    uintptr_t event=(uintptr_t)ev,obj=(uintptr_t)self;
    bool tracked=false,left=false,edge=false;
    uint32_t flags=0;
    float value=0,timer=0;
    uint32_t before=0,after=0;
    if((traceActivate || activateRoleFix) && InterlockedCompareExchange(&active,0,0) &&
       readable(event,0x38,false) && *(uint32_t*)(event+12)==0 &&
       *(uintptr_t*)(event+0x18)==activateAction && object_type(event,RawButtonRTTI) &&
       (*(uint32_t*)(event+8)==5 || *(uint32_t*)(event+8)==6) &&
       *(uint32_t*)(event+0x20)==7 && readmode(&left)) {
        tracked=true;flags=*(uint32_t*)(event+0x28);
        value=*(float*)(event+0x30);timer=*(float*)(event+0x34);
        edge=(value>0.05f && timer==0.0f) || value==0.0f;
        if(readable(obj+0x60,4,false)) memcpy(&before,(void*)(obj+0x60),4);
    }
    if(probeInteraction && tracked && edge) interaction_snapshot(left,flags,value,timer);
    RoleChange change=activation_role_prepare(event,true);
    nativeActivateProcess(self,ev,data);
    activation_role_restore(event,change);
    if(tracked && edge) {
        if(readable(obj+0x60,4,false)) memcpy(&after,(void*)(obj+0x60),4);
        logline("ACTPROCESS left=%d mapped=%d role=%u>%u value=%.3f timer=%.3f state60-63=%08X>%08X",
                left,mapped_activation(event),flags,change.changed?change.target:flags,value,timer,before,after);
    }
}
static bool activate_can_hook(void *self,void *ev) {
    uintptr_t event=(uintptr_t)ev;
    bool left=false,tracked=false,mapped=false;
    uint32_t dev=0,key=0,flags=0,extra=0;
    float value=0,timer=0;
    if(traceActivate && InterlockedCompareExchange(&active,0,0) &&
       readable(event,0x38,false) && *(uint32_t*)(event+12)==0 &&
       *(uintptr_t*)(event+0x18)==activateAction && object_type(event,RawButtonRTTI) &&
       readmode(&left)) {
        dev=*(uint32_t*)(event+8);key=*(uint32_t*)(event+0x20);
        flags=*(uint32_t*)(event+0x28);extra=*(uint32_t*)(event+0x2C);
        value=*(float*)(event+0x30);timer=*(float*)(event+0x34);
        tracked=(dev==5 || dev==6) && key==7 && ((value>0.05f && timer==0.0f) || value==0.0f);
        if(mappedActivateThread==GetCurrentThreadId())
            for(size_t i=0;i<mappedActivateCount;i++) if(mappedActivateEvents[i]==event) mapped=true;
    }
    RoleChange change=activation_role_prepare(event,false);
    bool result=nativeActivateCan(self,ev);
    activation_role_restore(event,change);
    if(tracked && change.changed) logline("ACTROLE CanProcess flags=%u>%u; native can=%d",change.original,change.target,result);
    if(tracked) {
        uintptr_t a=image+0x01E717A8,b=image+0x01EC59C0;
        int gate1=readable(a,1,false)?*(volatile uint8_t*)a:-1;
        int gate2=readable(b,1,false)?*(volatile uint8_t*)b:-1;
        logline("ACTGATE flags left=%d mapped=%d gate1=%d gate2=%d can=%d",left,mapped,gate1,gate2,result);
    }
    if(tracked) logline("ACTIVATE CanProcess left=%d dev=%u key=%02X mapped=%d flags=%08X extra=%08X value=%.3f timer=%.3f result=%d",
                        left,dev,key,mapped,flags,extra,value,timer,result);
    return result;
}
static bool act_patch(uintptr_t slot,uintptr_t original,void *replacement) {
    DWORD prot;
    if(!VirtualProtect((void*)slot,8,PAGE_READWRITE,&prot)) return false;
    void *prior=InterlockedCompareExchangePointer((void *volatile*)slot,replacement,(void*)original);
    DWORD ignored;
    if(!VirtualProtect((void*)slot,8,prot,&ignored)) logline("ACTIVATE warning page protection not restored");
    return prior==(void*)original;
}
/* Read unwind bounds if available; avoid spilling into subsequent functions.
 * For leaf functions without unwind metadata, read only a short prefix. */
typedef PRUNTIME_FUNCTION (WINAPI *LookupFn)(DWORD64,PDWORD64,PUNWIND_HISTORY_TABLE);
static void act_code(const char *label,uintptr_t fn,size_t limit) {
    if(!game_executable(fn)) {pipe_owner(label,fn);return;}
    size_t size=limit<0x100?limit:0x100;
    DWORD64 base=0;
    HMODULE ntdll=GetModuleHandleW(L"ntdll.dll");
    LookupFn lookup=ntdll?(LookupFn)(uintptr_t)GetProcAddress(ntdll,"RtlLookupFunctionEntry"):NULL;
    PRUNTIME_FUNCTION entry=lookup?lookup((DWORD64)fn,&base,NULL):NULL;
    if(entry && base==image && readable((uintptr_t)entry,sizeof *entry,false) &&
       image+entry->BeginAddress<=fn && image+entry->EndAddress>fn) {
        size=(size_t)(image+entry->EndAddress-fn);
        if(size>limit) size=limit;
    }
    if(!readable(fn,size,false)) return;
    logline("ACTNEXT %s RVA=%08llX size=%u",label,(unsigned long long)(fn-image),(unsigned)size);
    for(size_t i=0;i<size;i+=16) {
        char line[49]={0};
        size_t n=size-i<16?size-i:16;
        for(size_t j=0;j<n;j++) snprintf(line+j*3,4,"%02X ",((const uint8_t*)fn)[i+j]);
        logline("ACTNEXT bytes %08llX %s",(unsigned long long)(fn-image+i),line);
    }
}
/* VR Address Library IDs 39534 and 39535, both mapped to VR.
 * Inspect the live target-selection and crosshair-update functions
 * once. Bounds limited to the next named address and unwind metadata.
 * No function invocation, pointer changes, or additional hooks. */
static void targeting_probe(void) {
    if(!probeTargeting || targetingProbed) return;
    targetingProbed=true;
    logline("TARGETPROBE begin (read only)");
    /* v031 showed a loop over indices 0..2. Inspect its native raycast
     * and the device-specific eligibility, node and HUD helpers.
     * These are read-only byte dumps, not calls into game functions. */
    act_code("TARGETPROBE CrosshairPickData::Pick",
             image+0x003BA0C0,0x10E0);
    act_code("TARGETPROBE device eligibility candidate",
             image+0x006E9FD0,0x300);
    act_code("TARGETPROBE player VR node candidate",
             image+0x006B0030,0x300);
    act_code("TARGETPROBE per-device crosshair visibility",
             image+0x006D3560,0x210);
    act_code("TARGETPROBE input mode helper A",
             image+0x00C4C720,0x10);
    act_code("TARGETPROBE input mode helper B",
             image+0x00C4C730,0x10);
    logline("TARGETPROBE end");
}
/* Read-only search for the native UI button-name lookup callers.
 * VR Address Library IDs 67253 and 67316. Candidate E8/E9 matches
 * are not assumed to be instruction boundaries or HUD callers; they
 * are for offline disassembly only. No executable memory is modified. */
static void hud_bytes(const char *label,uintptr_t addr,size_t size) {
    if(!game_executable(addr) || !readable(addr,size,false)) return;
    logline("HUDPROBE code %s RVA=%08llX size=%u",label,(unsigned long long)(addr-image),(unsigned)size);
    for(size_t i=0;i<size;i+=16) {
        char line[49]={0};
        size_t n=size-i<16?size-i:16;
        for(size_t j=0;j<n;j++) snprintf(line+j*3,4,"%02X ",((const uint8_t*)addr)[i+j]);
        logline("HUDPROBE bytes %08llX %s",(unsigned long long)(addr-image+i),line);
    }
}
static void interaction_hud_probe(void) {
    if(!probeInteractionHUD || interactionHUDProbed) return;
    interactionHUDProbed=true;
    logline("HUDVIS begin (read only)");
    /* Known entry 006D3560 and next named entry 006D3770; this
     * routine has multiple unwind fragments. Dump bounded range. */
    hud_bytes("visibility routine",image+0x006D3560,0x210);
    logline("HUDVIS end");
}
/* v037 confirms the type-2 text message goes to InterfaceStrings+260,
 * WSActivateRollover, rather than HUDMenu. The SKSE/NG VR RTTI identifies
 * the class; find its primary and secondary vtables through verified
 * MSVC x64 complete-object locators. Read only; no calls or new patches. */
static void hud_placement_probe(void) {
    if(!probeHUDPlacement || hudPlacementProbed) return;
    hudPlacementProbed=true;
    logline("HUDPLACE begin (WSActivateRollover, read only)");
    const uint32_t typeRVA=0x01EFE408;
    const char typeName[]=".?AVWSActivateRollover@@";
    if(!readable(image+typeRVA+16,sizeof typeName,false) ||
       memcmp((void*)(image+typeRVA+16),typeName,sizeof typeName)) {
        logline("HUDPLACE RTTI name mismatch");goto done;
    }
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if(!readable(image,sizeof dos,false)) goto done;
    memcpy(&dos,(void*)image,sizeof dos);
    if(dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 || dos.e_lfanew>0x100000 ||
       !readable(image+(uintptr_t)dos.e_lfanew,sizeof nt,false)) goto done;
    memcpy(&nt,(void*)(image+(uintptr_t)dos.e_lfanew),sizeof nt);
    if(nt.Signature!=IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt.FileHeader.NumberOfSections>96 || nt.OptionalHeader.SizeOfImage>0x10000000) goto done;
    uintptr_t sec=image+(uintptr_t)dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader;
    uintptr_t cols[16]={0};
    uint32_t offsets[16]={0};
    unsigned colCount=0,vtCount=0;
    uint8_t *buf=HeapAlloc(GetProcessHeap(),0,65536+24);
    if(!buf) goto done;
    /* COL records have 4-byte alignment; vtable references 8-byte alignment. */
    for(unsigned pass=0;pass<2;pass++) {
        for(unsigned j=0;j<nt.FileHeader.NumberOfSections;j++) {
            IMAGE_SECTION_HEADER sh;
            if(!readable(sec+j*sizeof sh,sizeof sh,false)) break;
            memcpy(&sh,(void*)(sec+j*sizeof sh),sizeof sh);
            if(memcmp(sh.Name,".rdata",6) && memcmp(sh.Name,".data",5)) continue;
            size_t size=sh.Misc.VirtualSize;
            if(sh.VirtualAddress>=nt.OptionalHeader.SizeOfImage ||
               size>nt.OptionalHeader.SizeOfImage-sh.VirtualAddress) continue;
            uintptr_t base=image+sh.VirtualAddress;
            for(size_t off=0;off<size;off+=65536) {
                size_t chunk=size-off>65536?65536:size-off;
                size_t len=size-off>chunk+24?chunk+24:size-off;
                SIZE_T got=0;
                if(!ReadProcessMemory(GetCurrentProcess(),(void*)(base+off),buf,len,&got) || got!=len) continue;
                size_t step=pass?8:4,need=pass?8:24;
                for(size_t k=0;k<chunk && k+need<=len;k+=step) {
                    uintptr_t at=base+off+k;
                    if(!pass) {
                        uint32_t c[6];memcpy(c,buf+k,sizeof c);
                        if(c[0]!=1 || c[3]!=typeRVA || c[5]!=at-image ||
                           (c[1]!=0 && c[1]!=0x40) || c[2]!=0 ||
                           c[4]>=nt.OptionalHeader.SizeOfImage || colCount>=16) continue;
                        cols[colCount]=at;offsets[colCount++]=c[1];
                        logline("HUDPLACE COL RVA=%08llX suboffset=%X",(unsigned long long)(at-image),c[1]);
                    } else {
                        uintptr_t ptr;memcpy(&ptr,buf+k,8);
                        for(unsigned n=0;n<colCount;n++) {
                            if(ptr!=cols[n] || vtCount>=8) continue;
                            uintptr_t vt=at+8,fn[14];
                            unsigned slots=offsets[n]?2:14;
                            if(!readable(vt,slots*8,false)) continue;
                            memcpy(fn,(void*)vt,slots*8);
                            bool valid=true;
                            for(unsigned z=0;z<slots;z++) if(!game_executable(fn[z])) valid=false;
                            if(!valid) continue;
                            ++vtCount;
                            logline("HUDPLACE vtable RVA=%08llX suboffset=%X",(unsigned long long)(vt-image),offsets[n]);
                            for(unsigned z=0;z<slots;z++)
                                logline("HUDPLACE slot=%02X RVA=%08llX",z,(unsigned long long)(fn[z]-image));
                            if(!offsets[n]) {
                                act_code("HUDPLACE PostCreate",fn[2],0x1400);
                                act_code("HUDPLACE ProcessMessage",fn[4],0x2000);
                                act_code("HUDPLACE RefreshPlatform",fn[8],0x800);
                                act_code("HUDPLACE UpdateNode",fn[9],0x800);
                                act_code("HUDPLACE SetupMenuNode",fn[11],0x800);
                                act_code("HUDPLACE GetMenuParentNode",fn[12],0x1000);
                                act_code("HUDPLACE SetTransform",fn[13],0x1000);
                            } else {
                                act_code("HUDPLACE HudModeChangeEvent",fn[1],0x800);
                            }
                        }
                    }
                }
            }
        }
    }
    HeapFree(GetProcessHeap(),0,buf);
    logline("HUDPLACE scan complete COL=%u vtables=%u",colCount,vtCount);
done:
    logline("HUDPLACE end");
}
static void hud_glyph_probe(void) {
    if(!probeHUDGlyph || hudGlyphProbed) return;
    hudGlyphProbed=true;
    logline("HUDGLYPH begin (read only)");
    act_code("HUDGLYPH message update",image+0x0053EC60,0x1800);
    act_code("HUDGLYPH message show",image+0x0053EFE0,0x1000);
    logline("HUDGLYPH end");
}
/* Locate live code that directly references the singleton holding the
 * three target handles. Only candidate x64 RIP-relative MOV/LEA patterns
 * are identified; offline disassembly must verify instruction boundaries.
 * Read-only, bounded, one time, no invocation or patching. */
static void hud_target_readers_probe(void) {
    if(!probeHUDTargetReaders || hudTargetReadersProbed) return;
    hudTargetReadersProbed=true;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if(!readable(image,sizeof dos,false)) return;
    memcpy(&dos,(void*)image,sizeof dos);
    if(dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 || dos.e_lfanew>0x100000 ||
       !readable(image+(uintptr_t)dos.e_lfanew,sizeof nt,false)) return;
    memcpy(&nt,(void*)(image+(uintptr_t)dos.e_lfanew),sizeof nt);
    if(nt.Signature!=IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt.FileHeader.NumberOfSections>96 || nt.OptionalHeader.SizeOfImage>0x10000000) return;
    uintptr_t sec=image+(uintptr_t)dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader;
    uint8_t *buf=HeapAlloc(GetProcessHeap(),0,65536+6);
    if(!buf) return;
    HMODULE ntdll=GetModuleHandleW(L"ntdll.dll");
    LookupFn lookup=ntdll?(LookupFn)(uintptr_t)GetProcAddress(ntdll,"RtlLookupFunctionEntry"):NULL;
    unsigned count=0,printed=0,fullCount=0;
    uint32_t fullFunctions[96]={0};
    logline("HUDREAD begin (read only)");
    for(unsigned j=0;j<nt.FileHeader.NumberOfSections;j++) {
        IMAGE_SECTION_HEADER sh;
        if(!readable(sec+j*sizeof sh,sizeof sh,false)) break;
        memcpy(&sh,(void*)(sec+j*sizeof sh),sizeof sh);
        if(!(sh.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        size_t size=sh.Misc.VirtualSize;
        if(sh.VirtualAddress>=nt.OptionalHeader.SizeOfImage ||
           size>nt.OptionalHeader.SizeOfImage-sh.VirtualAddress) continue;
        uintptr_t base=image+sh.VirtualAddress;
        for(size_t off=0;off+7<=size;off+=65536) {
            size_t remaining=size-off,chunk=remaining>65536?65536:remaining;
            size_t len=remaining>chunk+6?chunk+6:remaining;
            SIZE_T got=0;
            if(!ReadProcessMemory(GetCurrentProcess(),(void*)(base+off),buf,len,&got) || got!=len) continue;
            size_t n=len-6;if(n>chunk)n=chunk;
            for(size_t k=0;k<n;k++) {
                if(buf[k]<0x48 || buf[k]>0x4F || (buf[k+1]!=0x8B && buf[k+1]!=0x8D) ||
                   (buf[k+2]&0xC7)!=0x05) continue;
                int32_t rel;memcpy(&rel,buf+k+3,4);
                uintptr_t site=base+off+k,dest=site+7+(intptr_t)rel;
                if(dest!=image+0x02FC60C0) continue;
                ++count;
                if(printed>=96) continue;
                ++printed;
                DWORD64 fbase=0;
                PRUNTIME_FUNCTION entry=lookup?lookup((DWORD64)site,&fbase,NULL):NULL;
                uintptr_t start=site>=base+96?site-96:base,end=site+160;
                if(end>base+size) end=base+size;
                uint32_t fn=0,fnsize=0;
                if(entry && fbase==image && readable((uintptr_t)entry,sizeof *entry,false) &&
                   image+entry->BeginAddress<=site && image+entry->EndAddress>site) {
                    fn=entry->BeginAddress;fnsize=entry->EndAddress-fn;
                    if(start<image+fn) start=image+fn;
                    if(end>image+entry->EndAddress) end=image+entry->EndAddress;
                }
                logline("HUDREAD candidate site=%08llX function=%08X size=%u op=%02X %02X %02X",
                        (unsigned long long)(site-image),fn,fnsize,buf[k],buf[k+1],buf[k+2]);
                if(fn && fnsize<=0x300) {
                    bool already=false;
                    for(unsigned f=0;f<fullCount;f++) if(fullFunctions[f]==fn) already=true;
                    if(!already && fullCount<96) {
                        fullFunctions[fullCount++]=fn;
                        hud_bytes("HUDREAD small function",image+fn,fnsize);
                    }
                } else if(end>start) hud_bytes("HUDREAD context",start,end-start);
            }
        }
    }
    HeapFree(GetProcessHeap(),0,buf);
    logline("HUDREAD end; candidates=%u printed=%u",count,printed);
}
static void hud_probe(void) {
    if(!probeHUD || hudProbed) return;
    hudProbed=true;
    static const uint32_t targets[]={0x00C4E900,0x00C51AC0};
    static const char *labels[]={"ControlMap button-name lookup","DeviceManager button-name lookup"};
    for(unsigned i=0;i<2;i++) hud_bytes(labels[i],image+targets[i],0x100);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if(!readable(image,sizeof dos,false)) return;
    memcpy(&dos,(void*)image,sizeof dos);
    if(dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 || dos.e_lfanew>0x100000 ||
       !readable(image+(uintptr_t)dos.e_lfanew,sizeof nt,false)) return;
    memcpy(&nt,(void*)(image+(uintptr_t)dos.e_lfanew),sizeof nt);
    if(nt.Signature!=IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt.FileHeader.NumberOfSections>96 || nt.OptionalHeader.SizeOfImage>0x10000000) return;
    uintptr_t sec=image+(uintptr_t)dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader;
    uint8_t *buf=HeapAlloc(GetProcessHeap(),0,65536+4);
    if(!buf) return;
    HMODULE ntdll=GetModuleHandleW(L"ntdll.dll");
    LookupFn lookup=ntdll?(LookupFn)(uintptr_t)GetProcAddress(ntdll,"RtlLookupFunctionEntry"):NULL;
    unsigned counts[2]={0,0};
    logline("HUDPROBE scan begin; read only");
    for(unsigned j=0;j<nt.FileHeader.NumberOfSections;j++) {
        IMAGE_SECTION_HEADER sh;
        if(!readable(sec+j*sizeof sh,sizeof sh,false)) break;
        memcpy(&sh,(void*)(sec+j*sizeof sh),sizeof sh);
        if(!(sh.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        size_t size=sh.Misc.VirtualSize;
        if(sh.VirtualAddress>=nt.OptionalHeader.SizeOfImage ||
           size>nt.OptionalHeader.SizeOfImage-sh.VirtualAddress) continue;
        uintptr_t base=image+sh.VirtualAddress;
        for(size_t off=0;off+5<=size;off+=65536) {
            size_t remaining=size-off,chunk=remaining>65536?65536:remaining;
            size_t len=remaining>chunk+4?chunk+4:remaining;
            SIZE_T got=0;
            if(!ReadProcessMemory(GetCurrentProcess(),(void*)(base+off),buf,len,&got) || got!=len) continue;
            size_t n=len-4;if(n>chunk)n=chunk;
            for(size_t k=0;k<n;k++) {
                if(buf[k]!=0xE8 && buf[k]!=0xE9) continue;
                int32_t rel;memcpy(&rel,buf+k+1,4);
                uintptr_t site=base+off+k,dest=site+5+(intptr_t)rel;
                for(unsigned t=0;t<2;t++) {
                    if(dest!=image+targets[t]) continue;
                    if(++counts[t]>48) continue;
                    DWORD64 fbase=0;
                    PRUNTIME_FUNCTION entry=lookup?lookup((DWORD64)site,&fbase,NULL):NULL;
                    uintptr_t start=site>=image+48?site-48:site,end=site+32;
                    uint32_t fn=0;
                    if(entry && fbase==image && readable((uintptr_t)entry,sizeof *entry,false) &&
                       image+entry->BeginAddress<=site && image+entry->EndAddress>site) {
                        fn=entry->BeginAddress;
                        if(start<image+entry->BeginAddress) start=image+entry->BeginAddress;
                        if(end>image+entry->EndAddress) end=image+entry->EndAddress;
                    }
                    logline("HUDPROBE candidate target=%08X site=%08llX function=%08X op=%02X",
                            targets[t],(unsigned long long)(site-image),fn,buf[k]);
                    if(end>start) hud_bytes("candidate context",start,end-start);
                }
            }
        }
    }
    HeapFree(GetProcessHeap(),0,buf);
    logline("HUDPROBE scan complete; ControlMap=%u DeviceManager=%u (max 48 contexts each)",counts[0],counts[1]);
}
static void install_activate_hook(void) {
    if(activateHookAttempted || (!traceActivate && !fixActivate && !activateRoleFix)) return;
    activateHookAttempted=true;
    uintptr_t player=0,obj=0,vt=0,can=0,events=0,action=0;
    if(!readptr(image+PlayerControlsRVA,&player) || !object_type(player,PlayerControlsRTTI) ||
       !readptr(player+0x1A0,&obj) || !object_type(obj,ActivateRTTI) ||
       !readptr(obj,&vt) || vt!=image+ActivateVtable ||
       !readptr(vt+8,&can) || can!=image+0x00733BA0 || !game_executable(can) ||
       !readptr(image+UserEventsRVA,&events) || !readptr(events+0x38,&action)) {
        logline("ACTIVATE preflight failed; no patch");return;
    }
    char name[81]={0};action_name(action,name);
    if(strcmp(name,"Activate")) {logline("ACTIVATE action preflight failed; no patch");return;}
    activateAction=action;nativeActivateCan=(ActivateCan)can;
    logline("ACTNEXT begin v035");
    act_code("PlayerCharacter activation blocker",image+0x006A8E40,0x900);
    /* If another mod has detoured the function, identify its destination
     * without calling or changing it. */
    uintptr_t blocker=image+0x006A8E40;
    if(readable(blocker,16,false)) {
        const uint8_t *b=(const uint8_t*)blocker;
        uintptr_t dest=0;
        if(b[0]==0x48 && b[1]==0xB8 && b[10]==0xFF && b[11]==0xE0) memcpy(&dest,b+2,8);
        else if(b[0]==0xE9) {int32_t rel;memcpy(&rel,b+1,4);dest=blocker+5+(intptr_t)rel;}
        else if(b[0]==0xFF && b[1]==0x25) {int32_t rel;memcpy(&rel,b+2,4);readptr(blocker+6+(intptr_t)rel,&dest);}
        if(dest) pipe_owner("ACTGATE blocker detour",dest);
    }
    act_code("Input hand helper",image+0x00C4C380,0x280);
    act_code("Process input hand field",image+0x00C5A380,0x50);
    act_code("Process hand index helper",image+0x00C4C340,0x40);
    uintptr_t vr=0,vrvt=0,fn=0;
    if(readptr(image+0x02FEB9B0,&vr) && vr && readptr(vr,&vrvt)) {
        if(readptr(vrvt+0x68,&fn)) act_code("VR tracked index for hand slot 0D",fn,0x80);
        if(readptr(vrvt+0x78,&fn)) act_code("VR input role helper slot 0F",fn,0x100);
    }
    if(probeInteraction) {
        /* Native ProcessButton short-press path calls ActivatePickRef
         * from 00730426. Dump native implementation only; no new hook. */
        act_code("PICKPROBE ActivatePickRef",image+0x006CBCE0,0x800);
        act_code("PICKPROBE CrosshairPickData::Pick",image+0x003BA0C0,0x100);
        act_code("PICKPROBE ProcessButton tail",image+0x00730374,0xF8);
    }
    logline("ACTNEXT end v035");
    if(!act_patch(vt+8,can,(void*)activate_can_hook)) {
        logline("ACTIVATE CanProcess hook failed");return;
    }
    activateHandlerVerified=true;
    logline("ACTIVATE CanProcess trace installed");
    if(activateRoleFix || traceActivate) {
        static const uint8_t procPrefix[]={
            0x48,0x8B,0xC4,0x56,0x57,0x41,0x56,0x48,0x83,0xEC,0x50,0x48,0xC7,0x40,0xC0,0xFE,
            0xFF,0xFF,0xFF,0x48,0x89,0x58,0x10,0x48,0x89,0x68,0x18,0x0F,0x29,0x70,0xD8,0x48,
            0x8B,0xEA,0x48,0x8B,0xF9,0xBE,0x02,0x00,0x00,0x00,0xE8,0x71,0xC7,0x51,0x00,0x84,
            0xC0,0x74,0x2E,0x48,0x8B,0xCD,0xE8,0xC5,0xA3,0x52,0x00,0x8B,0xC8,0xE8,0x7E,0xC3,
            0x51,0x00,0x8B,0xF0};
        uintptr_t proc=0;
        if(!readptr(vt+0x30,&proc) || proc!=image+0x0072FF80 || !game_executable(proc) ||
           !readable(proc,sizeof procPrefix,false) || memcmp((void*)proc,procPrefix,sizeof procPrefix)) {
            logline("ACTROLE ProcessButton signature mismatch; role change disabled");return;
        }
        nativeActivateProcess=(ActivateProcess)proc;
        if(!act_patch(vt+0x30,proc,(void*)activate_process_hook)) {
            logline("ACTROLE ProcessButton hook failed; role change disabled");return;
        }
        activateRoleReady=activation_hand_helper_verified() && activation_blocker_verified();
        logline("ACTROLE ProcessButton hook installed; role fix=%d ready=%d",activateRoleFix,activateRoleReady);
    }
}
static bool read_stick_actions(void) {
    uintptr_t events,move,look;
    if(!readptr(image+UserEventsRVA,&events) || !events ||
       !readptr(events+0x28,&move) || !readptr(events+0x30,&look)) return false;
    char mn[81]={0},ln[81]={0};
    action_name(move,mn); action_name(look,ln);
    if(strcmp(mn,"Move") || strcmp(ln,"Look")) {
        logline("STICK UserEvents check failed: move=%s look=%s",mn,ln);return false;
    }
    moveAction=move;lookAction=look;return true;
}
static uint32_t player_receive_hook(void *self,void **head,void *dispatcher) {
    bool left,pause;
    if(!oldPlayerReceive) return 0;
    if(!InterlockedCompareExchange(&stickOwned,0,0) ||
       !InterlockedCompareExchange(&active,0,0) ||
       !readmode(&left) || !left || !paused(&pause) || pause ||
       InterlockedCompareExchange(&stickBusy,1,0)) return oldPlayerReceive(self,head,dispatcher);
    if(!stickEntered) {stickEntered=true; logline("STICK active PlayerControls callback entered");}
    StickChange changes[32];
    size_t count=0;
    uintptr_t event=0;
    bool valid=readptr((uintptr_t)head,&event);
    unsigned visited=0;
    for(;valid && event && visited<128;visited++) {
        uintptr_t next;
        if(!readable(event,0x18,false) || !readptr(event+0x10,&next) || next==event) {valid=false;break;}
        uint32_t dev=*(uint32_t*)(event+8),type=*(uint32_t*)(event+12);
        if(type==3 && (dev==5 || dev==6) && (!readable(event,0x30,true) || !object_type(event,ThumbstickRTTI))) {
            if(!stickRejected) {stickRejected=true; logline("STICK rejected axis layout or RTTI");}
        }
        if(type==3 && (dev==5 || dev==6) && readable(event,0x30,true) && object_type(event,ThumbstickRTTI)) {
            uint32_t key=*(uint32_t*)(event+0x20);
            uintptr_t action=*(uintptr_t*)(event+0x18);
            bool recognized=(dev==5 && key==0xC && action==lookAction) ||
                            (dev==6 && key==0xB && action==moveAction);
            if(!recognized && ((dev==5 && key==0xC) || (dev==6 && key==0xB))) {
                char name[81]={0}; action_name(action,name);
                recognized=strcmp(name,dev==5?"Look":"Move")==0;
                if(!recognized && !stickRejected) {
                    stickRejected=true; logline("STICK rejected action dev=%u key=%08X action=%s",dev,key,name);
                }
            }
            if(recognized) {
                if(count>=32) {valid=false; break;}
                bool duplicate=false;
                for(size_t k=0;k<count;k++) if(changes[k].event==event) duplicate=true;
                if(duplicate) {valid=false;break;}
                changes[count++]=(StickChange){event,action,dev,key};
            }
        }
        event=next;
    }
    if(event) valid=false;
    if(!valid) count=0;
    for(size_t i=0;i<count;i++) {
        StickChange c=changes[i]; bool wasLook=c.device==5;
        *(uint32_t*)(c.event+8)=wasLook?6:5;
        *(uint32_t*)(c.event+0x20)=wasLook?0xB:0xC;
        *(uintptr_t*)(c.event+0x18)=wasLook?moveAction:lookAction;
        float x=*(float*)(c.event+0x28),y=*(float*)(c.event+0x2C);
        ULONGLONG now=GetTickCount64();
        unsigned j=wasLook?0:1;
        if((x>0.45f || x< -0.45f || y>0.45f || y< -0.45f) && now-stickLogTime[j]>=750) {
            stickLogTime[j]=now;
            logline("STICK remap %s>%s dev=%u>%u x=%.3f y=%.3f",wasLook?"Look":"Move",
                    wasLook?"Move":"Look",c.device,wasLook?6:5,x,y);
        }
    }
    uint32_t result=oldPlayerReceive(self,head,dispatcher);
    /* Restore shared events before returning to the event source. */
    for(size_t i=count;i>0;i--) {
        StickChange c=changes[i-1];
        *(uintptr_t*)(c.event+0x18)=c.action;
        *(uint32_t*)(c.event+0x20)=c.key;
        *(uint32_t*)(c.event+8)=c.device;
    }
    InterlockedExchange(&stickBusy,0);
    return result;
}
static void install_stick_hook(void) {
    if(!remapSticks || hookAttempted) return;
    hookAttempted=true;
    uintptr_t player,vt,original;
    if(!readptr(image+PlayerControlsRVA,&player) || !player ||
       !object_type(player,PlayerControlsRTTI) || !readptr(player,&vt) ||
       !readptr(vt+8,&original) || !game_executable(original) || !read_stick_actions()) {
        logline("STICK preflight failed (PlayerControls RTTI, original function, or UserEvents); no patch");
        return;
    }
    MEMORY_BASIC_INFORMATION m;
    if(!VirtualQuery((void*)(vt+8),&m,sizeof m) || (uintptr_t)m.AllocationBase!=image) {
        logline("STICK preflight failed (vtable owner); no patch");return;
    }
    DWORD oldProtect;
    if(!VirtualProtect((void*)(vt+8),8,PAGE_READWRITE,&oldProtect)) {
        logline("STICK VirtualProtect failed; no patch");return;
    }
    oldPlayerReceive=(PlayerReceive)original;
    void *prior=InterlockedCompareExchangePointer((void *volatile*)(vt+8),(void*)player_receive_hook,(void*)original);
    DWORD ignored;
    if(!VirtualProtect((void*)(vt+8),8,oldProtect,&ignored))
        logline("STICK warning: could not restore page protection");
    if(prior!=(void*)original) { logline("STICK vtable changed during preflight; no patch");return;}
    hookInstalled=true;
    logline("STICK PlayerControls hook installed; orig RVA=%08llX; vtable RVA=%08llX; Move/Look verified",
            (unsigned long long)(original-image),(unsigned long long)(vt-image));
}

static bool sig(uintptr_t rva,const uint8_t *bytes,size_t size) {
    return executable(image+rva) && readable(image+rva,size,false) &&
           memcmp((void*)(image+rva),bytes,size)==0;
}
/* Engine Fixes VR memorymanager.cpp replaces both functions with
 * mov rax, imm64; jmp rax; INT3 padding. Keep the game's entry point and
 * allocator pairing intact; accept only the recognized module and stub. */
static HMODULE allocator_owner(uintptr_t rva) {
    uint8_t data[16];
    uintptr_t entry=image+rva, target=0;
    if(!executable(entry) || !readable(entry,sizeof data,false)) return NULL;
    memcpy(data,(void*)entry,sizeof data);
    if(data[0]!=0x48 || data[1]!=0xB8 || data[10]!=0xFF || data[11]!=0xE0) return NULL;
    for(size_t i=12;i<sizeof data;i++) if(data[i]!=0xCC) return NULL;
    memcpy(&target,data+2,8);
    HMODULE owner=NULL;
    if(!executable(target) || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)target,&owner)) return NULL;
    wchar_t path[MAX_PATH]={0};
    if(!GetModuleFileNameW(owner,path,MAX_PATH)) return NULL;
    const wchar_t *name=wcsrchr(path,L'\\'); name=name?name+1:path;
    logline("Allocator RVA=%08llX -> %ls+%llX",(unsigned long long)rva,name,
            (unsigned long long)(target-(uintptr_t)owner));
    if(_wcsicmp(name,L"EngineFixesVR.dll") && _wcsicmp(name,L"EngineFixes.dll")) return NULL;
    return owner;
}
static bool native_ready(void) {
    const uint8_t compile[]={0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xEC,0x40,0x48,0xC7,0x44,0x24,0x38,0xFE,0xFF,0xFF,0xFF};
    const uint8_t heap[]={0x40,0x53,0x48,0x83,0xEC,0x20,0x83,0x3D};
    const uint8_t alloc[]={0x48,0x89,0x5C,0x24};
    const uint8_t freeSig[]={0x48,0x85,0xD2,0x0F,0x84};
    if(!sig(CompileRVA,compile,sizeof compile) || !sig(HeapSingletonRVA,heap,sizeof heap)) {
        logline("Native core signature mismatch"); return false;
    }
    if(sig(HeapAllocateRVA,alloc,sizeof alloc) && sig(HeapFreeRVA,freeSig,sizeof freeSig)) {
        logline("Native allocator pair: vanilla"); return true;
    }
    HMODULE a=allocator_owner(HeapAllocateRVA), b=allocator_owner(HeapFreeRVA);
    if(a && b && a==b) { logline("Native allocator pair: verified Engine Fixes VR"); return true; }
    logline("Native allocator pair: unrecognized; no calls"); return false;
}
static bool equipment_unchanged(uintptr_t expectedA,uintptr_t expectedB) {
    uintptr_t player,process,a,b;
    return readptr(image+PlayerRVA,&player) && player &&
        readptr(player+ProcessManagerOffset,&process) && process &&
        readptr(process+EquippedOffset,&a) && readptr(process+EquippedOffset+8,&b) &&
        a==expectedA && b==expectedB;
}
static bool transition_context(bool expectedPause,uintptr_t expectedA,uintptr_t expectedB) {
    bool p;
    return InterlockedCompareExchange(&active,0,0) && paused(&p) &&
           p==expectedPause && equipment_unchanged(expectedA,expectedB);
}
static bool setmode(bool left,bool expectedPause,uintptr_t expectedA,uintptr_t expectedB) {
    bool current;
    if(!readmode(&current) || !transition_context(expectedPause,expectedA,expectedB)) return false;
    if(current==left) return true;
    if(!controller_command_allowed(controller_profile(),policy.owns,left)) {
        logline("CONTROLLER guard rejected native transition; targetLeft=%d owned=%d",left,policy.owns);
        return false;
    }
    uintptr_t factory, vt, create, typefn, scriptvt, destroy;
    if(readable(image+FactoriesReadyRVA,1,false))
        logline("Factory ready=%u (corrected RVA=%08X)",*(uint8_t*)(image+FactoriesReadyRVA),FactoriesReadyRVA);
    if(!native_ready() || !readable(image+FactoriesReadyRVA,1,false) ||
       *(uint8_t*)(image+FactoriesReadyRVA)!=1 ||
       !readptr(image+FactoriesRVA+ScriptForm*8,&factory) || !factory ||
       !readptr(factory,&vt) || !readptr(vt+8,&create) || !readptr(vt+24,&typefn) ||
       !game_executable(create) || !game_executable(typefn)) {
        logline("Native preflight failed (signature/factory)");
        return false;
    }
    logline("Native: checking Script factory type");
    if(((uint8_t(*)(void*))typefn)((void*)factory)!=ScriptForm) {
        logline("Native preflight failed (factory type)"); return false;
    }
    logline("Native: getting heap singleton");
    void *heap=((void*(*)(void))(image+HeapSingletonRVA))();
    if(!heap) return false;
    const char *command=left ? "setini \"bLeftHandedMode:VRInput\" 1" : "setini \"bLeftHandedMode:VRInput\" 0";
    logline("Native: creating Script; tid=%lu",(unsigned long)GetCurrentThreadId());
    void *script=((void*(*)(void*))create)((void*)factory);
    if(!script || !readable((uintptr_t)script,ScriptSize,true) ||
       !readptr((uintptr_t)script,&scriptvt) || !readptr(scriptvt,&destroy) || !game_executable(destroy)) {
        logline("Native failed (script/vtable)"); return false;
    }
    bool ok=false;
    if(*(uint8_t*)((uintptr_t)script+FormTypeOffset)==ScriptForm &&
       !*(uintptr_t*)((uintptr_t)script+ScriptTextOffset)) {
        char *buffer=((void*(*)(void*,size_t,int32_t,bool))(image+HeapAllocateRVA))(heap,strlen(command)+1,0,false);
        if(buffer) {
            memcpy(buffer,command,strlen(command)+1);
            *(char**)((uintptr_t)script+ScriptTextOffset)=buffer;
            if(transition_context(expectedPause,expectedA,expectedB) &&
               controller_command_allowed(controller_profile(),policy.owns,left)) {
                uint8_t compiler=0;
                logline("Native: CompileAndRun %s; paused=%d tid=%lu",command,expectedPause,(unsigned long)GetCurrentThreadId());
                ((void(*)(void*,void*,uint32_t,void*))(image+CompileRVA))(script,&compiler,1,NULL);
                logline("Native: CompileAndRun returned");
                ok=readmode(&current) && current==left;
            } else logline("Native: transition context changed; no command called");
        }
    } else logline("Native failed (unexpected script layout)");
    logline("Native: deleting Script");
    ((void(*)(void*,uint32_t))destroy)(script,1);
    logline("Native: complete verified=%d",ok);
    return ok;
}
typedef struct {uint32_t id; uint8_t formType, weaponType;} Equipped;
static bool item(uintptr_t p,Equipped *e) {
    *e=(Equipped){0};
    if(!p) return true;
    if(!readable(p+FormIDOffset,7,false)) return false;
    e->id=*(uint32_t*)(p+FormIDOffset);
    e->formType=*(uint8_t*)(p+FormTypeOffset);
    if(e->formType==WEAP) {
        if(!readable(p+WeaponTypeOffset,1,false)) return false;
        e->weaponType=*(uint8_t*)(p+WeaponTypeOffset);
    }
    return true;
}
static bool isbow(Equipped e) {
    return e.formType==WEAP && (e.weaponType==Bow || e.weaponType==BowAlt);
}
/* Query live equipped slots just before the scoped correction. The
 * configurable automatic transition delay must not extend the exception
 * into the sword/other-weapon period. */
static bool player_has_bow(uintptr_t expectedPlayer) {
    uintptr_t player,process,a,b;
    Equipped e[2];
    return readptr(image+PlayerRVA,&player) && player && player==expectedPlayer &&
        readptr(player+ProcessManagerOffset,&process) && process &&
        readptr(process+EquippedOffset,&a) && readptr(process+EquippedOffset+8,&b) &&
        item(a,&e[0]) && item(b,&e[1]) && (isbow(e[0]) || isbow(e[1]));
}
static void reset_session(void) {
    bool left;
    if(readmode(&left))
        logline("SESSION reset: nativeLeft=%d previousOwned=%d; reconcile after successful load",left,policy.owns);
    InterlockedExchange(&stickOwned,0);
    InterlockedExchange(&hudAnchorPending,0);
    policy=(Policy){0}; sw_sync(false,false,false); logged=false; baselineKnown=false;
    pauseKnown=false; snapshotKnown=false; armed=false;
    refreshAttempted=false; refreshPending=false;
    controllerKnown=false; lastController=ControllerUnknown;
}
static void run(Task *t) {
    (void)t;
    if(!InterlockedCompareExchange(&active,0,0)) return;
    if(!uiSeen) {uiSeen=true; logline("First UI task; tid=%lu",(unsigned long)GetCurrentThreadId());}
    pipeline_probe();
    install_stick_hook();
    install_activate_hook();
    hud_probe();
    targeting_probe();
    interaction_hud_probe();
    hud_target_readers_probe();
    hud_placement_probe();
    hud_glyph_probe();
    uintptr_t player,process,a,b;
    bool left;
    if(!readmode(&left) || !readptr(image+PlayerRVA,&player) ||
       !player || !readptr(player+ProcessManagerOffset,&process) || !process ||
       !readptr(process+EquippedOffset,&a) || !readptr(process+EquippedOffset+8,&b)) return;
    Equipped e[2];
    if(!item(a,&e[0]) || !item(b,&e[1])) return;
    bool bow=isbow(e[0]) || isbow(e[1]);
    ControllerProfile profile=controller_profile();
    ControllerDecision controller=controller_decision(profile,policy.owns,left);
    bool supported=controller==ControllerAllow;
    if(!controllerKnown || profile!=lastController) {
        logline("CONTROLLER profile=%s code=%d supported=%d motion input family; automatic=%d owned=%d",
                controller_name(profile),profile,supported,autoSwitch && baselineRight && supported,policy.owns);
        if(controller==ControllerRestoreOwned)
            logline("CONTROLLER incompatible profile after owned left mode; controlled restoration pending");
        else if(!supported)
            logline("CONTROLLER guard: no automatic handedness change for this profile");
        controllerKnown=true; lastController=profile;
        /* Restart the existing equipment stability gate if profile changes. */
        snapshotKnown=false; armed=false;
    }
    /* Unknown while already owning left mode: keep the current state until
     * the VR profile is readable again. Never adopt an unverified mode. */
    bool retaining=controller==ControllerHold && profile==ControllerUnknown && policy.owns && left;
    sw_sync(autoSwitch && baselineRight && (supported || retaining),policy.owns && bow && left,left);
    if(!baselineKnown) {
        baselineKnown=true;
        logline("Session baseline handedness=%d (configured); nativeLeft=%d bow=%d",!baselineRight,left,bow);
    }
    if(!logged || lastID[0]!=e[0].id || lastID[1]!=e[1].id || lastLeft!=left || lastBow!=bow) {
        logline("slot0=%08X form=%02X weapon=%u slot1=%08X form=%02X weapon=%u bow=%d left=%d",
                e[0].id,e[0].formType,e[0].weaponType,e[1].id,e[1].formType,e[1].weaponType,bow,left);
        lastID[0]=e[0].id; lastID[1]=e[1].id; lastLeft=left; lastBow=bow; logged=true;
    }
    bool isPaused;
    if(!paused(&isPaused)) {
        if(pauseKnown) logline("Pause state unavailable; no transition");
        pauseKnown=false; armed=false; return;
    }
    ULONGLONG now=GetTickCount64();
    if(!pauseKnown || isPaused!=lastPaused) {
        logline("Pause=%d; armed=%d; tid=%lu",isPaused,armed,(unsigned long)GetCurrentThreadId());
        pauseKnown=true; lastPaused=isPaused; pauseSince=now;
    }
    if(!snapshotKnown || stableID[0]!=e[0].id || stableID[1]!=e[1].id || stableBow!=bow) {
        snapshotKnown=true; stableID[0]=e[0].id; stableID[1]=e[1].id;
        stableBow=bow; stableSince=now; armed=false;
    }
    if(!autoSwitch || !baselineRight) return;
    if(controller==ControllerHold) {
        if(!retaining) {
            policy=(Policy){0};
            InterlockedExchange(&stickOwned,0);
            refreshPending=false;
        }
        return;
    }
    /* Pause mode preserves v0.1.3 behavior. Active mode waits until both
     * equipment and the unpaused state have stabilized. Never switch inside
     * menus when active mode is selected. */
    if(requirePause && !isPaused) {
        if(now-stableSince>=switchDelay && !armed) {
            armed=true;
            logline("Equipment stable; pending pause test (bow=%d left=%d)",bow,left);
        }
        return;
    }
    if(!transition_allowed(requirePause,isPaused,armed,now-stableSince,now-pauseSince,switchDelay)) return;
    armed=false;
    /* Rebuild the native handedness-dependent targeting state only for
     * an initially adopted bow. Each leg uses the existing validated
     * UI-task path; do not call twice in the same UI task. Re-evaluate
     * live equipped slots after a fresh stability interval. */
    bool refreshReady=interactionRight && activateRoleReady &&
        activateHandlerVerified && premapInstalled &&
        InterlockedCompareExchange(&targetHookInstalled,0,0);
    if(supported && needs_loaded_bow_refresh(refreshLoadedBow,refreshAttempted,policy.seen,
                                bow,left,refreshReady,requirePause)) {
        refreshAttempted=true;
        uint32_t roles[2]={UINT32_MAX,UINT32_MAX};
        if(readable(player+0x6D4,sizeof roles,false))
            memcpy(roles,(void*)(player+0x6D4),sizeof roles);
        logline("LOADREFRESH begin: bow already left; native roles=%u/%u",roles[0],roles[1]);
        if(setmode(false,isPaused,a,b)) {
            refreshPending=true;
            snapshotKnown=false;
            InterlockedExchange(&stickOwned,0);
            sw_sync(autoSwitch && baselineRight,false,false);
            logline("LOADREFRESH stage 1 verified: right; waiting for stable live equipment");
            return;
        }
        /* A rejected/failed native call must not be blindly retried.
         * If still in the original state, preserve 0.4.1 adoption
         * instead of disabling its proven compensation. */
        bool actual=false;
        if(!readmode(&actual) || !actual || !transition_context(isPaused,a,b)) {
            logline("ERROR: LOADREFRESH stage 1 uncertain; automatic mode disabled");
            autoSwitch=false;
            return;
        }
        logline("LOADREFRESH stage 1 rejected; using v0.4.1 adoption");
    }
    Policy proposed=policy;
    Decision d=decide(&proposed,supported && bow,left,true);
    if(d==SetLeft || d==RestoreRight) {
        bool target=d==SetLeft;
        ULONGLONG switchStart=GetTickCount64();
        logline("Controlled switch requested: left=%d paused=%d tid=%lu",target,isPaused,(unsigned long)GetCurrentThreadId());
        InterlockedExchange(&hudAnchorPending,target?1:0);
        bool switched=setmode(target,isPaused,a,b);
        InterlockedExchange(&hudAnchorPending,0);
        if(switched) {
            policy=proposed;
            sw_sync(autoSwitch && baselineRight && supported,policy.owns && bow && target,target);
            if(controller==ControllerRestoreOwned)
                logline("CONTROLLER owned left mode restored to right; automatic transitions blocked for current profile");
            if(refreshPending) {
                refreshPending=false;
                logline("LOADREFRESH complete: nativeLeft=%d bow=%d",target,bow);
            }
            InterlockedExchange(&stickOwned,(hookInstalled || premapInstalled) && policy.owns?1:0);
            logline("Controlled switch verified: left=%d; stick compensation=%d",target,hookInstalled && policy.owns);
            logline("TIMING left=%d equipmentStableMs=%llu pauseStateStableMs=%llu nativeMs=%llu observedToVerifiedMs=%llu",
                    target,(unsigned long long)(switchStart-stableSince),
                    (unsigned long long)(switchStart-pauseSince),
                    (unsigned long long)(GetTickCount64()-switchStart),
                    (unsigned long long)(GetTickCount64()-stableSince));
        }
        else { refreshPending=false; logline("ERROR: native transition not verified; automatic mode disabled"); autoSwitch=false; }
    } else {
        bool first=!policy.seen;
        bool ownershipChanged=policy.owns!=proposed.owns;
        policy=proposed;
        if(first || ownershipChanged) sw_sync(autoSwitch && baselineRight,policy.owns && bow && left,left);
        if(refreshPending) {
            refreshPending=false;
            logline("LOADREFRESH complete: live state already matches nativeLeft=%d bow=%d",left,bow);
        }
        InterlockedExchange(&stickOwned,(hookInstalled || premapInstalled) && policy.owns?1:0);
        if(first || ownershipChanged)
            logline("SESSION synchronized: nativeLeft=%d bow=%d owned=%d stick compensation=%d; no native switch needed",
                    left,bow,policy.owns,hookInstalled && policy.owns);
    }
}
static void dispose(Task *t) {(void)t; InterlockedExchange(&pending,0);}
static const TaskVtable vtable={run,dispose};
static Task task={&vtable};
static DWORD WINAPI worker(void *p) {
    (void)p;
    for(;;) {
        Sleep(pollInterval);
        if(InterlockedCompareExchange(&active,0,0) && !InterlockedCompareExchange(&pending,1,0))
            tasks->AddUITask(&task);
    }
    return 0;
}
static void onmessage(Message *m) {
    if(!m) return;
    if(m->type==PostLoad && !threadStarted) {
        sw_install();
        HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);
        if(!thread) {logline("ERROR: worker creation failed"); return;}
        CloseHandle(thread); threadStarted=true;
        logline("Worker started");
    } else if(m->type==InputLoaded) {
        install_premap();
        install_act_gate_probe();
        install_target_hook();
        install_hud_role_hook();
        install_hud_text_hook();
        install_hud_anchor_hook();
        install_hud_glyph_hook();
        register_input_trace();
    } else if(m->type==PreLoadGame) {
        InterlockedExchange(&active,0);
        reset_session();
        logline("PreLoadGame");
    } else if(m->type==PostLoadGame || m->type==NewGame) {
        InterlockedExchange(&active,0);
        reset_session();
        if(m->type==PostLoadGame && !m->data) { logline("Load failed"); return; }
        logline("Game session ready");
        if(threadStarted) InterlockedExchange(&active,1);
    }
}
__declspec(dllexport) bool SKSEPlugin_Query(const SKSEInterface *s, PluginInfo *i) {
    if(!s || !i) return false;
    i->infoVersion=1; i->name="LeftHandedArcheryVR"; i->version=40;
    path_init();
    logline("v1.0.0 Query runtime=%08X skse=%08X",s->runtimeVersion,s->skseVersion);
    return !s->isEditor && s->runtimeVersion==RuntimeVR;
}
__declspec(dllexport) bool SKSEPlugin_Load(const SKSEInterface *s) {
    if(!s || s->runtimeVersion!=RuntimeVR || !s->QueryInterface || !s->GetPluginHandle) return false;
    image=(uintptr_t)GetModuleHandleW(NULL);
    bool left;
    if(!image || !readmode(&left)) {logline("Unsupported memory layout");return false;}
    tasks=(TaskInterface*)s->QueryInterface(InterfaceTask);
    MessagingInterface *msg=(MessagingInterface*)s->QueryInterface(InterfaceMessaging);
    if(!tasks || tasks->interfaceVersion<2 || !tasks->AddUITask || !msg ||
       msg->interfaceVersion<2 || !msg->RegisterListener) {logline("Missing SKSE interfaces");return false;}
    autoSwitch=GetPrivateProfileIntW(L"General",L"AutoSwitch",0,iniPath)==1;
    wchar_t baseline[32]={0};
    GetPrivateProfileStringW(L"General",L"BaselineHandedness",L"Right",baseline,32,iniPath);
    baselineRight=_wcsicmp(baseline,L"Right")==0;
    /* Left is a native pass-through, not a reverse-archery mode.
     * An unknown value also fails closed. */
    if(!baselineRight) {
        if(_wcsicmp(baseline,L"Left"))
            logline("ERROR: unsupported BaselineHandedness; automatic mode disabled");
        autoSwitch=false;
    }
    logline("SESSION BaselineHandedness=%s; automatic reconciliation=%d",
            baselineRight?"Right":(_wcsicmp(baseline,L"Left")==0?"Left (native pass-through)":"invalid"),autoSwitch);
    sw_enabled=GetPrivateProfileIntW(L"General",L"FixSpellWheelVR",0,iniPath)==1 && autoSwitch && baselineRight;
    logline("SPELLWHEEL enabled=%d; physical list compensation based on SpellWheel cached roles",sw_enabled);
    remapSticks=GetPrivateProfileIntW(L"General",L"RemapSticks",0,iniPath)==1;
    traceActivate=GetPrivateProfileIntW(L"General",L"TraceActivate",0,iniPath)==1;
    fixActivate=GetPrivateProfileIntW(L"General",L"FixActivate",0,iniPath)==1;
    activateRoleFix=GetPrivateProfileIntW(L"General",L"ActivateRoleFix",0,iniPath)==1;
    premapButtons=GetPrivateProfileIntW(L"General",L"PreMapFaceButtons",0,iniPath)==1;
    premapMenuButtons=GetPrivateProfileIntW(L"General",L"PreMapMenuFaceButtons",0,iniPath)==1;
    logline("MENUMAP enabled=%d; owned left mode, paused menus only",premapMenuButtons);
    premapStickClick=GetPrivateProfileIntW(L"General",L"PreMapStickClicks",0,iniPath)==1;
    premapGrip=GetPrivateProfileIntW(L"General",L"PreMapGripButtons",0,iniPath)==1;
    logline("GRIPMAP enabled=%d; gameplay grip pair Ready Weapon/Shout only",premapGrip);
    trampoline=(TrampolineInterface*)s->QueryInterface(InterfaceTrampoline);
    pluginHandle=s->GetPluginHandle();
    probeInputPipeline=GetPrivateProfileIntW(L"General",L"ProbeInputPipeline",0,iniPath)==1;
    wchar_t hand[32]={0};
    GetPrivateProfileStringW(L"General",L"InteractionHand",L"Dynamic",hand,32,iniPath);
    interactionRight=_wcsicmp(hand,L"Right")==0;
    if(!interactionRight && _wcsicmp(hand,L"Dynamic"))
        logline("TARGETFIX unsupported InteractionHand; using Dynamic");
    logline("TARGETFIX InteractionHand=%s",interactionRight?"Right":"Dynamic");
    refreshLoadedBow=GetPrivateProfileIntW(L"General",L"RefreshLoadedBow",1,iniPath)==1;
    logline("LOADREFRESH enabled=%d (right interaction; initial adopted bow; active mode only)",refreshLoadedBow);
    fixInteractionHUD=GetPrivateProfileIntW(L"General",L"FixInteractionHUD",0,iniPath)==1;
    fixHUDTargetReader=GetPrivateProfileIntW(L"General",L"FixHUDTargetReader",0,iniPath)==1;
    logline("HUDTEXT enabled=%d",fixHUDTargetReader);
    fixHUDAnchor=GetPrivateProfileIntW(L"General",L"FixHUDAnchor",0,iniPath)==1;
    probeHUDGlyph=GetPrivateProfileIntW(L"General",L"ProbeHUDGlyph",0,iniPath)==1;
    logline("HUDANCHOR enabled=%d; HUDGLYPH probe=%d",fixHUDAnchor,probeHUDGlyph);
    fixHUDGlyph=GetPrivateProfileIntW(L"General",L"FixHUDGlyph",0,iniPath)==1;
    logline("HUDGLYPHFIX enabled=%d",fixHUDGlyph);
    probeHUDPlacement=GetPrivateProfileIntW(L"General",L"ProbeHUDPlacement",0,iniPath)==1;
    logline("HUDPLACE probe=%d",probeHUDPlacement);
    probeHUDTargetReaders=GetPrivateProfileIntW(L"General",L"ProbeHUDTargetReaders",0,iniPath)==1;
    probeInteractionHUD=GetPrivateProfileIntW(L"General",L"ProbeInteractionHUD",0,iniPath)==1;
    logline("HUDFIX enabled=%d; HUDVIS probe=%d; HUDREAD probe=%d",fixInteractionHUD,probeInteractionHUD,probeHUDTargetReaders);
    probeTargeting=GetPrivateProfileIntW(L"General",L"ProbeTargeting",0,iniPath)==1;
    probeInteraction=GetPrivateProfileIntW(L"General",L"ProbeInteraction",0,iniPath)==1;
    probeHUD=GetPrivateProfileIntW(L"General",L"ProbeHUD",0,iniPath)==1;
    traceEnabled=GetPrivateProfileIntW(L"General",L"InputTrace",0,iniPath)==1;
    requirePause=GetPrivateProfileIntW(L"General",L"RequirePause",1,iniPath)!=0;
    uint32_t requestedDelay=GetPrivateProfileIntW(L"General",L"SwitchDelayMs",DefaultSwitchDelayMs,iniPath);
    uint32_t requestedPoll=GetPrivateProfileIntW(L"General",L"PollIntervalMs",DefaultPollIntervalMs,iniPath);
    switchDelay=validated_switch_delay(requestedDelay);
    pollInterval=validated_poll_interval(requestedPoll);
    if(switchDelay!=requestedDelay || pollInterval!=requestedPoll)
        logline("TIMING invalid INI: requested delay=%u poll=%u; effective delay=%u poll=%u",
                requestedDelay,requestedPoll,switchDelay,pollInterval);
    if(!msg->RegisterListener(s->GetPluginHandle(),"SKSE",onmessage)) {logline("Listener registration failed");return false;}
    if(autoSwitch) logline("Startup allocator preflight=%d (rechecked before any call)",native_ready());
    logline("Loaded; AutoSwitch=%d; RequirePause=%d; SwitchDelayMs=%u; Native command; SKSE UI task queue; RemapSticks=%d; InputTrace=%d; ProbeInputPipeline=%d; PreMapFaceButtons=%d; PreMapStickClicks=%d; TraceActivate=%d; FixActivate=%d; ActivateRoleFix=%d; PollIntervalMs=%u; ProbeHUD=%d",autoSwitch,requirePause,switchDelay,remapSticks,traceEnabled,probeInputPipeline,premapButtons,premapStickClick,traceActivate,fixActivate,activateRoleFix,pollInterval,probeHUD);
    logline("PICKPROBE enabled=%d (read only)",probeInteraction);
    logline("TARGETPROBE enabled=%d (read only)",probeTargeting);
    return true;
}
