/* The headset's controls as a picture, from Pit stop's VR page: over the whole
 * panel until any button is pressed. Included by host_sdl.c. */
#include "or2_vrguide_picture.h"
static int vrGuide;             /* it is showing */
/* An LZ4 block; 0 if it does not come out whole. */
static int vrgUnpack(const unsigned char *s,int n,unsigned char *d,int room){
 const unsigned char *end=s+n;int at=0;
 while(s<end){
  int token=*s++,len=token>>4;
  if(len==15){int b;do{if(s>=end)return 0;b=*s++;len+=b;}while(b==255);}
  if(len>end-s||len>room-at)return 0;
  memcpy(d+at,s,(size_t)len);s+=len;at+=len;
  if(s>=end)break;
  if(end-s<2)return 0;
  int back=s[0]|s[1]<<8;s+=2;len=token&15;
  if(len==15){int b;do{if(s>=end)return 0;b=*s++;len+=b;}while(b==255);}
  len+=4;
  if(!back||back>at||len>room-at)return 0;
  for(int i=0;i<len;i++,at++)d[at]=d[at-back];
 }
 return at==room;
}
static void vrguide_draw(int w,int h){
 static GLuint tex;static int bad;
 if(!tex&&!bad){
  const int n=VRG_W*VRG_H;unsigned char *ix=malloc((size_t)n),*rgb=malloc((size_t)n*3);
  const unsigned char *pal=(const unsigned char *)vrgColours;
  if(ix&&rgb&&vrgUnpack((const unsigned char *)vrgData,VRG_SIZE,ix,n)){
   for(int i=0;i<n;i++)memcpy(rgb+3*i,pal+3*(ix[i]&127),3);
   glGenTextures(1,&tex);pause_texture_setup(tex);
   GLint align=4,row=0;glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);
   glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
   glTexImage2D(GL_TEXTURE_2D,0,GL_RGB8,VRG_W,VRG_H,0,GL_RGB,GL_UNSIGNED_BYTE,rgb);
   glPixelStorei(GL_UNPACK_ALIGNMENT,align);glPixelStorei(GL_UNPACK_ROW_LENGTH,row);
  }else{bad=1;fprintf(stderr,"[vr] no picture of the controls\n");}
  free(ix);free(rgb);
 }
 if(!tex)return;
 float k=fminf(w*.94f/VRG_W,h*.94f/VRG_H),pw=VRG_W*k,ph=VRG_H*k;
 glBindTexture(GL_TEXTURE_2D,tex);glColor3f(1,1,1);
 pause_quad((w-pw)/2,(h-ph)/2,pw,ph,0);
}
