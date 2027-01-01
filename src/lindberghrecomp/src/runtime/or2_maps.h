/* Reproject opaque indexed draws into a light-space depth buffer.
   Vertex variants live in driver memory only. Positions are post projection.
   The denominator (1.000012 - depth) / .1 matches the scene reconstruction. */
static struct {
 GLuint fb,tex,program[1024],target;
 unsigned frame,draws;
 int size,ready;
} sunMap;
extern void or2_vertex_binding(GLint *id);
static GLuint sunVariant(GLuint id){
 if(!id||id>=1024)return 0;
 if(sunMap.program[id])return sunMap.program[id]==~0u?0:sunMap.program[id];
 sunMap.program[id]=~0u;
 GLint n=0;glGetProgramivNV(id,GL_PROGRAM_LENGTH_NV,&n);
 if(n<16||n>65536)return 0;
 char *src=calloc(n+512,1);if(!src)return 0;
 glGetProgramStringNV(id,GL_PROGRAM_STRING_NV,(GLubyte*)src);
 const char *key="MOV o[HPOS], R13;";
 char *line=strstr(src,key);
 if(!line){free(src);return 0;}
 const char *emit="DP4 o[HPOS].x, R13, c[92];\nDP4 o[HPOS].y, R13, c[93];\n"
                  "DP4 o[HPOS].z, R13, c[94];\nDP4 o[HPOS].w, R13, c[95];\n";
 memmove(line+strlen(emit),line+strlen(key),strlen(line+strlen(key))+1);
 memcpy(line,emit,strlen(emit));
 GLuint clone;glGenProgramsNV(1,&clone);
 glLoadProgramNV(GL_VERTEX_PROGRAM_NV,clone,(GLsizei)strlen(src),(GLubyte*)src);
 free(src);
 GLint err=-1;glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB,&err);
 if(err>=0){fprintf(stderr,"[maps] rejected %u at %d\n",id,err);glDeleteProgramsNV(1,&clone);return 0;}
 return sunMap.program[id]=clone;
}
/* The two surface shaders already identified by the material patch
   only need one texture for coverage. Keep the original cutout threshold
   and the local opacity of each program, even after a material change. */
static unsigned char shadowKind[4096];
void or2_shadow_material(GLuint id,int kind){
 if(id<4096)shadowKind[id]=kind;
}
/* Only skip empty tiles on capable 4K/120 renderers. */
static int compact4K(void){
 return split_id||(current.refresh&&or2_w==3840&&or2_h==2160&&GLEW_NV_shading_rate_image&&GLEW_VERSION_4_5);
}
static void shadowBind(GLuint fp,const GLfloat *opacity){
 static GLuint variants[3];
 glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB,fp);
 int kind=fp<4096?shadowKind[fp]:0;
 if(!split_id||!kind||variants[kind]==~0u)return;
 if(!variants[kind]){
  const char *src=kind==1?
   "!!ARBfp1.0\nTEMP s;\nTEX s,fragment.texcoord[0],texture[0],2D;\n"
   "MUL_SAT s.w,s.w,fragment.color.primary.w;\n":
   "!!ARBfp1.0\nTEMP s;\nTEX s,fragment.texcoord[1],texture[1],CUBE;\n";
  char code[384];
  int len=snprintf(code,sizeof code,"%sADD s.w,s.w,-0.5;\nCMP_SAT result.color,s.w,{0,0,0,0},program.local[0].wwww;\nEND\n",src);
  GLuint v=0;GLint err=-1;
  glGenProgramsARB(1,&v);
  if(v){
   glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB,v);
   glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB,GL_PROGRAM_FORMAT_ASCII_ARB,len,code);
   glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB,&err);
  }
  if(!v||err>=0){
   glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB,fp);
   if(v)glDeleteProgramsARB(1,&v);
   variants[kind]=~0u;return;
  }
  variants[kind]=v;
 }else glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB,variants[kind]);
 glProgramLocalParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB,0,opacity);
}
static void sunBegin(int level,GLuint target){
 int size=512<<level;
 sunMap.frame=g_frame;sunMap.target=target;sunMap.draws=0;sunMap.ready=0;
 if(!sunMap.fb){glGenFramebuffers(1,&sunMap.fb);glGenTextures(1,&sunMap.tex);}
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,sunMap.fb);
 if(sunMap.size!=size){
  GLint old,buf;glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&buf);
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glBindTexture(GL_TEXTURE_2D,sunMap.tex);
  glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,size,size,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  // The PCF kernel needs unfiltered blocker heights, including leaf cutouts.
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_NONE);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D,old);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,buf);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,sunMap.tex,0);
  glDrawBuffer(GL_NONE);sunMap.size=size;
 }
 if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
  glPushAttrib(GL_DEPTH_BUFFER_BIT|GL_SCISSOR_BIT);glDisable(GL_SCISSOR_TEST);
  glClearDepth(1);glClear(GL_DEPTH_BUFFER_BIT);glPopAttrib();sunMap.ready=1;
 }
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
}
/* Replay VBO meshes in one depth pass. Preserve alpha cutouts by keeping
   material, texture bindings and test threshold. Fall back immediately
   for client pointers, unsupported programs or a full queue. */
