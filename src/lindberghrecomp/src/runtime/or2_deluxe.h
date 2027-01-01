int or2_request=-1;
static int radioTrack;
static const wchar_t *songs[]={
 L"Magical Sound Shower",L"Passing Breeze",L"Splash Wave",L"Risky Ride",L"Shiny World",L"Night Flight",L"Life Was a Bore",
 L"Splash Wave  /  Original",L"Magical Sound Shower  /  Original",L"Passing Breeze  /  Original",L"Shake the Street",
 L"Rush a Difficulty",L"Who Are You",L"Keep Your Heart",L"Last Wave"};
static int inRace(void){return rd32(GVA(0x8303cf4))==15;}
static int playing(void){
 int base=GVA(0x8375800)+rd32(GVA(0x81df85c))*0x3da00;
 if(rd32(base+4))for(int i=0;i<15;i++)if(rd32(base)==rd32(GVA(0x81df7c0)+4*i))return i;
 return -1;
}
#include "or2_radio.h"
/* Only the main race camera uses these near/far settings. Keep the
   stock reconstruction exactly for every other projection. */
static float sceneNear(void){
 float n=rdss(GVA(0x8713af0));
 return current.detail[2]&&(n==.2f||n==.4f)&&rdss(GVA(0x8713af4))==4000.f?n:.1f;
}
#include "or2_coast.h"
void or2_before_particles(void){
 /* The draw counter is one frame late. Read the current live count
    after particle simulation, before the first translucent draw. */
 if(!photoPass&&rd32(GVA(0x85be980)+4*0x84+0x6c)&&
    (current.fx[0]||current.fx[1]||current.fx[8]||current.advanced[0]||current.advanced[1])){
  if(sampleRecording)sdx_record_marker(2);
  coastDraw(1);
 }
}

/* SDX submits pre-projected tyre quads. Retain the compatibility vertex
   pipeline, fog-free colour modulation and the original depth test.
   Fade only alpha where a billboard intersects solid geometry. */
static GLuint tyreProgram(void){
 static GLuint program;
 static int tried;
 if(tried)return program;
 tried=1;
 const char *src=
  "#version 330 compatibility\n"
  "uniform sampler2D sprite,opaqueZ;uniform float nearZ;"
  "out vec4 colour;"
  "void main(){"
  " vec4 c=texture(sprite,gl_TexCoord[0].xy)*gl_Color;"
  " float scene=texelFetch(opaqueZ,ivec2(gl_FragCoord.xy),0).r;"
  " vec2 z=nearZ/max(vec2(.000001),1.+.00012*nearZ-vec2(scene,gl_FragCoord.z));"
  " c.a*=smoothstep(0.,.60,z.x-z.y);colour=c;"
  "}";
 GLuint sh=glCreateShader(GL_FRAGMENT_SHADER);
 if(!sh)return 0;
 glShaderSource(sh,1,&src,NULL);glCompileShader(sh);
 GLint ok=0;glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
 if(ok){
  program=glCreateProgram();
  if(program){
   glAttachShader(program,sh);glLinkProgram(program);
   glGetProgramiv(program,GL_LINK_STATUS,&ok);
   if(!ok){glDeleteProgram(program);program=0;}
  }
 }
 glDeleteShader(sh);
 if(!program)fprintf(stderr,"[tyres] soft intersections unavailable, using native smoke\n");
 return program;
}
void or2_tyre_quad(unsigned pool,int begin){
 static GLint oldTex,oldSampler;
 static int bound;
 static GLuint depth;
 static int w,h;
 if(pool!=GVA(0x85be980)+4*0x84)return;
 if(sampleRecording)sdx_record_marker(begin?3:4);
 if(!begin){
  if(bound){
   glUseProgram(0);glActiveTexture(GL_TEXTURE1);
   glBindTexture(GL_TEXTURE_2D,oldTex);glBindSampler(1,oldSampler);
   glActiveTexture(GL_TEXTURE0);bound=0;
  }
  return;
 }
 if(photoPass||!inRace())return;
 extern GLuint or2_target;
 GLint target,vp[4],unit,old;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&target);
 glGetIntegerv(GL_VIEWPORT,vp);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
 glGetIntegerv(GL_CURRENT_PROGRAM,&old);
 if(!target||target==or2_target||vp[0]||vp[1]||vp[2]!=or2_w||vp[3]!=or2_h||old||unit!=GL_TEXTURE0||
    glIsEnabled(GL_FRAGMENT_PROGRAM_ARB)||!glIsEnabled(GL_DEPTH_TEST))return;
 GLuint p=tyreProgram();
 if(!p)return;
 glActiveTexture(GL_TEXTURE1);glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTex);
 glGetIntegeri_v(GL_SAMPLER_BINDING,1,&oldSampler);glBindSampler(1,0);
 if(coastShaded(target)){
  glBindTexture(GL_TEXTURE_2D,coast.tex[D_Z]);
 }else{
  /* Arcade Original has no lighting pass. Copy depth only on smoke frames. */
  GLint read;
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
  glBindFramebuffer(GL_READ_FRAMEBUFFER,target);
  GLint attachment=0;
  glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&attachment);
  if(attachment==GL_NONE){
   glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
   glBindSampler(1,oldSampler);glActiveTexture(GL_TEXTURE0);return;
  }
  if(!depth)glGenTextures(1,&depth);
  glBindTexture(GL_TEXTURE_2D,depth);
  if(w!=or2_w||h!=or2_h){
   w=or2_w;h=or2_h;
   glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
   glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
   glCopyTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,0,0,w,h,0);
  }else glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
  glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
 }
 glActiveTexture(GL_TEXTURE0);glUseProgram(p);
 glUniform1i(glGetUniformLocation(p,"opaqueZ"),1);
 glUniform1f(glGetUniformLocation(p,"nearZ"),sceneNear());
 bound=1;
}
static void creditInset(void);
void or2_sprite(int enter){
 if(sampleRecording)sdx_record_marker(enter);
 if(!enter&&rd32(GVA(0x8303cf4))==22)creditInset();
 if(enter&&photoPass!=2)coastDraw(0);
 if(enter&&photoPass==1)studioGrab();
 static GLint vp[4];static int changed;
 if(!split_vertical&&or2_w*9<=or2_h*16)return;
 if(enter){
   glGetIntegerv(GL_VIEWPORT,vp);changed=vp[2]==or2_w&&vp[3]==or2_h;
   if(changed&&split_vertical){int h=or2_w*9/16;glViewport(0,(or2_h-h)/2,or2_w,h);}
   else if(changed){int w=or2_h*16/9;glViewport((or2_w-w)/2,0,w,or2_h);}
 }else if(changed)glViewport(vp[0],vp[1],vp[2],vp[3]);
}
/* Only the verified 4-vertex strip at the first sprite call site uses
   this 640x480 logical atlas. Use UVs for the rotating burst and zooming
   countdown digits, not texture names (which change on a retry). */
