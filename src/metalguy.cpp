// MetalGuy - Rockman-style amps, drive pedal, octaver, gate, chorus, delay and
// reverb as a native VST2 insert effect for Akai MPC standalone, with an animated
// character on the AMP page (clean: headphones, dirty: headbanging).
//
// The file is self-contained and freestanding: it needs no libc, libm or
// libstdc++, so the same source builds for ARM (32 and 64 bit) with a plain
// clang + lld cross toolchain and loads on any MPC OS regardless of glibc.
//
// Signal path (mono core, stereo from the chorus onwards):
//   in -> input gain -> Hi-Z comp -> gate (keyed from the guitar,
//      1.5 ms look-ahead, own threshold per amp) -> compressor -> octaver
//      -> Fluff Drive style pedal -> amp (4x oversampled gain stages, per-amp
//      bass/mid/treble, power amp) -> speaker cab -> RAD chorus -> Halo delay
//      -> Nocturne style reverb (nocturne, plate, spring) -> volume
//
// SPDX-License-Identifier: MIT

#include "vst2.h"

typedef __SIZE_TYPE__ usize;

#ifdef MD_HOSTED
#include <string.h>
#else
extern "C" {
__attribute__((optnone)) void* memset(void* d, int c, usize n)
{ unsigned char* p = (unsigned char*)d; while (n--) *p++ = (unsigned char)c; return d; }
__attribute__((optnone)) void* memcpy(void* d, const void* s, usize n)
{ unsigned char* a = (unsigned char*)d; const unsigned char* b = (const unsigned char*)s; while (n--) *a++ = *b++; return d; }
__attribute__((optnone)) void* memmove(void* d, const void* s, usize n)
{
    unsigned char* a = (unsigned char*)d; const unsigned char* b = (const unsigned char*)s;
    if (a < b) { while (n--) *a++ = *b++; } else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
}
#endif

#define MD_EXPORT extern "C" __attribute__((visibility("default")))

namespace {

// ===========================================================================
// Math (no libm)
// ===========================================================================
union FI { float f; i32 i; };

inline float fabs_(float x) { return __builtin_fabsf(x); }
inline float sqrt_(float x) { return __builtin_sqrtf(x); }
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

inline float exp2_(float x)
{
    if (x < -120.f) return 0.f;
    if (x > 100.f) x = 100.f;
    float fl = (float)(int)x;
    if (fl > x) fl -= 1.f;
    const float f = x - fl;
    const float p = 1.f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    FI u; u.i = ((int)fl + 127) << 23;
    return p * u.f;
}
inline float dB2g(float db) { return exp2_(db * 0.16609640f); }

inline float log2_(float x)
{
    if (x <= 1e-30f) return -100.f;
    FI u; u.f = x;
    int e = ((u.i >> 23) & 255) - 127;
    u.i = (u.i & 0x7fffff) | 0x3f800000;
    float m = u.f;
    if (m > 1.41421356f) { m *= 0.5f; e += 1; }
    const float s = (m - 1.f) / (m + 1.f), s2 = s * s;
    const float ln = 2.f * s * (1.f + s2 * (0.33333333f + s2 * (0.2f + s2 * 0.14285714f)));
    return (float)e + ln * 1.44269504f;
}

// sin(pi*u), u in [-1,1]
inline float sinPi(float u)
{
    const float y = 4.f * u * (1.f - fabs_(u));
    return y * (0.775f + 0.225f * fabs_(y));
}
inline float sin2pi(float p) { return -sinPi(2.f * p - 1.f); }          // p in [0,1)
inline float cos2pi(float p) { p += 0.25f; if (p >= 1.f) p -= 1.f; return sin2pi(p); }

inline float ftanh(float x)
{
    if (x > 3.f) return 1.f;
    if (x < -3.f) return -1.f;
    const float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

const float kPi2 = 6.2831853f;
const float kDen = 1e-20f;                       // anti-denormal bias

// ===========================================================================
// Filters
// ===========================================================================
struct BQC { float b0, b1, b2, a1, a2; };

inline BQC bqNorm(float b0, float b1, float b2, float a0, float a1, float a2)
{ const float r = 1.f / a0; BQC c = { b0 * r, b1 * r, b2 * r, a1 * r, a2 * r }; return c; }

inline BQC bqIdentity() { BQC c = { 1.f, 0.f, 0.f, 0.f, 0.f }; return c; }

inline BQC bqLP(float f, float q, float sr)
{
    f = clampf(f, 10.f, sr * 0.45f);
    const float cs = cos2pi(f / sr), al = sin2pi(f / sr) / (2.f * q);
    return bqNorm((1.f - cs) * .5f, 1.f - cs, (1.f - cs) * .5f, 1.f + al, -2.f * cs, 1.f - al);
}
inline BQC bqHP(float f, float q, float sr)
{
    f = clampf(f, 10.f, sr * 0.45f);
    const float cs = cos2pi(f / sr), al = sin2pi(f / sr) / (2.f * q);
    return bqNorm((1.f + cs) * .5f, -(1.f + cs), (1.f + cs) * .5f, 1.f + al, -2.f * cs, 1.f - al);
}
inline BQC bqPeak(float f, float q, float db, float sr)
{
    f = clampf(f, 10.f, sr * 0.45f);
    const float A = exp2_(db * 0.0830482f);
    const float cs = cos2pi(f / sr), al = sin2pi(f / sr) / (2.f * q);
    return bqNorm(1.f + al * A, -2.f * cs, 1.f - al * A, 1.f + al / A, -2.f * cs, 1.f - al / A);
}
inline BQC bqLowShelf(float f, float db, float sr)
{
    f = clampf(f, 10.f, sr * 0.45f);
    const float A = exp2_(db * 0.0830482f), sA = sqrt_(A);
    const float cs = cos2pi(f / sr), al = sin2pi(f / sr) / (2.f * 0.7071f);
    return bqNorm(A * ((A + 1.f) - (A - 1.f) * cs + 2.f * sA * al),
                  2.f * A * ((A - 1.f) - (A + 1.f) * cs),
                  A * ((A + 1.f) - (A - 1.f) * cs - 2.f * sA * al),
                  (A + 1.f) + (A - 1.f) * cs + 2.f * sA * al,
                  -2.f * ((A - 1.f) + (A + 1.f) * cs),
                  (A + 1.f) + (A - 1.f) * cs - 2.f * sA * al);
}
inline BQC bqHighShelf(float f, float db, float sr)
{
    f = clampf(f, 10.f, sr * 0.45f);
    const float A = exp2_(db * 0.0830482f), sA = sqrt_(A);
    const float cs = cos2pi(f / sr), al = sin2pi(f / sr) / (2.f * 0.7071f);
    return bqNorm(A * ((A + 1.f) + (A - 1.f) * cs + 2.f * sA * al),
                  -2.f * A * ((A - 1.f) + (A + 1.f) * cs),
                  A * ((A + 1.f) + (A - 1.f) * cs - 2.f * sA * al),
                  (A + 1.f) - (A - 1.f) * cs + 2.f * sA * al,
                  2.f * ((A - 1.f) - (A + 1.f) * cs),
                  (A + 1.f) - (A - 1.f) * cs - 2.f * sA * al);
}

struct BQ
{
    BQC c; float z1, z2;
    void init() { c = bqIdentity(); z1 = z2 = 0.f; }
    void clear() { z1 = z2 = 0.f; }
    inline float run(float x)
    {
        const float y = c.b0 * x + z1 + kDen;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

struct OP   // one pole low-pass
{
    float a, y;
    void set(float fc, float sr) { const float w = kPi2 * fc / sr; a = w / (1.f + w); }
    inline float run(float x) { y += a * (x - y) + kDen; return y; }
};
inline float opCoef(float ms, float sr) { return 1.f - exp2_(-1.442695f / (0.001f * ms * sr)); }

struct Smooth
{
    float v, t, a;
    void init(float x, float ms, float sr) { v = t = x; a = opCoef(ms, sr); }
    inline float tick() { v += a * (t - v); return v; }
};

template <int N> struct DL   // power-of-two delay line, linear interpolation
{
    float b[N]; int w;
    void clear() { for (int i = 0; i < N; ++i) b[i] = 0.f; w = 0; }
    inline void push(float x) { b[w] = x; w = (w + 1) & (N - 1); }
    inline float tap(float d) const   // d >= 1 sample after a push
    {
        const int di = (int)d; const float fr = d - (float)di;
        const float a = b[(w - di) & (N - 1)], c = b[(w - di - 1) & (N - 1)];
        return a + (c - a) * fr;
    }
};

// ===========================================================================
// Noise gate: side-chain high-pass, peak detector, hysteresis, hold,
// 1.5 ms look-ahead so the pick attack is never clipped.
// ===========================================================================
struct Gate
{
    DL<256> look; BQ sc;
    float env, gain, aA, aR, aOpen, aClose;
    int hold, holdMax, lookN; bool open;

    void prepare(float sr)
    {
        look.clear(); sc.init(); sc.c = bqHP(130.f, 0.7f, sr);
        env = 0.f; gain = 0.f; hold = 0; open = false;
        aA = opCoef(0.15f, sr); aR = opCoef(18.f, sr); aOpen = opCoef(0.35f, sr);
        aClose = opCoef(120.f, sr);
        holdMax = (int)(0.035f * sr);
        lookN = (int)(0.0015f * sr); if (lookN > 200) lookN = 200; if (lookN < 8) lookN = 8;
    }
    void setRelease(float ms, float sr) { aClose = opCoef(ms, sr); }
    inline float run(float x, bool on, float thr)
    {
        const float s = fabs_(sc.run(x));
        env += (s > env ? aA : aR) * (s - env);
        if (env > thr) { open = true; hold = holdMax; }
        else if (open)
        {
            if (hold > 0) --hold;
            else if (env < thr * 0.5f) open = false;
        }
        const float target = (open || !on) ? 1.f : 0.f;
        gain += (target > gain ? aOpen : aClose) * (target - gain);
        look.push(x);
        return look.tap((float)lookN) * gain;
    }
};

// ===========================================================================
// 4x oversampling (8th order Butterworth up and down) shared by the clippers.
// High gain at 2x folds a lot of harmonics back down as fizz.
// ===========================================================================
struct OS4
{
    BQ up[4], dn[4];
    void init(float sr)
    {
        const float q[4] = { 0.5098f, 0.6013f, 0.9000f, 2.5629f };
        for (int i = 0; i < 4; ++i) { up[i].init(); dn[i].init(); up[i].c = bqLP(sr * 0.43f, q[i], sr * 4.f); dn[i].c = up[i].c; }
    }
    template <class F> inline float run(float x, F f)
    {
        float y = 0.f;
        for (int k = 0; k < 4; ++k)
        {
            float u = k ? 0.f : x * 4.f;
            for (int i = 0; i < 4; ++i) u = up[i].run(u);
            float s = f(u);
            for (int i = 0; i < 4; ++i) s = dn[i].run(s);
            y = s;
        }
        return y;
    }
};

// Noise gate for a single pedal: keyed from the pedal's input, applied to its
// output, so the hiss its own gain adds is shut off too. Knob at minimum = off.
struct PedalGate
{
    float env, gain, aA, aR, aOpen, aClose; int hold, holdMax; bool open;
    void prepare(float sr)
    {
        env = 0.f; gain = 1.f; hold = 0; open = false;
        aA = opCoef(0.15f, sr); aR = opCoef(18.f, sr); aOpen = opCoef(0.35f, sr); aClose = opCoef(70.f, sr);
        holdMax = (int)(0.030f * sr);
    }
    inline float run(float key, float y, float knob)
    {
        const float thr = knob < 0.005f ? 0.f : dB2g(-80.f + 60.f * knob);
        const float s = fabs_(key);
        env += (s > env ? aA : aR) * (s - env);
        if (env > thr) { open = true; hold = holdMax; }
        else if (open) { if (hold > 0) --hold; else if (env < thr * 0.5f) open = false; }
        const float target = (open || thr == 0.f) ? 1.f : 0.f;
        gain += (target > gain ? aOpen : aClose) * (target - gain);
        return y * gain;
    }
};

// ===========================================================================
// Warm Audio Fluff Drive style pedal: a modded Tube Screamer built to drive a
// high gain amp. Controls: Drive, Tone, Level, Mid Enhance with a Pre/Off/Post
// switch (mids pushed into the clipping or added after it), a Low Boost switch
// (Classic = screamer bass cut; Low Boost = tight but full low end for down
// tuning), a 9V/18V switch (18V = more headroom) and a Gate switch
// (Off/Low/High, keyed from the pedal input).
// ===========================================================================
struct Fluff
{
    BQ hp, midA, midB, lowS, tone, tone2; OP legA, legB; OS4 os; PedalGate ng; Smooth on, drv, lvl, ceil, midG;
    float sr, cTone, cMid, cLow, cPos; int midPos, lowB, gateSw;
    void init(float sr_)
    {
        sr = sr_; hp.init(); midA.init(); midB.init(); lowS.init(); tone.init(); tone2.init();
        hp.c = bqHP(35.f, 0.7f, sr); legA.y = legB.y = 0.f; legA.set(720.f, sr); legB.set(60.f, sr);
        os.init(sr); ng.prepare(sr); cTone = cMid = cLow = cPos = -1.f; midPos = 1; lowB = 0; gateSw = 0;
        on.init(0.f, 12.f, sr); drv.init(0.25f, 15.f, sr); lvl.init(1.f, 15.f, sr); ceil.init(0.55f, 20.f, sr); midG.init(0.f, 15.f, sr);
    }
    void set(float drive, float toneK, float levelDb, float mid, int pos, int low, int volt, int gate)
    {
        drv.t = drive; lvl.t = dB2g(levelDb); ceil.t = volt ? 0.9f : 0.55f; midG.t = mid; midPos = pos; gateSw = gate;
        if (toneK != cTone) { cTone = toneK; const float fc = 700.f * exp2_(toneK * 3.1f); tone.c = bqLP(fc, 0.6f, sr); tone2.c = bqLP(fc * 2.4f, 0.7f, sr); }
        if (low != cLow) { cLow = (float)low; lowB = low; legA.set(low ? 240.f : 720.f, sr); lowS.c = bqLowShelf(95.f, low ? 4.0f : 0.f, sr); }
        if (mid != cMid) { cMid = mid; midA.c = bqPeak(780.f, 0.85f, 12.f * mid, sr); midB.c = midA.c; }
    }
    inline float run(float x)
    {
        const float o = on.tick();
        if (o < 0.0005f && on.t < 0.5f) return x;
        float y = hp.run(x);
        y = lowS.run(y);
        if (midPos == 0) y = midA.run(y);                         // Mid Enhance: PRE
        const float d = drv.tick(), rf = 1.f + 160.f * d * d + 10.f * d;
        const float k = ceil.tick();
        y = y + rf * (y - legA.run(y)) + rf * 0.08f * (y - legB.run(y));    // screamer gain stage, more gain above the corner
        y = os.run(y, [k](float v) { return k * ftanh(v * (0.55f / k)); });  // diode clipping in the feedback loop
        y = tone2.run(tone.run(y));
        if (midPos == 2) y = midB.run(y);                         // Mid Enhance: POST
        y *= lvl.tick() * 1.1f * (1.f + (k - 0.55f));      // 18V: more headroom and more output
        y = ng.run(x, y, gateSw == 2 ? 0.70f : (gateSw == 1 ? 0.55f : 0.f));
        return x + (y - x) * o;
    }
};

// ===========================================================================
// Octaver (Boss OC-5 style): POLY = pitch-shifting granular octaves that
// track chords; ORANGE / RODENT = poly + Keeley style distortion.
// ===========================================================================
struct PolyShift
{
    // Two-head granular pitch shifter with waveform-aligned splicing: whenever a
    // head restarts, its start point is chosen (by normalised cross-correlation
    // against the other head's recent output) so the two heads overlap in phase.
    // That removes the amplitude wobble of a naive crossfading shifter and keeps
    // chords intact.
    float buf[4096]; int w; float phase, offA, offB;
    void clear() { for (int i = 0; i < 4096; ++i) buf[i] = 0.f; w = 0; phase = 0.f; offA = offB = 0.f; }
    inline float tapAt(float d) const
    {
        const int di = (int)d; const float fr = d - (float)di;
        const float a = buf[(w - di) & 4095], c = buf[(w - di - 1) & 4095];
        return a + (c - a) * fr;
    }
    float bestOffset(float dRef, int base, int P, int L) const
    {
        const int ref = w - (int)dRef;
        float er = 0.f;
        for (int j = 0; j < L; ++j) { const float r = buf[(ref - j) & 4095]; er += r * r; }
        if (er < 1e-10f) return 0.f;
        float best = -1e30f; int bd = 0;
        for (int d = 0; d <= P; d += 2)
        {
            const int cand = w - (base + d);
            float c = 0.f, ec = 0.f;
            for (int j = 0; j < L; ++j) { const float a = buf[(cand - j) & 4095]; c += a * buf[(ref - j) & 4095]; ec += a * a; }
            const float sc = (c > 0.f ? c * c : -c * c) / (ec + 1e-9f);
            if (sc > best) { best = sc; bd = d; }
        }
        return (float)bd;
    }
    inline float run(float x, float inc, float W, int P, int L, bool up)
    {
        buf[w] = x; w = (w + 1) & 4095;
        float pB = phase + 0.5f; if (pB >= 1.f) pB -= 1.f;
        const float dA = (up ? 1.f - phase : phase) * W + 2.f + offA, dB = (up ? 1.f - pB : pB) * W + 2.f + offB;
        const float sA = sin2pi(phase * 0.5f), sB = sin2pi(pB * 0.5f);
        const float y = tapAt(dA) * (sA * sA) + tapAt(dB) * (sB * sB);
        float np = phase + inc;
        const int base = up ? (int)W + 2 : 2;
        if (np >= 1.f) { np -= 1.f; offA = bestOffset(dB, base, P, L); }
        if (pB + inc >= 1.f) offB = bestOffset(dA, base, P, L);
        phase = np;
        return y;
    }
};

// ===========================================================================
// One-knob Rockman-style compressor / sustainer: the knob sets threshold,
// ratio and make-up together. Fast attack, smooth release, soft knee.
// ===========================================================================
struct Comp
{
    float env, gain, aAtk, aRel, aG; Smooth amt, on;
    void prepare(float sr)
    {
        env = 0.f; gain = 1.f; aAtk = opCoef(1.2f, sr); aRel = opCoef(170.f, sr); aG = opCoef(6.f, sr);
        amt.init(1.f, 20.f, sr); on.init(0.f, 12.f, sr);
    }
    inline float run(float x)
    {
        const float o = on.tick(), m = amt.tick(), c = 1.f;   // fixed at full compression; amt is the wet/dry mix
        if (o < 0.0005f && on.t < 0.5f) return x;
        const float a = fabs_(x);
        env += (a > env ? aAtk : aRel) * (a - env);
        const float thr = -8.f - 28.f * c, ratio = 1.f + 9.f * c, k = 1.f - 1.f / ratio;
        const float over = 6.0206f * log2_(env + 1e-9f) - thr;
        float gr;
        if (over <= -3.f) gr = 0.f;
        else if (over >= 3.f) gr = over * k;
        else gr = k * (over + 3.f) * (over + 3.f) * (1.f / 12.f);
        const float g = dB2g(k * (-10.f - thr) - gr);   // make-up: a normal playing level (peak about -10 dBFS) keeps its level at any setting
        gain += aG * (g - gain);
        return x + (x * gain - x) * o * m;
    }
};

// Keeley Angry Orange style: DS-1 hard-clipping stage into Big Muff style
// cascaded fuzz clipping with a scooped tone stack.
struct Orange
{
    BQ inHp, f1, lp, hp, out; OP legA; OS4 os; PedalGate ng; Smooth dist, tone, lvl; float sr, gateK;
    void prepare(float sr_)
    {
        sr = sr_; inHp.init(); f1.init(); lp.init(); hp.init(); out.init();
        inHp.c = bqHP(70.f, 0.7f, sr); out.c = bqHP(70.f, 0.7f, sr);
        f1.c = bqLP(7500.f, 0.7f, sr); lp.c = bqLP(1100.f, 0.7f, sr); hp.c = bqHP(1100.f, 0.7f, sr);
        legA.y = 0.f; legA.set(600.f, sr);
        os.init(sr); ng.prepare(sr); dist.init(0.75f, 15.f, sr); tone.init(0.5f, 15.f, sr); lvl.init(0.2f, 15.f, sr); gateK = 0.f;
    }
    void set(float d, float t, float level, float gate)
    {
        dist.t = d; tone.t = t; lvl.t = dB2g(-32.f + 32.f * level) * (level < 0.01f ? 0.f : 1.f); gateK = gate;
    }
    inline float run(float x)
    {
        const float v = inHp.run(x), d = dist.tick();
        const float gA = 4.f + 70.f * d * d, gB = 5.f + 45.f * d;
        const float e = v + 1.6f * (v - legA.run(v));
        float y = os.run(e, [gA, gB](float s) {
            s *= gA; const float q = s * s; s = s / sqrt_(sqrt_(1.f + q * q));        // DS-1 hard clip
            float a = ftanh(s * gB * 0.35f);                                          // fuzz stage 1
            float b = ftanh(a * gB * 0.35f + 0.18f) - ftanh(0.18f);                   // fuzz stage 2 (biased)
            return b; });
        y = f1.run(y);
        const float t = tone.tick();
        y = (lp.run(y) * (1.f - t) * 1.15f + hp.run(y) * t * 1.5f);
        y = out.run(y) * lvl.tick();
        return ng.run(x, y, gateK);
    }
};

// ===========================================================================
// Octaver: dry + octave down + octave up, each with its own level.
// POLY = waveform-aligned pitch shifting (tracks chords). ORANGE runs the same
// octaves + dry through a Keeley Angry Orange style distortion with its own gate.
// ===========================================================================
struct Octaver
{
    PolyShift pd, pu; BQ lpD, lpU; Orange orange;
    float W, incD, incU; int P, L;
    Smooth gD, gU, gDry, on, dOr;

    void prepare(float sr)
    {
        pd.clear(); pu.clear(); orange.prepare(sr);
        W = 0.030f * sr; if (W > 2400.f) W = 2400.f;
        P = (int)(0.014f * sr); if (P > 900) P = 900; L = (int)(0.006f * sr); if (L > 300) L = 300; if (L < 64) L = 64;
        incD = 0.5f / W; incU = 1.0f / W;
        lpD.init(); lpD.c = bqLP(2600.f, 0.6f, sr);
        lpU.init(); lpU.c = bqLP(6000.f, 0.6f, sr);
        gD.init(0.f, 12.f, sr); gU.init(0.f, 12.f, sr); gDry.init(1.f, 12.f, sr); on.init(0.f, 12.f, sr);
        dOr.init(0.f, 12.f, sr);
    }
    bool active() const { return on.v > 0.0005f || on.t > 0.5f; }
    inline float run(float x, int mode)
    {
        const float fade = on.tick();
        const float lD = gD.tick(), lU = gU.tick(), lDry = gDry.tick();
        const float dn = lpD.run(pd.run(x, incD, W, P, L, false));
        const float up = lpU.run(pu.run(x, incU, W, P, L, true));
        float wet = x * lDry + dn * lD + up * lU;
        dOr.t = mode == 1 ? 1.f : 0.f;
        const float wo = dOr.tick();
        if (wo > 0.0005f || mode == 1) wet += (orange.run(wet) - wet) * wo;
        return x * (1.f - fade) + wet * fade;
    }
};

// ===========================================================================
// Amp voicings. Four distinct circuits, each with its own gain staging,
// interstage filtering, tone stack, power amp and speaker cabinet.
// ===========================================================================
struct Voice
{
    float inHp, preHz, preDb_, preQ;            // tightening + push *before* the clipping
    float preDb; int n;
    float g[4], bias[4], cHp[4], cLp[4];
    float mudHz, mudDb, midHz, midDb, midQ, bassHz, bassDb, trebHz, trebDb, pwr;
    float cabTop;
    float comp, outDb;
    float gateRel;                              // this amp's noise gate release, ms
    float pwrK;                                 // power amp drive scale: lower = more linear, so the tone stack keeps its authority
};

// Channel order matches the Tone parameter: 0 DIRTY, 1 CLEAN.
const Voice kVoice[2] = {
    // DIRTY - early 2000s hard rock / nu metal: scooped, chunky, big low end, bright bite (CUT switch adds the Revv style mid push)
    { 110.f, 1500.f, 2.f, 0.6f,
      0.f, 3, {12.f, 8.f, 5.f, 0.f}, {0.12f, 0.08f, 0.05f, 0.f},
      {100.f, 90.f, 70.f, 0.f}, {12500.f, 11000.f, 10000.f, 0.f},
      230.f, -1.5f, 700.f, -5.0f, 0.9f, 100.f, 4.5f, 2800.f, 7.5f, 1.2f,
      8800.f, 0.f, -11.4f, 129.8f, 0.4f },
    // CLEAN - Rockman X100 CLN2: bright, squashed, glassy
    { 130.f, 2800.f, 4.f, 0.6f,
      -10.f, 1, {1.1f, 0.f, 0.f, 0.f}, {0.02f, 0.f, 0.f, 0.f},
      {60.f, 0.f, 0.f, 0.f}, {15000.f, 0.f, 0.f, 0.f},
      380.f, -4.5f, 2500.f, 2.0f, 0.7f, 120.f, -2.0f, 3000.f, 10.0f, 1.0f,
      10500.f, 1.f, 5.5f, 119.7f, 0.4f },
};

// ===========================================================================
// Speaker cab: modelled Mesa oversized slant 4x12, Celestion V30 and G12M 25
// blended 50/50, miked Fredman style (two SM57s at the same spot, one on axis
// and one at 55 degrees, summed at equal level). Filter and delay model, not a
// capture of a real cab.
// ===========================================================================
struct Cab
{
    BQ hp, thump, box, v1, v2, v3, g1, g2, g3, lp1, lp2; OP off; DL<64> mic; float d;
    void init(float sr)
    {
        BQ* all[] = { &hp, &thump, &box, &v1, &v2, &v3, &g1, &g2, &g3, &lp1, &lp2 };
        for (BQ* b : all) b->init();
        mic.clear(); off.y = 0.f; off.set(4300.f, sr); d = 1.f + 0.000045f * sr;
        hp.c = bqHP(78.f, 0.95f, sr);                 // oversized closed back
        thump.c = bqPeak(115.f, 1.2f, 1.5f, sr);
        box.c = bqPeak(430.f, 0.9f, -4.5f, sr);
        v1.c = bqPeak(1250.f, 1.4f, -1.5f, sr);       // V30: upper-mid bite
        v2.c = bqPeak(2450.f, 1.3f, 6.5f, sr);
        v3.c = bqPeak(4100.f, 1.8f, 5.0f, sr);
        g1.c = bqPeak(780.f, 0.9f, 2.5f, sr);         // G12M: woody mids, softer top
        g2.c = bqPeak(2750.f, 1.1f, 4.0f, sr);
        g3.c = bqHighShelf(4300.f, -1.5f, sr);
    }
    void setTop(float fc, float sr) { lp1.c = bqLP(fc, 0.5412f, sr); lp2.c = bqLP(fc * 1.08f, 1.3066f, sr); }
    inline float run(float x)
    {
        const float c = box.run(thump.run(hp.run(x)));
        float y = 0.5f * (v3.run(v2.run(v1.run(c))) + g3.run(g2.run(g1.run(c))));
        y = lp2.run(lp1.run(y));
        mic.push(y);
        return 0.5f * (y + off.run(mic.tap(d)));
    }
};

struct Amp
{
    Cab cab;
    BQ inHp, preEq, mud, mid, bass, treb, cutPk, cutSh, aggHp, aggFat; bool cutOn; int agg; float aggG, aggB, aggOut;
    OS4 os; BQ cHp[4]; OP cLp[4];   // gain stages run at 4x
    Smooth pre, ampM, cabM; int tone; float sr, env, aAtk, aRel;

    void prepare(float sr_)
    {
        sr = sr_;
        inHp.init(); preEq.init(); mud.init(); mid.init(); bass.init(); treb.init(); cutPk.init(); cutSh.init(); aggHp.init(); aggFat.init(); cutOn = false; setCut(false); agg = 0; aggG = 1.f; aggB = 0.f; aggOut = 1.f; cab.init(sr);
        os.init(sr);
        env = 0.f; aAtk = opCoef(9.f, sr); aRel = opCoef(220.f, sr);
        for (int i = 0; i < 4; ++i) { cHp[i].init(); cLp[i].y = 0.f; cLp[i].a = 0.5f; }
        pre.init(1.f, 12.f, sr); ampM.init(1.f, 12.f, sr); cabM.init(1.f, 12.f, sr); tone = -1;
    }
    // Revv style CUT: pushes the upper mids and presence so the amp cuts through and sounds brighter.
    void setCut(bool on)
    {
        cutOn = on;
        cutPk.c = bqPeak(2100.f, 0.8f, on ? 5.5f : 0.f, sr);
        cutSh.c = bqHighShelf(4200.f, on ? 4.5f : 0.f, sr);
    }
    // Revv style AGGRESSION: 0 off, 1 GREEN (least saturation), 2 BLUE (tight), 3 RED (most and fattest saturation).
    void setAgg(int a)
    {
        agg = a; aggG = 1.f; aggB = 0.f; aggOut = 1.f;
        if (a == 1) { aggG = 0.6f; aggOut = 1.12f; }
        else if (a == 2) { aggG = 1.f; aggOut = 1.f; aggHp.c = bqHP(190.f, 0.7f, sr); }
        else if (a == 3) { aggG = 1.5f; aggB = 0.04f; aggOut = 0.94f; aggFat.c = bqLowShelf(140.f, 3.f, sr); }
    }
    void setVoice(int t, float bassK, float midK, float trebK)
    {
        tone = t; const Voice& v = kVoice[t]; const float sr4 = sr * 4.f;
        inHp.c = bqHP(v.inHp, 0.7f, sr);
        preEq.c = bqPeak(v.preHz, v.preQ, v.preDb_, sr);
        for (int i = 0; i < v.n; ++i) { cHp[i].c = bqHP(v.cHp[i], 0.6f, sr4); cLp[i].set(v.cLp[i], sr4); }
        mud.c   = bqPeak(v.mudHz, 0.9f, v.mudDb, sr);
        mid.c   = bqPeak(v.midHz, v.midQ, v.midDb + (midK - 0.5f) * 20.f, sr);
        bass.c  = bqLowShelf(v.bassHz, v.bassDb + (bassK - 0.5f) * 24.f, sr);
        treb.c  = bqHighShelf(v.trebHz, v.trebDb + (trebK - 0.5f) * 24.f, sr);
        cab.setTop(v.cabTop, sr);
    }
    inline float run(float x, float outGain)
    {
        const Voice& v = kVoice[tone]; const float xin = x;
        x = preEq.run(inHp.run(x)) * pre.tick();
        if (agg == 2) x = aggHp.run(x);
        if (v.comp > 0.f)   // the X100's built-in squash
        {
            const float a = fabs_(x);
            env += (a > env ? aAtk : aRel) * (a - env);
            x *= 3.4f / (1.f + 16.f * env);
        }
        const float aG = aggG, aB = aggB;
        float y = os.run(x, [this, &v, aG, aB](float s)
        {
            for (int k = 0; k < v.n; ++k)
            {
                s = ftanh(s * v.g[k] * aG + v.bias[k] + aB) - ftanh(v.bias[k] + aB);
                s = cLp[k].run(cHp[k].run(s));
            }
            return s;
        });
        // tone stack + power amp + cabinet
        y = treb.run(bass.run(mid.run(mud.run(y))));
        if (agg == 3) y = aggFat.run(y);
        y *= aggOut;
        if (cutOn) y = cutSh.run(cutPk.run(y));
        { const float pk = v.pwr * v.pwrK; y = ftanh(y * pk) * (1.f / pk); }
        const float yc = cab.run(y);
        const float cm = cabM.tick(), am = ampM.tick();
        y = y + (yc - y) * cm;
        return y * outGain * am + xin * (1.f - am);
    }
};

// ===========================================================================
// Chorus after the Rockman X100 / Stereo Chorus: a single MN3007 style bucket
// brigade line, about 20 ms nominal delay swept between roughly 17 and 23 ms,
// band-limited by the BBD's anti-aliasing and reconstruction filters, with a
// triangle LFO on the clock. The stereo image comes from mixing the same wet
// signal into the two outputs at different levels (the X100 does it with a
// 39k and a 220k resistor), not from two modulated lines. Model, not a capture:
// the LFO rate and the filter corners are estimates.
// ===========================================================================
struct Chorus
{
    DL<4096> d; OP lpIn[2], lpOut[2]; float ph; Smooth mix;
    void prepare(float sr)
    {
        d.clear();
        for (int i = 0; i < 2; ++i) { lpIn[i].y = lpOut[i].y = 0.f; lpIn[i].set(6200.f, sr); lpOut[i].set(5600.f, sr); }
        ph = 0.f; mix.init(0.f, 20.f, sr);
    }
    inline void run(float x, float& L, float& R, float rate, float depth, float sr, float mixT)
    {
        mix.t = mixT; const float m = mix.tick();
        d.push(lpIn[1].run(lpIn[0].run(x)));
        ph += rate / sr; if (ph >= 1.f) ph -= 1.f;
        const float tri = ph < 0.5f ? 4.f * ph - 1.f : 3.f - 4.f * ph;          // -1..1
        const float dev = depth * 2.f * 0.003f;                                   // +-3 ms at the default depth (55 %: +-3.3 ms)
        float w = lpOut[1].run(lpOut[0].run(d.tap((0.0182f + dev * tri) * sr)));
        w = ftanh(w * 1.3f) * (1.f / 1.3f);                                       // the companded BBD's mild saturation
        const float dry = x * (1.f - 0.3f * m);
        L = dry + w * m;
        R = dry + w * m * 0.18f;                                                  // 39k : 220k offset mix
    }
};

// ===========================================================================
// Halo delay - Keeley Halo style dual-voice echo: second voice slightly
// longer and slowly modulated, damped warm feedback, stereo spread.
// ===========================================================================
struct Halo
{
    DL<65536> d[2]; OP damp[2], hp[2]; float modPh, tS, aT; Smooth inG; int maxD;
    void prepare(float sr)
    {
        d[0].clear(); d[1].clear();
        for (int c = 0; c < 2; ++c) { damp[c].y = hp[c].y = 0.f; damp[c].set(5600.f, sr); hp[c].set(140.f, sr); }
        modPh = 0.f; tS = 0.38f * sr; aT = opCoef(45.f, sr); inG.init(0.f, 25.f, sr);
        maxD = (int)(0.9f * sr); if (maxD > 65000) maxD = 65000;
    }
    inline void run(float& L, float& R, bool on, float timeMs, float fb, float halo, float mix, float sr)
    {
        inG.t = on ? 1.f : 0.f; const float ig = inG.tick();
        float tT = timeMs * 0.001f * sr; if (tT > (float)(maxD - 40)) tT = (float)(maxD - 40);
        tS += aT * (tT - tS);
        modPh += 0.33f / sr; if (modPh >= 1.f) modPh -= 1.f;
        const float mod = sin2pi(modPh) * halo * 0.0022f * sr;
        float in[2] = { L, R }, wet[2];
        for (int c = 0; c < 2; ++c)
        {
            const float t = tS * (c ? 1.013f : 1.f);
            float t2 = t * (1.f + 0.115f * halo) + mod;
            const float lim = (float)(maxD - 4); if (t2 > lim) t2 = lim; if (t2 < 4.f) t2 = 4.f;
            const float a = d[c].tap(t < 4.f ? 4.f : t), b = d[c].tap(t2);
            const float voice = a + b * (0.55f * halo);
            float f = damp[c].run(voice); f -= hp[c].run(f);
            f = ftanh(f * 1.15f) * 0.87f;
            d[c].push(in[c] * ig + f * fb);
            wet[c] = voice;
        }
        L = in[0] + wet[0] * mix; R = in[1] + wet[1] * mix;
    }
};

template <int N> inline float apass(DL<N>& d, float x, float len, float g)
{
    const float dd = d.tap(len), v = x - g * dd;
    d.push(v);
    return dd + g * v;
}

// ===========================================================================
// Crystal delay - Strymon TimeLine "Ice" style (a model): a stereo delay whose
// repeats are sliced and replayed at a chosen pitch interval (-12 .. +24
// semitones). The slicer is a two-head crossfading granular pitch shifter in
// the feedback path, so every repeat steps again by the interval.
//   Interval  pitch of the slices      Slice   SHORT / MEDIUM / LONG, scales with the delay time
//   Blend     dry echo <-> Ice echo    Smear   softens the attack of the repeats (allpass diffusion, full bandwidth)
//   High Pass thins the wet after the delay (off .. 900 Hz)       Filter  darkens the repeats
// ===========================================================================
struct Crystal
{
    DL<65536> d[2]; DL<8192> sh[2]; DL<2048> a1[2], a2[2];
    OP damp[2], hpl[2]; Smooth inG; float ph, tS, gS, cF, cH, aT, sr_;
    void prepare(float sr)
    {
        for (int c = 0; c < 2; ++c) { d[c].clear(); sh[c].clear(); a1[c].clear(); a2[c].clear(); damp[c].y = hpl[c].y = 0.f; }
        ph = 0.f; tS = 0.38f * sr; gS = 0.04f * sr; cF = -1.f; cH = -1.f; aT = opCoef(45.f, sr); sr_ = sr; inG.init(0.f, 25.f, sr);
    }
    inline void run(float& L, float& R, bool on, float timeMs, float fb, float blend, float semis, int slice, float smear,
                    float hpHz, float filt, float mix)
    {
        const float sr = sr_;
        inG.t = on ? 1.f : 0.f; const float ig = inG.tick();
        float tT = timeMs * 0.001f * sr; if (tT > 65000.f) tT = 65000.f; if (tT < 64.f) tT = 64.f;
        tS += aT * (tT - tS);
        static const float kSl[3] = { 0.10f, 0.22f, 0.45f };
        float gT = tS * kSl[slice < 0 ? 0 : (slice > 2 ? 2 : slice)];
        gT = clampf(gT, 0.020f * sr, 0.085f * sr);
        gS += aT * (gT - gS);
        if (filt != cF) { cF = filt; const float fc = 15000.f * exp2_(-filt * 4.4f); damp[0].set(fc < sr * 0.42f ? fc : sr * 0.42f, sr); damp[1] = damp[0]; }
        if (hpHz != cH) { cH = hpHz; hpl[0].set(hpHz < 25.f ? 5.f : hpHz, sr); hpl[1] = hpl[0]; }
        const bool hpOn = hpHz >= 25.f;
        const float p = exp2_((float)(int)(semis + (semis < 0.f ? -0.5f : 0.5f)) * (1.f / 12.f));
        ph += (1.f - p) / gS; ph -= (float)(int)ph; if (ph < 0.f) ph += 1.f;
        float in[2] = { L, R }, wet[2];
        for (int c = 0; c < 2; ++c)
        {
            const float t = tS * (c ? 1.011f : 1.f);
            const float x = d[c].tap(t < 4.f ? 4.f : t);
            // slicer: two crossfading read heads
            sh[c].push(x);
            float p1 = ph + (c ? 0.25f : 0.f); p1 -= (float)(int)p1;
            float p2 = p1 + 0.5f; p2 -= (float)(int)p2;
            const float w1 = 0.5f - 0.5f * cos2pi(p1), w2 = 0.5f - 0.5f * cos2pi(p2);
            const float shifted = sh[c].tap(4.f + p1 * gS) * w1 + sh[c].tap(4.f + p2 * gS) * w2;
            float sig = x + blend * (shifted - x);
            if (smear > 0.001f)
            {
                const float q1 = apass(a1[c], sig, 0.0113f * sr, 0.55f);
                const float q2 = apass(a2[c], q1, 0.0231f * sr, 0.55f);
                sig += smear * (q2 - sig);
            }
            const float f = damp[c].run(sig);
            d[c].push(in[c] * ig + ftanh(f * 1.1f) * 0.9f * fb);
            wet[c] = hpOn ? f - hpl[c].run(f) : f;
        }
        L = in[0] + wet[0] * mix; R = in[1] + wet[1] * mix;
    }
};

// ===========================================================================
// Vibe - a radio (band-limited, slightly pinched and driven) with vinyl
// surface noise: hiss, pops and crackle. No pitch wobble.
// ===========================================================================
struct Vibe
{
    BQ hp, hp2, pk, lp1, lp2, lp3, nhp, nlp; Smooth on; unsigned rng; float pop; int next;
    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng >> 8) * (1.f / 16777216.f); }
    void prepare(float sr)
    {
        hp.init(); hp2.init(); pk.init(); lp1.init(); lp2.init(); lp3.init(); nhp.init(); nlp.init();
        hp.c = bqHP(450.f, 0.8f, sr); hp2.c = bqHP(380.f, 0.7f, sr); pk.c = bqPeak(1500.f, 1.1f, 5.f, sr);
        lp1.c = bqLP(3100.f, 0.8f, sr); lp2.c = bqLP(3600.f, 0.7f, sr); lp3.c = bqLP(4200.f, 0.7f, sr);
        nhp.c = bqHP(1800.f, 0.7f, sr); nlp.c = bqLP(9000.f, 0.7f, sr);
        on.init(0.f, 40.f, sr); rng = 0x2545F491u; pop = 0.f; next = (int)(0.05f * sr);
    }
    inline void run(float& L, float& R, bool vOn, float mix, float sr)
    {
        on.t = vOn ? 1.f : 0.f; const float o = on.tick();
        if (o < 1e-4f && !vOn) return;
        float x = 0.5f * (L + R);
        x = hp2.run(hp.run(x)); x = pk.run(x); x = lp3.run(lp2.run(lp1.run(x)));
        x = ftanh(x * 2.2f) * 0.75f * 1.5f;
        // surface noise: constant hiss, plus pops that come alone or in little bursts
        float n = (rnd() * 2.f - 1.f) * 0.0035f;
        if (--next <= 0)
        {
            pop = (rnd() * rnd() * rnd()) * 0.16f * (rnd() < 0.5f ? -1.f : 1.f);
            next = rnd() < 0.35f ? (int)((0.002f + 0.012f * rnd()) * sr) : (int)((0.03f + 0.22f * rnd()) * sr);
        }
        n += pop * (rnd() * 2.f - 1.f) * 4.f; pop *= 0.985f;
        n = nlp.run(nhp.run(n));
        const float wet = x + n;
        const float m = mix * o;
        L = L + (wet - L) * m; R = R + (wet - R) * m;
    }
};

// ===========================================================================
// Space: four algorithms with Level, Decay, Tone, Mod, a high-pass on the
// input and a pre-delay. Models, not captures.
//   NOCTURNE  (Keeley Nocturne style) Dattorro plate tank, long and heavily
//             modulated, with distinct echoes blended into the tail.
//   PLATE     a fat, dense Lexicon style plate: extra input diffusion for a
//             smooth, instant build, long bright-to-dark decay, a thick low
//             end and slow lush modulation. Same plate network as the old
//             Gated, with no gate.
//   TERA      (Boss Tera Echo style, a model) the Echoz engine by GreasyCratez
//             (MIT), see struct Echoz: six bands echo at different, spreading
//             times, each repeat closes its own resonant filter, more the
//             harder you play, around a small diffuse space. Time is S-TIME,
//             Decay FEEDBACK, Tone TONE, Level the mix, Mod the pitch drift,
//             Freeze holds the sound.
// ===========================================================================

// ---------------------------------------------------------------------------
// Echoz engine (TERA algorithm). Ported from "Echoz" by GreasyCratez,
// https://github.com/GreasyCratez/Echoz (MIT License, Copyright (c) 2026 GreasyCratez),
// engine only: no BENT page, no voices (Pedal voice), no deck extras. Changes: freestanding maths, fixed arrays,
// 65536 sample lines, per-sample entry point, the MetalGuy controls drive E.LEVEL (the Space mix), TONE, FEEDBACK
// (Decay), S-TIME (Time), Motion (Mod) and hold (Freeze).
//
// A spread-echo ambience, neither delay nor reverb, modelled on what manuals and reviews of such pedals describe (not
// measured against any hardware): the input is split into 6 bands that echo at different, spreading times; each repeat
// closes its own resonant low-pass, more the harder you play; around a small diffuse space (8-line FDN).
// ---------------------------------------------------------------------------
struct Echoz
{
    enum { B = 6, FD = 8, LINE = 65536, LM = LINE - 1, APL = 2048, APM = APL - 1, FDL = 8192, FDM = FDL - 1, BLK = 16 };
    float line[B][LINE], apA[B][APL], apB[B][APL], fdn[FD][FDL], inAp[2][APL];
    int apD1[B], apD2[B], inApD[2], fdnD[FD];
    int w, fw, ctl; bool fresh;
    float fs, xoC[B - 1], xoS[B - 1][2];
    float hpC, hp, gainC, engC, fastA, fastR, bandA, bandR, govC, holdC, dcC, pkC;
    float frz, fast, dyn, eG, pIn, pHold, pWet, gov, govRoom;
    float t[B], tHeld[B], tStep[B], tapR[B], loopG[B];
    float damp[B], dc[B], dampC, pk[B], ev[B], ic1[B], ic2[B], a1[B], a2[B], a3[B], kk[B];
    float filtMix, lfoPh[B], lfo[B], lfoStep[B], panL[B], panR[B];
    float fdnG[FD], fdnLp[FD], fdnDamp, spaceG, toneC, toneHi, toneLo[2], widthG;
    // settings (0..1 unless noted)
    float sTone, sFb, sTime, sMotion; bool sHold;

    static float pw(float a, float b) { return exp2_(b * log2_(a)); }
    static float ex(float x) { return exp2_(x * 1.44269504f); }
    static float tanPi(float x) { return sinPi(x) / sinPi(x + 0.5f); }          // tan(pi x), x in [0,0.45]
    static float bandMs(int b, float s)
    {
        static const float base[B] = { 86.f, 73.f, 61.f, 52.f, 43.f, 37.f };
        static const float span[B] = { 830.f, 590.f, 450.f, 330.f, 235.f, 170.f };
        return base[b] + s * span[b];
    }
    static float tapRatio(int b) { static const float r[B] = { 0.41f, 0.64f, 0.47f, 0.72f, 0.55f, 0.66f }; return r[b]; }
    // S-TIME law: more knob travel for the short, slapback end
    static float spread01(float x) { return 0.35f * x + 0.65f * x * x; }

    float bandSamples(int b, float sp) const
    {
        const float s = bandMs(b, sp) * 0.001f * fs;
        return clampf(s, 32.f, (float)(LINE - 4096));
    }
    static float rd(const float* l, float delay, int w_)
    {
        const float d = clampf(delay, 2.f, (float)(LINE - 4));
        const int di = (int)d; const float f = d - (float)di;
        const float a = l[(w_ - di) & LM], b = l[(w_ - di - 1) & LM];
        return a + f * (b - a);
    }
    static float allp(float* m, int d, float g, float x, int w_)
    {
        const float z = m[(w_ - d) & APM]; const float v = x - g * z;
        m[w_ & APM] = v; return z + g * v;
    }
    static float knee(float x)
    {
        const float a = fabs_(x); if (a <= 0.8f) return x;
        const float o = a - 0.8f, y = 0.8f + o / (1.f + o * 2.5f);
        return x < 0.f ? -y : y;
    }
    static void hadamard(float* v)
    {
        for (int h = 1; h < FD; h <<= 1)
            for (int i = 0; i < FD; i += h << 1)
                for (int j = i; j < i + h; ++j) { const float x = v[j], y = v[j + h]; v[j] = x + y; v[j + h] = x - y; }
        for (int i = 0; i < FD; ++i) v[i] *= 0.35355339f;
    }

    void prepare(float rate)
    {
        fs = rate > 8000.f ? rate : 48000.f;
        static const float fdnMs[FD] = { 23.3f, 29.7f, 37.1f, 41.3f, 47.9f, 53.7f, 61.9f, 71.3f };
        for (int i = 0; i < FD; ++i) { fdnD[i] = (int)(fdnMs[i] * 0.001f * fs); if (fdnD[i] > FDL - 8) fdnD[i] = FDL - 8; }
        static const float ap1[B] = { 9.1f, 7.7f, 6.1f, 5.3f, 4.1f, 3.1f }, ap2[B] = { 14.9f, 12.3f, 10.7f, 8.9f, 7.3f, 5.9f };
        for (int b = 0; b < B; ++b) { apD1[b] = (int)(ap1[b] * 0.001f * fs); apD2[b] = (int)(ap2[b] * 0.001f * fs); }
        inApD[0] = (int)(0.0047f * fs); inApD[1] = (int)(0.0103f * fs);
        static const float xo[B - 1] = { 260.f, 520.f, 1050.f, 2100.f, 4200.f };
        for (int b = 0; b < B - 1; ++b) xoC[b] = 1.f - ex(-kPi2 * xo[b] / fs);
        hpC = 1.f - ex(-kPi2 * 90.f / fs);
        gainC = 1.f - ex(-1.f / (0.015f * fs)); engC = 1.f - ex(-1.f / (0.008f * fs));
        fastA = 1.f - ex(-1.f / (0.0015f * fs)); fastR = 1.f - ex(-1.f / (0.090f * fs));
        bandA = 1.f - ex(-1.f / (0.0015f * fs)); bandR = 1.f - ex(-1.f / (0.120f * fs));
        govC = 1.f - ex(-1.f / (0.200f * fs)); holdC = ex(-1.f / (4.f * fs));
        dcC = 1.f - ex(-kPi2 * 25.f / fs); pkC = ex(-(float)BLK / (0.9f * fs));
        reset();
    }
    void reset()
    {
        for (int b = 0; b < B; ++b)
        {
            for (int i = 0; i < LINE; ++i) line[b][i] = 0.f;
            for (int i = 0; i < APL; ++i) apA[b][i] = apB[b][i] = 0.f;
            damp[b] = dc[b] = ev[b] = pk[b] = ic1[b] = ic2[b] = lfo[b] = lfoStep[b] = 0.f; lfoPh[b] = 0.17f * (float)b;
        }
        for (int i = 0; i < FD; ++i) { for (int j = 0; j < FDL; ++j) fdn[i][j] = 0.f; fdnLp[i] = 0.f; }
        for (int i = 0; i < 2; ++i) for (int j = 0; j < APL; ++j) inAp[i][j] = 0.f;
        for (int i = 0; i < B - 1; ++i) xoS[i][0] = xoS[i][1] = 0.f;
        hp = 0.f; w = fw = ctl = 0; fast = dyn = 0.f; pIn = pHold = pWet = 0.f; gov = 1.f;
        toneLo[0] = toneLo[1] = 0.f; frz = sHold ? 1.f : 0.f; fresh = true;
        sTone = 0.f; sFb = 0.5f; sTime = 0.5f; sMotion = 1.f;
    }

    // E.LEVEL is fixed here: the Space mix is the level control
    void control()
    {
        const float sp = spread01(sTime);
        const float db = 6.0205999f * log2_(fast + 1e-6f);
        const float now = clampf((db + 36.f) / 30.f, 0.f, 1.f);
        dyn = now > dyn ? now : dyn + (now - dyn) * (float)BLK / (0.45f * fs);

        const float c = 1.f - ex(-(float)BLK / (0.11f * fs));
        for (int b = 0; b < B; ++b)
        {
            const float want = bandSamples(b, sp);
            if (!sHold) tHeld[b] = want;
            const float next = t[b] + (want - t[b]) * c;
            tStep[b] = (next - t[b]) / (float)BLK;
            tapR[b] = tapRatio(b);
        }
        const float fb = sFb;
        float per = 0.10f + 0.80f * fb;
        if (fb > 0.82f) per += (fb - 0.82f) / 0.18f * 0.115f;
        for (int b = 0; b < B; ++b)
        {
            const float tms = tHeld[b] / fs * 1000.f;
            const float g = pw(per, clampf(tms / 300.f, 0.12f, 3.f));
            loopG[b] = (g < 1.02f ? g : 1.02f);
        }
        float rt = 0.45f + 3.4f * fb * fb + 1.0f * sp;
        if (fb > 0.82f) rt += (fb - 0.82f) / 0.18f * 12.f;
        for (int k = 0; k < FD; ++k)
        {
            const float g = exp2_(-9.965784f * (float)fdnD[k] / (rt * fs));     // 10^(-3 d / (rt fs))
            fdnG[k] = g < 0.985f ? g : 0.985f;
        }
        spaceG = 0.34f * (1.45f - 0.75f * sp);

        const float tt = sTone;                                                    // -1 .. +1
        const float pivot = 1800.f * exp2_(tt * 0.7f);
        toneC = 1.f - ex(-kPi2 * pivot / fs);
        toneHi = (tt < 0.f ? 1.f + tt * 0.88f : 1.f + tt * 1.1f) * clampf(1.f + 1.f * (dyn - 0.6f) * 1.3f, 0.45f, 1.8f);
        { float f = 7400.f * exp2_(tt * 1.4f); if (f > 0.45f * fs) f = 0.45f * fs; dampC = 1.f - ex(-kPi2 * f / fs); }
        { float f = 6200.f * exp2_(tt * 1.2f); if (f > 0.45f * fs) f = 0.45f * fs; fdnDamp = 1.f - ex(-kPi2 * f / fs); }
        widthG = 1.f;

        static const float centre[B] = { 260.f, 560.f, 1100.f, 2200.f, 4500.f, 8200.f };
        const float push = 1.f * (0.15f + 1.05f * dyn);
        const float res = 1.2f + 3.2f * clampf(dyn, 0.f, 1.6f);
        filtMix = clampf(0.30f + 0.45f * push, 0.f, 0.95f);
        const float depth = 0.55f + 1.9f * push, lift = 1.7f * dyn - 0.7f;
        for (int b = 0; b < B; ++b)
        {
            pk[b] = ev[b] > pk[b] * pkC ? ev[b] : pk[b] * pkC;
            const float e = pk[b] > 1e-4f ? clampf(ev[b] / pk[b], 0.f, 1.f) : 0.f;
            const float oct = depth * (e - 0.55f) + lift;
            const float fc = clampf(centre[b] * exp2_(oct + tt * 0.5f), 60.f, 0.45f * fs);
            const float g = tanPi(fc / fs);
            kk[b] = 1.f / res;
            a1[b] = 1.f / (1.f + g * (g + kk[b])); a2[b] = g * a1[b]; a3[b] = g * a2[b];
        }
        static const float rate[B] = { 0.23f, 0.37f, 0.52f, 0.71f, 0.93f, 1.17f };
        static const float pan[B] = { -0.18f, 0.50f, -0.68f, 0.74f, -0.86f, 0.92f };
        const float depthMs = sMotion * (0.18f + 1.25f * clampf(dyn, 0.f, 1.4f));
        for (int b = 0; b < B; ++b)
        {
            lfoPh[b] += rate[b] * (float)BLK / fs; if (lfoPh[b] >= 1.f) lfoPh[b] -= 1.f;
            const float amp = depthMs * 0.001f * fs * (1.f - 0.09f * (float)b);
            lfoStep[b] = (amp * sin2pi(lfoPh[b]) - lfo[b]) / (float)BLK;
            const float u = (pan[b] + 1.f) * 0.25f;
            panL[b] = sinPi(0.5f - u) * 1.1f; panR[b] = sinPi(u) * 1.1f;
        }
        // governor room (E.LEVEL fixed at 0.55)
        const float eg = 0.858f;
        float room = 0.5f * eg; if (room > 1.f) room = 1.f;
        room += (fb > 0.82f ? (fb - 0.82f) * 2.f : 0.f);
        govRoom = room;
    }

    // one sample: returns the effect sound (no direct sound)
    inline void run(float l, float r, float& el, float& er)
    {
        if (fresh)
        {
            fresh = false; frz = sHold ? 1.f : 0.f;
            const float sp = spread01(sTime);
            for (int b = 0; b < B; ++b) { t[b] = bandSamples(b, sp); tHeld[b] = t[b]; tStep[b] = 0.f; }
            fast = 0.f; control(); ctl = BLK;
        }
        if (ctl <= 0) { control(); ctl = BLK; }
        --ctl;
        const float mono = 0.5f * (l + r), side = 0.5f * (l - r);
        frz += engC * ((sHold ? 1.f : 0.f) - frz);
        if (fabs_(frz - (sHold ? 1.f : 0.f)) < 1e-4f) frz = sHold ? 1.f : 0.f;
        const float feed = 1.f - frz;
        const float a = fabs_(mono) * feed;
        fast += (a > fast ? fastA : fastR) * (a - fast);
        hp += hpC * (mono - hp);
        const float x = (mono - hp) * feed;

        float band[B]; float rest = x;
        for (int b = 0; b < B - 1; ++b)
        {
            xoS[b][0] += xoC[b] * (rest - xoS[b][0]);
            xoS[b][1] += xoC[b] * (xoS[b][0] - xoS[b][1]);
            band[b] = xoS[b][1]; rest -= band[b];
        }
        band[B - 1] = rest;

        float wl = 0.f, wr = 0.f, mid = 0.f;
        for (int b = 0; b < B; ++b)
        {
            float v = allp(apA[b], apD1[b], 0.55f, band[b], w);
            v = allp(apB[b], apD2[b], 0.45f, v, w);
            t[b] += tStep[b];
            const int loopD = (int)(tHeld[b] + 0.5f);
            const float y = line[b][(w - loopD) & LM];
            damp[b] += dampC * (y - damp[b]);
            dc[b] += dcC * (damp[b] - dc[b]);
            const float back = (damp[b] - dc[b]) * loopG[b];
            float wr0 = knee(v + back + kDen);
            line[b][w] = wr0 + frz * (y - wr0);

            lfo[b] += lfoStep[b];
            const float d1 = t[b] + lfo[b], d2 = t[b] * tapR[b] - lfo[b] * 0.7f;
            const float t1 = rd(line[b], d1, w), t2 = rd(line[b], d2, w);
            const float mag = fabs_(t1) + 0.6f * fabs_(t2);
            ev[b] += (mag > ev[b] ? bandA : bandR) * (mag - ev[b]);
            const float both = t1 + 0.8f * t2;
            const float v3 = both - ic2[b];
            const float v1 = a1[b] * ic1[b] + a2[b] * v3;
            const float v2 = ic2[b] + a2[b] * ic1[b] + a3[b] * v3;
            ic1[b] = 2.f * v1 - ic1[b]; ic2[b] = 2.f * v2 - ic2[b];
            const float filt = 0.75f * v2 + kk[b] * v1;
            const float tap1 = t1 + filtMix * (filt * 0.62f - t1);
            const float tap2 = 0.8f * t2 + filtMix * (filt * 0.45f - 0.8f * t2);
            wl += tap1 * panL[b] + tap2 * panR[b];
            wr += tap1 * panR[b] + tap2 * panL[b];
            mid += tap1 + tap2;
        }
        w = (w + 1) & LM;

        float fin = 0.16f * mid * feed + 0.30f * x;
        fin = allp(inAp[0], inApD[0], 0.62f, fin, fw);
        fin = allp(inAp[1], inApD[1], 0.62f, fin, fw);
        float q[FD];
        for (int k = 0; k < FD; ++k)
        {
            const float y = fdn[k][(fw - fdnD[k]) & FDM];
            fdnLp[k] += fdnDamp * (y - fdnLp[k]);
            const float lossy = fdnLp[k] * fdnG[k];
            q[k] = lossy + frz * (y - lossy);
        }
        hadamard(q);
        for (int k = 0; k < FD; ++k) fdn[k][fw] = q[k] + ((k & 1) ? fin - side * feed * 0.25f : fin + side * feed * 0.25f);
        fw = (fw + 1) & FDM;
        const float rl = (q[0] - q[2] + q[4] - q[6]) * 0.5f, rr = (q[1] - q[3] + q[5] - q[7]) * 0.5f;

        float e1 = wl * 0.74f + rl * spaceG, e2 = wr * 0.74f + rr * spaceG;
        toneLo[0] += toneC * (e1 - toneLo[0]); toneLo[1] += toneC * (e2 - toneLo[1]);
        e1 = toneLo[0] + toneHi * (e1 - toneLo[0]); e2 = toneLo[1] + toneHi * (e2 - toneLo[1]);
        e1 *= 0.858f; e2 *= 0.858f;

        // level governor: the effect is kept from rising above the music that made it
        pIn += govC * (mono * mono - pIn);
        pHold = pIn > pHold * holdC ? pIn : pHold * holdC;
        const float pwr = 0.5f * (e1 * e1 + e2 * e2);
        pWet += govC * (pwr - pWet);
        float g = 1.f;
        const float ceil = pHold * govRoom;
        if (!(frz > 0.5f) && pWet > ceil && pWet > 1e-7f) g = sqrt_((ceil > 1e-7f ? ceil : 1e-7f) / pWet);
        gov += gainC * (g - gov);
        el = e1 * gov; er = e2 * gov;
    }
};

struct Reverb
{
    enum { NTAP = 8 };
    DL<16384> pre; DL<4096> i0, i1, i2, i3, m0, m1;
    DL<16384> dl1, al2, dl2, dr1, ar2, dr2;
    DL<32768> echo;
    DL<4096> i4, i5;                    // PLATE: extra input diffusion
    Echoz ez;                           // TERA
    OP bw, dampL, dampR, fatL, fatR; BQ hp; Smooth inG, decayS;
    float r, lOut, rOut, la, lb, sr, cTone, cHpf; int cMode;

    void prepare(float rate)
    {
        sr = rate; r = rate / 29761.f;
        pre.clear(); i0.clear(); i1.clear(); i2.clear(); i3.clear(); m0.clear(); m1.clear();
        dl1.clear(); al2.clear(); dl2.clear(); dr1.clear(); ar2.clear(); dr2.clear(); echo.clear();
        i4.clear(); i5.clear(); ez.prepare(rate);
        bw.y = dampL.y = dampR.y = fatL.y = fatR.y = 0.f;
        lOut = rOut = 0.f; la = 0.f; lb = 0.37f; cTone = -1.f; cHpf = -1.f; cMode = -1;
        fatL.set(330.f, rate); fatR.set(330.f, rate);
        hp.init();
        inG.init(0.f, 25.f, rate); decayS.init(0.5f, 60.f, rate);
    }
    // mode 0 NOCTURNE, 1 PLATE, 2 TERA
    inline void run(float& L, float& R, bool on, int mode, float mix, float decayK, float tone, float mod, float hpfHz, float preMs,
                    float teraT, bool frz)
    {
        if (tone != cTone || mode != cMode)
        {
            cTone = tone; cMode = mode;
            const float fc = mode == 1 ? 2400.f * exp2_(tone * 2.6f) : 1100.f * exp2_(tone * 3.4f);
            const float fm = fc > sr * 0.42f ? sr * 0.42f : fc;
            dampL.set(fm, sr); dampR.set(fm, sr);
            bw.set(fm * 3.f > sr * 0.4f ? sr * 0.4f : fm * 3.f, sr);
        }
        if (hpfHz != cHpf) { cHpf = hpfHz; hp.c = bqHP(hpfHz, 0.7f, sr); }
        inG.t = on ? 1.f : 0.f; const float ig = inG.tick();

        const float xin = hp.run((L + R) * 0.5f * ig);
        float wL, wR, wg;

        if (mode == 2)
        {
            float pdl = preMs * 0.001f * sr; if (pdl < 1.f) pdl = 1.f; if (pdl > 16000.f) pdl = 16000.f;
            const float pd = pre.tap(pdl); pre.push(xin);
            ez.sTone = tone * 2.f - 1.f; ez.sFb = decayK; ez.sTime = teraT; ez.sMotion = 2.f * mod; ez.sHold = frz;
            ez.run(pd, pd, wL, wR); wg = 4.0f;
        }
        else
        {
            float pdl = preMs * 0.001f * sr; if (pdl < 1.f) pdl = 1.f; if (pdl > 16000.f) pdl = 16000.f;
            const float pd = pre.tap(pdl); pre.push(xin);
            const bool noct = mode == 0;
            decayS.t = noct ? 0.55f + 0.38f * decayK : 0.68f + 0.29f * decayK; const float decay = decayS.tick();
            float e1 = 0.f, e2 = 0.f, x;
            if (noct)
            {
                float l1 = 0.19f * sr, l2 = 0.37f * sr; if (l1 > 32000.f) l1 = 32000.f; if (l2 > 32000.f) l2 = 32000.f;
                e1 = echo.tap(l1); e2 = echo.tap(l2); echo.push(pd + 0.33f * e2);
                x = pd + 0.45f * e1 + 0.32f * e2;
            }
            else x = pd;
            x = bw.run(x);
            x = apass(i0, x, 142.f * r, 0.75f);  x = apass(i1, x, 107.f * r, 0.75f);
            x = apass(i2, x, 379.f * r, 0.625f); x = apass(i3, x, 277.f * r, 0.625f);
            if (!noct) { x = apass(i4, x, 211.f * r, 0.7f); x = apass(i5, x, 163.f * r, 0.7f); }   // PLATE: denser, smoother build

            la += (noct ? 0.9f : 0.7f) / sr; if (la >= 1.f) la -= 1.f;
            lb += (noct ? 1.1f : 0.9f) / sr; if (lb >= 1.f) lb -= 1.f;
            const float exc = (noct ? 5.f + 32.f * mod : 2.f + 6.f * mod) * r;
            float v = apass(m0, x + decay * rOut + kDen, 672.f * r + exc * sin2pi(la), 0.7f);
            float d1 = dl1.tap(4453.f * r); dl1.push(v);
            float a = apass(al2, dampL.run(d1) * decay, 1800.f * r, 0.5f);
            const float newL = dl2.tap(3720.f * r); dl2.push(a);
            v = apass(m1, x + decay * lOut + kDen, 908.f * r + exc * sin2pi(lb), 0.7f);
            d1 = dr1.tap(4217.f * r); dr1.push(v);
            a = apass(ar2, dampR.run(d1) * decay, 2656.f * r, 0.5f);
            const float newR = dr2.tap(3163.f * r); dr2.push(a);
            lOut = newL; rOut = newR;

            wL = dr1.tap(266.f * r) + dr1.tap(2974.f * r) - ar2.tap(1913.f * r) + dr2.tap(1996.f * r)
               - dl1.tap(1990.f * r) - al2.tap(187.f * r) - dl2.tap(1066.f * r);
            wR = dl1.tap(353.f * r) + dl1.tap(3627.f * r) - al2.tap(1228.f * r) + dl2.tap(2673.f * r)
               - dr1.tap(2111.f * r) - ar2.tap(335.f * r) - dr2.tap(121.f * r);
            if (noct) { wL += 0.30f * e1; wR += 0.30f * e2; }
            wg = noct ? 0.80f : 0.90f;

            if (mode == 1)
            {
                // PLATE: a thick low end (the lows ring a little longer and louder, like a big plate)
                wL += 0.9f * fatL.run(wL); wR += 0.9f * fatR.run(wR);
                wg = 0.62f;
            }
        }
        const float dry = 1.f - 0.6f * mix, g = mix * wg;
        L = L * dry + wL * g; R = R * dry + wR * g;
    }
};

// ===========================================================================
// Parameters
// ===========================================================================
enum Param
{
    P_TONE, P_RAD, P_RADMIX, P_RADRATE, P_RADDEPTH,
    P_GATE, P_FRAME,
    P_AMP, P_CAB, P_INGAIN, P_HIZ, P_HIZAMT,
    // the knobs of the selected amp (what the screen and the Q-Links show); each amp keeps its own copy below
    P_DRIVE, P_BASS, P_MID, P_TREB, P_VOL, P_GTHR,
    // each amp has its own Drive, Bass, Mid, Treble, Volume and Gate threshold (DIRTY, CLEAN)
    P_DRIVE0, P_BASS0, P_MID0, P_TREB0, P_VOL0, P_GTHR0,
    P_DRIVE1, P_BASS1, P_MID1, P_TREB1, P_VOL1, P_GTHR1,
    P_CUT,                       // DIRTY only: Revv style CUT switch
    // Fluff Drive style pedal
    P_BOOST, P_FDRIVE, P_FTONE, P_FLEVEL, P_FMID, P_FMIDPOS, P_FLOWB, P_FVOLT, P_FGATE,
    P_COMPON, P_COMP,
    P_OCT, P_OMODE, P_OCT1, P_OCTUP, P_ODIR, P_ORDIST, P_ORTONE, P_ORLVL, P_ORGATE,
    P_DLY, P_DTIME, P_DFB, P_HALO, P_DMIX,
    P_REV, P_RMODE, P_RMIX, P_RDECAY, P_RTONE, P_RMOD, P_RHPF, P_RPRE,
    P_AGG,                       // DIRTY only: Revv style AGGRESSION switch (OFF, GREEN, BLUE, RED)
    P_RTIME, P_RFRZ,            // Space: TERA spread time (S-TIME) and freeze
    P_DMODE, P_CINT, P_CSLICE, P_CBLEND, P_CSMEAR, P_CHP, P_CFILT,   // Time: HALO / CRYSTAL mode and the Crystal (Ice) controls
    P_VIBE, P_VMIX,             // Vibe: radio + vinyl on the main page, and its mix
    P_COUNT
};
const int kAmps = 2;
const int kChanParams = 6;       // per amp: Drive, Bass, Mid, Treble, Volume, Gate threshold
enum Kind { K_FLOAT, K_LOG, K_CHOICE, K_BOOL };

struct ParamSpec { const char* name; const char* unit; int kind; float lo, hi, def; int n; const char* const* names; int dec; };

const char* const kToneN[]  = { "DIRTY", "CLEAN" };
const char* const kAggN[] = { "OFF", "GREEN", "BLUE", "RED" };
const char* const kDModeN[] = { "HALO", "CRYSTAL" };
const char* const kSliceN[] = { "SHORT", "MEDIUM", "LONG" };
const char* const kRModeN[] = { "NOCTURNE", "PLATE", "TERA" };
const char* const kOModeN[] = { "POLY", "RAGE" };
// Picture shown in the middle of the AMP page: 0 = blank (the static pose of the selected amp shows),
// 1..8 = DIRTY frames, 9..14 = CLEAN frames. The plugin steps it by itself (see Engine::process).
const char* const kFrameN[] = { "-", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "D8", "C1", "C2", "C3", "C4", "C5", "C6" };
const char* const kMidPosN[] = { "PRE", "OFF", "POST" };
const char* const kLowBN[]  = { "CLASSIC", "LOW BOOST" };
const char* const kVoltN[]  = { "9V", "18V" };
const char* const kFGateN[] = { "OFF", "LOW", "HIGH" };

const ParamSpec kSpec[P_COUNT] = {
    { "Tone", "", K_CHOICE, 0, 1, 0, 2, kToneN, 0 },
    { "Rad", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Chorus Level", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Chorus Rate", "Hz", K_FLOAT, 0.1f, 3.f, 0.65f, 0, 0, 2 },
    { "Chorus Depth", "%", K_FLOAT, 0, 100, 55, 0, 0, 0 },
    { "Gate", "", K_BOOL, 0, 1, 1, 0, 0, 0 },
    { "Animation", "", K_CHOICE, 0, 14, 0, 15, kFrameN, 0 },
    { "Amp", "", K_BOOL, 0, 1, 1, 0, 0, 0 },
    { "Cab", "", K_BOOL, 0, 1, 1, 0, 0, 0 },
    { "In Gain", "dB", K_FLOAT, 0, 30, 0, 0, 0, 1 },
    { "Hi-Z Comp", "", K_BOOL, 0, 1, 1, 0, 0, 0 },
    { "Hi-Z Amount", "%", K_FLOAT, 0, 100, 60, 0, 0, 0 },
    { "Drive", "%", K_FLOAT, 0, 100, 62, 0, 0, 0 },
    { "Bass", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Mid", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Treble", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Volume", "dB", K_FLOAT, -24, 12, 0, 0, 0, 1 },
    { "Gate Thr", "dB", K_FLOAT, -80, -20, -52, 0, 0, 0 },
    { "DIRTY Drive", "%", K_FLOAT, 0, 100, 54, 0, 0, 0 },
    { "DIRTY Bass", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "DIRTY Mid", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "DIRTY Treble", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "DIRTY Volume", "dB", K_FLOAT, -24, 12, 0, 0, 0, 1 },
    { "DIRTY Gate", "dB", K_FLOAT, -80, -20, -54, 0, 0, 0 },
    { "CLEAN Drive", "%", K_FLOAT, 0, 100, 28, 0, 0, 0 },
    { "CLEAN Bass", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "CLEAN Mid", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "CLEAN Treble", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "CLEAN Volume", "dB", K_FLOAT, -24, 12, 0, 0, 0, 1 },
    { "CLEAN Gate", "dB", K_FLOAT, -80, -20, -64, 0, 0, 0 },
    { "Cut", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Boost", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Boost Drive", "%", K_FLOAT, 0, 100, 25, 0, 0, 0 },
    { "Boost Tone", "%", K_FLOAT, 0, 100, 55, 0, 0, 0 },
    { "Boost Level", "dB", K_FLOAT, -20, 12, 0, 0, 0, 1 },
    { "Mid Enhance", "%", K_FLOAT, 0, 100, 40, 0, 0, 0 },
    { "Mid Switch", "", K_CHOICE, 0, 2, 0, 3, kMidPosN, 0 },
    { "Low Switch", "", K_CHOICE, 0, 1, 0, 2, kLowBN, 0 },
    { "Voltage", "", K_CHOICE, 0, 1, 0, 2, kVoltN, 0 },
    { "Boost Gate", "", K_CHOICE, 0, 2, 0, 3, kFGateN, 0 },
    { "Compressor", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Comp Mix", "%", K_FLOAT, 0, 100, 100, 0, 0, 0 },
    { "Octaver", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Oct Mode", "", K_CHOICE, 0, 1, 0, 2, kOModeN, 0 },
    { "Oct Down", "%", K_FLOAT, 0, 100, 60, 0, 0, 0 },
    { "Oct Up", "%", K_FLOAT, 0, 100, 0, 0, 0, 0 },
    { "Dry", "%", K_FLOAT, 0, 100, 100, 0, 0, 0 },
    { "Rage Dist", "%", K_FLOAT, 0, 100, 70, 0, 0, 0 },
    { "Rage Tone", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Rage Level", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Rage Gate", "dB", K_FLOAT, -80, -20, -55, 0, 0, 0 },
    { "Time", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Time Delay", "ms", K_LOG, 40, 900, 380, 0, 0, 0 },
    { "Time Fdbk", "%", K_FLOAT, 0, 85, 38, 0, 0, 0 },
    { "Time Halo", "%", K_FLOAT, 0, 100, 45, 0, 0, 0 },
    { "Time Level", "%", K_FLOAT, 0, 60, 22, 0, 0, 0 },
    { "Space", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Space Mode", "", K_CHOICE, 0, 2, 0, 3, kRModeN, 0 },
    { "Space Level", "%", K_FLOAT, 0, 100, 30, 0, 0, 0 },
    { "Space Decay", "%", K_FLOAT, 0, 100, 55, 0, 0, 0 },
    { "Space Tone", "%", K_FLOAT, 0, 100, 55, 0, 0, 0 },
    { "Space Mod", "%", K_FLOAT, 0, 100, 40, 0, 0, 0 },
    { "Space HPF", "Hz", K_LOG, 20, 800, 80, 0, 0, 0 },
    { "Space Pre-Delay", "ms", K_FLOAT, 0, 100, 12, 0, 0, 0 },
    { "Aggression", "", K_CHOICE, 0, 3, 0, 4, kAggN, 0 },
    { "Space Tera Time", "%", K_FLOAT, 0, 100, 50, 0, 0, 0 },
    { "Space Freeze", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Time Mode", "", K_CHOICE, 0, 1, 0, 2, kDModeN, 0 },
    { "Crystal Interval", "st", K_FLOAT, -12, 24, 12, 0, 0, 0 },
    { "Crystal Slice", "", K_CHOICE, 0, 2, 1, 3, kSliceN, 0 },
    { "Crystal Blend", "%", K_FLOAT, 0, 100, 60, 0, 0, 0 },
    { "Crystal Smear", "%", K_FLOAT, 0, 100, 35, 0, 0, 0 },
    { "Crystal High Pass", "Hz", K_LOG, 20, 900, 20, 0, 0, 0 },
    { "Crystal Filter", "%", K_FLOAT, 0, 100, 30, 0, 0, 0 },
    { "Vibe", "", K_BOOL, 0, 1, 0, 0, 0, 0 },
    { "Vibe Mix", "%", K_FLOAT, 0, 100, 100, 0, 0, 0 },
};
static_assert(sizeof(kSpec) / sizeof(kSpec[0]) == P_COUNT, "spec/enum mismatch");

inline float plainOf(int i, float v)
{
    const ParamSpec& s = kSpec[i]; v = clampf(v, 0.f, 1.f);
    switch (s.kind)
    {
        case K_LOG:    return exp2_(log2_(s.lo) + v * (log2_(s.hi) - log2_(s.lo)));
        case K_CHOICE: return (float)(int)(v * (float)(s.n - 1) + 0.5f);
        case K_BOOL:   return v >= 0.5f ? 1.f : 0.f;
        default:       return s.lo + (s.hi - s.lo) * v;
    }
}
inline float normOf(int i, float p)
{
    const ParamSpec& s = kSpec[i];
    switch (s.kind)
    {
        case K_LOG:    return (log2_(p) - log2_(s.lo)) / (log2_(s.hi) - log2_(s.lo));
        case K_CHOICE: return s.n > 1 ? p / (float)(s.n - 1) : 0.f;
        case K_BOOL:   return p >= 0.5f ? 1.f : 0.f;
        default:       return (p - s.lo) / (s.hi - s.lo);
    }
}

int fmtNum(char* o, float v, int dec, int cap)
{
    int n = 0; if (v < 0.f) { o[n++] = '-'; v = -v; } else if (dec > 0 && cap == 1) { o[n++] = '+'; }
    float scale = 1.f; for (int i = 0; i < dec; ++i) scale *= 10.f;
    int total = (int)(v * scale + 0.5f);
    int ip = total, fp = 0; int div = 1; for (int i = 0; i < dec; ++i) div *= 10;
    if (dec > 0) { ip = 0; while (total >= div) { total -= div; ++ip; } fp = total; }
    char tmp[12]; int t = 0; if (ip == 0) tmp[t++] = '0';
    while (ip > 0) { int q = 0, r = ip; while (r >= 10) { r -= 10; ++q; } tmp[t++] = (char)('0' + r); ip = q; }
    while (t) o[n++] = tmp[--t];
    if (dec > 0)
    {
        o[n++] = '.'; char fr[4]; for (int i = dec - 1; i >= 0; --i) { int q = 0, r = fp; while (r >= 10) { r -= 10; ++q; } fr[i] = (char)('0' + r); fp = q; }
        for (int i = 0; i < dec; ++i) o[n++] = fr[i];
    }
    o[n] = 0; return n;
}
void cpy(char* d, const char* s, int cap) { int i = 0; while (s[i] && i < cap - 1) { d[i] = s[i]; ++i; } d[i] = 0; }
void cat(char* d, const char* s, int cap) { int n = 0; while (d[n]) ++n; int i = 0; while (s[i] && n + i < cap - 1) { d[n + i] = s[i]; ++i; } d[n + i] = 0; }

// ===========================================================================
// Engine
// ===========================================================================
struct Engine
{
    float pv[P_COUNT];
    float sr; int monoMode;           // 0 sum, 1 left, 2 right
    int program; bool ready;

    Gate gate; Comp comp; Octaver oct; Fluff fluff; Amp amp; Chorus chorus; Halo halo; Crystal crystal; Vibe vibe; Reverb rev;
    Smooth level, radOn; BQ dcL, dcR;
    float cTone, cBass, cMid, cTreb, cHiz, animAcc; int animF;
    BQ hizPk, hizS1; Smooth inGain, hizGain;

    // The selected amp's knobs are mirrored into P_DRIVE..P_GTHR so one fixed set of controls and Q-Links edits whichever amp is on.
    int curAmp() const { return (int)plainOf(P_TONE, pv[P_TONE]); }
    void syncShared() { const int b = P_DRIVE0 + curAmp() * kChanParams; for (int k = 0; k < kChanParams; ++k) pv[P_DRIVE + k] = pv[b + k]; }
    void applyDefaults()
    {
        for (int i = 0; i < P_COUNT; ++i) pv[i] = normOf(i, kSpec[i].def);
        syncShared();
    }
    // Returns true when the selected amp changed, so the host has to be told the knobs now show other values.
    bool set(int i, float v)
    {
        v = clampf(v, 0.f, 1.f);
        if (i < 0 || i >= P_COUNT) return false;
        if (i == P_TONE) { const int old = curAmp(); pv[i] = v; if (curAmp() != old) { syncShared(); return true; } return false; }
        pv[i] = v;
        if (i >= P_DRIVE && i < P_DRIVE + kChanParams) pv[P_DRIVE0 + curAmp() * kChanParams + (i - P_DRIVE)] = v;
        else if (i >= P_DRIVE0 && i < P_DRIVE0 + kAmps * kChanParams)
        { const int c = (i - P_DRIVE0) / kChanParams; if (c == curAmp()) pv[P_DRIVE + (i - P_DRIVE0) % kChanParams] = v; }
        return false;
    }

    void prepare(float rate)
    {
        sr = rate < 8000.f ? 44100.f : rate; monoMode = 0;
        gate.prepare(sr); comp.prepare(sr); oct.prepare(sr); fluff.init(sr); amp.prepare(sr);
        chorus.prepare(sr); halo.prepare(sr); crystal.prepare(sr); vibe.prepare(sr); rev.prepare(sr);
        level.init(1.f, 15.f, sr); radOn.init(0.f, 15.f, sr);
        dcL.init(); dcR.init(); dcL.c = bqHP(18.f, 0.7f, sr); dcR.c = dcL.c;
        hizPk.init(); hizS1.init(); inGain.init(1.f, 15.f, sr); hizGain.init(1.f, 15.f, sr);
        cTone = cBass = cMid = cTreb = cHiz = -1.f; animAcc = 0.f; animF = 0; ready = true;
    }

    float P(int i) const { return plainOf(i, pv[i]); }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        // --- parameters -------------------------------------------------
        const int tone = (int)P(P_TONE);
        const int ci = P_DRIVE0 + tone * kChanParams;          // this amp's own knobs
        const float driveK = pv[ci], bassK = pv[ci + 1], midK = pv[ci + 2], trebK = pv[ci + 3];
        if ((float)tone != cTone || bassK != cBass || midK != cMid || trebK != cTreb)
        {
            if ((float)tone != cTone) gate.setRelease(kVoice[tone].gateRel, sr);
            cTone = (float)tone; cBass = bassK; cMid = midK; cTreb = trebK; amp.setVoice(tone, bassK, midK, trebK);
        }
        { const bool cut = tone == 0 && P(P_CUT) > 0.5f; if (cut != amp.cutOn) amp.setCut(cut); }
        { const int ag = tone == 0 ? (int)P(P_AGG) : 0; if (ag != amp.agg) amp.setAgg(ag); }
        fluff.set(pv[P_FDRIVE], pv[P_FTONE], P(P_FLEVEL), pv[P_FMID], (int)P(P_FMIDPOS), (int)P(P_FLOWB), (int)P(P_FVOLT), (int)P(P_FGATE));
        oct.orange.set(pv[P_ORDIST], pv[P_ORTONE], pv[P_ORLVL], pv[P_ORGATE]);
        // Hi-Z compensation: a line input loads the pickups (~10k), which rolls off the
        // top end and leaves it dark and boomy. Put the highs and the resonant peak back,
        // and add the gain an instrument input would have had. The gain goes in after
        // the gate, so it doesn't move the gate threshold.
        const bool hizOn = P(P_HIZ) > 0.5f; const float hz = pv[P_HIZAMT];
        if (hz != cHiz)
        {
            cHiz = hz;
            hizPk.c = bqPeak(3400.f, 0.8f, 5.f * hz, sr);
            hizS1.c = bqHighShelf(1300.f, 8.f * hz, sr);
        }
        hizGain.t = hizOn ? dB2g(15.f * hz) : 1.f;
        inGain.t = dB2g(P(P_INGAIN));

        const Voice& vo = kVoice[tone];
        amp.pre.t = dB2g(vo.preDb + (driveK - 0.5f) * 36.f);
        level.t = dB2g(P(ci + 4));
        const bool gateOn = P(P_GATE) > 0.5f;
        const float gthr = dB2g(P(ci + 5));                      // this amp's gate threshold, keyed from the guitar input
        fluff.on.t = P(P_BOOST) > 0.5f ? 1.f : 0.f;
        amp.ampM.t = P(P_AMP) > 0.5f ? 1.f : 0.f; amp.cabM.t = P(P_CAB) > 0.5f ? 1.f : 0.f;
        const bool octOn = P(P_OCT) > 0.5f;
        oct.on.t = octOn ? 1.f : 0.f;
        oct.gD.t = pv[P_OCT1] * 1.5f; oct.gU.t = pv[P_OCTUP] * 1.5f; oct.gDry.t = pv[P_ODIR];
        comp.on.t = P(P_COMPON) > 0.5f ? 1.f : 0.f; comp.amt.t = pv[P_COMP];
        const int omode = (int)P(P_OMODE);
        const bool radP = P(P_RAD) > 0.5f;
        const float radMix = radP ? pv[P_RADMIX] * 0.9f : 0.f;
        const float radRate = P(P_RADRATE), radDepth = pv[P_RADDEPTH];
        const bool revOn = P(P_REV) > 0.5f; const int rMode = (int)P(P_RMODE);
        const float rMix = pv[P_RMIX], rDecay = pv[P_RDECAY], rTone = pv[P_RTONE], rMod = pv[P_RMOD], rHpf = P(P_RHPF), rPre = P(P_RPRE);
        const float rTime = pv[P_RTIME]; const bool rFrz = P(P_RFRZ) > 0.5f;
        const bool dlyOn = P(P_DLY) > 0.5f; const int dMode = (int)P(P_DMODE);
        const float cInt = P(P_CINT), cBlend = pv[P_CBLEND], cSmear = pv[P_CSMEAR], cHp = P(P_CHP), cFilt = pv[P_CFILT];
        const int cSlice = (int)P(P_CSLICE); const bool vibeOn = P(P_VIBE) > 0.5f; const float vMix = pv[P_VMIX];
        const float dTime = P(P_DTIME), dFb = P(P_DFB) * 0.01f, dHalo = pv[P_HALO], dMix = P(P_DMIX) * 0.01f;

        // --- mono source selection -------------------------------------
        float eL = 0.f, eR = 0.f;
        for (int i = 0; i < n; i += 2) { eL += inL[i] * inL[i]; eR += inR[i] * inR[i]; }
        if (eL > 100.f * eR + 1e-9f) monoMode = 1;
        else if (eR > 100.f * eL + 1e-9f) monoMode = 2;
        else if (eL > 1e-9f || eR > 1e-9f) monoMode = 0;

        bool bad = false;
        for (int i = 0; i < n; ++i)
        {
            float x = monoMode == 1 ? inL[i] : (monoMode == 2 ? inR[i] : 0.5f * (inL[i] + inR[i]));
            x *= inGain.tick();
            if (hizOn) x = hizS1.run(hizPk.run(x));
            x = gate.run(x, gateOn, gthr) * hizGain.tick();
            x = comp.run(x);
            if (oct.active() || octOn) x = oct.run(x, omode);
            x = fluff.run(x);
            float y = amp.run(x, dB2g(vo.outDb));
            float L, R;
            chorus.run(y, L, R, radRate, radDepth, sr, radMix);
            halo.run(L, R, dlyOn && dMode == 0, dTime, dFb, dHalo, dMix, sr);
            crystal.run(L, R, dlyOn && dMode == 1, dTime, dFb, cBlend, cInt, cSlice, cSmear, cHp, cFilt, dMix);
            rev.run(L, R, revOn, rMode, rMix, rDecay, rTone, rMod, rHpf, rPre, rTime, rFrz);
            const float g = level.tick();
            L = dcL.run(L) * g; R = dcR.run(R) * g;
            vibe.run(L, R, vibeOn, vMix, sr);
            L = soft(L); R = soft(R);
            if (!(L == L) || !(R == R)) bad = true;
            outL[i] = L; outR[i] = R;
        }
        if (bad)
        {
            prepare(sr);
            for (int i = 0; i < n; ++i) { outL[i] = 0.f; outR[i] = 0.f; }
        }

        // --- the character on the AMP page: CLEAN has 6 frames at 6 fps, DIRTY 8 frames at 8 fps ---
        {
            const int nf = tone == 0 ? 8 : 6; const float per = sr / (float)nf;
            animAcc += (float)n; while (animAcc >= per) { animAcc -= per; ++animF; }
            animF %= nf;
            pv[P_FRAME] = (float)(1 + (tone == 0 ? 0 : 8) + animF) / 14.f;
        }
    }

    static inline float soft(float x)
    {
        const float a = fabs_(x);
        if (a < 0.8f) return x;
        const float s = x < 0.f ? -1.f : 1.f;
        return s * (0.8f + 0.2f * ftanh((a - 0.8f) * 5.f));
    }
};

// ===========================================================================
// Programs
// ===========================================================================
const int kNumPrograms = 4;
const char* const kProgName[kNumPrograms] = { "DIRTY", "DIRTY CUT", "CLEAN", "OCTAVE LEAD" };

void loadProgram(Engine& e, int idx)
{
    const float keepFrame = e.pv[P_FRAME];
    e.applyDefaults();
    auto S = [&](int p, float plain) { e.pv[p] = normOf(p, plain); };
    switch (idx)
    {
        case 0: S(P_TONE, 0); S(P_BOOST, 1); S(P_FDRIVE, 20); S(P_FLEVEL, 4); S(P_FMID, 45); break;
        case 1: S(P_TONE, 0); S(P_CUT, 1); S(P_COMPON, 1); S(P_COMP, 100); S(P_REV, 1); S(P_RMODE, 0); S(P_RMIX, 20); S(P_BOOST, 1); S(P_FDRIVE, 15); S(P_FLEVEL, 2); S(P_FTONE, 60);
                S(P_RAD, 1); S(P_RADMIX, 35); S(P_DLY, 1); S(P_DMIX, 24); S(P_HALO, 60); break;
        case 2: S(P_TONE, 1); S(P_COMPON, 1); S(P_COMP, 100); S(P_REV, 1); S(P_RMODE, 1); S(P_RMIX, 28); S(P_RAD, 1); S(P_RADMIX, 55); S(P_DLY, 1); S(P_DMIX, 18); break;
        case 3: S(P_TONE, 0); S(P_CUT, 1); S(P_OCT, 1); S(P_OMODE, 0); S(P_OCT1, 65); S(P_OCTUP, 25); S(P_BOOST, 1); break;
    }
    e.syncShared();
    e.pv[P_FRAME] = keepFrame;
    e.program = idx;
}

// ===========================================================================
// VST2 glue
// ===========================================================================
void paramDisplay(Engine& e, int i, char* out)
{
    const ParamSpec& s = kSpec[i]; const float p = plainOf(i, e.pv[i]);
    if (s.kind == K_BOOL) { cpy(out, p > 0.5f ? "ON" : "OFF", 24); return; }
    if (s.kind == K_CHOICE)
    {
        cpy(out, s.names[(int)p], 24); return;
    }
    if (i == P_ORGATE && e.pv[i] < 0.005f) { cpy(out, "OFF", 24); return; }
    char t[16]; fmtNum(t, p, s.dec, 0); cpy(out, t, 24);
    if (s.unit[0]) { cat(out, " ", 24); cat(out, s.unit, 24); }
}

struct Instance { AEffect fx; Engine eng; bool used; HostCallback host; float sentFrame; bool syncPending; };

// MPC only redraws a control when the plugin reports it, so when the picture moves to its next
// frame the plugin says so (at most 8 times a second). Called from the audio callback, after process.
void reportAnim(AEffect* a)
{
    Instance& in = *(Instance*)a->object; Engine& e = in.eng;
    if (!in.host) return;
    const float v = e.pv[P_FRAME];
    if (fabs_(v - in.sentFrame) < 0.001f) return;
    in.sentFrame = v;
    in.host(a, 0 /* audioMasterAutomate */, P_FRAME, 0, 0, v);
    in.host(a, 42 /* audioMasterUpdateDisplay */, 0, 0, 0, 0.f);
}
Instance g_pool[4];

Engine& E(AEffect* a) { return ((Instance*)a->object)->eng; }

void procRep(AEffect* a, float** in, float** out, i32 n)
{
    Engine& e = E(a); if (!e.ready) return;
    const float* il = in[0]; const float* ir = in[1] ? in[1] : in[0];
    e.process(il, ir, out[0], out[1], n);
    reportAnim(a);
    Instance& inst = *(Instance*)a->object;
    if (inst.syncPending && inst.host)      // another amp was selected: tell the host the shared knobs changed
    {
        inst.syncPending = false;
        for (int k = 0; k < kChanParams; ++k) inst.host(a, 0 /* audioMasterAutomate */, P_DRIVE + k, 0, 0, e.pv[P_DRIVE + k]);
        inst.host(a, 42 /* audioMasterUpdateDisplay */, 0, 0, 0, 0.f);
    }
}
void procAcc(AEffect* a, float** in, float** out, i32 n)
{
    float tl[256], tr[256]; Engine& e = E(a); if (!e.ready) return;
    for (int base = 0; base < n; base += 256)
    {
        const int m = n - base < 256 ? n - base : 256;
        e.process(in[0] + base, (in[1] ? in[1] : in[0]) + base, tl, tr, m);
        for (int i = 0; i < m; ++i) { out[0][base + i] += tl[i]; out[1][base + i] += tr[i]; }
    }
}
void setParam(AEffect* a, i32 i, float v) { if (E(a).set(i, v)) ((Instance*)a->object)->syncPending = true; }
float getParam(AEffect* a, i32 i) { return (i >= 0 && i < P_COUNT) ? E(a).pv[i] : 0.f; }

iptr dispatch(AEffect* a, i32 op, i32 index, iptr value, void* ptr, float opt)
{
    Engine& e = E(a); char* s = (char*)ptr;
    switch (op)
    {
        case effOpen: return 0;
        case effClose: ((Instance*)a->object)->used = false; return 0;
        case effSetProgram: if (value >= 0 && value < kNumPrograms) { loadProgram(e, (int)value); ((Instance*)a->object)->syncPending = true; } return 0;
        case effGetProgram: return e.program;
        case effSetProgramName: return 0;
        case effGetProgramName: cpy(s, kProgName[e.program], 24); return 0;
        case effGetProgramNameIndexed: if (index >= 0 && index < kNumPrograms) { cpy(s, kProgName[index], 24); return 1; } return 0;
        case effGetParamLabel: if (index >= 0 && index < P_COUNT) cpy(s, kSpec[index].unit, 8); return 0;
        case effGetParamDisplay: if (index >= 0 && index < P_COUNT) paramDisplay(e, index, s); return 0;
        case effGetParamName: if (index >= 0 && index < P_COUNT) cpy(s, kSpec[index].name, 16); return 0;
        case effSetSampleRate: e.prepare(opt); a->initialDelay = e.gate.lookN; return 0;
        case effSetBlockSize: return 0;
        case effMainsChanged: if (value) e.prepare(e.sr); return 0;
        case effProcessEvents: return 1;
        case effCanBeAutomated: return (index >= 0 && index < P_COUNT) ? 1 : 0;
        case effGetInputProperties:
        case effGetOutputProperties:
        {
            VstPinProperties* p = (VstPinProperties*)ptr;
            if (index > 1) return 0;
            cpy(p->label, index ? "Right" : "Left", 64); p->flags = kVstPinIsActive | kVstPinIsStereo;
            p->arrangementType = 1; cpy(p->shortLabel, index ? "R" : "L", 8); return 1;
        }
        case effGetPlugCategory: return kPlugCategEffect;
        case effGetEffectName: cpy(s, "MetalGuy", 32); return 1;
        case effGetProductString: cpy(s, "MetalGuy", 32); return 1;
        case effGetVendorString: cpy(s, "Doctor Disco", 64); return 1;
        case effGetVendorVersion: return 2100;
        case effGetTailSize: return 0;
        case effGetVstVersion: return 2400;
        case effStartProcess: case effStopProcess: return 0;
        default: return 0;
    }
}

}  // namespace

MD_EXPORT AEffect* VSTPluginMain(HostCallback);
MD_EXPORT AEffect* mdMain(HostCallback) __asm__("main");

MD_EXPORT AEffect* VSTPluginMain(HostCallback cb)
{
    Instance* inst = 0;
    for (int i = 0; i < 4; ++i) if (!g_pool[i].used) { inst = &g_pool[i]; break; }
    if (!inst) return 0;
    memset(inst, 0, sizeof(Instance));
    inst->used = true;
    Engine& e = inst->eng;
    e.applyDefaults(); loadProgram(e, 0);
    e.prepare(44100.f);

    inst->host = cb; inst->sentFrame = -1.f;
    AEffect& f = inst->fx;
    f.magic = kEffectMagic; f.dispatcher = dispatch; f.process = procAcc;
    f.setParameter = setParam; f.getParameter = getParam;
    f.numPrograms = kNumPrograms; f.numParams = P_COUNT; f.numInputs = 2; f.numOutputs = 2;
    f.flags = effFlagsCanReplacing; f.initialDelay = e.gate.lookN;
    f.object = inst; f.uniqueID = 0x44644d67; f.version = 2100;
    f.processReplacing = procRep; f.processDoubleReplacing = 0;
    return &f;
}
MD_EXPORT AEffect* mdMain(HostCallback cb) { return VSTPluginMain(cb); }