typedef struct {GLint buf,size,type,norm,stride;void *addr;} SunAttr;
typedef struct {
 GLuint vp,ibo,fp; GLint tex[4],cube[4],af;GLfloat ref; GLenum mode,type;GLsizei count;const void *offset;
 GLfloat mv[16],proj[16],regs[84*4],opacity[4];
 SunAttr a[16];
} SunMesh;
static struct { SunMesh mesh[1024]; int n; unsigned frame; } casters;
extern GLfloat or2_nv_pose[84*4];
static int sunCollect(GLuint vp,GLenum mode,GLsizei count,GLenum type,const void *offset){
 if(casters.frame!=g_frame){casters.frame=g_frame;casters.n=0;}
 if(!GLEW_VERSION_4_5||casters.n>=1024||!glIsEnabled(GL_FRAGMENT_PROGRAM_ARB))return 0;
 SunMesh *m=&casters.mesh[casters.n];
 GLint ibo=0;glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ibo);if(!ibo)return 0;
 GLint fp;glGetProgramivARB(GL_FRAGMENT_PROGRAM_ARB,GL_PROGRAM_BINDING_ARB,&fp);
 m->opacity[3]=0;
 if(split_id&&fp>0&&fp<4096&&shadowKind[fp])glGetProgramLocalParameterfvARB(GL_FRAGMENT_PROGRAM_ARB,shadowKind[fp]==1?19:20,m->opacity);
 m->fp=fp;m->af=GL_ALWAYS;m->ref=0;
 if(glIsEnabled(GL_ALPHA_TEST)){glGetIntegerv(GL_ALPHA_TEST_FUNC,&m->af);glGetFloatv(GL_ALPHA_TEST_REF,&m->ref);}
 for(int i=0;i<4;i++){glGetIntegeri_v(GL_TEXTURE_BINDING_2D,i,m->tex+i);glGetIntegeri_v(GL_TEXTURE_BINDING_CUBE_MAP,i,m->cube+i);}
 m->vp=vp;m->ibo=ibo;m->mode=mode;m->count=count;m->type=type;m->offset=offset;
 for(int i=0;i<16;i++){
  SunAttr *a=m->a+i;GLint on;glGetVertexAttribiv(i,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&on);
  a->buf=0;if(!on)continue;
  glGetVertexAttribiv(i,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&a->buf);
  if(!a->buf)return 0;
  glGetVertexAttribiv(i,GL_VERTEX_ATTRIB_ARRAY_SIZE,&a->size);
  glGetVertexAttribiv(i,GL_VERTEX_ATTRIB_ARRAY_TYPE,&a->type);
  glGetVertexAttribiv(i,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&a->norm);
  glGetVertexAttribiv(i,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&a->stride);
  glGetVertexAttribPointerv(i,GL_VERTEX_ATTRIB_ARRAY_POINTER,&a->addr);
 }
 if(!m->a[0].buf)return 0;
 glGetFloatv(GL_MODELVIEW_MATRIX,m->mv);glGetFloatv(GL_PROJECTION_MATRIX,m->proj);
 memcpy(m->regs,or2_nv_pose,sizeof m->regs);
 casters.n++;return 1;
}
static void lightProjection(GLfloat *rows){
 float n=sceneNear();
 if(n==.1f)return;
 float k=.5f/n;
 rows[6]=k;rows[7]=.025f-k-.00012f;rows[14]=-k;rows[15]=k+.00012f;
}
/* Shadow maps lack camera jitter. Keep their alpha threshold constant. */
static int stableCoverage(GLfloat *saved){
 if(!current.detail[3]||!current.advanced[2])return 0;
 glGetProgramEnvParameterfvARB(GL_FRAGMENT_PROGRAM_ARB,29,saved);
 if(saved[3]==0)return 0;
 glProgramEnvParameter4fARB(GL_FRAGMENT_PROGRAM_ARB,29,saved[0],saved[1],saved[2],0);
 return 1;
}
static void sunReplay(void){
 if(!casters.n||casters.frame!=g_frame)return;
 GLint oldVp,oldFp,oldMode;
 or2_vertex_binding(&oldVp);
 glGetProgramivARB(GL_FRAGMENT_PROGRAM_ARB,GL_PROGRAM_BINDING_ARB,&oldFp);
 glGetIntegerv(GL_MATRIX_MODE,&oldMode);
 GLfloat saved[88*4];
 for(int k=8;k<96;k++)glGetProgramParameterfvNV(GL_VERTEX_PROGRAM_NV,k,GL_PROGRAM_PARAMETER_NV,saved+4*(k-8));
 glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
 glMatrixMode(GL_MODELVIEW);glPushMatrix();glMatrixMode(GL_PROJECTION);glPushMatrix();
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,sunMap.fb);glViewport(0,0,sunMap.size,sunMap.size);
 glDepthRange(0,1);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDisable(GL_POLYGON_OFFSET_FILL);
 glEnable(GL_VERTEX_PROGRAM_NV);glEnable(GL_FRAGMENT_PROGRAM_ARB);
 glEnable(GL_ALPHA_TEST);
 GLfloat rows[16]={.515f*or2_w/or2_h/36.f,-.52f*.515f/36,0,0,
       0,-.38f*.515f/40,5,-5.00012f+.025f, 0,-.515f/40,0,0, 0,0,-5,5.00012f};
 lightProjection(rows);glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,92,4,rows);
 GLfloat coverage[4];int reset=stableCoverage(coverage);
 const SunMesh *prev=NULL;
 for(int k=0;k<casters.n;k++){
  const SunMesh *m=casters.mesh+k;
  if(!prev||prev->fp!=m->fp||prev->opacity[3]!=m->opacity[3])shadowBind(m->fp,m->opacity);
  if(!prev||prev->af!=m->af||prev->ref!=m->ref)glAlphaFunc(m->af,m->ref);
  for(int t=0;t<4;t++){
   if(!prev||prev->tex[t]!=m->tex[t]){glActiveTexture(GL_TEXTURE0+t);glBindTexture(GL_TEXTURE_2D,m->tex[t]);}
   if(!prev||prev->cube[t]!=m->cube[t]){glActiveTexture(GL_TEXTURE0+t);glBindTexture(GL_TEXTURE_CUBE_MAP,m->cube[t]);}
  }
  if(!prev||prev->vp!=m->vp)glBindProgramNV(GL_VERTEX_PROGRAM_NV,m->vp);
  if(!prev||prev->ibo!=m->ibo)glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m->ibo);
  if(!prev||memcmp(prev->proj,m->proj,64)){glMatrixMode(GL_PROJECTION);glLoadMatrixf(m->proj);}
  if(!prev||memcmp(prev->mv,m->mv,64)){glMatrixMode(GL_MODELVIEW);glLoadMatrixf(m->mv);}
  if(!prev||memcmp(prev->regs,m->regs,sizeof m->regs))glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,8,84,m->regs);
  for(int i=0;i<16;i++){
   const SunAttr *a=m->a+i;
   if(!a->buf){if(!prev||prev->a[i].buf)glDisableVertexAttribArray(i);continue;}
   if(prev&&!memcmp(prev->a+i,a,sizeof *a))continue;
   if(!prev||!prev->a[i].buf)glEnableVertexAttribArray(i);
   glBindBuffer(GL_ARRAY_BUFFER,a->buf);
   glVertexAttribPointer(i,a->size,a->type,a->norm,a->stride,a->addr);
  }
  glDrawElements(m->mode,m->count,m->type,m->offset);prev=m;
 }
 if(reset)glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB,29,coverage);
 glBindProgramNV(GL_VERTEX_PROGRAM_NV,oldVp);glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB,oldFp);
 glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,8,88,saved);
 glMatrixMode(GL_MODELVIEW);glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(oldMode);
 glActiveTexture(GL_TEXTURE0);glDisable(GL_ALPHA_TEST);glPopClientAttrib();glDisable(GL_VERTEX_PROGRAM_NV);glDisable(GL_FRAGMENT_PROGRAM_ARB);
 glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
 sunMap.draws+=casters.n;
 if(getenv("OR2_PROBE")&&g_frame%300==0)fprintf(stderr,"[batch] %u draws %d GL %x\n",g_frame,casters.n,glGetError());
 casters.n=0;
}
/* Optional one-frame reference using the original pass. */
static struct {GLuint fb,depth;int size;unsigned frame;} verifyMap;
static void refBegin(void){
 if(!verifyMap.fb){glGenFramebuffers(1,&verifyMap.fb);glGenRenderbuffers(1,&verifyMap.depth);}
 GLint old,rb;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&old);glGetIntegerv(GL_RENDERBUFFER_BINDING,&rb);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,verifyMap.fb);
 if(verifyMap.size!=sunMap.size){
  glBindRenderbuffer(GL_RENDERBUFFER,verifyMap.depth);
  glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,sunMap.size,sunMap.size);
  glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,verifyMap.depth);glDrawBuffer(GL_NONE);
  verifyMap.size=sunMap.size;
  glBindRenderbuffer(GL_RENDERBUFFER,rb);
 }
 glPushAttrib(GL_DEPTH_BUFFER_BIT|GL_SCISSOR_BIT);glDisable(GL_SCISSOR_TEST);glClearDepth(1);glClear(GL_DEPTH_BUFFER_BIT);glPopAttrib();
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,old);verifyMap.frame=g_frame;
}
static void queryReceiverMask(unsigned char *dst);
static void refCheck(int masked){
 if(!verifyMap.fb||verifyMap.frame!=g_frame)return;
 size_t n=(size_t)sunMap.size*sunMap.size;GLuint *a=malloc(n*4),*b=malloc(n*4);
 if(a&&b){
  GLint pack;glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
  glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
  glBindFramebuffer(GL_READ_FRAMEBUFFER,verifyMap.fb);
  glReadPixels(0,0,sunMap.size,sunMap.size,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,a);
  glBindFramebuffer(GL_READ_FRAMEBUFFER,sunMap.fb);
  glReadPixels(0,0,sunMap.size,sunMap.size,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,b);
  static unsigned char keep[65536];
  if(masked)queryReceiverMask(keep);
  int diff=0,large=0,hi=0,lo=0,ac=0,bc=0;
  for(size_t i=0;i<n;i++){
   if(masked&&!keep[(i/sunMap.size/16)*256+(i%sunMap.size)/16])continue;
   diff+=a[i]!=b[i];hi+=a[i]>b[i];lo+=a[i]<b[i];ac+=a[i]==~0u;bc+=b[i]==~0u;
   large+=llabs((long long)a[i]-(long long)b[i])>40000;
  }
  fprintf(stderr,"[compare] large %d hi %d lo %d empty A %d B %d\n",large,hi,lo,ac,bc);
  fprintf(stderr,"[diff] frame %u changed %d of %zu GL %x\n",g_frame,diff,n,glGetError());
  glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
 }
 free(a);free(b);
}
/* Draw before switching targets or starting a non-indexed layer. Its state
   and resources can differ from the indexed scene, even for the same VP. */
