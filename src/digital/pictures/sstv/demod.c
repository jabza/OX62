/* demod.c - FM discriminator for SSTV
 *
 * The audio is mixed down to complex baseband around 1750 Hz (middle of the
 * 1200..2300 Hz SSTV band), low-pass filtered (Blackman windowed sinc, 1100 Hz)
 * and the phase difference between consecutive samples gives the frequency.
 */
#include <math.h>
#include <stdlib.h>
#include "sstv.h"
#include "demod.h"

#define FM_CUTOFF 1100.0
/* on the simulated channel 750 Hz gives 2-3 dB better pictures from 0 to 15 dB SNR than 1100 Hz
 * and still takes +-150 Hz mistuning; 600 Hz does not. Above 20 dB it only blurs. */
#define SOFT_CUTOFF 750.0

struct fmdemod {
    double fs;
    int    ntap;
    float *h;
    float *bre, *bim;     /* doubled delay lines (no modulo in the FIR loop) */
    int    pos;
    double ph, dph; float cr, ci, sr, si; int nph;
    float pre, pim;      /* previous filter output */
};

static fmdemod *new_ex(double fs, double cutoff, int N)
{
    fmdemod *d = calloc(1, sizeof *d);
    N |= 1;
    d->fs = fs;
    d->ntap = N;
    d->h = malloc((size_t)N * sizeof(float));
    d->bre = calloc((size_t)2 * N, sizeof(float));
    d->bim = calloc((size_t)2 * N, sizeof(float));

    double fc = cutoff / fs, sum = 0;
    int M = N - 1;
    for (int i = 0; i < N; i++) {
        double k = i - M / 2.0;
        double s = (k == 0) ? 2 * fc : sin(2 * M_PI * fc * k) / (M_PI * k);
        double w = 0.42 - 0.5 * cos(2 * M_PI * i / M) + 0.08 * cos(4 * M_PI * i / M);
        d->h[i] = (float)(s * w);
        sum += s * w;
    }
    for (int i = 0; i < N; i++) d->h[i] = (float)(d->h[i] / sum);

    d->dph = 2 * M_PI * FM_CENTER / fs;
    d->pre = 1;
    d->pim = 0;
    return d;
}

fmdemod *fmdemod_new(double fs)
{
    int N = (int)(fs * 0.005);
    if (N < 15) N = 15;
    return new_ex(fs, FM_CUTOFF, N | 1);
}

fmdemod *fmdemod_new_soft(double fs)
{
    int N = (int)(fs * 0.005);
    if (N < 15) N = 15;
    return new_ex(fs, SOFT_CUTOFF, N | 1);
}

void fmdemod_free(fmdemod *d)
{
    if (!d) return;
    free(d->h);
    free(d->bre);
    free(d->bim);
    free(d);
}

int fmdemod_delay(const fmdemod *d) { return (d->ntap - 1) / 2; }

float fmdemod_process(fmdemod *d, float x)
{
    if (d->nph-- == 0) {                       /* the exact phase again every 256 samples, a rotation in between */
        d->cr = (float)cos(d->ph); d->ci = (float)sin(d->ph); d->sr = (float)cos(d->dph); d->si = (float)sin(d->dph);
        d->ph = fmod(d->ph + 256 * d->dph, 2 * M_PI); d->nph = 255;
    }
    float c = d->cr, s = d->ci;
    d->cr = c * d->sr - s * d->si; d->ci = c * d->si + s * d->sr;

    int N = d->ntap;
    d->pos = (d->pos == 0 ? N : d->pos) - 1;
    d->bre[d->pos] = d->bre[d->pos + N] = (float)(x * c);
    d->bim[d->pos] = d->bim[d->pos + N] = (float)(-x * s);

    const float *br = d->bre + d->pos, *bi = d->bim + d->pos;
    float yr = 0, yi = 0;
    const float *h = d->h;
    for (int i = 0; i < N; i++) {
        yr += h[i] * br[i];
        yi += h[i] * bi[i];
    }

    /* y[n] * conj(y[n-1]) */
    float dr = yr * d->pre + yi * d->pim;
    float di = yi * d->pre - yr * d->pim;
    d->pre = yr;
    d->pim = yi;
    return (float)FM_CENTER + atan2f(di, dr) * (float)(d->fs / (2 * M_PI));
}

void fmdemod_baseband(const fmdemod *d, float *re, float *im) { *re = (float)d->pre; *im = (float)d->pim; }
