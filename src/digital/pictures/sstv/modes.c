/* modes.c - SSTV mode table
 *
 * Every line is described as a list of segments, so the encoder and the
 * decoder need no mode-specific code. Adding a new mode of an existing
 * family means adding one line to this table.
 *
 * Two-row modes (PD, Robot 36) are described as one "line" that carries two
 * image rows; the colour difference scans are shared by both rows.
 */
#include <stddef.h>
#include "sstv.h"

#define TONE(ms, f)        { SEG_TONE, (ms), (f),         CH_R, 0 }
#define SYNC(ms)           { SEG_SYNC, (ms), SSTV_F_SYNC, CH_R, 0 }
#define SCAN(c, ms)        { SEG_SCAN, (ms), 0.0,         (c),  0 }
#define SCANR(c, ms, row)  { SEG_SCAN, (ms), 0.0,         (c),  (row) }

/* Scottie: sep, G, sep, B, sync, porch, R  (+ one extra sync before line 0) */
#define SCOTTIE(t) 7, { TONE(1.5, 1500.0), SCAN(CH_G, t), TONE(1.5, 1500.0), \
                        SCAN(CH_B, t), SYNC(9.0), TONE(1.5, 1500.0), SCAN(CH_R, t) }

/* Martin: sync, porch, G, sep, B, sep, R, sep */
#define MARTIN(t)  8, { SYNC(4.862), TONE(0.572, 1500.0), SCAN(CH_G, t), \
                        TONE(0.572, 1500.0), SCAN(CH_B, t), TONE(0.572, 1500.0), \
                        SCAN(CH_R, t), TONE(0.572, 1500.0) }

/* Wraase SC2: sync, porch, R, G, B */
#define WRAASE(t)  5, { SYNC(5.5225), TONE(0.5, 1500.0), SCAN(CH_R, t), SCAN(CH_G, t), SCAN(CH_B, t) }

/* Pasokon: sync, porch, R, porch, G, porch, B, porch */
#define PASOKON(s, p, t) 8, { SYNC(s), TONE(p, 1500.0), SCAN(CH_R, t), TONE(p, 1500.0), \
                              SCAN(CH_G, t), TONE(p, 1500.0), SCAN(CH_B, t), TONE(p, 1500.0) }

/* PD: sync, porch, Y(row 0), R-Y, B-Y, Y(row 1) */
#define PD(t)      6, { SYNC(20.0), TONE(2.080, 1500.0), SCANR(CH_Y, t, 0), \
                        SCAN(CH_CR, t), SCAN(CH_CB, t), SCANR(CH_Y, t, 1) }

/* Robot 72: sync, porch, Y, sep 1500 + porch 1900, R-Y, sep 2300 + porch 1900, B-Y */
#define ROBOT72    9, { SYNC(9.0), TONE(3.0, 1500.0), SCAN(CH_Y, 138.0), \
                        TONE(4.5, 1500.0), TONE(1.5, 1900.0), SCAN(CH_CR, 69.0), \
                        TONE(4.5, 2300.0), TONE(1.5, 1900.0), SCAN(CH_CB, 69.0) }

/* Robot 36: two 150 ms lines; the even one carries R-Y (separator 1500 Hz),
 * the odd one B-Y (separator 2300 Hz) */
#define ROBOT36   12, { SYNC(9.0), TONE(3.0, 1500.0), SCANR(CH_Y, 88.0, 0), \
                        TONE(4.5, 1500.0), TONE(1.5, 1900.0), SCAN(CH_CR, 44.0), \
                        SYNC(9.0), TONE(3.0, 1500.0), SCANR(CH_Y, 88.0, 1), \
                        TONE(4.5, 2300.0), TONE(1.5, 1900.0), SCAN(CH_CB, 44.0) }

/* Robot B/W (8 s, 12 s): sync, porch, luminance; 160 x 120 (timings as MMSSTV / QSSTV) */
#define ROBOTBW(t) 3, { SYNC(6.0), TONE(2.0, 1500.0), SCAN(CH_Y, t) }

/* FAX480: black and white */
#define FAX480     2, { SYNC(5.12), SCAN(CH_Y, 262.144) }