static int receiverInit(void);
static GLuint sceneDepth(void);
static int receiversStart(GLuint depth);
static void receiversEnd(void);
void or2_flush_depth(void){

 if(!casters.n||casters.frame!=g_frame)return;
 GLint fb,program;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);glGetIntegerv(GL_CURRENT_PROGRAM,&program);
 glPushAttrib(GL_ALL_ATTRIB_BITS);
 glUseProgram(0);glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);
 GLint read,buf;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&buf);
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glBindFramebuffer(GL_READ_FRAMEBUFFER,sunMap.target);
 glActiveTexture(GL_TEXTURE0);
 int masked=casters.n>=60&&current.advanced[2]&&receiverInit()&&receiversStart(sceneDepth());
 sunReplay();if(masked)receiversEnd();
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,buf);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);glUseProgram(program);glPopAttrib();
}
#include "or2_samples.h"
void or2_indexed(GLenum mode,GLsizei count,GLenum type,const void *indices){
 int shifted=0;
 int maps=current.advanced[1],taa=current.advanced[2],nativeAA=dlActive();
 extern GLuint or2_sand_texture;
 int sand=0;
 if(or2_sand_texture&&current.fx[9]&&glGetIntegeri_v&&inRace()){
  GLint tex=0;glGetIntegeri_v(GL_TEXTURE_BINDING_2D,0,&tex);
  if((GLuint)tex==or2_sand_texture){
   glProgramEnvParameter4fARB(GL_FRAGMENT_PROGRAM_ARB,28,1,0,0,0);
   sand=1;
  }
 }
 if(!(maps||taa||nativeAA||sampleRecording||samplePass)||!inRace()||!glIsEnabled(GL_VERTEX_PROGRAM_NV))goto stock;
 GLint vp[4],fb;glGetIntegerv(GL_VIEWPORT,vp);
 if(vp[2]!=or2_w||vp[3]!=or2_h||vp[0]||vp[1])goto stock;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
 extern GLuint or2_target;
 if(!fb||fb==or2_target)goto stock;
 if(sampleRecording||samplePass)shifted=sampleMesh(mode,count,type,indices);
 if(maps&&!samplePass&&glIsEnabled(GL_DEPTH_TEST)&&!glIsEnabled(GL_BLEND)){
  GLboolean write;glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
  if(write){
   if(sunMap.frame!=g_frame){sunBegin(maps,fb);if(g_frame%100==0&&getenv("OR2_VALIDATE_MAP")&&getenv("OR2_PROBE"))refBegin();}
   GLint id=0;or2_vertex_binding(&id);
   GLuint shader=sunMap.ready&&sunMap.target==fb?sunVariant(id):0;
   int queued=shader&&sunCollect(shader,mode,count,type,indices);
   int check=verifyMap.fb&&verifyMap.frame==g_frame;
   if(shader&&(!queued||check)){
    GLfloat old[16],rows[16]={.515f*or2_w/or2_h/36.f,-.52f*.515f/36,0,0,
       0,-.38f*.515f/40,5,-5.00012f+.025f, 0,-.515f/40,0,0, 0,0,-5,5.00012f};
    lightProjection(rows);for(int k=0;k<4;k++)glGetProgramParameterfvNV(GL_VERTEX_PROGRAM_NV,92+k,GL_PROGRAM_PARAMETER_NV,old+4*k);
    glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,92,4,rows);
    glPushAttrib(GL_VIEWPORT_BIT|GL_ENABLE_BIT|GL_DEPTH_BUFFER_BIT|GL_POLYGON_BIT);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,sunMap.fb);glViewport(0,0,sunMap.size,sunMap.size);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);
    glDepthRange(0,1);glDepthFunc(GL_LESS);glDisable(GL_POLYGON_OFFSET_FILL);
    glBindProgramNV(GL_VERTEX_PROGRAM_NV,shader);
    GLfloat coverage[4];int reset=stableCoverage(coverage);
    if(!queued)glDrawElements(mode,count,type,indices);
    if(check){glBindFramebuffer(GL_DRAW_FRAMEBUFFER,verifyMap.fb);glDrawElements(mode,count,type,indices);}
    if(reset)glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB,29,coverage);
    glBindProgramNV(GL_VERTEX_PROGRAM_NV,id);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);glPopAttrib();
    glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,92,4,old);
    if(!queued)sunMap.draws++;
   }
  }
 }
 if(nativeAA)dlObjectDraw(mode,count,type,indices);
 if((taa||nativeAA)&&glViewportIndexedf){
  static const float jit[4][2]={{-.375f,.125f},{.125f,.375f},{.375f,-.125f},{-.125f,-.375f}};
  /* Each stream keeps the original four-sample TAA footprint. Rotate
     the midpoint sequence so the grid and camera cuts get two distinct
     subpixel samples even when there is no previous camera. */
  const float *j=nativeAA?dlShift():jit[(g_frame+samplePass)&3];
  glViewportIndexedf(0,j[0],j[1],or2_w,or2_h);
  glDrawElements(mode,count,type,indices);
  glViewport(0,0,or2_w,or2_h);goto finish;
 }
stock:
 glDrawElements(mode,count,type,indices);
finish:
 if(shifted)glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,8,4,or2_nv_pose);
 if(sand)glProgramEnvParameter4fARB(GL_FRAGMENT_PROGRAM_ARB,28,0,0,0,0);
}
