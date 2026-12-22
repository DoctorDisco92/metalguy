// Offline test of the VST3 build: loads build/vst3/libmetalguy_vst3_test.so (the VST3 code with the Windows COM layout) and drives it
// the way a host does, through the hand-written ABI. Run: tests/run_vst3_tests.sh
#include "../src/vst3_abi.h"
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>

static int fails = 0, checks = 0;
static void check(const char* name, bool ok, const char* extra = "") { ++checks; if (!ok) ++fails; printf("%s: %s %s\n", ok ? "PASS" : "FAIL", name, extra); }

struct MemStream { IBStreamVtbl* v; std::vector<unsigned char> d; size_t pos; };
static tresult msQ(void*, const TUID, void**) { return kNoInterface; }
static uint32_t msA(void*) { return 1; }
static tresult msRead(void* s, void* b, int32_t n, int32_t* done) { MemStream* m = (MemStream*)s; int32_t k = (int32_t)std::min<size_t>(n, m->d.size() - m->pos); memcpy(b, m->d.data() + m->pos, k); m->pos += k; if (done) *done = k; return kResultOk; }
static tresult msWrite(void* s, void* b, int32_t n, int32_t* done) { MemStream* m = (MemStream*)s; m->d.insert(m->d.end(), (unsigned char*)b, (unsigned char*)b + n); if (done) *done = n; return kResultOk; }
static tresult msSeek(void*, int64_t, int32_t, int64_t*) { return kNotImplemented; }
static tresult msTell(void*, int64_t*) { return kNotImplemented; }
static IBStreamVtbl msV = { msQ, msA, msA, msRead, msWrite, msSeek, msTell };

// parameter changes
struct PQ { IParamValueQueueVtbl* v; uint32_t id; std::vector<std::pair<int, double>> pts; };
static tresult pqQ(void*, const TUID, void**) { return kNoInterface; }
static uint32_t pqGetId(void* s) { return ((PQ*)s)->id; }
static int32_t pqCount(void* s) { return (int32_t)((PQ*)s)->pts.size(); }
static tresult pqGet(void* s, int32_t i, int32_t* o, double* v) { PQ* q = (PQ*)s; *o = q->pts[i].first; *v = q->pts[i].second; return kResultOk; }
static tresult pqAdd(void* s, int32_t o, double v, int32_t* i) { PQ* q = (PQ*)s; q->pts.push_back({ o, v }); *i = (int32_t)q->pts.size() - 1; return kResultOk; }
static IParamValueQueueVtbl pqV = { pqQ, msA, msA, pqGetId, pqCount, pqGet, pqAdd };
struct PC { IParameterChangesVtbl* v; std::vector<PQ*> q; };
static int32_t pcCount(void* s) { return (int32_t)((PC*)s)->q.size(); }
static IParamValueQueue* pcGet(void* s, int32_t i) { return (IParamValueQueue*)((PC*)s)->q[i]; }
static IParamValueQueue* pcAdd(void* s, const uint32_t* id, int32_t* idx)
{ PC* c = (PC*)s; PQ* q = new PQ{ &pqV, *id, {} }; c->q.push_back(q); *idx = (int32_t)c->q.size() - 1; return (IParamValueQueue*)q; }
static IParameterChangesVtbl pcV = { pqQ, msA, msA, pcCount, pcGet, pcAdd };

// component handler
static int restarts = 0, restartFlags = 0;
static tresult chBegin(void*, uint32_t) { return kResultOk; }
static tresult chPerf(void*, uint32_t, double) { return kResultOk; }
static tresult chRestart(void*, int32_t f) { ++restarts; restartFlags |= f; return kResultOk; }
static IComponentHandlerVtbl chV = { pqQ, msA, msA, chBegin, chPerf, chBegin, chRestart };
static IComponentHandler handler = { &chV };

