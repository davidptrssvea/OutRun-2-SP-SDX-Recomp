/* Native DLAA. Optical flow for presentation is downstream of this pass.
   No SDK headers or redistributables are needed to build the game itself. */
static struct {
 HMODULE library; void *ctx;
 void *(*create)(unsigned,unsigned,const GLuint*,const wchar_t*,void (*)(const char*,unsigned));
 void (*destroy)(void*);
 int (*access)(void*,int);
 int (*evaluate)(void*,float,float,int);
 GLuint shared[4],fb,pack,copy;
 int state,held,valid,reset,w,h;
 unsigned last,frame,frames;
 float reproj[16],view[16],proj[16],prevView[16],prevProj[16];
} dlaa;
static void dlReport(const char *s,unsigned rc){fprintf(stderr,"[dlaa] %s (0x%x)\n",s,rc);}
static int dlMeshInit(void);
static void dlMeshStop(void);
static void dlStop(void){
 dlMeshStop();
 if(dlaa.ctx){
  if(dlaa.held)dlaa.access(dlaa.ctx,0);
  dlaa.destroy(dlaa.ctx);dlaa.ctx=NULL;dlaa.held=0;
 }
 if(dlaa.shared[0])glDeleteTextures(4,dlaa.shared);
 if(dlaa.fb)glDeleteFramebuffers(1,&dlaa.fb);
 if(dlaa.pack)glDeleteProgram(dlaa.pack);
 if(dlaa.copy)glDeleteProgram(dlaa.copy);
 if(dlaa.library)FreeLibrary(dlaa.library);
 memset(&dlaa,0,sizeof dlaa);
}
static void dlShutdown(void){
 if(dlaa.state>0&&wglGetCurrentContext())dlStop();
}
static int dlFallback(const char *msg){
 fprintf(stderr,"[dlaa] %s - using SMAA Ultra\n",msg);dlStop();dlaa.state=-1;return 0;
}
static int dlSelected(void){return current.fx[5]==3&&!current.advanced[2]&&!split_id&&!stereo_enabled();}
static int dlActive(void){return dlSelected()&&dlaa.state==1&&!photoPass;}
static GLuint dlProgram(const char *vert,const char *frag){
 static const char *quad="#version 430 compatibility\nvoid main(){gl_Position=gl_Vertex;}";
 GLuint p=glCreateProgram();GLint ok=0;char msg[1024]={0};
 for(int i=0;i<2;i++){
  const char *src=i?frag:vert?vert:quad;
  GLuint s=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);
  glShaderSource(s,1,&src,NULL);glCompileShader(s);glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
  if(!ok){glGetShaderInfoLog(s,sizeof msg,NULL,msg);fprintf(stderr,"[dlaa] shader: %s\n",msg);glDeleteShader(s);glDeleteProgram(p);return 0;}
  glAttachShader(p,s);glDeleteShader(s);
 }
 glLinkProgram(p);glGetProgramiv(p,GL_LINK_STATUS,&ok);
 if(!ok){glGetProgramInfoLog(p,sizeof msg,NULL,msg);fprintf(stderr,"[dlaa] link: %s\n",msg);glDeleteProgram(p);return 0;}
 return p;
}
static const char dlPackFS[]=
 "#version 430 compatibility\n"
 "layout(binding=0) uniform sampler2D scene; layout(binding=1) uniform sampler2D zTex;"
 "layout(location=0) out vec4 color; layout(location=1) out float depth; layout(location=2) out vec2 velocity;"
 "uniform mat4 previous;uniform vec2 shift;uniform bool resetHistory;"
 "void main(){ivec2 s=textureSize(scene,0),q=ivec2(gl_FragCoord.xy);q.y=s.y-1-q.y;"
 " color=texelFetch(scene,q,0);depth=texelFetch(zTex,q,0).r;"
 " vec2 uv=(vec2(q)+.5-shift)/vec2(s);"
 " vec4 h=previous*vec4(uv*2.-1.,depth*2.-1.,1.);"
 " vec2 flow=(h.xy/max(.00001,h.w)*.5+.5-uv)*vec2(s)*vec2(1.,-1.);"
 " velocity=resetHistory||any(isnan(flow))||h.w<=.00001||any(greaterThan(abs(flow),vec2(s)*.5))?vec2(0.):flow;"
 "}";
