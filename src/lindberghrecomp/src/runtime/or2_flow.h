/* Per-view optical flow. Keep the two unmodified pre-sprite scenes.
   Displacements are symmetric about the intermediate pixel, in native pixels.
   The final guest texture is read-only. The CRT/FXAA pass runs after synthesis. */
static struct {
 GLuint scene[2],field[6],mid,fb,match,resolve;
 unsigned captured,prior;
 int slot,w,h,ready,hz;
} flow;
static void flowReset(void){flow.captured=flow.prior=0;}
static int flowRate(void){
 SDL_DisplayMode m;int n=SDL_GetWindowDisplayIndex(g_win.win);
 return n>=0&&!SDL_GetCurrentDisplayMode(n,&m)?m.refresh_rate:0;
}
/* Let the GL driver see completed 3D frames before switching the window
   to DXGI. Going directly from the light 2D menus to interop can leave
   the driver synchronizing its command thread on every draw. */
static unsigned flowWarm;
static int flowNoOutput;
static unsigned midCount,tickCount,lastMids;
static void flowReport(void){
 if(!current.refresh||!inRace()||retry_loading()){
   tickCount=midCount=lastMids=0;return;
 }
 if(g_pause_requested)return;
 midCount+=!!flowDouble;
 if(++tickCount==120){
   lastMids=midCount+1;
   static int previous=-1;
   if(previous!=(int)midCount||getenv("OR2_PROBE")){
    fprintf(stderr,"[motion] requested 120, display %d Hz, %u %s in 120 race ticks\n",flow.hz,midCount,native120()?"geometry redraws":"interpolated frames");
    previous=midCount;
   }
   tickCount=midCount=0;
 }
}
static const wchar_t *flowHint(void){
 if(!draft.refresh)return L"Arcade timing  /  60 Hz";
 if(native120()&&dlActive())return L"DLAA active  /  Using 60 Hz";
 if(flow.ready<0||!GLEW_VERSION_4_3||flowNoOutput)return L"120 Hz unavailable  /  Using 60 Hz";
 if(flowRate()<119)return L"Set display to 120 Hz or higher";
 if(pair&&current.refresh&&inRace()&&flowWarm>=30&&
    (!pair->readyAt[0]||!pair->readyAt[1]))return L"Waiting for both views  /  Using 60 Hz";
 if(current.refresh&&inRace()&&lastMids){
   static wchar_t hint[90];
   swprintf(hint,90,native120()?L"%d Hz display / %u of 120 ticks redrawn":L"%d Hz display / %u of 120 ticks interpolated",flow.hz,lastMids-1);
   return hint;
 }
 return native120()?L"Experimental  /  60 Hz physics + 120 Hz 3D":L"Experimental  /  60 Hz + motion";
}
static const char *flowSearch=
"uniform int level;\n"
"float residual(vec2 at, vec2 v, float l){"
" vec2 delta=v*px,stepUV=px*exp2(l)*1.25;"
" float total=0.;"
" for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){"
"  vec2 p=at+vec2(i,j)*stepUV;"
"  vec3 d=abs(textureLod(a,p-delta,l).rgb-textureLod(b,p+delta,l).rgb);"
"  total+=min(.25,dot(d,vec3(.27,.53,.2)));"
" }return total/9.;}"
"void main(){"
" float l=float(level), stride=exp2(l)*.5;"
" vec2 seed=level==5?vec2(0.):texture(prev,uv).xy;"
" vec2 best=seed;float err=residual(uv,best,l);"
/* Each candidate other than the seed costs at least .0015 in the first
   ring. A second search around an unchanged origin would repeat it. */
" for(int step=0;step<2&&err>.00149;++step){"
"  vec2 origin=best;"
"  for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){"
"   if(i==0&&j==0)continue;"
"   vec2 v=origin+stride*vec2(i,j);"
"   float e=residual(uv,v,l)+.0015*length(v-seed)/stride+.00008*length(v);"
"   if(e<err){best=v;err=e;}"
"  }"
"  if(all(equal(origin,best)))break;"
" }"
" float zero=residual(uv,vec2(0.),l);"
" if(zero+.001<err){best=vec2(0.);err=zero;}"
/* Dilate large disocclusions on the block grid. Avoid tearing thin,
   high-contrast shapes where the originals have no reliable overlap. */