static const sstv_mode modes[] = {
    /* name            VIS  w    h  rows pre segments */
    { "Robot 36",         8, 320, 240, 2, 0.0, ROBOT36 },
    { "Robot 72",        12, 320, 240, 1, 0.0, ROBOT72 },
    { "Scottie 1",       60, 320, 256, 1, 9.0, SCOTTIE(138.240) },
    { "Scottie 2",       56, 320, 256, 1, 9.0, SCOTTIE(88.064) },
    { "Scottie 3",       52, 320, 128, 1, 9.0, SCOTTIE(138.240) },
    { "Scottie 4",       48, 320, 128, 1, 9.0, SCOTTIE(88.064) },
    { "Scottie DX",      76, 320, 256, 1, 9.0, SCOTTIE(345.600) },
    { "Martin 1",        44, 320, 256, 1, 0.0, MARTIN(146.432) },
    { "Martin 2",        40, 320, 256, 1, 0.0, MARTIN(73.216) },
    { "Martin 3",        36, 320, 128, 1, 0.0, MARTIN(146.432) },
    { "Martin 4",        32, 320, 128, 1, 0.0, MARTIN(73.216) },
    { "PD50",            93, 320, 256, 2, 0.0, PD(91.520) },
    { "PD90",            99, 320, 256, 2, 0.0, PD(170.240) },
    { "PD120",           95, 640, 496, 2, 0.0, PD(121.600) },
    { "PD160",           98, 512, 400, 2, 0.0, PD(195.584) },
    { "PD180",           96, 640, 496, 2, 0.0, PD(183.040) },
    { "PD240",           97, 640, 496, 2, 0.0, PD(244.480) },
    { "PD290",           94, 800, 616, 2, 0.0, PD(228.800) },
    { "Wraase SC2-60",   59, 320, 256, 1, 0.0, WRAASE(78.1207) },
    { "Wraase SC2-120",  63, 320, 256, 1, 0.0, WRAASE(156.5025) },
    { "Wraase SC2-180",  55, 320, 256, 1, 0.0, WRAASE(235.000) },
    { "Pasokon P3",     113, 640, 496, 1, 0.0, PASOKON(5.208, 1.042, 133.333) },
    { "Pasokon P5",     114, 640, 496, 1, 0.0, PASOKON(7.813, 1.563, 200.000) },
    { "Pasokon P7",     115, 640, 496, 1, 0.0, PASOKON(10.417, 2.083, 266.667) },
    { "Robot 8 B/W",      2, 160, 120, 1, 0.0, ROBOTBW(58.89709) },
    { "Robot 12 B/W",     6, 160, 120, 1, 0.0, ROBOTBW(92.0) },
    { "Robot 24 B/W",    10, 320, 240, 1, 0.0, ROBOTBW(92.0) }, /* 600 lpm, 240 lines */
    { "Robot 36 B/W",    14, 320, 240, 1, 0.0, ROBOTBW(142.0) }, /* 400 lpm, 240 lines */
    { "FAX480",          85, 512, 480, 1, 0.0, FAX480 },
};
#define NMODES (int)(sizeof modes / sizeof modes[0])

int sstv_mode_count(void) { return NMODES; }
const sstv_mode *sstv_mode_at(int i) { return i >= 0 && i < NMODES ? &modes[i] : NULL; }

const sstv_mode *sstv_mode_by_vis(int vis)
{
    for (int i = 0; i < NMODES; i++)
        if (modes[i].vis == vis) return &modes[i];
    return NULL;
}

double sstv_line_ms(const sstv_mode *m)
{
    double t = 0;
    for (int i = 0; i < m->nseg; i++) t += m->seg[i].ms;
    return t;
}

double sstv_seg_start_ms(const sstv_mode *m, int idx)
{
    double t = 0;
    for (int i = 0; i < idx; i++) t += m->seg[i].ms;
    return t;
}

int sstv_sync_seg(const sstv_mode *m)
{
    for (int i = 0; i < m->nseg; i++)
        if (m->seg[i].type == SEG_SYNC) return i;
    return -1;
}

int sstv_sync_count(const sstv_mode *m)
{
    int n = 0;
    for (int i = 0; i < m->nseg; i++) n += m->seg[i].type == SEG_SYNC;
    return n;
}

int sstv_nlines(const sstv_mode *m) { return m->height / m->rows; }

int sstv_is_ycc(const sstv_mode *m)
{
    for (int i = 0; i < m->nseg; i++)
        if (m->seg[i].type == SEG_SCAN && m->seg[i].ch >= CH_Y) return 1;
    return 0;
}

static unsigned char clamp8(double v)
{
    return v < 0 ? 0 : v > 255 ? 255 : (unsigned char)(v + 0.5);
}

/* BT.601 studio range for every Y/colour mode: MMSSTV sends and draws Robot, PD, MP and MN with GetRY / YCtoRGB (ComLib.cpp),
 * and Robot36 for Android reads them so. Full range would be about 7 % too pale */
void sstv_ycc_to_rgb(double y, double cr, double cb, unsigned char rgb[3])
{
    y -= 16; cr -= 128; cb -= 128;
    rgb[0] = clamp8(1.164457 * y + 1.596128 * cr);
    rgb[1] = clamp8(1.164457 * y - 0.813022 * cr - 0.391786 * cb);
    rgb[2] = clamp8(1.164457 * y + 2.017364 * cb);
}

void sstv_rgb_to_ycc(const unsigned char rgb[3], double *y, double *cr, double *cb)
{
    double R = rgb[0], G = rgb[1], B = rgb[2];
    *y  = 16.0 + 0.256773 * R + 0.504097 * G + 0.097900 * B;
    *cr = 128.0 + 0.439187 * R - 0.367766 * G - 0.071421 * B;
    *cb = 128.0 - 0.148213 * R - 0.290974 * G + 0.439187 * B;
}
