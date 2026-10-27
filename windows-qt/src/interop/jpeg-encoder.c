/* C-only error boundary: libjpeg longjmp never crosses a C++ stack frame. */
#include "jpeg-encoder.h"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>
#include <jpeglib.h>
#include <jerror.h>

struct compositor_jpeg_encoder {
    struct jpeg_compress_struct image;
    struct jpeg_error_mgr error;
    struct jpeg_destination_mgr destination;
    jmp_buf boundary;
    char message[JMSG_LENGTH_MAX];
    unsigned char buffer[65536];
    compositor_jpeg_write write;
    void *owner;
    int started;
};
static void fail(j_common_ptr image){
    compositor_jpeg_encoder *encoder=(compositor_jpeg_encoder *)image->client_data;
    (*image->err->format_message)(image,encoder->message);
    longjmp(encoder->boundary,1);
}
static void begin_output(j_compress_ptr image){compositor_jpeg_encoder *encoder=(compositor_jpeg_encoder *)image->client_data;encoder->destination.next_output_byte=encoder->buffer;encoder->destination.free_in_buffer=sizeof(encoder->buffer);}
static boolean flush_output(j_compress_ptr image){
    compositor_jpeg_encoder *encoder=(compositor_jpeg_encoder *)image->client_data;
    if(!encoder->write(encoder->owner,encoder->buffer,sizeof(encoder->buffer)))ERREXIT(image,JERR_FILE_WRITE);
    begin_output(image);return TRUE;
}
static void end_output(j_compress_ptr image){
    compositor_jpeg_encoder *encoder=(compositor_jpeg_encoder *)image->client_data;
    const size_t length=sizeof(encoder->buffer)-encoder->destination.free_in_buffer;
    if(length&&!encoder->write(encoder->owner,encoder->buffer,length))ERREXIT(image,JERR_FILE_WRITE);
}
compositor_jpeg_encoder *compositor_jpeg_create(void){
    compositor_jpeg_encoder *encoder=(compositor_jpeg_encoder *)calloc(1,sizeof(compositor_jpeg_encoder));
    if(!encoder)return NULL;
    encoder->image.err=jpeg_std_error(&encoder->error);encoder->image.client_data=encoder;encoder->error.error_exit=fail;
    if(setjmp(encoder->boundary)){compositor_jpeg_destroy(encoder);return NULL;}
    jpeg_create_compress(&encoder->image);return encoder;
}
void compositor_jpeg_destroy(compositor_jpeg_encoder *encoder){if(!encoder)return;if(!setjmp(encoder->boundary))jpeg_destroy_compress(&encoder->image);free(encoder);}
int compositor_jpeg_start(compositor_jpeg_encoder *encoder,unsigned width,unsigned height,int quality,unsigned dpi,const unsigned char *icc,unsigned icc_length,compositor_jpeg_write write,void *owner){
    if(setjmp(encoder->boundary))return 0;
    encoder->write=write;encoder->owner=owner;encoder->destination.init_destination=begin_output;encoder->destination.empty_output_buffer=flush_output;encoder->destination.term_destination=end_output;encoder->image.dest=&encoder->destination;
    encoder->image.image_width=width;encoder->image.image_height=height;encoder->image.input_components=3;encoder->image.in_color_space=JCS_RGB;
    jpeg_set_defaults(&encoder->image);jpeg_set_quality(&encoder->image,quality,TRUE);
    if(quality==100){encoder->image.comp_info[0].h_samp_factor=1;encoder->image.comp_info[0].v_samp_factor=1;}
    encoder->image.density_unit=1;encoder->image.X_density=(UINT16)dpi;encoder->image.Y_density=(UINT16)dpi;
    /* One-pass sequential coding keeps coefficient storage bounded. */
    encoder->image.optimize_coding=FALSE;
    jpeg_start_compress(&encoder->image,TRUE);encoder->started=1;
    if(icc_length)jpeg_write_icc_profile(&encoder->image,icc,icc_length);
    return 1;
}
int compositor_jpeg_row(compositor_jpeg_encoder *encoder,const unsigned char *rgb){
    if(setjmp(encoder->boundary))return 0;
    JSAMPROW row=(JSAMPROW)rgb;return encoder->started&&jpeg_write_scanlines(&encoder->image,&row,1)==1;
}
int compositor_jpeg_finish(compositor_jpeg_encoder *encoder){if(setjmp(encoder->boundary))return 0;jpeg_finish_compress(&encoder->image);encoder->started=0;return 1;}
const char *compositor_jpeg_error(const compositor_jpeg_encoder *encoder){return encoder->message[0]?encoder->message:"JPEG encoding failed";}
