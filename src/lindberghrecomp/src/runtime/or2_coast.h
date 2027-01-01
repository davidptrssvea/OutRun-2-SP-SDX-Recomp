#include "or2_dlaa.h"
#include "or2_maps.h"
/* Scene processing before Jennifer's first sprite draw, never on a reflection face. */
#include "smaa/AreaTex.h"
#include "smaa/SearchTex.h"
#include "smaa/shader.h"
#include "coast_glsl.h"
enum {D_COLOR,D_Z,D_AO,D_GLOW,D_SCENE,D_EDGES,D_WEIGHT,D_AREA,D_SEARCH,D_POINT,D_LIGHT,D_PREV,D_NEXT,D_MID,D_COUNT};
static struct {GLuint program[10],tex[D_COUNT],fb;int w,h,status,aa,tw,th,valid,taa;unsigned history;} coast;
static GLuint dualTemporal;
static GLuint flowDestination(void);
static GLuint motionCopy;
static GLuint coastProgram(int pass,int ultra){
 static const char *body[]={
  "void main(){occlusion();}","void main(){highlights();}","void main(){composite();}",
  "void main(){vec4 o[3];SMAAEdgeDetectionVS(uv,o);outColor=vec4(SMAALumaEdgeDetectionPS(uv,o,scene),0.,1.);}",
  "void main(){vec4 o[3];vec2 p;SMAABlendingWeightCalculationVS(uv,p,o);outColor=SMAABlendingWeightCalculationPS(uv,p,o,scene,aux,lightMap,vec4(0.));}",
  "void main(){vec4 o;SMAANeighborhoodBlendingVS(uv,o);outColor=SMAANeighborhoodBlendingPS(uv,o,scene,aux);}","void main(){sourcePoint();}","void main(){scatter();}",
  "void main(){temporal();}","void main(){outColor=vec4(texture(scene,uv).rgb,texture(aux,uv).a);}"};
 /* Store both the half-float history and the resolved image in one pass.
    On the NVIDIA path RGBA16F stores truncate to ten mantissa bits.
    Match that conversion before RGBA8 output. Half subnormals round to
    zero in RGBA8. The history itself is still written as full RGBA16F. */
 const char *dual="layout(location=1) out vec4 resolved;layout(location=2) out vec4 motionScene;\n"
  "void main(){temporal();vec3 rgb=uintBitsToFloat(floatBitsToUint(outColor.rgb)&uvec3(0xffffe000u));"
  "resolved=vec4(rgb,texture(lightMap,uv).a);motionScene=resolved;}";
 int smaa=pass>=3&&pass<=5;
 const char *version=pass==10?"#version 420 compatibility\n":"#version 330 compatibility\n";
 if(pass==2&&split_id&&current.refresh&&GLEW_VERSION_4_2&&
    ((or2_w==3840&&or2_h==1080)||(or2_w==1920&&or2_h==2160)))
  version="#version 420 compatibility\n#define OR2_GATHER_DEPTH 1\n";
 const char *vs="out vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_Vertex.xy*.5+.5;}";
 const char *preset=ultra?"#define SMAA_PRESET_ULTRA 1\n":"#define SMAA_PRESET_HIGH 1\n";
 const char *colorEdges="void main(){vec4 o[3];SMAAEdgeDetectionVS(uv,o);outColor=vec4(SMAAColorEdgeDetectionPS(uv,o,scene),0.,1.);}";
 const char *decl="#define SMAA_GLSL_3 1\n#define SMAA_RT_METRICS metrics\n"
  "uniform vec4 metrics;uniform sampler2D scene,aux,lightMap;in vec2 uv;out vec4 outColor;\n";
 GLuint p=glCreateProgram();GLint ok;char log[2048];
 for(int i=0;i<2;i++){
  const char *src[]={version,i&&smaa?preset:"",i?(!smaa?coastGLSL:decl):vs,i&&smaa?coastSMAA:"","\n",i?(pass==10?dual:ultra&&pass==3?colorEdges:body[pass]):""};
  GLuint sh=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);
  glShaderSource(sh,6,src,NULL);glCompileShader(sh);glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
  if(!ok){glGetShaderInfoLog(sh,sizeof log,NULL,log);fprintf(stderr,"[coast] shader %d error %s\n",pass,log);glDeleteShader(sh);glDeleteProgram(p);return 0;}
  glAttachShader(p,sh);glDeleteShader(sh);
 }
 if(pass==10)glBindFragDataLocation(p,0,"outColor");
 glLinkProgram(p);glGetProgramiv(p,GL_LINK_STATUS,&ok);
 if(!ok){glGetProgramInfoLog(p,sizeof log,NULL,log);fprintf(stderr,"[coast] link error %s\n",log);glDeleteProgram(p);return 0;}
 glUseProgram(p);const char *samplers[]={"scene","depthMap","aux","lightMap"};
 for(int i=0;i<4;i++)glUniform1i(glGetUniformLocation(p,samplers[i]),i);
 glUniform1i(glGetUniformLocation(p,"lightDepth"),4);
 return p;
}
static void coastAlloc(int id,int w,int h,GLenum internal,GLenum fmt,const void *data){
 glBindTexture(GL_TEXTURE_2D,coast.tex[id]);
 GLint filter=id==D_Z?GL_NEAREST:GL_LINEAR;
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 glTexImage2D(GL_TEXTURE_2D,0,internal,w,h,0,fmt,id==D_Z?GL_UNSIGNED_INT:GL_UNSIGNED_BYTE,data);
}
/* Ultra changes edge detection and the weight search only. Share the
   neighbourhood blend and lookup tables. Fall back as a pair on older GL. */
