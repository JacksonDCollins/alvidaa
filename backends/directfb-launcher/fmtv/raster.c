/* SPDX-License-Identifier: GPL-2.0-or-later
 * Native CPU scene renderer. FreeType + HarfBuzz, not HTML or a browser.
 */
#include "raster.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include <hb-ft.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define WIDTH 1920
#define HEIGHT 1080
#define MAX_FONTS 8
struct fmtv_raster { int dir,images; FT_Library library; FT_Face fonts[MAX_FONTS]; FT_MM_Var *axes[MAX_FONTS]; unsigned sizes[MAX_FONTS],weights[MAX_FONTS]; unsigned char *font_bytes[MAX_FONTS]; unsigned count,missing,revision; char language[33]; uint32_t pixels[WIDTH*HEIGHT]; };
static uint32_t word(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static unsigned char *load(int dir,const char *name,size_t maximum,size_t *length){
 int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);if(fd<0)return NULL;
 struct stat st;unsigned char *p=NULL;*length=0;
 if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||(uint64_t)st.st_size>maximum)goto done;
 p=malloc((size_t)st.st_size+1);if(!p)goto done;
 while(*length<(size_t)st.st_size+1){ssize_t n=read(fd,p+*length,(size_t)st.st_size+1-*length);if(n<0&&errno==EINTR)continue;if(n<0){free(p);p=NULL;goto done;}if(!n)break;*length+=(size_t)n;}
 if(*length!=(size_t)st.st_size){free(p);p=NULL;goto done;}p[*length]=0;
 done:close(fd);return p;
}
static int asset_key(const unsigned char *s,size_t n){if(!n||n>80)return 0;for(size_t i=0;i<n;i++)if(!((s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')||s[i]=='-'||s[i]=='_'))return 0;return 1;}
struct fmtv_raster *fmtv_raster_open_fd(int assets){
 struct stat directory;
 if(fstat(assets,&directory)||!S_ISDIR(directory.st_mode)||(directory.st_mode&(S_IWGRP|S_IWOTH))||(directory.st_uid!=0&&directory.st_uid!=getuid()))return NULL;
 struct fmtv_raster *r=calloc(1,sizeof *r);if(!r)return NULL;r->dir=-1;r->images=-1;
 r->dir=fcntl(assets,F_DUPFD_CLOEXEC,11);if(r->dir<0||FT_Init_FreeType(&r->library))goto fail;
 size_t n;unsigned char *list=load(r->dir,"fonts.list",1024,&n);if(!list)goto fail;
 char *save=NULL,*line=strtok_r((char *)list,"\n",&save);size_t total=0;
 while(line){
  size_t len=strlen(line);if(r->count==MAX_FONTS||len<5||len>84||!asset_key((unsigned char *)line,len-4)||(strcmp(line+len-4,".ttf")&&strcmp(line+len-4,".otf"))){free(list);goto fail;}
  unsigned char *bytes=load(r->dir,line,32*1024*1024,&n);total+=n;
  if(!bytes||total>64*1024*1024){free(bytes);free(list);goto fail;}
  if(FT_New_Memory_Face(r->library,bytes,(FT_Long)n,0,&r->fonts[r->count])){free(bytes);free(list);goto fail;}
  if(FT_HAS_MULTIPLE_MASTERS(r->fonts[r->count])){FT_MM_Var *axes=NULL;if(!FT_Get_MM_Var(r->fonts[r->count],&axes)){if(axes&&axes->num_axis<=16)r->axes[r->count]=axes;else if(axes)FT_Done_MM_Var(r->library,axes);}}
  r->font_bytes[r->count++]=bytes;line=strtok_r(NULL,"\n",&save);
 }
 free(list);if(!r->count)goto fail;return r;
 fail:fmtv_raster_close(r);return NULL;
}
struct fmtv_raster *fmtv_raster_open(const char *assets){
 int fd=open(assets,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return NULL;
 struct fmtv_raster *r=fmtv_raster_open_fd(fd);close(fd);return r;
}
int fmtv_raster_images(struct fmtv_raster *r,int directory){
 struct stat st;if(!r||fstat(directory,&st)||!S_ISDIR(st.st_mode)||(st.st_mode&(S_IWGRP|S_IWOTH))||(st.st_uid!=0&&st.st_uid!=getuid()))return -1;
 int fd=fcntl(directory,F_DUPFD_CLOEXEC,11);if(fd<0)return -1;if(r->images>=0)close(r->images);r->images=fd;return 0;
}
void fmtv_raster_close(struct fmtv_raster *r){if(!r)return;for(unsigned i=0;i<r->count;i++){if(r->axes[i])FT_Done_MM_Var(r->library,r->axes[i]);FT_Done_Face(r->fonts[i]);free(r->font_bytes[i]);}if(r->library)FT_Done_FreeType(r->library);if(r->dir>=0)close(r->dir);if(r->images>=0)close(r->images);free(r);}
const uint32_t *fmtv_raster_pixels(const struct fmtv_raster *r){return r->pixels;}
unsigned fmtv_raster_missing(const struct fmtv_raster *r){return r->missing;}
unsigned fmtv_raster_revision(const struct fmtv_raster *r){return r->revision;}
static void pixel(struct fmtv_raster *r,int x,int y,uint32_t c,unsigned coverage){
 if(x<0||x>=WIDTH||y<0||y>=HEIGHT)return;
 unsigned a=(c>>24)*coverage/255;uint32_t old=r->pixels[y*WIDTH+x];
 unsigned red=(((c>>16)&255)*a+((old>>16)&255)*(255-a)+127)/255;
 unsigned green=(((c>>8)&255)*a+((old>>8)&255)*(255-a)+127)/255;
 unsigned blue=((c&255)*a+(old&255)*(255-a)+127)/255;
 r->pixels[y*WIDTH+x]=0xff000000|red<<16|green<<8|blue;
}
static void rectangle(struct fmtv_raster *r,int x,int y,int w,int h,uint32_t c,int radius,uint32_t bottom){
 if(radius>w/2)radius=w/2;
 if(radius>h/2)radius=h/2;
 for(int j=0;j<h;j++){uint32_t row=c;if(c!=bottom&&h>1){row=0;for(unsigned shift=0;shift<32;shift+=8){unsigned a=(c>>shift)&255,b=(bottom>>shift)&255;row|=((a*(unsigned)(h-1-j)+b*(unsigned)j)/(unsigned)(h-1))<<shift;}}
  int inset=0;if(radius&&(j<radius||j>=h-radius)){double dy=j<radius?radius-j-0.5:j-(h-radius)+0.5;inset=(int)ceil(radius-sqrt(radius*radius-dy*dy));}for(int i=inset;i<w-inset;i++)pixel(r,x+i,y+j,row,255);}
}
/* Reject malformed UTF-8 instead of passing embedded NULs or overlong encodings
 * to the shaping library. Return the next code point and consumed byte count. */
static unsigned utf8(const unsigned char *s,size_t n,size_t *used){
 if(!n){*used=0;return 0;}unsigned c=s[0],v;size_t k;
 if(c<128){*used=1;return c;}
 if(c>=194&&c<=223){k=2;v=c&31;}else if(c>=224&&c<=239){k=3;v=c&15;}else if(c>=240&&c<=244){k=4;v=c&7;}else{*used=0;return 0;}
 if(k>n){*used=0;return 0;}for(size_t i=1;i<k;i++){if((s[i]&192)!=128){*used=0;return 0;}v=v*64+(s[i]&63);}
 if((k==3&&v<2048)||(k==4&&v<65536)||(v>=0xd800&&v<=0xdfff)||v>0x10ffff){*used=0;return 0;}*used=k;return v;
}
static unsigned font_for(struct fmtv_raster *r,unsigned code){for(unsigned i=0;i<r->count;i++)if(FT_Get_Char_Index(r->fonts[i],code))return i;return 0;}
static int text(struct fmtv_raster *r,const unsigned char *s,size_t n,int x,int y,int w,int h,uint32_t c,unsigned size,unsigned weight,int measure){
 size_t at=0;int pen=x,baseline=y+(int)size;
 while(at<n){size_t step;unsigned code=utf8(s+at,n-at,&step);if(!step||!code)return -1;if(code=='\n'){at+=step;pen=x;baseline+=(int)size*5/4;continue;}
  unsigned font=font_for(r,code);size_t end=at+step;
  while(end<n){code=utf8(s+end,n-end,&step);if(!step||!code)return -1;if(code=='\n'||font_for(r,code)!=font)break;end+=step;}
  FT_Face face=r->fonts[font];
  if(r->axes[font]&&(r->sizes[font]!=size||r->weights[font]!=weight)){
   FT_MM_Var *axes=r->axes[font];FT_Fixed coords[16];
   for(unsigned i=0;i<axes->num_axis;i++){FT_Var_Axis *a=&axes->axis[i];FT_Fixed value=a->def;
    if(a->tag==FT_MAKE_TAG('w','g','h','t'))value=(FT_Fixed)weight*65536;
    if(a->tag==FT_MAKE_TAG('o','p','s','z'))value=(FT_Fixed)size*65536;
    coords[i]=value<a->minimum?a->minimum:value>a->maximum?a->maximum:value;
   }
   if(FT_Set_Var_Design_Coordinates(face,axes->num_axis,coords))return -1;
   r->sizes[font]=size;r->weights[font]=weight;
  }
  if(FT_Set_Pixel_Sizes(face,0,size))return -1;
  hb_font_t *hf=hb_ft_font_create_referenced(face);hb_buffer_t *b=hb_buffer_create();
  hb_buffer_add_utf8(b,(const char *)s+at,(int)(end-at),0,(int)(end-at));if(r->language[0])hb_buffer_set_language(b,hb_language_from_string(r->language,-1));hb_buffer_guess_segment_properties(b);hb_shape(hf,b,NULL,0);
  unsigned count;hb_glyph_info_t *info=hb_buffer_get_glyph_infos(b,&count);hb_glyph_position_t *pos=hb_buffer_get_glyph_positions(b,NULL);
  int bad=0;
  for(unsigned g=0;g<count;g++){
   if(measure){pen+=pos[g].x_advance/64;continue;}
   if(!info[g].codepoint)r->missing++;
   if(FT_Load_Glyph(face,info[g].codepoint,FT_LOAD_DEFAULT)||FT_Render_Glyph(face->glyph,FT_RENDER_MODE_NORMAL)){bad=1;break;}
   FT_GlyphSlot glyph=face->glyph;FT_Bitmap *bitmap=&glyph->bitmap;
   if(bitmap->pixel_mode!=FT_PIXEL_MODE_GRAY&&bitmap->rows){bad=1;break;}
   int gx=pen+glyph->bitmap_left+pos[g].x_offset/64,gy=baseline-glyph->bitmap_top-pos[g].y_offset/64;
   for(unsigned row=0;row<bitmap->rows;row++)for(unsigned col=0;col<bitmap->width;col++){
    int px=gx+(int)col,py=gy+(int)row;
    if(px>=x&&px<x+w&&py>=y&&py<y+h)pixel(r,px,py,c,bitmap->buffer[(ptrdiff_t)row*bitmap->pitch+col]);
   }
   pen+=pos[g].x_advance/64;
  }
  hb_buffer_destroy(b);hb_font_destroy(hf);if(bad)return -1;at=end;
 }
 return pen-x;
}
static int picture(struct fmtv_raster *r,const unsigned char *key,size_t n,int x,int y,int w,int h,uint32_t tint,unsigned style,int animated){
 if(!asset_key(key,n))return -1;
 char name[90];memcpy(name,key,n);memcpy(name+n,".rgba",6);
 size_t len;unsigned char *bytes=load(!strncmp(name,"photo_",6)?r->images:r->dir,name,12+1920*1080*4,&len);if(!bytes)return 0; /* A cache miss is not a failed display lease. */
 if(len<12||memcmp(bytes,"FRA1",4)){free(bytes);return -1;}uint32_t sw=word(bytes+4),sh=word(bytes+8);
 if(!sw||!sh||sw>1920||sh>1080||len!=12+(size_t)sw*sh*4){free(bytes);return -1;}
 /* The baked wallpaper is already full-size opaque ARGB. Avoid four-sample
  * interpolation and blending for every pixel on every navigation frame. */
 if(!animated&&!tint&&!style&&sw==(unsigned)w&&sh==(unsigned)h){
  int opaque=1;for(size_t i=15;i<len;i+=4)if(bytes[i]!=255){opaque=0;break;}
  if(opaque){
   const unsigned endian=1;
   for(int row=0;row<h;row++){
    const unsigned char *src=bytes+12+(size_t)row*(size_t)w*4;
    uint32_t *dst=r->pixels+(size_t)(y+row)*WIDTH+(unsigned)x;
    if(*(const unsigned char *)&endian)memcpy(dst,src,(size_t)w*4);
    else for(int col=0;col<w;col++)dst[col]=word(src+(size_t)col*4);
   }
   free(bytes);return 0;
  }
 }
 unsigned cw=sw,ch=sh,cx=0,cy=0,radius=style&255;
 if(style&256){if((uint64_t)w*sh>(uint64_t)h*sw)ch=sw*(unsigned)h/(unsigned)w;else cw=sh*(unsigned)w/(unsigned)h;
  if(!cw){cw=1;}if(!ch){ch=1;}cx=(sw-cw)/2;cy=(sh-ch)/2;
 }else{int dw=w,dh=h;if((uint64_t)w*sh>(uint64_t)h*sw)dw=(int)((uint64_t)h*sw/sh);else dh=(int)((uint64_t)w*sh/sw);
  if(dw<1){dw=1;}if(dh<1){dh=1;}x+=(w-dw)/2;y+=(h-dh)/2;w=dw;h=dh;
 }
 if(animated){unsigned zoom=(style>>16)&255,pan=style>>24;
  unsigned zw=cw*1000/(1000+zoom),zh=ch*1000/(1000+zoom);if(!zw)zw=1;if(!zh)zh=1;
  cx+=(cw-zw)*pan/100;cy+=(ch-zh)/2;cw=zw;ch=zh;
 }
 if(radius>(unsigned)w/2){radius=(unsigned)w/2;}if(radius>(unsigned)h/2){radius=(unsigned)h/2;}
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){
  int dx=i<(int)radius?(int)radius-i-1:i>=w-(int)radius?i-w+(int)radius:0;
  int dy=j<(int)radius?(int)radius-j-1:j>=h-(int)radius?j-h+(int)radius:0;
  if(dx*dx+dy*dy>(int)(radius*radius))continue;
  int fx=(int)(cx*256)+(int)(((uint64_t)(2*i+1)*cw*128)/(unsigned)w)-128,fy=(int)(cy*256)+(int)(((uint64_t)(2*j+1)*ch*128)/(unsigned)h)-128;
  if(fx<0){fx=0;}if(fy<0){fy=0;}if(fx>(int)(sw-1)*256){fx=(int)(sw-1)*256;}if(fy>(int)(sh-1)*256){fy=(int)(sh-1)*256;}
  unsigned sx=(unsigned)fx>>8,sy=(unsigned)fy>>8,sx1=sx+1<sw?sx+1:sx,sy1=sy+1<sh?sy+1:sy,tx=(unsigned)fx&255,ty=(unsigned)fy&255;
  unsigned weights[4]={(256-tx)*(256-ty),tx*(256-ty),(256-tx)*ty,tx*ty};
  size_t offsets[4]={(size_t)sy*sw+sx,(size_t)sy*sw+sx1,(size_t)sy1*sw+sx,(size_t)sy1*sw+sx1};
  uint32_t a=0,red=0,green=0,blue=0;
  for(unsigned k=0;k<4;k++){uint32_t c=word(bytes+12+offsets[k]*4),wa=weights[k]*(c>>24);a+=wa;red+=wa*((c>>16)&255);green+=wa*((c>>8)&255);blue+=wa*(c&255);}
  if(!a)continue;
  uint32_t c=((a+32768)>>16)<<24|(red/a)<<16|(green/a)<<8|blue/a;
  if(animated){c=(c&0xffffff)|((tint*(c>>24)/255)<<24);}
  else if(tint){c=(tint&0xffffff)|((tint>>24)*(c>>24)/255)<<24;}
  pixel(r,x+i,y+j,c,255);
 }
 free(bytes);return 0;
}
int fmtv_raster_draw(struct fmtv_raster *r,const unsigned char *data,size_t length){
 if(!r||length<16||length>131072||memcmp(data,"FMTV2\0\0\0",8))return -1;
 uint32_t count=word(data+8);if(count>512)return -1;
 /* Validate every record before painting; no partially accepted protocol. */
 size_t at=16;uint64_t work=0;
 for(uint32_t i=0;i<count;i++){
  if(length-at<32)return -1;
  const unsigned char *p=data+at;
  uint32_t op=word(p),x=word(p+4),y=word(p+8),w=word(p+12),h=word(p+16),style=word(p+24),n=word(p+28),size=(op==2||op==6||op==7)?style&65535:style,weight=style>>16;
  if(op<1||op>8||x>=WIDTH||y>=HEIGHT||!w||!h||w>WIDTH-x||h>HEIGHT-y||n>2048||n>length-at-32)return -1;
  if((op==1&&(n||size>100))||((op==2||op==6||op==7)&&(size<10||size>240||(weight&&(weight<100||weight>900))))||(op==3&&(!asset_key(p+32,n)||(size&255)>100||(size>>8)>1)))return -1;
  if(op==5&&(!asset_key(p+32,n)||n<7||memcmp(p+32,"photo_",6)||word(p+20)>255||(style&65535)!=256||((style>>16)&255)>80||(style>>24)>100))return -1;
  if(op==4){if(!n||n>32)return -1;for(uint32_t j=0;j<n;j++){unsigned char c=p[32+j];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return -1;}}
  if(op==8&&(n!=4||size>100))return -1;
  if((op==6||op==7)&&memchr(p+32,'\n',n))return -1;
  if(op==2||op==6||op==7){size_t t=0;while(t<n){size_t used;unsigned cp=utf8(p+32+t,n-t,&used);if(!used||!cp)return -1;t+=used;}}
  work+=(uint64_t)w*h*((op==3||op==5)?4:1);if(op==2||op==6||op==7)work+=(uint64_t)n*size*size;
  if(work>40000000)return -1;
  at+=32+n;
 }
 if(at!=length)return -1;
 for(unsigned i=0;i<WIDTH*HEIGHT;i++)r->pixels[i]=0xff000000;
 r->missing=0;r->revision=word(data+12);at=16;
 for(uint32_t i=0;i<count;i++){
  const unsigned char *p=data+at;uint32_t op=word(p),x=word(p+4),y=word(p+8),w=word(p+12),h=word(p+16),c=word(p+20),size=word(p+24),n=word(p+28);
  if(op==1||op==8)rectangle(r,(int)x,(int)y,(int)w,(int)h,c,(int)size,op==8?word(p+32):c);
  else if(op==2||op==6||op==7){unsigned weight=(size>>16)?size>>16:400;size&=65535;
   if(op>=6){int extent=text(r,p+32,n,(int)x,(int)y,(int)w,(int)h,c,size,weight,1);if(extent<0)return -1;
    unsigned shift=extent<(int)w?(w-(unsigned)extent)/(op==6?2:1):0;x+=shift;w-=shift;
   }
   if(text(r,p+32,n,(int)x,(int)y,(int)w,(int)h,c,size,weight,0)<0)return -1;
  }
  else if(op==3||op==5){if(picture(r,p+32,n,(int)x,(int)y,(int)w,(int)h,c,size,op==5))return -1;}
  else {memcpy(r->language,p+32,n);r->language[n]=0;}
  at+=32+n;
 }
 return 0;
}