struct Plug { ComponentVtbl** comp; ProcessorVtbl** proc; ControllerVtbl** ctrl; CtxReqVtbl** req; };
static FactoryVtbl** fac;
static Plug make()
{
    Plug p{}; void* o = 0; static const TUID cid = IID(0x4D657461u, 0x6C477579u, 0x56535433u, 0x00000220u);
    if (fac[0]->createInstance(fac, (const char*)cid, (const char*)iid_IComponent, &o) != kResultOk) return p;
    p.comp = (ComponentVtbl**)o; void* x;
    if ((*p.comp)->queryInterface(p.comp, iid_IAudioProcessor, &x) == kResultOk) p.proc = (ProcessorVtbl**)x;
    if ((*p.comp)->queryInterface(p.comp, iid_IEditController, &x) == kResultOk) p.ctrl = (ControllerVtbl**)x;
    if ((*p.comp)->queryInterface(p.comp, iid_IProcessContextRequirements, &x) == kResultOk) p.req = (CtxReqVtbl**)x;
    return p;
}
static std::string str16(const char16* s) { std::string o; while (*s) o += (char)*s++; return o; }
static int findParam(Plug& p, const char* title)
{
    const int n = (*p.ctrl)->getParameterCount(p.ctrl);
    for (int i = 0; i < n; ++i) { ParameterInfo pi; (*p.ctrl)->getParameterInfo(p.ctrl, i, &pi); if (str16(pi.title) == title) return (int)pi.id; }
    return -1;
}
// one block of audio through the plugin; params = changes to deliver at the block start
static void run(Plug& p, const float* inL, const float* inR, float* oL, float* oR, int n, std::vector<std::pair<int, double>> params = {}, double tempo = 0, PC* out = nullptr)
{
    float* inb[2] = { (float*)inL, (float*)inR }; float* outb[2] = { oL, oR };
    AudioBusBuffers ib{ 2, 0, inb }, ob{ 2, 0, outb }; PC pc{ &pcV, {} };
    for (auto& pr : params) { PQ* q = new PQ{ &pqV, (uint32_t)pr.first, { { 0, pr.second } } }; pc.q.push_back(q); }
    ProcessContext ctx{}; ctx.state = tempo > 0 ? kTempoValid : 0; ctx.tempo = tempo; ctx.sampleRate = 48000;
    ProcessData d{}; d.processMode = 0; d.symbolicSampleSize = 0; d.numSamples = n; d.numInputs = 1; d.numOutputs = 1; d.inputs = &ib; d.outputs = &ob;
    d.inputParameterChanges = (IParameterChanges*)&pc; d.outputParameterChanges = (IParameterChanges*)out; d.processContext = &ctx;
    (*p.proc)->process(p.proc, &d);
    for (auto* q : pc.q) delete q;
}
static double rms(const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)v[i] * v[i]; return sqrt(s / (double)(b - a)); }

