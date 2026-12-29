// The sound of the radio -> what the hands should feel. No Windows, no game: tested on its own.
#pragma once
#include <math.h>
#include <string.h>
#define FRAME 256
#define RATE 48000.0f

typedef struct {
    float strength;   // 0..2, 1 = normal
    float punch;      // 0 = follows the bass evenly .. 2 = only the hits
    float low, high;  // the band, Hz
    float duck;       // 0 = never steps back .. 1 = fully, when the game itself shakes the pad
} Settings;

typedef struct {
    float hp, lp1, lp2, hp_in;
    float fast, slow;     // the level now, and the loudest level of the last seconds
    float gate, ducked;   // smoothed on/off, smoothed stepping back
} Dsp;

#define PEAK 0.25f        // the usual hit at strength 1, before the player's own haptics gain
#define CEIL 0.60f
#define QUIET 0.0006f     // bass below this is no music

static float coef(float seconds) { return 1.0f - expf(-1.0f / (seconds * RATE)); }

// One block of the radio (mono) into one block for the pad.
static void dsp_block(Dsp *d, const Settings *s, const float *in, float *out, int on)
{
    const float kl = 1.0f - expf(-6.2831853f * s->high / RATE), kh = 1.0f - expf(-6.2831853f * s->low / RATE);
    const float fa = coef(0.003f), fr = coef(0.070f), sa = coef(0.030f), sr = coef(4.0f), g = coef(0.040f);
    for (int i = 0; i < FRAME; i++) {
        float x = in[i];
        if (!(x > -8.0f && x < 8.0f))   // NaN too
            x = 0;
        d->lp1 += kl * (x - d->lp1);
        d->lp2 += kl * (d->lp1 - d->lp2);
        d->hp += kh * (d->lp2 - d->hp);
        float b = d->lp2 - d->hp, a = fabsf(b);
        d->fast += (a > d->fast ? fa : fr) * (a - d->fast);
        d->slow += (d->fast > d->slow ? sa : sr) * (d->fast - d->slow);
        d->gate += g * ((on ? 1.0f : 0.0f) - d->gate);
        float y = 0;
        if (d->slow > QUIET) {
            float rel = d->fast / d->slow;
            if (rel > 1) rel = 1;
            y = b / d->slow * powf(rel, s->punch) * PEAK * s->strength * d->gate;
            float lim = CEIL * tanhf(y / CEIL);
            y = lim;
        }
        out[i] = y;
    }
    if (d->fast < 1e-12f) d->fast = 0;
    if (d->slow < 1e-12f) d->slow = 0;
}

// Adds the block to what the game has for the pad; steps back while the game's own is strong.
static void dsp_mix(Dsp *d, const Settings *s, const float *block, float *left, float *right)
{
    float p = 0;
    for (int i = 0; i < FRAME; i++) {
        float a = fabsf(left[i]), b = fabsf(right[i]);
        if (a > p && a < 100) p = a;
        if (b > p && b < 100) p = b;
    }
    float r = p / 0.05f, want = s->duck * (r * r / (1 + r * r)), from = d->ducked;
    d->ducked += (want > from ? 0.7f : 0.02f) * (want - from);   // at once, and back in about 0.3 s
    for (int i = 0; i < FRAME; i++) {
        float k = 1.0f - (from + (d->ducked - from) * (float)(i + 1) / FRAME);
        left[i] += block[i] * k;
        if (right != left)
            right[i] += block[i] * k;
    }
}