" float guard=0.;"
" if(level==1){"
"  for(int j=-2;j<=2;++j)for(int i=-2;i<=2;++i){"
"   vec2 p=uv+vec2(i,j)*px*16.;"
"   vec3 change=abs(textureLod(a,p,4.).rgb-textureLod(b,p,4.).rgb);"
"   float peak=max(change.r,max(change.g,change.b));"
"   guard=max(guard,smoothstep(.115,.23,peak));"
"  }"
" }"
" color=vec4(best,err,guard);}";
static const char *flowBlend=
"uniform sampler2D game;"
"void main(){"
" vec4 finalPixel=texture(game,uv);"
" vec3 now=textureLod(b,uv,0.).rgb;"
" vec3 diff=abs(now-finalPixel.rgb);"
" if(max(max(diff.r,diff.g),diff.b)>.018){color=finalPixel;return;}"
" vec4 data=texture(prev,uv);"
/* A large change near the sample used to freeze an entire patch at
   60 Hz. Keep the guard for poor matches, release it for reliable motion. */
" if(data.w>.999 && data.z>=.05){color=finalPixel;return;}"
" vec2 delta=data.xy*px;"
" vec3 past=textureLod(a,uv-delta,0.).rgb;"
" vec3 next=textureLod(b,uv+delta,0.).rgb;"
" float error=dot(abs(past-next),vec3(.299,.587,.114));"
" float confidence=(1.-smoothstep(.012,.05,data.z))*(1.-smoothstep(.018,.075,error));"
" data.w*=1.-confidence*smoothstep(.7,2.,length(data.xy));"
" float reject=max(smoothstep(.04,.15,data.z),smoothstep(.055,.22,error));"
 /* A thin object can be smaller than the flow block. If the same pixel
    agrees in both originals, don't replace it with a moving background. */
" vec3 old=textureLod(a,uv,0.).rgb;"
" vec3 stable=abs(old-now);"
" float stationary=1.-smoothstep(.014,.075,max(stable.r,max(stable.g,stable.b)));"
" float mismatch=length(now-.5*(past+next));"
" reject=max(reject,stationary*smoothstep(.028,.115,mismatch));"
" reject=max(reject,smoothstep(.11,.35,error+max(0.,error-length(stable))));"
" if(any(lessThan(uv-abs(delta),vec2(0.)))||any(greaterThan(uv+abs(delta),vec2(1.))))reject=1.;"
" color=vec4(mix((past+next)*.5,finalPixel.rgb,max(reject,data.w)),finalPixel.a);}";
static GLuint flowProgram(const char *body){
 const char *head="#version 430 compatibility\n";
 const char *vs="out vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_Vertex.xy*.5+.5;}";
 const char *fs="in vec2 uv;out vec4 color;uniform sampler2D a,b,prev;uniform vec2 px;";
 GLuint p=glCreateProgram();GLint ok=0;char log[1024]={0};
 for(int i=0;i<2;i++){
  const char *s[]={head,i?fs:vs,i?body:""};
  GLuint sh=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);
  glShaderSource(sh,3,s,NULL);glCompileShader(sh);glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
  if(!ok){glGetShaderInfoLog(sh,sizeof log,NULL,log);glDeleteShader(sh);goto fail;}
  glAttachShader(p,sh);glDeleteShader(sh);
 }
 glLinkProgram(p);glGetProgramiv(p,GL_LINK_STATUS,&ok);
 if(!ok){glGetProgramInfoLog(p,sizeof log,NULL,log);goto fail;}
 glUseProgram(p);glUniform1i(glGetUniformLocation(p,"a"),0);glUniform1i(glGetUniformLocation(p,"b"),1);
 glUniform1i(glGetUniformLocation(p,"prev"),2);glUniform1i(glGetUniformLocation(p,"game"),3);
 glUniform2f(glGetUniformLocation(p,"px"),1.f/or2_w,1.f/or2_h);
 return p;