int main(int argc, char** argv)
{
    void* h = dlopen(argc > 1 ? argv[1] : "build/vst3/libmetalguy_vst3_test.so", RTLD_NOW);
    if (!h) { printf("cannot load: %s\n", dlerror()); return 2; }
    typedef void* (*GetF)(); GetF gf = (GetF)dlsym(h, "GetPluginFactory");
    check("exports GetPluginFactory", gf != 0); if (!gf) return 1;
    fac = (FactoryVtbl**)gf();
    PFactoryInfo fi; (*fac)->getFactoryInfo(fac, &fi);
    check("factory: vendor Doctor Disco", !strcmp(fi.vendor, "Doctor Disco"));
    check("factory: one class", (*fac)->countClasses(fac) == 1);
    PClassInfo2 ci; (*fac)->getClassInfo2(fac, 0, &ci);
    check("class: Audio Module Class, MetalGuy, Fx|Distortion", !strcmp(ci.category, "Audio Module Class") && !strcmp(ci.name, "MetalGuy") && !strcmp(ci.subCategories, "Fx|Distortion"), ci.version);
    void* q = 0; check("factory: QI IPluginFactory2", (*fac)->queryInterface(fac, iid_IPluginFactory2, &q) == kResultOk);
    check("factory: unknown IID refused", (*fac)->queryInterface(fac, iid_IMidiMapping, &q) == kNoInterface && q == 0);
    Plug p = make(); check("create: component, processor, controller, context requirements", p.comp && p.proc && p.ctrl && p.req);
    if (!(p.comp && p.proc && p.ctrl && p.req)) return 1;
    check("context requirements ask for the tempo", ((*p.req)->getProcessContextRequirements(p.req) & kNeedTempo) != 0);
    void* z = 0; check("component: unknown IID refused", (*p.comp)->queryInterface(p.comp, iid_IMidiMapping, &z) == kNoInterface);
    check("one audio bus in, one out, no events", (*p.comp)->getBusCount(p.comp, kAudio, kInput) == 1 && (*p.comp)->getBusCount(p.comp, kAudio, kOutput) == 1 && (*p.comp)->getBusCount(p.comp, kEvent, kInput) == 0);
    BusInfo bi; (*p.comp)->getBusInfo(p.comp, kAudio, kInput, 0, &bi); check("input bus is stereo", bi.channelCount == 2);
    uint64_t st = kStereo, mono = 1; check("stereo arrangement accepted", (*p.proc)->setBusArrangements(p.proc, &st, 1, &st, 1) == kResultOk);
    check("mono arrangement refused", (*p.proc)->setBusArrangements(p.proc, &mono, 1, &st, 1) != kResultOk);
    check("64-bit audio refused, 32-bit accepted", (*p.proc)->canProcessSampleSize(p.proc, 1) != kResultOk && (*p.proc)->canProcessSampleSize(p.proc, 0) == kResultOk);
    check("latency is the gate look-ahead (a few ms)", (*p.proc)->getLatencySamples(p.proc) > 0 && (*p.proc)->getLatencySamples(p.proc) < 400);
    (*p.ctrl)->setComponentHandler(p.ctrl, &handler);

    // parameters
    const int np = (*p.ctrl)->getParameterCount(p.ctrl); check("parameter count is the engine's plus the preset list", np > 70, std::to_string(np).c_str());
    bool ids = true, names = true; int hidden = 0, lists = 0, prog = 0;
    for (int i = 0; i < np; ++i)
    {
        ParameterInfo pi; (*p.ctrl)->getParameterInfo(p.ctrl, i, &pi);
        ids &= pi.id == (uint32_t)i; names &= !str16(pi.title).empty();
        if (pi.flags & kIsHidden) ++hidden; if (pi.flags & kIsList) ++lists; if (pi.flags & kIsProgramChange) ++prog;
    }
    check("IDs are the parameter numbers, all titled", ids && names);
    check("hidden: the animation frame and the per-amp copies (13)", hidden == 13, std::to_string(hidden).c_str());
    check("one program-change list (the presets)", prog == 1 && lists > 3);
    const int rhy = findParam(p, "Time Rhythm"), sync = findParam(p, "Time Sync"), bpm = findParam(p, "Time BPM");
    const int vtone = findParam(p, "Vibe Tone"), rmode = findParam(p, "Space Mode"), dtime = findParam(p, "Time Delay"), amp = findParam(p, "Tone");
    check("found Time Rhythm, Sync, BPM, Vibe Tone, Space Mode", rhy >= 0 && sync >= 0 && bpm >= 0 && vtone >= 0 && rmode >= 0 && dtime >= 0);
    { ParameterInfo pi; (*p.ctrl)->getParameterInfo(p.ctrl, rhy, &pi); check("Rhythm is a 5 step list", pi.stepCount == 4 && (pi.flags & kIsList)); }
    { ParameterInfo pi; (*p.ctrl)->getParameterInfo(p.ctrl, rmode, &pi); check("Space Mode is a 3 step list", pi.stepCount == 2); }
    char16 s16[128]; (*p.ctrl)->getParamStringByValue(p.ctrl, rhy, 0.5, s16); check("Rhythm 0.5 reads HALO", str16(s16) == "HALO", str16(s16).c_str());
    (*p.ctrl)->getParamStringByValue(p.ctrl, rmode, 1.0, s16); check("Space Mode 1.0 reads BLOOM", str16(s16) == "BLOOM", str16(s16).c_str());
    (*p.ctrl)->getParamStringByValue(p.ctrl, dtime, 0.5, s16); std::string ts = str16(s16); check("Time Delay 0.5 reads ~87 ms", ts.find("86") == 0 || ts.find("87") == 0, ts.c_str());
    double back = 0; char16 in16[128]; for (int i = 0; i < 128; ++i) in16[i] = (char16)(i < (int)ts.size() ? ts[i] : 0);
    (*p.ctrl)->getParamValueByString(p.ctrl, dtime, in16, &back); check("typed text maps back to the value", fabs(back - 0.5) < 0.01, std::to_string(back).c_str());
    check("plain/normalized round trip", fabs((*p.ctrl)->plainParamToNormalized(p.ctrl, dtime, (*p.ctrl)->normalizedParamToPlain(p.ctrl, dtime, 0.3)) - 0.3) < 1e-4);

    // audio
    (*p.proc)->setupProcessing(p.proc, new ProcessSetup{ 0, 0, 512, 48000.0 });
    (*p.comp)->setActive(p.comp, 1); (*p.proc)->setProcessing(p.proc, 1);
    const int N = 48000;
    std::vector<float> x(N), L(N), R(N);
    for (int i = 0; i < N; ++i) x[i] = 0.25f * sinf(6.2831853f * 196.f * i / 48000.f);
    for (int b = 0; b < N; b += 480) run(p, &x[b], &x[b], &L[b], &R[b], 480);
    bool fin = true; for (int i = 0; i < N; ++i) fin &= isfinite(L[i]) && isfinite(R[i]);
    check("audio: finite", fin); check("audio: sound comes out", rms(L, 24000, N) > 0.02, std::to_string(rms(L, 24000, N)).c_str());
    // Drive changes the level / sound through a parameter change
    const int drive = findParam(p, "Drive"); (void)amp; check("found Drive", drive >= 0);
    std::vector<float> L2(N), R2(N);
    for (int b = 0; b < N; b += 480) run(p, &x[b], &x[b], &L2[b], &R2[b], 480, b == 0 ? std::vector<std::pair<int, double>>{ { drive >= 0 ? drive : 0, 0.0 } } : std::vector<std::pair<int, double>>{});
    double d1 = 0; for (int i = 24000; i < N; ++i) d1 += fabs(L[i] - L2[i]); check("a parameter change reaches the engine", d1 > 1.0, std::to_string(d1).c_str());

    // tempo sync from the host
    const int dmix = findParam(p, "Time Level"), dfb = findParam(p, "Time Fdbk"), hhp = findParam(p, "Time Rhythm");
    Plug p2 = make(); (*p2.proc)->setupProcessing(p2.proc, new ProcessSetup{ 0, 0, 512, 48000.0 }); (*p2.comp)->setActive(p2.comp, 1);
    const int dly = findParam(p2, "Time"); check("found Time (on/off)", dly >= 0);
    std::vector<float> clk(96000, 0.f), oL(96000), oR(96000); for (int i = 0; i < 300; ++i) clk[2000 + i] = 0.3f * sinf(3.14159f * i / 300);
    bool first = true;
    for (int b = 0; b < 96000; b += 480)
    {
        std::vector<std::pair<int, double>> pr; if (first) { pr = { { dly, 1.0 }, { sync, 0.5 }, { rhy, 0.0 }, { dmix, 1.0 }, { dfb, 0.0 } }; first = false; }
        run(p2, &clk[b], &clk[b], &oL[b], &oR[b], 480, pr, 100.0);
    }
    size_t pk = 0; float mx = 0; for (size_t i = 6000; i < 96000; ++i) if (fabsf(oL[i]) > mx) { mx = fabsf(oL[i]); pk = i; }
    const double ms = (double)(pk - 2150) / 48.0; check("Sync HOST: the delay follows the host tempo (100 bpm = 600 ms)", fabs(ms - 600.0) < 15.0, std::to_string(ms).c_str());
    (void)hhp;

    // state
    MemStream ms1{ &msV, {}, 0 }; check("getState writes", (*p2.comp)->getState(p2.comp, (IBStream*)&ms1) == kResultOk && ms1.d.size() > 300, std::to_string(ms1.d.size()).c_str());
    Plug p3 = make(); ms1.pos = 0; check("setState reads it back", (*p3.comp)->setState(p3.comp, (IBStream*)&ms1) == kResultOk);
    bool same = true; int bad = -1;
    for (int i = 0; i < np; ++i)
    {
        ParameterInfo pi; (*p2.ctrl)->getParameterInfo(p2.ctrl, i, &pi); if (pi.id == 6 || (pi.flags & kIsHidden) && str16(pi.title) == "Animation") continue;   // the animation frame is not state
        if (fabs((*p2.ctrl)->getParamNormalized(p2.ctrl, i) - (*p3.ctrl)->getParamNormalized(p3.ctrl, i)) > 1e-6) { same = false; bad = i; }
    }
    check("state round trip: every parameter equal", same, std::to_string(bad).c_str());
    MemStream junk{ &msV, { 1, 2, 3, 4 }, 0 }; check("garbage state refused, not a crash", (*p3.comp)->setState(p3.comp, (IBStream*)&junk) != kResultOk);

    // switching the amp: shared knobs change, host is told (restart) and gets them in the next block
    (*p3.ctrl)->setComponentHandler(p3.ctrl, &handler);
    const int tone = findParam(p3, "Tone"); const int tone2 = tone >= 0 ? tone : 0;
    restarts = 0; (*p3.ctrl)->setParamNormalized(p3.ctrl, tone2, 1.0); (void)tone2;
    check("changing the amp asks the host to re-read the values", restarts >= 1 && (restartFlags & kParamValuesChanged), std::to_string(restarts).c_str());
    PC outc{ &pcV, {} }; std::vector<float> a(480, 0.f), c(480), d(480);
    run(p3, &a[0], &a[0], &c[0], &d[0], 480, {}, 0, &outc);
    check("...and sends the shared knobs back in the next block", outc.q.size() > 10, std::to_string(outc.q.size()).c_str());
    // presets
    const double beforeP = (*p3.ctrl)->getParamNormalized(p3.ctrl, np - 1);
    (*p3.ctrl)->setParamNormalized(p3.ctrl, np - 1, 1.0 / 3.0);
    (*p3.ctrl)->getParamStringByValue(p3.ctrl, np - 1, (*p3.ctrl)->getParamNormalized(p3.ctrl, np - 1), s16);
    check("preset change loads preset 2", str16(s16) == "DIRTY CUT" && beforeP != 1.0 / 3.0, str16(s16).c_str());
    // lifecycle
    (*p3.comp)->release(p3.comp); (*p3.proc)->release(p3.proc); (*p3.ctrl)->release(p3.ctrl); (*p3.req)->release(p3.req);
    Plug p4 = make(); check("instances are reusable after release", p4.comp != 0);
    // sample rates
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        Plug q2 = make(); (*q2.proc)->setupProcessing(q2.proc, new ProcessSetup{ 0, 0, 512, sr }); (*q2.comp)->setActive(q2.comp, 1);
        std::vector<float> xi(9600), l(9600), r(9600); for (int i = 0; i < 9600; ++i) xi[i] = 0.2f * sinf(0.05f * i);
        for (int b = 0; b < 9600; b += 300) run(q2, &xi[b], &xi[b], &l[b], &r[b], 300);
        bool f = true; for (int i = 0; i < 9600; ++i) f &= isfinite(l[i]);
        check(("sample rate " + std::to_string((int)sr) + ": finite output").c_str(), f);
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