typedef struct {float x,y,z,w;unsigned char rgba[4];float u,v;} RaceVertex;
_Static_assert(sizeof(RaceVertex)==28,"SDX sprite stride");
static int raceLayout(RaceVertex q[4],int wide,int fade,int hide){
 float x=0,y=0;
 for(int i=0;i<4;i++){x+=q[i].x*.25f;y+=q[i].y*.25f;}
 if(!isfinite(x)||!isfinite(y))return 0;
 int u=(int)lroundf(q[0].u*512),v=(int)lroundf(q[0].v*512);
 int du=(int)lroundf((q[2].u-q[0].u)*512);
 int start=fabsf(x-320)<4&&fabsf(y-240)<4&&
    ((v==351&&du==90&&(u==1||u==93||u==185))||
     (u==1&&v==511&&du==210)||(u==1&&v==355&&du==130));
 int timer=x>=240&&x<=400&&y>=10&&y<=94&&fabsf(q[2].x-q[0].x)<=160;
 int side=0;
 if(!start&&!timer){
   if(x<192&&(y<168||y>312))side=-1;
   if(x>448&&y<168)side=1;
   if(!side)return 0;
 }
 if(start&&!(hide&1))return 0;
 if(start||(timer&&(hide&2)))fade=10;
 if(!fade&&(!wide||!side))return 0;
 /* The native projection centres 640 units in a ~853-unit safe area.
    Retain 4:3 sprite proportions, including the rotating tacho needle. */
 for(int i=0;i<4;i++){
    if(wide)q[i].x+=side*82.f;
    q[i].rgba[3]=(q[i].rgba[3]*(10-fade)+5)/10;
 }
 return 1;
}
void or2_race_sprite(int enter){
 static RaceVertex saved[4];
 static int changed;
 RaceVertex *q=(RaceVertex*)G2H(GVA(0x08371b80));
 if(enter){
   or2_sprite(1);
   changed=0;
   if(inRace()&&(current.hudWide||current.hudFade||current.hideClock)){
      /* The recorder snapshots the adjusted strip on the draw call.
         Midpoints play back the ordinary sprite marker, so no double shift. */
      RaceVertex tmp[4];memcpy(tmp,q,sizeof tmp);
      if(raceLayout(tmp,current.hudWide,current.hudFade,current.hideClock)){
        memcpy(saved,q,sizeof saved);memcpy(q,tmp,sizeof tmp);changed=1;
      }
   }
 }else{
   if(changed){memcpy(q,saved,sizeof saved);changed=0;}
   or2_sprite(0);
 }
}
GLuint or2_target;
static GLuint or2_resolved;
static void pause_texture_setup(GLuint texture);
static void checkOutput(void){
 if(or2_target||!g_win.win)return;
 int w,h;SDL_GL_GetDrawableSize(g_win.win,&w,&h);
 if(!w||!h)return;
 if(!split_id&&!current.refresh&&w>=or2_w&&h>=or2_h&&!current.advanced[0]&&!current.advanced[1]&&!current.advanced[2]&&!current.advanced[3])return;
 /* Sample the final guest frame directly, including the HUD. */
 GLint old,buf,tex,unpack;
 glGetIntegerv(GL_FRAMEBUFFER_BINDING,&old);glGetIntegerv(GL_RENDERBUFFER_BINDING,&buf);
 glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
 GLuint rb;glGenRenderbuffers(1,&rb);glGenFramebuffers(1,&or2_target);glBindFramebuffer(GL_FRAMEBUFFER,or2_target);
 glGenTextures(1,&or2_resolved);pause_texture_setup(or2_resolved);
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,or2_w,or2_h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);glBindTexture(GL_TEXTURE_2D,tex);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,or2_resolved,0);
 glBindRenderbuffer(GL_RENDERBUFFER,rb);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,or2_w,or2_h);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,rb);
 if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
  glDeleteFramebuffers(1,&or2_target);glDeleteRenderbuffers(1,&rb);glDeleteTextures(1,&or2_resolved);
  or2_resolved=or2_target=0;
 }
 fprintf(stderr,"[output] %dx%d into %dx%d target %u\n",or2_w,or2_h,w,h,or2_target);
 glBindRenderbuffer(GL_RENDERBUFFER,buf);glBindFramebuffer(GL_FRAMEBUFFER,old?old:or2_target);
}
