// SPDX-License-Identifier: MIT
#define MD_HOSTED 1
#define MD_LIB 1
#include "../../../src/metalguy.cpp"
#include "mg_engine.h"
#include <stdlib.h>

struct MGEngine { Engine e; };

extern "C" {

MGEngine* mg_create(float sr)
{
    MGEngine* m = (MGEngine*)calloc(1, sizeof(MGEngine));
    if (!m) return 0;
    m->e.applyDefaults(); loadProgram(m->e, 0); m->e.prepare(sr);
    return m;
}
void mg_destroy(MGEngine* m) { free(m); }
void mg_prepare(MGEngine* m, float sr)
{
    float keep[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) keep[i] = m->e.pv[i];
    const int prog = m->e.program; const float bpm = m->e.hostBpm;
    m->e.prepare(sr);
    for (int i = 0; i < P_COUNT; ++i) m->e.pv[i] = keep[i];
    m->e.program = prog; m->e.hostBpm = bpm;
}
void mg_process(MGEngine* m, const float* l, const float* r, float* ol, float* orr, int n)
{
    if (!m->e.ready) { for (int i = 0; i < n; ++i) { ol[i] = 0.f; orr[i] = 0.f; } return; }
    m->e.process(l, r ? r : l, ol, orr, n);
}
int mg_latency(MGEngine* m) { return m->e.gate.lookN; }

int mg_param_count(void) { return P_COUNT; }
float mg_get(const MGEngine* m, int i) { return (i >= 0 && i < P_COUNT) ? m->e.pv[i] : 0.f; }
void mg_set(MGEngine* m, int i, float v) { m->e.set(i, v); }
const char* mg_param_name(int i) { return (i >= 0 && i < P_COUNT) ? kSpec[i].name : ""; }
void mg_param_text(const MGEngine* m, int i, char* out)
{
    out[0] = 0;
    if (i >= 0 && i < P_COUNT) paramText(i, m->e.pv[i], out);
}
int mg_param_steps(int i)
{
    if (i < 0 || i >= P_COUNT) return 0;
    const ParamSpec& s = kSpec[i];
    if (s.kind == K_BOOL) return 2;
    if (s.kind == K_CHOICE) return s.n;
    return 0;
}

int mg_program_count(void) { return kNumPrograms; }
const char* mg_program_name(int i) { return (i >= 0 && i < kNumPrograms) ? kProgName[i] : ""; }
int mg_program(const MGEngine* m) { return m->e.program; }
void mg_load_program(MGEngine* m, int i) { if (i >= 0 && i < kNumPrograms) loadProgram(m->e, i); }
void mg_set_bpm(MGEngine* m, float bpm) { m->e.hostBpm = bpm; }

}
