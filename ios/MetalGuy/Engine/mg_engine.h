// C interface to the MetalGuy engine for the iPad app. The engine itself is src/metalguy.cpp (the same code as the MPC and
// Windows builds); mg_engine.cpp compiles it into this file with MD_LIB so the plugin entry points are left out.
// SPDX-License-Identifier: MIT
#ifndef MG_ENGINE_H
#define MG_ENGINE_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct MGEngine MGEngine;

MGEngine* mg_create(float sampleRate);
void mg_destroy(MGEngine*);
void mg_prepare(MGEngine*, float sampleRate);            // call when the sample rate changes (not from the audio thread)
void mg_process(MGEngine*, const float* inL, const float* inR, float* outL, float* outR, int frames);
int mg_latency(MGEngine*);                                // look-ahead of the gate, in samples

int mg_param_count(void);
float mg_get(const MGEngine*, int index);                 // normalized 0..1
void mg_set(MGEngine*, int index, float normalized);
const char* mg_param_name(int index);
void mg_param_text(const MGEngine*, int index, char* out24);   // the value as text, "OFF", "35 %", "BBD" ...
int mg_param_steps(int index);                            // 0 = continuous; n >= 2 = number of choices (or 2 for a switch)

int mg_program_count(void);
const char* mg_program_name(int index);
int mg_program(const MGEngine*);
void mg_load_program(MGEngine*, int index);

void mg_set_bpm(MGEngine*, float bpm);                    // the tempo Time > Sync HOST follows (0 = none)

#ifdef __cplusplus
}
#endif
#endif
