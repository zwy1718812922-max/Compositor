#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int (*compositor_png_input)(void *owner,unsigned char *bytes,size_t length);
typedef int (*compositor_png_row)(void *owner,unsigned char *bytes,size_t length,unsigned y,int pass,int load);
int compositor_png_decode(unsigned width,unsigned height,compositor_png_input input,compositor_png_row row,void *owner,char *error,size_t error_size);
#ifdef __cplusplus
}
#endif
