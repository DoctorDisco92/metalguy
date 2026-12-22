// VST3 glue for MetalGuy (an effect without an editor window). Included at the end of metalguy.cpp when MD_VST3 is defined, so it
// shares the engine with the VST2 build: the sound is the same code. Hand-written ABI (src/vst3_abi.h), no Steinberg SDK, no libc.
//
// One object is processor and edit controller at once (the host asks the component for IEditController), so parameter values
// live in the engine and nothing is passed between the two. Parameter IDs are the engine's parameter numbers (the same as in the
// VST2 build), plus one extra: the preset list. The tempo for Time > Sync HOST comes from the host's ProcessContext.
// SPDX-License-Identifier: MIT
#include "vst3_abi.h"

#if defined(_WIN32)
#define MD_V3EXPORT extern "C" __declspec(dllexport)
#else
#define MD_V3EXPORT extern "C" __attribute__((visibility("default")))
#endif

#ifdef _WIN32
extern "C" int _fltused = 0;      // the compiler asks for this symbol whenever floating point is used and no C runtime is linked
#endif

namespace {

const int kV3Instances = 8;
const uint32_t kPresetId = P_COUNT;                       // parameter ID of the preset list
const TUID kClassId = IID(0x4D657461u, 0x6C477579u, 0x56535433u, 0x00000220u);   // "MetalGuyVST3" + 2.2.0, ours alone

inline bool sameId(const TUID a, const TUID b) { for (int i = 0; i < 16; ++i) if (a[i] != b[i]) return false; return true; }
inline void put16(char16* d, const char* s, int cap) { int i = 0; while (s[i] && i < cap - 1) { d[i] = (char16)(unsigned char)s[i]; ++i; } d[i] = 0; }
inline bool hiddenParam(int i) { return i == P_FRAME || (i >= P_DRIVE0 && i < P_DRIVE0 + kAmps * kChanParams); }

struct V3 {
    const void* comp; const void* proc; const void* ctrl; const void* req;   // the four faces; each points at its vtable
    uint32_t refs; bool used; bool active; bool syncPending;
    IComponentHandler* handler;
    Engine eng; float rate;
};
V3 g_v3[kV3Instances];

#define FACE(name, idx) inline V3* name(void* s) { return (V3*)((char*)s - idx * (int)sizeof(void*)); }
FACE(OC, 0) FACE(OP, 1) FACE(OT, 2) FACE(OR, 3)

// ---- IBStream helpers -------------------------------------------------------------------------------------------------
bool wr(IBStream* s, const void* p, int n) { int32_t d = 0; return s->v->write(s, (void*)p, n, &d) == kResultOk && d == n; }
bool rd(IBStream* s, void* p, int n) { int32_t d = 0; return s->v->read(s, p, n, &d) == kResultOk && d == n; }

// ---- FUnknown (shared) -------------------------------------------------------------------------------------------------
tresult v3Query(V3* o, const TUID iid, void** obj)
{
    const void* face = 0;
    if (sameId(iid, iid_FUnknown) || sameId(iid, iid_IComponent) || sameId(iid, iid_IPluginBase)) face = &o->comp;
    else if (sameId(iid, iid_IAudioProcessor)) face = &o->proc;
    else if (sameId(iid, iid_IEditController)) face = &o->ctrl;
    else if (sameId(iid, iid_IProcessContextRequirements)) face = &o->req;
    if (!face) { *obj = 0; return kNoInterface; }
    ++o->refs; *obj = (void*)face; return kResultOk;
}
uint32_t v3Add(V3* o) { return ++o->refs; }
uint32_t v3Rel(V3* o) { if (o->refs > 0 && --o->refs == 0) o->used = false; return o->refs; }

tresult cQuery(void* s, const TUID i, void** o) { return v3Query(OC(s), i, o); }
uint32_t cAdd(void* s) { return v3Add(OC(s)); }
uint32_t cRel(void* s) { return v3Rel(OC(s)); }
tresult pQuery(void* s, const TUID i, void** o) { return v3Query(OP(s), i, o); }
uint32_t pAdd(void* s) { return v3Add(OP(s)); }
uint32_t pRel(void* s) { return v3Rel(OP(s)); }
tresult tQuery(void* s, const TUID i, void** o) { return v3Query(OT(s), i, o); }
uint32_t tAdd(void* s) { return v3Add(OT(s)); }
uint32_t tRel(void* s) { return v3Rel(OT(s)); }
tresult rQuery(void* s, const TUID i, void** o) { return v3Query(OR(s), i, o); }
uint32_t rAdd(void* s) { return v3Add(OR(s)); }
uint32_t rRel(void* s) { return v3Rel(OR(s)); }

// ---- state: "MGV3", version, parameter count, the values, the preset index --------------------------------------------
void notifyAll(V3* o) { if (o->handler) o->handler->v->restartComponent(o->handler, kParamValuesChanged); }

tresult stateSave(V3* o, IBStream* s)
{
    if (!s) return kInvalidArgument;
    const uint32_t head[3] = { 0x3356474Du /* "MGV3" */, 1u, (uint32_t)P_COUNT };
    if (!wr(s, head, sizeof head) || !wr(s, o->eng.pv, (int)sizeof(float) * P_COUNT)) return kResultFalse;
    const int32_t prog = o->eng.program; return wr(s, &prog, 4) ? kResultOk : kResultFalse;
}
tresult stateLoad(V3* o, IBStream* s)
{
    if (!s) return kInvalidArgument;
    uint32_t head[3]; if (!rd(s, head, sizeof head) || head[0] != 0x3356474Du || head[1] != 1u) return kResultFalse;
    const uint32_t n = head[2] < (uint32_t)P_COUNT ? head[2] : (uint32_t)P_COUNT;   // fewer values: a state from an older build
    float v[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) v[i] = o->eng.pv[i];
    for (uint32_t i = 0; i < head[2]; ++i) { float f; if (!rd(s, &f, 4)) return kResultFalse; if (i < n) v[i] = f; }
    int32_t prog = 0; if (rd(s, &prog, 4) && prog >= 0 && prog < kNumPrograms) o->eng.program = prog;
    for (int i = 0; i < P_COUNT; ++i) { if (!(v[i] >= 0.f && v[i] <= 1.f)) v[i] = normOf(i, kSpec[i].def); o->eng.pv[i] = v[i]; }
    o->eng.pv[P_FRAME] = 0.f; o->eng.syncShared(); return kResultOk;
}

// ---- IComponent --------------------------------------------------------------------------------------------------------
tresult cInit(void*, FUnknown*) { return kResultOk; }
tresult cTerm(void*) { return kResultOk; }
tresult cCtrlId(void*, TUID) { return kNotImplemented; }           // one object: the host asks it for IEditController
tresult cIoMode(void*, int32_t) { return kResultOk; }
int32_t cBusCount(void*, int32_t type, int32_t) { return type == kAudio ? 1 : 0; }
tresult cBusInfo(void*, int32_t type, int32_t dir, int32_t idx, BusInfo* b)
{
    if (type != kAudio || idx != 0) return kInvalidArgument;
    b->mediaType = kAudio; b->direction = dir; b->channelCount = 2; put16(b->name, dir == kInput ? "Input" : "Output", 128);
    b->busType = kMain; b->flags = kDefaultActive; return kResultOk;
}
tresult cRouting(void*, RoutingInfo*, RoutingInfo*) { return kNotImplemented; }
tresult cActBus(void*, int32_t, int32_t, int32_t, uint8_t) { return kResultOk; }
tresult cActive(void* s, uint8_t st) { V3* o = OC(s); if (st && !o->active) o->eng.prepare(o->rate); o->active = st != 0; return kResultOk; }
tresult cSetState(void* s, IBStream* st) { return stateLoad(OC(s), st); }
tresult cGetState(void* s, IBStream* st) { return stateSave(OC(s), st); }
const ComponentVtbl kCompVtbl = { cQuery, cAdd, cRel, cInit, cTerm, cCtrlId, cIoMode, cBusCount, cBusInfo, cRouting, cActBus, cActive, cSetState, cGetState };

// ---- IAudioProcessor ---------------------------------------------------------------------------------------------------
tresult aBusArr(void*, uint64_t* in, int32_t ni, uint64_t* out, int32_t no)
{ return (ni == 1 && no == 1 && in[0] == (uint64_t)kStereo && out[0] == (uint64_t)kStereo) ? kResultOk : kResultFalse; }
tresult aGetArr(void*, int32_t, int32_t idx, uint64_t* a) { if (idx != 0) return kInvalidArgument; *a = (uint64_t)kStereo; return kResultOk; }
tresult aCanSize(void*, int32_t size) { return size == 0 ? kResultOk : kResultFalse; }       // 32-bit float only
uint32_t aLatency(void* s) { return (uint32_t)OP(s)->eng.gate.lookN; }
tresult aSetup(void* s, ProcessSetup* p)
{
    V3* o = OP(s); o->rate = p->sampleRate >= 8000.0 ? (float)p->sampleRate : 44100.f; o->eng.prepare(o->rate); return kResultOk;
}
tresult aSetProc(void*, uint8_t) { return kResultOk; }
uint32_t aTail(void*) { return 0; }

void applyParam(V3* o, uint32_t id, double v)
{
    if (id == kPresetId) { int p = (int)(v * (double)(kNumPrograms - 1) + 0.5); if (p < 0) p = 0; if (p >= kNumPrograms) p = kNumPrograms - 1;
                           if (p != o->eng.program) { loadProgram(o->eng, p); o->syncPending = true; } return; }
    if (id < (uint32_t)P_COUNT && id != (uint32_t)P_FRAME) { if (o->eng.set((int)id, (float)v)) o->syncPending = true; }
}
tresult aProcess(void* s, ProcessData* d)
{
    V3* o = OP(s); Engine& e = o->eng;
    if (d->inputParameterChanges)
    {
        const int n = d->inputParameterChanges->v->getParameterCount(d->inputParameterChanges);
        for (int k = 0; k < n; ++k)
        {
            IParamValueQueue* q = d->inputParameterChanges->v->getParameterData(d->inputParameterChanges, k);
            if (!q) continue;
            const int pc = q->v->getPointCount(q); if (pc <= 0) continue;
            int32_t off; double val;
            if (q->v->getPoint(q, pc - 1, &off, &val) == kResultOk) applyParam(o, q->v->getParameterId(q), val);   // block-rate: the last value
        }
    }
    e.hostBpm = 0.f;
    if (d->processContext && (d->processContext->state & kTempoValid) && d->processContext->tempo >= 20.0 && d->processContext->tempo <= 400.0)
        e.hostBpm = (float)d->processContext->tempo;
    if (o->syncPending && d->outputParameterChanges)     // the amp or the preset changed: tell the host which knobs moved
    {
        o->syncPending = false;
        for (int i = 0; i <= P_COUNT; ++i)
        {
            if (i < P_COUNT && hiddenParam(i)) continue;
            uint32_t id = (uint32_t)i; int32_t qi = 0;
            IParamValueQueue* q = d->outputParameterChanges->v->addParameterData(d->outputParameterChanges, &id, &qi);
            if (q) { int32_t pi = 0; q->v->addPoint(q, 0, i == P_COUNT ? (double)e.program / (double)(kNumPrograms - 1) : (double)e.pv[i], &pi); }
        }
    }
    if (d->numSamples <= 0) return kResultOk;
    if (!d->numInputs || !d->numOutputs || !d->inputs[0].channelBuffers32 || !d->outputs[0].channelBuffers32) return kResultOk;
    float** in = d->inputs[0].channelBuffers32; float** out = d->outputs[0].channelBuffers32;
    const float* il = in[0]; const float* ir = d->inputs[0].numChannels > 1 ? in[1] : in[0];
    if (!e.ready) e.prepare(o->rate);
    e.process(il, ir, out[0], d->outputs[0].numChannels > 1 ? out[1] : out[0], d->numSamples);
    return kResultOk;
}
const ProcessorVtbl kProcVtbl = { pQuery, pAdd, pRel, aBusArr, aGetArr, aCanSize, aLatency, aSetup, aSetProc, aProcess, aTail };

uint32_t rqFlags(void*) { return kNeedTempo; }
const CtxReqVtbl kReqVtbl = { rQuery, rAdd, rRel, rqFlags };

// ---- IEditController ---------------------------------------------------------------------------------------------------
tresult eInit(void*, FUnknown*) { return kResultOk; }
tresult eTerm(void*) { return kResultOk; }
tresult eSetCompState(void*, IBStream*) { return kResultOk; }     // one object: the engine already holds the state
tresult eSetState(void*, IBStream*) { return kResultOk; }
tresult eGetState(void*, IBStream*) { return kResultOk; }
int32_t eCount(void*) { return P_COUNT + 1; }
tresult eInfo(void*, int32_t i, ParameterInfo* p)
{
    if (i < 0 || i > P_COUNT) return kInvalidArgument;
    memset(p, 0, sizeof(ParameterInfo));
    if (i == P_COUNT)
    {
        p->id = kPresetId; put16(p->title, "Preset", 128); put16(p->shortTitle, "Preset", 128); p->stepCount = kNumPrograms - 1;
        p->flags = kCanAutomate | kIsList | kIsProgramChange; return kResultOk;
    }
    const ParamSpec& sp = kSpec[i];
    p->id = (uint32_t)i; put16(p->title, sp.name, 128); put16(p->shortTitle, sp.name, 128);
    if (sp.kind != K_CHOICE && sp.kind != K_BOOL) put16(p->units, sp.unit, 128);
    p->stepCount = sp.kind == K_CHOICE ? sp.n - 1 : (sp.kind == K_BOOL ? 1 : 0);
    p->defaultNormalizedValue = normOf(i, sp.def);
    p->flags = hiddenParam(i) ? (kIsHidden | kIsReadOnly) : (kCanAutomate | (sp.kind == K_CHOICE ? kIsList : 0));
    return kResultOk;
}
tresult eStr(void* s, uint32_t id, double v, char16* out)
{
    char t[32]; t[0] = 0;
    if (id == kPresetId) { int p = (int)(v * (double)(kNumPrograms - 1) + 0.5); if (p < 0) p = 0; if (p >= kNumPrograms) p = kNumPrograms - 1; cpy(t, kProgName[p], 32); }
    else if (id < (uint32_t)P_COUNT) paramText((int)id, (float)v, t);
    else return kInvalidArgument;
    put16(out, t, 128); return kResultOk;
}
tresult eVal(void*, uint32_t id, char16* str, double* v)
{
    char t[32]; int n = 0; while (str[n] && n < 31) { t[n] = (char)str[n]; ++n; } t[n] = 0;
    if (id == kPresetId) { for (int p = 0; p < kNumPrograms; ++p) { int k = 0; while (kProgName[p][k] && kProgName[p][k] == t[k]) ++k; if (!kProgName[p][k] && !t[k]) { *v = (double)p / (kNumPrograms - 1); return kResultOk; } } return kResultFalse; }
    if (id >= (uint32_t)P_COUNT) return kInvalidArgument;
    const ParamSpec& sp = kSpec[id];
    if (sp.kind == K_CHOICE)
        for (int c = 0; c < sp.n; ++c) { int k = 0; while (sp.names[c][k] && sp.names[c][k] == t[k]) ++k; if (!sp.names[c][k] && (!t[k] || t[k] == ' ')) { *v = normOf((int)id, (float)c); return kResultOk; } }
    if (sp.kind == K_BOOL) { *v = (t[0] == 'O' && t[1] == 'N') || t[0] == '1' ? 1.0 : 0.0; return kResultOk; }
    float x = 0.f, f = 0.1f; bool neg = false, dot = false, any = false; int k = 0;
    if (t[k] == '-') { neg = true; ++k; } else if (t[k] == '+') ++k;
    for (; t[k]; ++k)
    {
        if (t[k] >= '0' && t[k] <= '9') { any = true; if (!dot) x = x * 10.f + (float)(t[k] - '0'); else { x += f * (float)(t[k] - '0'); f *= 0.1f; } }
        else if (t[k] == '.' && !dot) dot = true; else break;
    }
    if (!any) return kResultFalse;
    if (neg) x = -x;
    float lo = sp.lo, hi = sp.hi; x = x < lo ? lo : (x > hi ? hi : x);
    *v = (double)normOf((int)id, x); return kResultOk;
}
double ePlain(void*, uint32_t id, double v)
{
    if (id == kPresetId) return (double)(int)(v * (double)(kNumPrograms - 1) + 0.5);
    return id < (uint32_t)P_COUNT ? (double)plainOf((int)id, (float)v) : 0.0;
}
double eNorm(void*, uint32_t id, double p)
{
    if (id == kPresetId) return p / (double)(kNumPrograms - 1);
    return id < (uint32_t)P_COUNT ? (double)normOf((int)id, (float)p) : 0.0;
}
double eGet(void* s, uint32_t id)
{
    V3* o = OT(s); if (id == kPresetId) return (double)o->eng.program / (double)(kNumPrograms - 1);
    return id < (uint32_t)P_COUNT ? (double)o->eng.pv[id] : 0.0;
}
tresult eSet(void* s, uint32_t id, double v)
{
    V3* o = OT(s); if (id != kPresetId && id >= (uint32_t)P_COUNT) return kInvalidArgument;
    const bool before = o->syncPending; o->syncPending = false;
    applyParam(o, id, v);
    if (o->syncPending) notifyAll(o);            // another amp or a preset: every shared knob changed
    o->syncPending = o->syncPending || before;
    return kResultOk;
}
tresult eHandler(void* s, IComponentHandler* h) { OT(s)->handler = h; return kResultOk; }
void* eView(void*, const char*) { return 0; }           // no editor window: the host shows its own parameter view
const ControllerVtbl kCtrlVtbl = { tQuery, tAdd, tRel, eInit, eTerm, eSetCompState, eSetState, eGetState, eCount, eInfo, eStr, eVal, ePlain, eNorm, eGet, eSet, eHandler, eView };

// ---- factory -----------------------------------------------------------------------------------------------------------
struct Factory { const FactoryVtbl* v; };
tresult fQuery(void* s, const TUID iid, void** o)
{ if (sameId(iid, iid_FUnknown) || sameId(iid, iid_IPluginFactory) || sameId(iid, iid_IPluginFactory2)) { *o = s; return kResultOk; } *o = 0; return kNoInterface; }
uint32_t fAdd(void*) { return 1; }
uint32_t fRel(void*) { return 1; }
void copyStr(char* d, const char* s, int cap) { int i = 0; while (s[i] && i < cap - 1) { d[i] = s[i]; ++i; } while (i < cap) d[i++] = 0; }
tresult fInfo(void*, PFactoryInfo* f)
{
    memset(f, 0, sizeof *f); copyStr(f->vendor, "Doctor Disco", 64); copyStr(f->url, "https://github.com/DoctorDisco92/metalguy", 256);
    f->flags = 8; /* kComponentNonDiscardable */ return kResultOk;
}
int32_t fCount(void*) { return 1; }
tresult fClass(void*, int32_t i, PClassInfo* c)
{
    if (i != 0) return kInvalidArgument;
    memset(c, 0, sizeof *c); for (int k = 0; k < 16; ++k) c->cid[k] = kClassId[k];
    c->cardinality = 0x7FFFFFFF; copyStr(c->category, "Audio Module Class", 32); copyStr(c->name, "MetalGuy", 64); return kResultOk;
}
tresult fClass2(void*, int32_t i, PClassInfo2* c)
{
    if (i != 0) return kInvalidArgument;
    memset(c, 0, sizeof *c); for (int k = 0; k < 16; ++k) c->cid[k] = kClassId[k];
    c->cardinality = 0x7FFFFFFF; copyStr(c->category, "Audio Module Class", 32); copyStr(c->name, "MetalGuy", 64);
    c->classFlags = 0; copyStr(c->subCategories, "Fx|Distortion", 128); copyStr(c->vendor, "Doctor Disco", 64);
    copyStr(c->version, "2.2.0", 64); copyStr(c->sdkVersion, "VST 3.7.0", 64); return kResultOk;
}
tresult fCreate(void*, const char* cid, const char* iid, void** obj)
{
    *obj = 0; if (!sameId((const uint8_t*)cid, kClassId)) return kNoInterface;
    V3* o = 0; for (int i = 0; i < kV3Instances; ++i) if (!g_v3[i].used) { o = &g_v3[i]; break; }
    if (!o) return kInternalError;
    memset(o, 0, sizeof *o);
    o->comp = &kCompVtbl; o->proc = &kProcVtbl; o->ctrl = &kCtrlVtbl; o->req = &kReqVtbl; o->used = true; o->rate = 44100.f;
    o->eng.applyDefaults(); loadProgram(o->eng, 0); o->eng.prepare(o->rate);
    const tresult r = v3Query(o, (const uint8_t*)iid, obj); if (r != kResultOk) { o->used = false; return r; }
    o->refs = 1; return kResultOk;
}
const FactoryVtbl kFactoryVtbl = { fQuery, fAdd, fRel, fInfo, fCount, fClass, fCreate, fClass2 };
Factory g_factory = { &kFactoryVtbl };

}  // namespace

MD_V3EXPORT void* GetPluginFactory() { return &g_factory; }
#ifdef _WIN32
MD_V3EXPORT bool InitDll() { return true; }
MD_V3EXPORT bool ExitDll() { return true; }
#else
MD_V3EXPORT bool ModuleEntry(void*) { return true; }
MD_V3EXPORT bool ModuleExit() { return true; }
#endif