static GLuint ultraSMAA[2];
static int ultraReady;
static void coastInit(int w,int h){
 if(!coast.status){
  coast.status=-1;
  for(int i=0;i<10;i++)if(!(coast.program[i]=coastProgram(i,0)))return;
  if(compact4K()&&GLEW_VERSION_4_5&&GLEW_NV_shading_rate_image)dualTemporal=coastProgram(10,0);
  glGenFramebuffers(1,&coast.fb);glGenTextures(D_COUNT,coast.tex);
  coastAlloc(D_AREA,AREATEX_WIDTH,AREATEX_HEIGHT,GL_RG8,GL_RG,areaTexBytes);
  coastAlloc(D_SEARCH,SEARCHTEX_WIDTH,SEARCHTEX_HEIGHT,GL_R8,GL_RED,searchTexBytes);
  coast.status=1;
 }
 if(coast.status>0&&current.fx[5]>=2&&!current.advanced[2]&&!ultraReady){
  ultraSMAA[0]=coastProgram(3,1);ultraSMAA[1]=coastProgram(4,1);
  ultraReady=ultraSMAA[0]&&ultraSMAA[1]?1:-1;
  fprintf(stderr,"[coast] SMAA Ultra %s\n",ultraReady>0?"ready":"failed, using High");
 }
 if(coast.w==w&&coast.h==h)return;
 coast.w=w;coast.h=h;
 coastAlloc(D_COLOR,w,h,GL_RGBA8,GL_RGBA,NULL);
 coastAlloc(D_Z,w,h,GL_DEPTH_COMPONENT24,GL_DEPTH_COMPONENT,NULL);
 coastAlloc(D_AO,w/2,h/2,GL_RGBA16F,GL_RGBA,NULL);
 coastAlloc(D_POINT,1,1,GL_RGBA16F,GL_RGBA,NULL);
 coastAlloc(D_LIGHT,w/4,h/4,GL_RGBA8,GL_RGBA,NULL);
 coastAlloc(D_GLOW,w/4,h/4,GL_RGBA8,GL_RGBA,NULL);
 coastAlloc(D_SCENE,w,h,GL_RGBA8,GL_RGBA,NULL);
 coastAlloc(D_EDGES,w,h,GL_RG8,GL_RG,NULL);
 coastAlloc(D_WEIGHT,w,h,GL_RGBA8,GL_RGBA,NULL);
 fprintf(stderr,"[coast] scene %dx%d ready\n",w,h);
}
static void coastHistory(void){
  if(coast.tw!=or2_w||coast.th!=or2_h){
   glActiveTexture(GL_TEXTURE0);
   coastAlloc(D_PREV,or2_w,or2_h,GL_RGBA16F,GL_RGBA,NULL);
   coastAlloc(D_NEXT,or2_w,or2_h,GL_RGBA16F,GL_RGBA,NULL);
   if(native120())coastAlloc(D_MID,or2_w,or2_h,GL_RGBA16F,GL_RGBA,NULL);
   coast.tw=or2_w;coast.th=or2_h;coast.taa=0;
  }
}

