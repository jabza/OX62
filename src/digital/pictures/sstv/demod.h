/* demod.h - FM discriminator for SSTV (instantaneous frequency in Hz)
 *
 * Streaming: fmdemod_process() takes one audio sample and returns the
 * frequency estimate, delayed by fmdemod_delay() samples.
 */
#ifndef DEMOD_H
#define DEMOD_H

#define FM_CENTER 1750.0     /* mixing frequency: freq = FM_CENTER + angle * fs / 2pi */

typedef struct fmdemod fmdemod;

fmdemod *fmdemod_new(double fs);
void     fmdemod_free(fmdemod *d);
float    fmdemod_process(fmdemod *d, float x);
int      fmdemod_delay(const fmdemod *d);
/* for the picture of a weak signal: the same discriminator with a narrower low-pass, same delay */
fmdemod *fmdemod_new_soft(double fs);
/* filtered complex baseband (around FM_CENTER) of the sample just processed */
void     fmdemod_baseband(const fmdemod *d, float *re, float *im);

#endif
