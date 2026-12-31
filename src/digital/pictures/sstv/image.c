/* image.c - simple RGB image */
#include <stdlib.h>
#include "image.h"

image *image_new(int w, int h)
{
    image *img = malloc(sizeof *img);
    img->w = w;
    img->h = h;
    img->px = calloc((size_t)w * h * 3, 1);
    return img;
}

void image_free(image *img)
{
    if (!img) return;
    free(img->px);
    free(img);
}