/* Compile programs and allocate the 4K targets on the course loading
   screen. Keep the lazy path for settings changed after loading. */
static int initSoftTiles(void);
static int receiversStart(GLuint depth);
static void receiversEnd(void);
static GLuint tyreProgram(void);
static void coastPrepare(void){
 tyreProgram();
 dlInit();
 const int *opt=current.advanced;
 if(coast.status||!(current.fx[5]>=2||opt[0]||opt[1]||opt[2]||opt[3]))return;
 GLint prog,unit,texture;
 glGetIntegerv(GL_CURRENT_PROGRAM,&prog);
 glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);glActiveTexture(GL_TEXTURE0);
 glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
 glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
 glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
 glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
 coastInit(or2_w,or2_h);
 if(coast.status==1&&opt[2])coastHistory();
 if(compact4K()&&current.fx[11])initSoftTiles();
 if(opt[1]&&opt[2])receiverInit();
 glPopClientAttrib();
 glBindTexture(GL_TEXTURE_2D,texture);glActiveTexture(unit);glUseProgram(prog);
}
static void coastBind(int unit,int id){
 glActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,coast.tex[id]);
}
/* During TAA, all depth reads are made into separate intermediate FBOs.
   Sample the original D24 plane there with a private nearest sampler.
   The final resolve writes to the game FBO, so never bind it there. */