static const char dlCopyFS[]=
 "#version 430 compatibility\n"
 "layout(binding=0) uniform sampler2D resultAA;layout(binding=1) uniform sampler2D original;"
 "out vec4 outColor;void main(){ivec2 q=ivec2(gl_FragCoord.xy);float alpha=texelFetch(original,q,0).a;"
 "q.y=textureSize(resultAA,0).y-1-q.y;outColor=vec4(texelFetch(resultAA,q,0).rgb,alpha);}";
static void dlInit(void){
 if(!dlSelected()||dlaa.state)return;
 if(!GLEW_VERSION_4_5||!GLEW_NV_vertex_program2||!glViewportIndexedf){dlFallback("unsupported GPU path");return;}
 wchar_t dir[2048],file[2080];
 DWORD n=GetModuleFileNameW(NULL,dir,2040);
 if(!n||n>=2040||!wcsrchr(dir,L'\\')){dlFallback("runtime path");return;}
 *wcsrchr(dir,L'\\')=0;
 wchar_t *base=wcsrchr(dir,L'\\');
 if(!base){dlFallback("Local directory");return;}
 wcscpy(base,L"\\DLAA");swprintf(file,sizeof file/sizeof *file,L"%ls\\sdx_ngx.dll",dir);
 dlaa.library=LoadLibraryExW(file,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!dlaa.library){dlFallback("optional bridge unavailable");return;}
#define DL_PROC(member,name) dlaa.member=(void*)GetProcAddress(dlaa.library,name);if(!dlaa.member){dlFallback(name);return;}
 DL_PROC(create,"sdxCreate");DL_PROC(destroy,"sdxDestroy");DL_PROC(access,"sdxAccess");DL_PROC(evaluate,"sdxEvaluate");
#undef DL_PROC
 dlaa.pack=dlProgram(NULL,dlPackFS);dlaa.copy=dlProgram(NULL,dlCopyFS);
 if(!dlaa.pack||!dlaa.copy||!dlMeshInit()){dlFallback("GL programs");return;}
 glGenTextures(4,dlaa.shared);glCreateFramebuffers(1,&dlaa.fb);
 dlaa.w=or2_w;dlaa.h=or2_h;
 dlaa.ctx=dlaa.create(or2_w,or2_h,dlaa.shared,dir,dlReport);
 if(!dlaa.ctx){dlFallback("initialization failed");return;}
 if(!dlaa.access(dlaa.ctx,1)){dlFallback("texture lock");return;}
 dlaa.held=1;
 const GLenum bufs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1,GL_COLOR_ATTACHMENT2};
 for(int i=0;i<4;i++){
  glTextureParameteri(dlaa.shared[i],GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  glTextureParameteri(dlaa.shared[i],GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  if(i<3)glNamedFramebufferTexture(dlaa.fb,bufs[i],dlaa.shared[i],0);
 }
 glNamedFramebufferDrawBuffers(dlaa.fb,3,bufs);
 GLenum status=glCheckNamedFramebufferStatus(dlaa.fb,GL_FRAMEBUFFER);
 if(!dlaa.access(dlaa.ctx,0)){dlFallback("texture unlock");return;}
 dlaa.held=0;
 if(getenv("OR2_PROBE"))fprintf(stderr,"[dlaa] FB=%x GL=%x\n",status,glGetError());
 if(status!=GL_FRAMEBUFFER_COMPLETE){dlReport("MRT",status);dlFallback("incomplete targets");return;}
 dlaa.state=1;atexit(dlShutdown);
 fprintf(stderr,"[dlaa] NGX D3D11 DLAA %dx%d -> %dx%d, four WGL shared textures ready\n",or2_w,or2_h,or2_w,or2_h);
}
/* Viewport translations in GL pixels. NGX takes sample offsets, so
   negate horizontal translation and account for the top-down DX view. */
static const float *dlShift(void){
 static const float points[][2]={{0,-.16666667f},{-.25f,.16666667f},{.25f,-.38888889f},{-.375f,-.05555556f},
   {.125f,.27777778f},{-.125f,-.27777778f},{.375f,.05555556f},{-.4375f,.38888889f}};
 return points[g_frame&7];
}
/* Column-major transforms. Accumulate in double precision for the long
   world-space translations between sections of a course. */
static void dlMul(float *out,const float *a,const float *b){
 float t[16];
 for(int i=0;i<16;i++){
  double v=0;
  for(int j=0;j<4;j++)v+=(double)a[(i&3)+4*j]*b[(i&12)+j];
  t[i]=(float)v;
 }
 memcpy(out,t,sizeof t);
}
static int dlInverse(float *out,const float *a){
 double r[4][8];
 for(int i=0;i<4;i++)for(int j=0;j<4;j++){r[i][j]=a[i+j*4];r[i][4+j]=i==j;}
 for(int c=0;c<4;c++){
  int k=c;
  for(int i=c+1;i<4;i++)if(fabs(r[i][c])>fabs(r[k][c]))k=i;
  if(!isfinite(r[k][c])||fabs(r[k][c])<1e-10)return 0;
  for(int j=0;j<8;j++){double x=r[k][j];r[k][j]=r[c][j];r[c][j]=x;}
  double d=r[c][c];for(int j=0;j<8;j++)r[c][j]/=d;
  for(int i=0;i<4;i++)if(i!=c){
   double m=r[i][c];for(int j=0;j<8;j++)r[i][j]-=m*r[c][j];
  }
 }
 for(int i=0;i<4;i++)for(int j=0;j<4;j++)out[i+j*4]=(float)r[i][4+j];
 return 1;
}
static int dlReproject(float *out,const float *m,const float *p,const float *oldM,const float *oldP){
 float im[16],ip[16];
 if(!dlInverse(im,m)||!dlInverse(ip,p))return 0;
 dlMul(out,oldM,im);dlMul(out,out,ip);dlMul(out,oldP,out);return 1;
}
static void dlCamera(uint32_t addr,int cut){
 if(!dlActive())return;
 memcpy(dlaa.view,G2H(addr+0x90),64);memcpy(dlaa.proj,G2H(GVA(0x85ad780)),64);
 dlaa.frame=g_frame;
 dlaa.reset=cut||!dlaa.valid||dlaa.last+1!=g_frame;
 if(!dlaa.reset&&!dlReproject(dlaa.reproj,dlaa.view,dlaa.proj,dlaa.prevView,dlaa.prevProj))dlaa.reset=1;
}

static int dlStatus(void){return dlaa.state;}
/* Record opaque indexed poses, never a copy of the game's geometry. SDX
   submits the model-to-clip rows at c[8..11]. Use camera motion
   when a mesh changes LOD or cannot be matched to the preceding frame. */
extern GLfloat or2_nv_pose[84*4];
extern void or2_vertex_binding(GLint *id);
typedef struct {
 GLint buf,size,type,norm,stride;
 void *offset;
} DLAttrib;
typedef struct {
 GLint vp,ibo,variant;
 GLenum type,mode;GLsizei count;
 const void *indices;
 DLAttrib pos,extra;
 float clip[16],bone[16],weights[2];
 int used,prev;
} DLMesh;
static struct {
 GLuint program,vao;
 int n[2],slot,matched,rigid,tween,skinned;
 unsigned frame;
 DLMesh mesh[2][640];
 signed char kind[1024];
} dlScene;
static const char dlObjectVS[]=
 "#version 430 compatibility\n"
 "layout(location=0) in vec4 position;layout(location=1) in vec4 extra;"
 "uniform mat4 clipNow,clipPrev,boneNow,bonePrev;uniform int variant;"
 "uniform vec4 weights;uniform vec2 jitter;out vec4 prevClip;"
 "void main(){vec4 v=position,u=position;"
 " if(variant==2){v=position*weights.x+extra*weights.y;u=position*weights.z+extra*weights.w;}"
 " if(variant==3){v=mix(boneNow*position,position,extra.x);u=mix(bonePrev*position,position,extra.x);}"
 " vec4 h=clipNow*v;prevClip=clipPrev*u;"
 " h.xy+=jitter*h.w;h.y=-h.y;gl_Position=h;}";
static const char dlObjectFS[]=
 "#version 430 compatibility\n"
 "layout(binding=1) uniform sampler2D zTex;uniform vec2 shift;in vec4 prevClip;"
 "layout(location=0) out vec2 velocity;"
 "void main(){ivec2 s=textureSize(zTex,0),q=ivec2(gl_FragCoord.xy);q.y=s.y-1-q.y;"
 " float z=texelFetch(zTex,q,0).r;"
 " if(prevClip.w<.01||abs(gl_FragCoord.z-z)>max(.000001,abs(1.-z)*.002))discard;"
 " vec2 old=.5+.5*prevClip.xy/prevClip.w;"
 " vec2 now=vec2(q)+.5-shift;"
 " vec2 v=(old*vec2(s)-now)*vec2(1.,-1.);"
 " if(any(isnan(v))||any(greaterThan(abs(v),vec2(s)*.25)))discard;"
 " velocity=v;}";
static int dlVariant(GLint vp){
 if(vp<=0||vp>=1024)return -1;
 if(dlScene.kind[vp])return dlScene.kind[vp];
 int kind=-1;GLint length=0;
 glGetProgramivNV(vp,GL_PROGRAM_LENGTH_NV,&length);
 if(length>0&&length<65536){
  char *s=calloc(1,length+1);if(!s)return -1;
  glGetProgramStringNV(vp,GL_PROGRAM_STRING_NV,(GLubyte*)s);
  if(strstr(s,"DP4 R13.x, R11, c[8]")&&strstr(s,"MOV o[HPOS], R13")){
   if(strstr(s,"MOV R11, v[OPOS]"))kind=1;
   else if(strstr(s,"MAD R11, v[13], c[107]"))kind=2;
   else if(strstr(s,"MAD R11, R5.x, R1, R0")&&strstr(s,"c[28]"))kind=3;
  }
  free(s);
 }
 dlScene.kind[vp]=kind;return kind;
}
static int dlAttr(GLuint slot,DLAttrib *a){
 GLint on;glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&on);if(!on)return 0;
 glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&a->buf);if(!a->buf)return 0;
 glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_SIZE,&a->size);
 glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_TYPE,&a->type);
 glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&a->norm);
 glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&a->stride);
 glGetVertexAttribPointerv(slot,GL_VERTEX_ATTRIB_ARRAY_POINTER,&a->offset);
 return 1;
}
static void dlObjectDraw(GLenum mode,GLsizei count,GLenum type,const void *indices){
 if(dlaa.frame!=g_frame)return;
 if(dlScene.frame!=g_frame){
  if(dlScene.frame+1!=g_frame||dlaa.reset)dlScene.n[dlScene.slot]=0;
  dlScene.slot^=1;dlScene.n[dlScene.slot]=0;dlScene.frame=g_frame;
  dlScene.matched=dlScene.rigid=dlScene.tween=dlScene.skinned=0;
 }
 int slot=dlScene.slot;
 const float *c=or2_nv_pose;
 if(dlScene.n[slot]>=640||count<=0||!isfinite(c[15])||c[15]<.2f||c[15]>155.f)return;
 // World geometry has the unmodified camera view. Its motion is analytic.
 if(fabsf(c[15]+dlaa.view[14])<.0002f&&fabsf(c[3]-dlaa.view[12]*dlaa.proj[0])<.001f&&
    fabsf(c[7]-dlaa.view[13]*dlaa.proj[5])<.001f)return;
 if(!glIsEnabled(GL_DEPTH_TEST)||glIsEnabled(GL_BLEND))return;
 GLboolean write;glGetBooleanv(GL_DEPTH_WRITEMASK,&write);if(!write)return;
 DLMesh *m=&dlScene.mesh[slot][dlScene.n[slot]];
 memset(m,0,sizeof *m);
 or2_vertex_binding(&m->vp);m->variant=dlVariant(m->vp);if(m->variant<1)return;
 glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&m->ibo);
 if(!m->ibo||!dlAttr(0,&m->pos))return;
 if(m->variant!=1&&!dlAttr(m->variant==2?13:1,&m->extra))return;
 if(m->variant==2){
  float v[4];glGetProgramParameterfvNV(GL_VERTEX_PROGRAM_NV,107,GL_PROGRAM_PARAMETER_NV,v);
  m->weights[0]=v[0];m->weights[1]=v[1];
 }else if(m->variant==3)memcpy(m->bone,c+80,64);
 m->indices=indices;m->count=count;m->mode=mode;m->type=type;m->prev=-1;
 memcpy(m->clip,c,64);dlScene.n[slot]++;
 // Predict the previous clip-space centre of a stationary object, then
 // pair repeated meshes by proximity, once per draw. Reject teleports.
 float pos[4]={0};
 for(int i=0;i<4;i++)for(int k=0;k<4;k++)pos[i]+=dlaa.reproj[i+4*k]*c[3+k*4];
 float best=16.f;
 for(int i=0;i<dlScene.n[slot^1];i++){
  DLMesh *p=&dlScene.mesh[slot^1][i];
  if(p->used||p->ibo!=m->ibo||p->vp!=m->vp||p->indices!=indices||p->count!=count||
     p->type!=type||p->mode!=mode||p->pos.buf!=m->pos.buf||p->pos.offset!=m->pos.offset)continue;
  float x=pos[0]-p->clip[3],y=pos[1]-p->clip[7],z=pos[3]-p->clip[15];
  float dist=x*x+y*y+z*z;
  if(dist<best){best=dist;m->prev=i;}
 }
 if(m->prev>=0){
  dlScene.mesh[slot^1][m->prev].used=1;dlScene.matched++;
  if(m->variant==1)dlScene.rigid++;else if(m->variant==2)dlScene.tween++;else dlScene.skinned++;
 }
}
static void dlBindAttr(GLuint slot,const DLAttrib *a){
 glBindBuffer(GL_ARRAY_BUFFER,a->buf);
 glVertexAttribPointer(slot,a->size,a->type,a->norm,a->stride,a->offset);
}
static void dlObjectPass(const float *j){
 if(dlScene.frame!=g_frame||!dlScene.matched||!dlScene.program)return;
 GLint oldVAO,oldBuf;
 glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&oldVAO);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldBuf);
 glBindVertexArray(dlScene.vao);
 glEnableVertexAttribArray(0);
 glDrawBuffer(GL_COLOR_ATTACHMENT2);
 GLuint p=dlScene.program;glUseProgram(p);
 glUniform2f(glGetUniformLocation(p,"jitter"),2*j[0]/or2_w,2*j[1]/or2_h);
 glUniform2fv(glGetUniformLocation(p,"shift"),1,j);
 GLint mat=glGetUniformLocation(p,"clipNow"),prev=glGetUniformLocation(p,"clipPrev");
 GLint variant=glGetUniformLocation(p,"variant"),w=glGetUniformLocation(p,"weights");
 GLint bn=glGetUniformLocation(p,"boneNow"),bp=glGetUniformLocation(p,"bonePrev");
 int slot=dlScene.slot;
 for(int k=0;k<dlScene.n[slot];k++){
  DLMesh *m=&dlScene.mesh[slot][k];if(m->prev<0)continue;
  const DLMesh *a=&dlScene.mesh[slot^1][m->prev];
  glUniformMatrix4fv(mat,1,GL_TRUE,m->clip);glUniformMatrix4fv(prev,1,GL_TRUE,a->clip);
  glUniform1i(variant,m->variant);
  dlBindAttr(0,&m->pos);
  if(m->variant==1)glDisableVertexAttribArray(1);
  else{
   glEnableVertexAttribArray(1);dlBindAttr(1,&m->extra);
   if(m->variant==2)glUniform4f(w,m->weights[0],m->weights[1],a->weights[0],a->weights[1]);
   else{glUniformMatrix4fv(bn,1,GL_TRUE,m->bone);glUniformMatrix4fv(bp,1,GL_TRUE,a->bone);}
  }
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m->ibo);
  glDrawElements(m->mode,m->count,m->type,m->indices);
 }
 glBindVertexArray(oldVAO);glBindBuffer(GL_ARRAY_BUFFER,oldBuf);
 const GLenum bufs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1,GL_COLOR_ATTACHMENT2};
 glDrawBuffers(3,bufs);
 if((g_frame%300==0||g_frame==4290)&&getenv("OR2_PROBE"))
  fprintf(stderr,"[dlaa-objects] f%u pairs=%d/%d rigid=%d morph=%d skin=%d GL=%x\n",g_frame,
          dlScene.matched,dlScene.n[slot],dlScene.rigid,dlScene.tween,dlScene.skinned,glGetError());
}
static int dlMeshInit(void){
 dlScene.program=dlProgram(dlObjectVS,dlObjectFS);
 glGenVertexArrays(1,&dlScene.vao);
 return dlScene.program&&dlScene.vao;
}
static void dlMeshStop(void){
 if(dlScene.program)glDeleteProgram(dlScene.program);
 if(dlScene.vao)glDeleteVertexArrays(1,&dlScene.vao);
 memset(&dlScene,0,sizeof dlScene);
}