fail:
 fprintf(stderr,"[motion] shader failed %s\n",log);glDeleteProgram(p);return 0;
}
static GLuint flowAlloc(int w,int h,GLenum fmt,int levels){
 GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
 glTexStorage2D(GL_TEXTURE_2D,levels,fmt,w,h);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,levels>1?GL_LINEAR_MIPMAP_NEAREST:GL_LINEAR);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 GLint check=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&check);
 if(check!=w){glDeleteTextures(1,&t);return 0;}return t;
}
static void flowInit(void){
 if(flow.ready||!current.refresh)return;
 flow.hz=flowRate();flow.ready=-1;
 if(!GLEW_VERSION_4_3)return;
 GLint old,unit,texture;
 glGetIntegerv(GL_CURRENT_PROGRAM,&old);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
 glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
 flow.w=or2_w;flow.h=or2_h;
 if(native120()){
  flow.mid=flowAlloc(or2_w,or2_h,GL_RGBA8,1);
  glBindTexture(GL_TEXTURE_2D,texture);glActiveTexture(unit);
  if(flow.mid&&GLEW_VERSION_4_5&&glProgramParameters4fvNV)flow.ready=1;
  fprintf(stderr,"[native120] %dx%d monitor %d Hz ready %d\n",flow.w,flow.h,flow.hz,flow.ready);
  return;
 }
 flow.match=flowProgram(flowSearch);flow.resolve=flowProgram(flowBlend);
 glGenFramebuffers(1,&flow.fb);
 flow.mid=flowAlloc(or2_w,or2_h,GL_RGBA8,1);
 for(int i=0;i<2;i++){
  flow.scene[i]=flowAlloc(or2_w,or2_h,GL_RGBA8,6);

 }
 int fields=1;
 for(int l=1;l<=5;l++){
  flow.field[l]=flowAlloc(or2_w>>(l+2),or2_h>>(l+2),GL_RGBA16F,1);
  if(!flow.field[l])fields=0;
 }
 if(flow.match&&flow.resolve&&flow.fb&&flow.mid&&flow.scene[0]&&flow.scene[1]&&fields)flow.ready=1;
 glBindTexture(GL_TEXTURE_2D,texture);glActiveTexture(unit);glUseProgram(old);
 fprintf(stderr,"[motion] %dx%d monitor %d Hz ready %d GL %x\n",flow.w,flow.h,flow.hz,flow.ready,glGetError());
}
static GLuint flowDestination(void){
 return !native120()&&current.refresh&&flow.ready==1&&flow.hz>=119&&or2_resolved&&
        flow.w==or2_w&&flow.h==or2_h?flow.scene[flow.slot^1]:0;
}
static void flowCapture(GLuint target){
 flowInit();
 if(g_frame%60==0)flow.hz=flowRate();
 if(flow.ready!=1||flow.hz<119||!or2_resolved)return;
 if(native120()){flow.prior=flow.captured;flow.captured=g_frame;return;}
 GLint read,unit,t;
 glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
 glBindFramebuffer(GL_READ_FRAMEBUFFER,target);glActiveTexture(GL_TEXTURE0);
 glGetIntegerv(GL_TEXTURE_BINDING_2D,&t);
 flow.slot^=1;flow.prior=flow.captured;flow.captured=g_frame;
 glBindTexture(GL_TEXTURE_2D,flow.scene[flow.slot]);
 if(motionCopy!=flow.scene[flow.slot])glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,flow.w,flow.h);
 glGenerateMipmap(GL_TEXTURE_2D);
 glBindTexture(GL_TEXTURE_2D,t);glActiveTexture(unit);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
}
static int flowMake(void){
 GLint old,draw,unit,sampler[4];int ok=1;
 glGetIntegerv(GL_CURRENT_PROGRAM,&old);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
 glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);glPushAttrib(GL_ALL_ATTRIB_BITS);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,flow.fb);glDrawBuffer(GL_COLOR_ATTACHMENT0);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
 glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_FRAMEBUFFER_SRGB);
 glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);glDisable(GL_COLOR_LOGIC_OP);
 glColorMask(1,1,1,1);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
 GLuint tex[]={flow.scene[1-flow.slot],flow.scene[flow.slot],flow.scene[0],or2_resolved};
 for(int i=0;i<4;i++){
  glGetIntegeri_v(GL_SAMPLER_BINDING,i,sampler+i);glBindSampler(i,0);
  glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,tex[i]);
 }
 glActiveTexture(GL_TEXTURE2);glUseProgram(flow.match);
 for(int level=5;level>=0;--level){
  GLuint output=level?flow.field[level]:flow.mid;
  if(level){
   int scale=1<<(level+2);
   glViewport(0,0,flow.w/scale,flow.h/scale);
   glUniform1i(glGetUniformLocation(flow.match,"level"),level);
  }else{glViewport(0,0,flow.w,flow.h);glUseProgram(flow.resolve);}
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
  if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){ok=0;break;}
  if(level!=5){
   glBindTexture(GL_TEXTURE_2D,flow.field[level+1]);
  }
  glBegin(GL_QUADS);glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);glEnd();
 }
 for(int i=0;i<4;i++)glBindSampler(i,sampler[i]);
 glUseProgram(old);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glPopAttrib();glActiveTexture(unit);
 return ok;
}