static GLuint coastDepth,coastNearest;
static GLuint sceneDepthTexture(void){
 if(!GLEW_VERSION_4_5)return 0;
 GLint name=0,level=0,type=0,bits=0,w=0,h=0;
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&level);
 if(!name||level)return 0;
 glGetTextureParameteriv(name,GL_TEXTURE_TARGET,&type);
 if(type!=GL_TEXTURE_2D)return 0;
 glGetTextureLevelParameteriv(name,0,GL_TEXTURE_DEPTH_SIZE,&bits);
 glGetTextureLevelParameteriv(name,0,GL_TEXTURE_WIDTH,&w);
 glGetTextureLevelParameteriv(name,0,GL_TEXTURE_HEIGHT,&h);
 if(bits!=24||w!=coast.w||h!=coast.h)return 0;
 if(!coastNearest){
  glGenSamplers(1,&coastNearest);
  if(!coastNearest)return 0;
  glSamplerParameteri(coastNearest,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  glSamplerParameteri(coastNearest,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  glSamplerParameteri(coastNearest,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  glSamplerParameteri(coastNearest,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 }
 return name;
}
static GLuint sceneDepth(void){return split_id?sceneDepthTexture():0;}
/* Depth describes the opaque scene. Apply reflections, occlusion and shadows before
   blending smoke, but still antialias and grade the complete image. */
static GLuint shadedTarget;
static unsigned shadedFrame=~0u;
static int coastShaded(GLuint target){
 return !photoPass&&shadedFrame==g_frame&&shadedTarget==target;
}
enum { COAST_SOLIDS=-2 };
static int coastPass(int n,int dst,GLuint target,int src,int aux,int glow){
 const int solids=n==COAST_SOLIDS;
 if(solids)n=2;
 const int shaded=n==2&&coastShaded(target);
 int w=coast.w,h=coast.h,scale=n==0?2:(n==1||n==7)?4:1;
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,dst<0?target:coast.fb);
 if(dst>=0){
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,coast.tex[dst],0);
  if(n==10){
   GLenum outputs[3]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1,GL_COLOR_ATTACHMENT2};glDrawBuffers(motionCopy?3:2,outputs);
  }else glDrawBuffer(GL_COLOR_ATTACHMENT0);
  if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
   if(n==10){dualTemporal=0;return 0;}
   coast.status=-1;fprintf(stderr,"[coast] framebuffer error %d\n",n);return 0;
  }
 }
 glViewport(0,0,n==6?1:w/scale,n==6?1:h/scale);
 if(n==3){glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);}
 coastBind(0,src);
 if(coastDepth&&dst>=0){
  glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,coastDepth);
 }else coastBind(1,D_Z);
 coastBind(2,aux);coastBind(3,glow);
 GLuint p=n==10?dualTemporal:coast.program[n];
 if((n==3||n==4)&&current.fx[5]>=2&&ultraReady>0)p=ultraSMAA[n-3];
 glUseProgram(p);
 glUniform1f(glGetUniformLocation(p,"nearZ"),sceneNear());
 if(n==2){
  float shutter=0;
  if(current.detail[5]&&!photoPass&&!solids){
   int kmh=(int)rd32(GVA(0x8279da0)+0x3ac);
   if(kmh>45&&kmh<600)shutter=fminf(1.f,(kmh-45)/225.f)*current.detail[5]*.0011f;
  }
  glUniform1f(glGetUniformLocation(p,"edgeBlur"),shutter);
  if(getenv("OR2_PROBE")&&current.detail[5]&&g_frame%300==0)
    fprintf(stderr,"[motion] tick %u edge blur %d shutter %.5f\n",g_frame,current.detail[5],shutter);
 }
 if(n==2)glUniform1f(glGetUniformLocation(p,"cutoutAA"),solids?0:current.detail[3]*(current.advanced[2]?.065f:.12f));
 glUniform4f(glGetUniformLocation(p,"metrics"),1.f/w,1.f/h,w,h);
 int *a=current.fx;
 glUniform4f(glGetUniformLocation(p,"fx"),shaded?0:a[0]*.68f,shaded?0:a[1]*.175f,shaded?0:a[8]*.22f,g_frame*.016667f);
 int *opt=current.advanced;
 int mapped=!shaded&&opt[1]&&sunMap.frame==g_frame&&sunMap.draws&&target==sunMap.target;
 glUniform4f(glGetUniformLocation(p,"light"),solids?0:a[4]*.083f*or2_sun,solids?0:a[6]*.09f*or2_bloom,solids?0:a[7],mapped?1.f:0.f);
 if(n==2&&mapped){glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D,sunMap.tex);}
 glUniform4f(glGetUniformLocation(p,"advanced"),shaded?0:opt[0]*.165f,mapped?1.f/sunMap.size:0,
              .21f*opt[2]+.12f,coast.valid);
 glBegin(GL_QUADS);glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);glEnd();
 return 1;
}
/* Optional A/B check runs before sprites. Log counts only, never save scene data. */
static void advancedProbe(GLuint target){
 if(!getenv("OR2_PROBE")||!getenv("OR2_AB")||g_frame%300||!current.advanced[2])return;
 size_t count=(size_t)or2_w*or2_h;
 unsigned char *a=malloc(count*4),*b=malloc(count*4);
 if(!a||!b){free(a);free(b);return;}
 GLint pack;glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
 glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
 glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,coast.tex[D_SCENE]);
 glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,a);
 for(int i=0;i<3;i++){
  if(i<2){
   int level=current.advanced[i];current.advanced[i]=0;
   coastPass(2,D_WEIGHT,target,D_COLOR,D_AO,D_LIGHT);
   current.advanced[i]=level;
  }
  glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,coast.tex[i==2?D_NEXT:D_WEIGHT]);
  glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,b);
  int changed=0,large=0,peak=0;
  for(size_t j=0;j<count*4;j+=4){
   int d=abs(a[j]-b[j])+abs(a[j+1]-b[j+1])+abs(a[j+2]-b[j+2]);
   changed+=d>0;large+=d>9;if(d>peak)peak=d;
  }
  fprintf(stderr,"[compare] frame %u %s changed %d >9 %d peak %d\n",g_frame,i==0?"SSR":i==1?"Maps":"TAA",changed,large,peak);
 }
 glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);free(a);free(b);
}
static void flowReset(void);
static void flowCapture(GLuint target);
static int taDrawGhost(void);
static void coastDraw(int solids){
 static unsigned stamps[2]={~0u,~0u};
 if((stamps[samplePass]==g_frame&&!photoPass)||!inRace()||coast.status<0)return;
 GLint target,vp[4],read,old,unpack,unit,sampler=0;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&target);
 extern GLuint or2_target;
 if(!target||target==or2_target)return;
 glGetIntegerv(GL_VIEWPORT,vp);
 if(vp[2]!=or2_w||vp[3]!=or2_h)return;
 GLint kind=0,face=0,color=0;
 glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&color);
 if(color!=GL_TEXTURE)return;
 glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&kind);
 glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE,&face);
 if(kind!=GL_TEXTURE||face)return;
 const int shaded=coastShaded(target);
 if(solids&&shaded)return;
 if(!solids)stamps[samplePass]=g_frame;
 motionCopy=0;
 dlInit();
 int *a=current.fx,*opt=current.advanced,taa=opt[2],aa=a[5]&&!taa;
 if(!(a[0]|a[1]|a[3]|a[4]|aa|a[6]|a[7]|a[8]|opt[0]|opt[1]|opt[3]|taa|current.detail[3]|(current.detail[5]&&!photoPass))){
   taDrawGhost();if(current.refresh&&!photoPass&&!samplePass)flowCapture(target);return;
 }
 glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_CURRENT_PROGRAM,&old);
 glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
 glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
 glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
 glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_STENCIL_TEST);glDisable(GL_FRAMEBUFFER_SRGB);
 glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);glDisable(GL_COLOR_LOGIC_OP);
 glColorMask(1,1,1,1);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glActiveTexture(GL_TEXTURE0);
 glBindFramebuffer(GL_READ_FRAMEBUFFER,target);
 if(g_frame%300==0&&getenv("OR2_PROBE"))fprintf(stderr,"[frustum] %u n %f f %f detail %d\n",g_frame,rdss(GVA(0x8713af0)),rdss(GVA(0x8713af4)),rd32(GVA(0x85a6260)));
 int masked=!shaded&&taa&&target==sunMap.target&&receiversStart(sceneDepth());
 if(!shaded){sunReplay();if(masked)receiversEnd();refCheck(masked);}
 if(getenv("OR2_PROBE")&&g_frame%300==0)fprintf(stderr,"[receiver] %u %d GL %x\n",g_frame,masked,glGetError());
 coastInit(or2_w,or2_h);if(coast.status<0)goto restore;
 glBindFramebuffer(GL_READ_FRAMEBUFFER,target);glReadBuffer(GL_COLOR_ATTACHMENT0);
 coastBind(0,D_COLOR);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,or2_w,or2_h);
 /* The final native TAA passes only sample depth in intermediate
    framebuffers. Use the same D24 plane and nearest/clamp sampler
    directly. Keep the independent depth copy for opaque lighting,
    which writes into the framebuffer that owns the depth attachment. */
 int directDepth=!split_id&&!solids&&taa&&native120()&&current.refresh&&
                 or2_w==3840&&or2_h==2160;
 coastDepth=directDepth?sceneDepthTexture():!solids&&(taa||dlActive())?sceneDepth():0;
 if(directDepth&&getenv("OR2_PROBE")&&g_frame%300==0)
  fprintf(stderr,"[native120] direct depth %u f%u\n",coastDepth,g_frame);
 if(coastDepth){
  glGetIntegeri_v(GL_SAMPLER_BINDING,1,&sampler);
  glBindSampler(1,coastNearest);
 }else{
  coastBind(1,D_Z);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,or2_w,or2_h);
 }
 int point=(!solids&&a[4])||(!shaded&&a[8]);
 if((point||(!solids&&a[6]))&&!coastPass(1,D_GLOW,target,D_COLOR,D_COLOR,D_COLOR))goto restore;
 if(point&&!coastPass(6,D_POINT,target,D_COLOR,D_COLOR,D_GLOW))goto restore;
 if(!shaded&&(a[0]||a[1]||a[8])&&!coastPass(0,D_AO,target,D_COLOR,D_COLOR,D_POINT))goto restore;
 if(solids){
  if(coastPass(COAST_SOLIDS,-1,target,D_COLOR,D_AO,D_LIGHT)){
   shadedFrame=g_frame;shadedTarget=target;
   if(getenv("OR2_PROBE")&&g_frame%30==0)fprintf(stderr,"[coast] opaque lighting f%u smoke %u GL %x\n",g_frame,rd32(GVA(0x85bf030)),glGetError());
  }
  goto restore;
 }
 if((a[4]||a[6])&&!coastPass(7,D_LIGHT,target,D_COLOR,D_POINT,D_GLOW))goto restore;
 if(!coastPass(2,(aa||taa)?D_SCENE:-1,target,D_COLOR,D_AO,D_LIGHT))goto restore;
 if(taa){
  coastHistory();
  coast.valid=coast.history+1==g_frame&&coast.taa==taa;
  int dual=0;
  if(dualTemporal){
   GLint colorTex=0,level=0,fmt=0,kind=0;
   glGetNamedFramebufferAttachmentParameteriv(target,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&level);
   glGetNamedFramebufferAttachmentParameteriv(target,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&colorTex);
   glGetTextureParameteriv(colorTex,GL_TEXTURE_TARGET,&kind);
   glGetTextureLevelParameteriv(colorTex,0,GL_TEXTURE_INTERNAL_FORMAT,&fmt);
   if(!level&&kind==GL_TEXTURE_2D&&fmt==GL_RGBA8){
    glNamedFramebufferTexture(coast.fb,GL_COLOR_ATTACHMENT1,colorTex,0);
    /* Save the identical RGBA8 pre-HUD image alongside the TAA resolve.
       Only attach the history destination when interpolation can use it. */
    motionCopy=flowDestination();
    if(motionCopy)glNamedFramebufferTexture(coast.fb,GL_COLOR_ATTACHMENT2,motionCopy,0);
    dual=coastPass(10,D_NEXT,target,D_SCENE,D_PREV,D_COLOR);
    if(motionCopy)glNamedFramebufferTexture(coast.fb,GL_COLOR_ATTACHMENT2,0,0);
    if(!dual)motionCopy=0;
    glNamedFramebufferTexture(coast.fb,GL_COLOR_ATTACHMENT1,0,0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
   }
  }
  if(!dual&&(!coastPass(8,D_NEXT,target,D_SCENE,D_PREV,D_COLOR)||
     !coastPass(9,-1,target,D_NEXT,D_COLOR,D_COLOR)))goto restore;
  advancedProbe(target);
  GLuint oldTex=coast.tex[D_PREV];coast.tex[D_PREV]=coast.tex[D_NEXT];coast.tex[D_NEXT]=oldTex;
  coast.taa=taa;coast.history=g_frame;coast.aa=1;
 }
 if(aa&&dlActive()&&dlResolve(target,coast.tex[D_SCENE],coastDepth?coastDepth:coast.tex[D_Z])){coast.aa=1;aa=0;}
 if(aa&&coastPass(3,D_EDGES,target,D_SCENE,D_AREA,D_SEARCH)&&
    coastPass(4,D_WEIGHT,target,D_EDGES,D_AREA,D_SEARCH)&&
    coastPass(5,-1,target,D_SCENE,D_WEIGHT,D_SEARCH))coast.aa=1;
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
 if(taDrawGhost())motionCopy=0; /* include it in the optical half-step */
 if(current.refresh&&!photoPass&&!samplePass)flowCapture(target);
 if(getenv("OR2_PROBE")&&g_frame%300==0)fprintf(stderr,"[coast] f%u preset %d AA %d SSR %d map %d draws %u target %d/%d TAA %d history %d GL %x\n",g_frame,current.style,coast.aa,opt[0],sunMap.size,sunMap.draws,sunMap.target,target,taa,coast.valid,glGetError());
restore:
 if(coastDepth){glBindSampler(1,sampler);coastDepth=0;}
 glUseProgram(old);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
 glPopClientAttrib();glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);glPopAttrib();glActiveTexture(unit);
}

#include "or2_soft.h"
#include "or2_receivers.h"
