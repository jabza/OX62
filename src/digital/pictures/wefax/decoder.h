// SPDX-License-Identifier: LGPL-2.1-or-later
//
// WeFax receiver: FM discriminator, line builder and what finds the beginning
// and the end (APT start/stop tones, black band, phasing pulse).
//
// Input: mono float audio at WEFAX_SAMPLE_RATE, USB with the fax centred on
// WEFAX_CENTER_HZ. Output: one grey row of WEFAX_WIDTH pixels every line
// (120 LPM, IOC 576), through the row callback, once a start tone was heard.

#ifndef OX62_WEFAX_DECODER_H
#define OX62_WEFAX_DECODER_H

#include <stdbool.h>     /* the auto_* answers */
#include <stdint.h>      /* uint8_t rows */

#define WEFAX_SAMPLE_RATE   12000       /* Hz, the audio this takes */
#define WEFAX_CENTER_HZ     1500        /* audio Hz between black and white */
#define WEFAX_SHIFT_HZ      850         /* Hz from black to white */
#define WEFAX_LPM           120         /* lines per minute */
#define WEFAX_IOC           576         /* index of cooperation */
#define WEFAX_WIDTH         1809        /* IOC * pi */

typedef struct wefax_decoder wefax_decoder_t;   /* opaque, see decoder.c */

typedef void (*wefax_row_callback_t)(const uint8_t *row, unsigned int width, unsigned int row_number, void *user_data);

wefax_decoder_t *wefax_decoder_create(void);    /* NULL without memory */
void wefax_decoder_destroy(wefax_decoder_t *decoder);

/* Forgets everything. After a stop tone, no start counts for a few seconds */
void wefax_decoder_reset(wefax_decoder_t *decoder);

void wefax_decoder_set_row_callback(wefax_decoder_t *decoder, wefax_row_callback_t callback, void *user_data);
void wefax_decoder_process(wefax_decoder_t *decoder, const float *samples, unsigned int count);

/* The stop tone was heard: the fax is over, and nothing more comes until a reset */
bool wefax_decoder_auto_stop_detected(const wefax_decoder_t *decoder);

/* Counts the start tones taken; a change means a new fax began */
uint32_t wefax_decoder_auto_start_generation(const wefax_decoder_t *decoder);

/* The black band after the start tone was seen, the rows are a real fax */
bool wefax_decoder_auto_fax_confirmed(const wefax_decoder_t *decoder);

/* Take a fax already going on: rows at once as a confirmed fax, its stop tone still ends it. Its start and phasing
 * were missed: the rows begin anywhere in the line */
void wefax_decoder_auto_join(wefax_decoder_t *decoder);

#endif /* OX62_WEFAX_DECODER_H */
