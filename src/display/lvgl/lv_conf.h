// LVGL settings for Display. Only what differs from LVGL's own defaults is here.
#ifndef LV_CONF_H
#define LV_CONF_H

// The C library's own functions: a Linux program has no reason for a fixed pool of memory.
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

// One thread does all of LVGL, so it needs no locks.
#define LV_USE_OS LV_OS_NONE

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

// Only the pixel formats Display uses: the screen itself, pictures and letters.
#define LV_DRAW_SW_SUPPORT_RGB565 0
#define LV_DRAW_SW_SUPPORT_RGB565_SWAPPED 0
#define LV_DRAW_SW_SUPPORT_RGB565A8 0
#define LV_DRAW_SW_SUPPORT_RGB888 0
#define LV_DRAW_SW_SUPPORT_L8 0
#define LV_DRAW_SW_SUPPORT_AL88 0
#define LV_DRAW_SW_SUPPORT_I1 0

#define LV_DRAW_SW_CIRCLE_CACHE_SIZE 16  // rounded corners of a dozen sizes are on every screen

// Themes are our own styles.
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0

#define LV_FONT_MONTSERRAT_14 0
#define LV_USE_CUSTOM_FONT_DEFAULT 1
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(ox_matrix_20)
#define LV_FONT_DEFAULT (&ox_matrix_20)

#define LV_USE_LOG 1
#define LV_LOG_PRINTF 1

#endif