static void dlQuad(void){
 glBegin(GL_QUADS);glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);glEnd();
}
static void dlCheck(void){
 static int check=-1;
 if(check<0)check=getenv("OR2_PROBE")&&getenv("OR2_QA_CFG")&&getenv("OR2_DLAA_CHECK");
 if(!check||
    (g_frame!=2500&&g_frame!=2700&&g_frame!=4290&&g_frame!=4400&&dlaa.frames!=8))return;
 int n=or2_w*or2_h,pack;
 glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
 glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);glPixelStorei(GL_PACK_ROW_LENGTH,0);
 glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_SKIP_PIXELS,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);
 unsigned char *a=malloc(n*4),*b=malloc(n*4);
 float *v=malloc(n*2*sizeof(float));
 if(a&&b&&v){
  glGetTextureImage(dlaa.shared[0],0,GL_RGBA,GL_UNSIGNED_BYTE,n*4,a);
  glGetTextureImage(dlaa.shared[3],0,GL_RGBA,GL_UNSIGNED_BYTE,n*4,b);
  glGetTextureImage(dlaa.shared[2],0,GL_RG,GL_FLOAT,n*8,v);
  int changed=0,invalid=0,moving=0;double err=0,car=0,road=0;int cars=0,roads=0;
  for(int i=0;i<n;i++){
   int d=abs(a[i*4]-b[i*4])+abs(a[i*4+1]-b[i*4+1])+abs(a[i*4+2]-b[i*4+2]);
   err+=d;changed+=d>9;
   float m=hypotf(v[2*i],v[2*i+1]);if(!isfinite(m)){invalid++;continue;}
   moving+=m>.5f;
   int x=i%or2_w,y=i/or2_w;
   if(y>or2_h*7/10&&y<or2_h*8/10){
    if(abs(x-or2_w/2)<or2_w/16){car+=m;cars++;}
    if(x>or2_w*7/10&&x<or2_w*8/10){road+=m;roads++;}
   }
  }
  fprintf(stderr,"[dlaa-check] f%u changed=%d MAE=%.3f moving=%d invalid=%d car=%.2f road=%.2f GL=%x\n",
      g_frame,changed,err/(3*n),moving,invalid,car/(cars+1),road/(roads+1),glGetError());
 }
 free(a);free(b);free(v);glPopClientAttrib();glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
}
static int dlResolve(GLuint target,GLuint input,GLuint depth){
 if(!dlActive()||!depth||dlaa.w!=or2_w||dlaa.h!=or2_h)return 0;
 int reset=dlaa.reset||!dlaa.valid||dlaa.frame!=g_frame||dlaa.last+1!=g_frame;
 const float *j=dlShift();
 GLint samp0=0,samp1=0;
 glGetIntegeri_v(GL_SAMPLER_BINDING,0,&samp0);glGetIntegeri_v(GL_SAMPLER_BINDING,1,&samp1);
 if(!dlaa.access(dlaa.ctx,1))return dlFallback("input lock");
 dlaa.held=1;
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,dlaa.fb);
 glViewport(0,0,or2_w,or2_h);
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,input);glBindSampler(0,0);
 glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,depth);
 glUseProgram(dlaa.pack);
 glUniformMatrix4fv(glGetUniformLocation(dlaa.pack,"previous"),1,GL_FALSE,dlaa.reproj);
 glUniform2fv(glGetUniformLocation(dlaa.pack,"shift"),1,j);
 glUniform1i(glGetUniformLocation(dlaa.pack,"resetHistory"),reset);
 dlQuad();
 if(!reset)dlObjectPass(j);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
 if(!dlaa.access(dlaa.ctx,0))goto error;
 dlaa.held=0;
 if(!dlaa.evaluate(dlaa.ctx,-j[0],j[1],reset)||!dlaa.access(dlaa.ctx,1))goto error;
 dlaa.held=1;
 glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,input);glBindSampler(1,0);
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,dlaa.shared[3]);
 glUseProgram(dlaa.copy);dlQuad();
 dlCheck();
 glBindTexture(GL_TEXTURE_2D,0);glBindSampler(0,samp0);glBindSampler(1,samp1);
 if(!dlaa.access(dlaa.ctx,0))goto error;
 dlaa.held=0;
 memcpy(dlaa.prevView,dlaa.view,64);memcpy(dlaa.prevProj,dlaa.proj,64);
 dlaa.valid=dlaa.frame==g_frame;dlaa.last=g_frame;dlaa.frames++;
 if(dlaa.frames==1||(g_frame%300==0&&getenv("OR2_PROBE")))
  fprintf(stderr,"[dlaa] evaluated f%u count=%u camera=%d reset=%d GL=%x\n",g_frame,dlaa.frames,dlaa.valid,reset,glGetError());
 return 1;
error:
 glBindSampler(0,samp0);glBindSampler(1,samp1);glUseProgram(0);
 return dlFallback("evaluation or interop failed");
}
