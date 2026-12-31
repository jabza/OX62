/* image.h - simple RGB image */
#ifndef IMAGE_H
#define IMAGE_H

typedef struct {
    int w, h;
    unsigned char *px;   /* RGB, row-major, 3 bytes per pixel */
} image;

image *image_new(int w, int h);
void   image_free(image *img);

#endif
