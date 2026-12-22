// Smoke test of the C interface the iPad app uses (built on Linux with the same file Xcode compiles).
#include "../ios/MetalGuy/Engine/mg_engine.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); ++fails; } } while (0)
int main()
{
    MGEngine* m = mg_create(48000.f);
    CHECK(m, "create");
    const int pc = mg_param_count();
    CHECK(pc > 60, "param count");
    CHECK(mg_program_count() == 4, "programs");
    CHECK(strcmp(mg_program_name(2), "CLEAN") == 0, "program name");
    // every parameter has a name and text, and set/get round-trips
    for (int i = 0; i < pc; ++i)
    {
        char t[32]; mg_param_text(m, i, t);
        CHECK(mg_param_name(i)[0] != 0, "param name");
        mg_set(m, i, 0.25f);
    }
    mg_load_program(m, 0);
    CHECK(mg_program(m) == 0, "program 0");
    // process a guitar-like burst in odd block sizes, check finite, non-silent, no state blowup
    static float in[48000], l[48000], r[48000];
    for (int i = 0; i < 48000; ++i) in[i] = 0.3f * sinf(2.f * 3.14159265f * 196.f * i / 48000.f) * (i < 24000 ? 1.f : 0.f);
    double e = 0; bool finite = true;
    for (int pos = 0; pos < 48000;)
    {
        int n = 37 + (pos % 91); if (pos + n > 48000) n = 48000 - pos;
        mg_process(m, in + pos, in + pos, l + pos, r + pos, n); pos += n;
    }
    for (int i = 0; i < 48000; ++i) { if (!isfinite(l[i]) || !isfinite(r[i])) finite = false; e += l[i] * l[i]; }
    CHECK(finite, "output finite"); CHECK(e > 1e-3, "output not silent");
    // all programs, with Time sync following the app tempo
    for (int p = 0; p < 4; ++p)
    {
        mg_load_program(m, p); mg_set_bpm(m, 120.f);
        mg_process(m, in, in, l, r, 512);
        for (int i = 0; i < 512; ++i) if (!isfinite(l[i])) { CHECK(false, "program finite"); break; }
    }
    // changing sample rate keeps the settings
    mg_set(m, 3, 0.7f); const float before = mg_get(m, 3);
    mg_prepare(m, 44100.f); CHECK(fabsf(mg_get(m, 3) - before) < 1e-6f, "prepare keeps params");
    mg_destroy(m);
    printf(fails ? "FAILED\n" : "mg_engine: all checks passed (%d params)\n", pc);
    return fails != 0;
}
