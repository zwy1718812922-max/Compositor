/* C-only error boundary: libpng longjmp never crosses a C++ stack frame. */
#include "png-decoder.h"
#include <png.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct decoder {
    png_structp png;
    png_infop info;
    unsigned char *bytes;
    jmp_buf boundary;
    compositor_png_input input;
    compositor_png_row row;
    void *owner;
    char message[256];
};
static void fail(png_structp png,png_const_charp message){struct decoder *d=(struct decoder *)png_get_error_ptr(png);snprintf(d->message,sizeof(d->message),"%s",message);longjmp(d->boundary,1);}
static void warning(png_structp png,png_const_charp message){(void)png;(void)message;}
static void read_bytes(png_structp png,png_bytep bytes,png_size_t length){struct decoder *d=(struct decoder *)png_get_io_ptr(png);if(!d->input(d->owner,bytes,length))png_error(png,"PNG input failed or canceled");}
static void destroy(struct decoder *d){if(d->png)png_destroy_read_struct(&d->png,&d->info,NULL);free(d->bytes);free(d);}
int compositor_png_decode(unsigned width,unsigned height,compositor_png_input input,compositor_png_row row,void *owner,char *error,size_t error_size){
    struct decoder *d=(struct decoder *)calloc(1,sizeof(struct decoder));unsigned y;int pass,passes,depth,color,transparent;
    if(!d){snprintf(error,error_size,"Cannot allocate PNG decoder");return 0;}
    d->input=input;d->row=row;d->owner=owner;
    if(setjmp(d->boundary)){snprintf(error,error_size,"%s",d->message[0]?d->message:"PNG decoding failed");destroy(d);return 0;}
    d->png=png_create_read_struct(PNG_LIBPNG_VER_STRING,d,fail,warning);if(!d->png){snprintf(error,error_size,"Cannot create PNG reader");destroy(d);return 0;}
    d->info=png_create_info_struct(d->png);if(!d->info)png_error(d->png,"Cannot create PNG information");
    png_set_read_fn(d->png,d,read_bytes);png_set_user_limits(d->png,16384,16384);png_set_crc_action(d->png,PNG_CRC_ERROR_QUIT,PNG_CRC_ERROR_QUIT);
    png_set_chunk_malloc_max(d->png,1024*1024);png_set_chunk_cache_max(d->png,16);
    {
        /* Project color metadata is stored separately; skip unneeded PNG text/profile allocations. */
        static const png_byte ignored[][5]={"iCCP","tEXt","zTXt","iTXt","sPLT","eXIf"};
        png_set_keep_unknown_chunks(d->png,PNG_HANDLE_CHUNK_NEVER,ignored[0],6);
    }
    png_read_info(d->png,d->info);
    if(png_get_image_width(d->png,d->info)!=width||png_get_image_height(d->png,d->info)!=height)png_error(d->png,"PNG dimensions mismatch");
    depth=png_get_bit_depth(d->png,d->info);color=png_get_color_type(d->png,d->info);transparent=png_get_valid(d->png,d->info,PNG_INFO_tRNS)!=0;
    if(color==PNG_COLOR_TYPE_PALETTE)png_set_palette_to_rgb(d->png);
    if(color==PNG_COLOR_TYPE_GRAY&&depth<8)png_set_expand_gray_1_2_4_to_8(d->png);
    if(transparent)png_set_tRNS_to_alpha(d->png);
    if(depth==16)png_set_scale_16(d->png);
    if(color==PNG_COLOR_TYPE_GRAY||color==PNG_COLOR_TYPE_GRAY_ALPHA)png_set_gray_to_rgb(d->png);
    if(!(color&PNG_COLOR_MASK_ALPHA)&&!transparent)png_set_add_alpha(d->png,255,PNG_FILLER_AFTER);
    passes=png_set_interlace_handling(d->png);png_read_update_info(d->png,d->info);
    if(png_get_rowbytes(d->png,d->info)!=(size_t)width*4||png_get_bit_depth(d->png,d->info)!=8)png_error(d->png,"Unexpected PNG output format");
    d->bytes=(unsigned char *)malloc((size_t)width*4);if(!d->bytes)png_error(d->png,"Cannot allocate PNG row");
    for(pass=0;pass<passes;++pass)for(y=0;y<height;++y){
        if(passes>1&&!d->row(owner,d->bytes,(size_t)width*4,y,pass,1))png_error(d->png,"PNG row restore failed or canceled");
        png_read_row(d->png,d->bytes,NULL);
        if(!d->row(owner,d->bytes,(size_t)width*4,y,pass,0))png_error(d->png,"PNG row delivery failed or canceled");
    }
    png_read_end(d->png,NULL);destroy(d);return 1;
}
