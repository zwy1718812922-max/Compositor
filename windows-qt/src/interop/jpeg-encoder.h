#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct compositor_jpeg_encoder compositor_jpeg_encoder;
typedef int (*compositor_jpeg_write)(void *owner,const unsigned char *bytes,size_t length);
compositor_jpeg_encoder *compositor_jpeg_create(void);
void compositor_jpeg_destroy(compositor_jpeg_encoder *encoder);
int compositor_jpeg_start(compositor_jpeg_encoder *encoder,unsigned width,unsigned height,int quality,unsigned dpi,const unsigned char *icc,unsigned icc_length,compositor_jpeg_write write,void *owner);
int compositor_jpeg_row(compositor_jpeg_encoder *encoder,const unsigned char *rgb);
int compositor_jpeg_finish(compositor_jpeg_encoder *encoder);
const char *compositor_jpeg_error(const compositor_jpeg_encoder *encoder);
#ifdef __cplusplus
}
#endif
