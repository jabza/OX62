/* tx.h - SSTV encoder (image -> audio) */
#ifndef TX_H
#define TX_H

#include "sstv.h"
#include "image.h"

/* The samples, from -1 to 1. The image has the mode's own size. clock_ppm is how fast the sender's clock is: only for
 * tests, else 0. Whoever calls frees them. */
float *sstv_encode(const sstv_mode *m, const image *img, double fs, double clock_ppm, long *nout);

#endif
