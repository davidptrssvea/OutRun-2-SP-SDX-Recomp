/* Windows HDR presentation. Optional Direct3D device, no D3D runtime files
   shipped. The game's final LDR buffer is expanded into a linear scRGB swap
   chain. Only show the child after the first successful Present. */
#include <d3d11.h>
#include <dxgi1_6.h>
#include <GL/wglew.h>
enum { PRESENT_HDR=1, PRESENT_SPLIT_SDR=2 };
static struct {
 HWND child;
 int w,h,state,wantedHdr,composed,backDirect;
 HMONITOR screen;
 ID3D11Device *dev;
 ID3D11DeviceContext *ctx;
 IDXGISwapChain *swap;
 ID3D11Texture2D *shared,*back,*spare;
 HANDLE spareObj;
 GLuint spareRb;
 HANDLE dx,obj;
 GLuint rb,fb,src,program;
 PFNWGLDXOPENDEVICENVPROC open;
 PFNWGLDXCLOSEDEVICENVPROC close;
 PFNWGLDXREGISTEROBJECTNVPROC reg;
 PFNWGLDXUNREGISTEROBJECTNVPROC unreg;
 PFNWGLDXLOCKOBJECTSNVPROC lock;
 PFNWGLDXUNLOCKOBJECTSNVPROC unlock;
} hdr;
/* At most one completed full frame may be waiting for its deadline.
   The guest can work on the next GL scene, but may not touch DXGI or the
   immediate D3D context before finishFull() joins this submission. */
static struct {
 HANDLE start,done,thread;
 int pending,paired,probe,batchCopy;
 UINT interval;
 Uint64 midDue,midSubmit,midStamp;
 UINT midCount;
 Uint64 deadline,stamp,lead;
 LONG packet;
 unsigned timer,score;
 HRESULT result;
} flip;
static int allowOverlap;
/* Optional QA diagnostics. Record deadlines separately from actual returns. */
static struct {Uint64 ready,due,submit;} frameClock;
/* Let Windows schedule the two short presentation jobs as multimedia
   work. These are thread-local, optional hints, not CPU affinity or a
   process-wide priority change. The worker survives menu transitions. */
typedef HANDLE (WINAPI *Or2JoinGames)(LPCWSTR,LPDWORD);
typedef BOOL (WINAPI *Or2LeaveGames)(HANDLE);
/* The worker receives a snapshot. Both halves of a 120 Hz pair use the
   same interval even if the next game tick changes a shared option. */
static HRESULT syncPresent(UINT interval){
 static int last=-1;
 HRESULT result=IDXGISwapChain_Present(hdr.swap,interval,0);
 if(last!=(int)interval||FAILED(result)){
  last=(int)interval;
  fprintf(stderr,"[vsync] DXGI seat %d interval %u result %lx\n",split_id,interval,(unsigned long)result);
 }
 return result;
}
static DWORD WINAPI presentLoop(void *unused){
 HMODULE mm=NULL;HANDLE task=NULL;Or2LeaveGames leave=NULL;
 if(split_id&&unused){
  mm=LoadLibraryExW(L"avrt.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(mm){
   Or2JoinGames join=(Or2JoinGames)(void*)GetProcAddress(mm,"AvSetMmThreadCharacteristicsW");
   leave=(Or2LeaveGames)(void*)GetProcAddress(mm,"AvRevertMmThreadCharacteristics");
   DWORD index=0;
   if(join&&leave)task=join(L"Games",&index);
  }
  if(flip.probe)fprintf(stderr,"[pace] Games worker %d\n",!!task);
 }
 while(WaitForSingleObject(flip.start,INFINITE)==WAIT_OBJECT_0){
  if(flip.paired){
   /* Both GL targets were unlocked together. Only this worker owns
      the immediate context until finishFull joins the entire pair. */
   waitDeadlineLead(flip.midDue,flip.lead);
   flip.midSubmit=SDL_GetPerformanceCounter();
   flip.result=syncPresent(flip.interval);
   flip.midStamp=SDL_GetPerformanceCounter();
   if(FAILED(flip.result)){SetEvent(flip.done);continue;}
   if(flip.probe){
    flip.midCount=0;
    IDXGISwapChain_GetLastPresentCount(hdr.swap,&flip.midCount);
   }
   ID3D11DeviceContext_CopyResource(hdr.ctx,(ID3D11Resource*)hdr.back,(ID3D11Resource*)hdr.shared);
   /* Present submits the full-frame copy as part of the same batch.
      A separate flush between the two native draws can block both
      seats behind the next GL scene on a busy GPU. */
   if(!flip.batchCopy)ID3D11DeviceContext_Flush(hdr.ctx);
  }
  waitDeadlineLead(flip.deadline,flip.lead);
  frameClock.submit=SDL_GetPerformanceCounter();
  flip.result=syncPresent(flip.interval);
  flip.stamp=SDL_GetPerformanceCounter();
  SetEvent(flip.done);
 }
 if(task)leave(task);
 if(mm)FreeLibrary(mm);
 return 0;
}
static int ensureWorker(void){
 static int tried;
 if(!tried){
  tried=1;
  flip.probe=!!getenv("OR2_MOTION_LOG")&&!!getenv("OR2_PROBE")&&!!getenv("OR2_QA_CFG");
  flip.start=CreateEventW(NULL,FALSE,FALSE,NULL);
  flip.done=CreateEventW(NULL,FALSE,FALSE,NULL);
  if(flip.start&&flip.done)flip.thread=CreateThread(NULL,0,presentLoop,hdr.composed?(void*)&flip:NULL,0,NULL);
  /* Keep the timed Present from waiting behind the next simulation tick. */
  if(flip.thread&&(!pair||hdr.composed))SetThreadPriority(flip.thread,THREAD_PRIORITY_HIGHEST);
  if(!flip.thread){
   if(flip.start)CloseHandle(flip.start);
   if(flip.done)CloseHandle(flip.done);
  }
 }
 return !!flip.thread;
}
static int queueFull(int paired){
 if(!ensureWorker())return 0;
 flip.batchCopy=paired&&native120()&&!current.vsync;
 flip.paired=paired;flip.interval=(UINT)current.vsync;
 if(paired)flip.midDue=nextDeadlineWithLead(!pair&&native120()&&!flow.prior);
 /* Leave room for scheduler wake-up jitter in the 8.33 ms cadence.
    Only the timed flip uses elevated priority. No process-wide changes. */
 flip.lead=paired?1600:split_id&&!hdr.composed?500:3000;
 flip.deadline=nextDeadline();
 frameClock.ready=SDL_GetPerformanceCounter();frameClock.due=flip.deadline;
 flip.packet=serial;flip.timer=rd32(GVA(0x830b748));flip.score=scorePeak;
 flip.pending=1;SetEvent(flip.start);
 return 1;
}
static const wchar_t *hdrStatus(void){
 return hdr.state==PRESENT_SPLIT_SDR?(split_id?L"Split Screen  /  SDR":L"SDR  /  120 Hz"):hdr.state==PRESENT_HDR?L"Windows HDR active  /  scRGB":hdr.state==-1?L"SDR fallback   /   Enable Windows HDR":
 hdr.state<0?L"SDR fallback   /   HDR unavailable":L"Requires Windows HDR   /   scRGB";
}
static void hdrFree(void){
 if(hdr.child)ShowWindow(hdr.child,SW_HIDE);
 if(hdr.spareObj)hdr.unreg(hdr.dx,hdr.spareObj);
 if(hdr.spareRb)glDeleteRenderbuffers(1,&hdr.spareRb);
 if(hdr.spare)ID3D11Texture2D_Release(hdr.spare);
 if(hdr.obj)hdr.unreg(hdr.dx,hdr.obj);
 if(hdr.dx)hdr.close(hdr.dx);
 if(hdr.fb)glDeleteFramebuffers(1,&hdr.fb);
 if(hdr.rb)glDeleteRenderbuffers(1,&hdr.rb);
 if(hdr.src)glDeleteTextures(1,&hdr.src);
 if(hdr.program)glDeleteProgram(hdr.program);
 if(hdr.shared)ID3D11Texture2D_Release(hdr.shared);
 if(hdr.back)ID3D11Texture2D_Release(hdr.back);
 if(hdr.swap)IDXGISwapChain_Release(hdr.swap);
 if(hdr.ctx)ID3D11DeviceContext_Release(hdr.ctx);
 if(hdr.dev)ID3D11Device_Release(hdr.dev);
 if(hdr.child)DestroyWindow(hdr.child);
 memset(&hdr,0,sizeof hdr);
}
static int hdrEnabled(void){
 static const GUID iid={0x068346e8,0xaaec,0x4b84,{0xad,0xd7,0x13,0x7f,0x51,0x3f,0x77,0xa1}};
 IDXGIOutput *out=NULL;IDXGIOutput6 *v6=NULL;
 DXGI_OUTPUT_DESC1 desc={0};
 if(FAILED(IDXGISwapChain_GetContainingOutput(hdr.swap,&out)))return 0;
 HRESULT hr=IDXGIOutput_QueryInterface(out,&iid,(void**)&v6);
 IDXGIOutput_Release(out);
 if(FAILED(hr))return 0;
 hr=IDXGIOutput6_GetDesc1(v6,&desc);
 IDXGIOutput6_Release(v6);
 if(FAILED(hr))return 0;
 if(!hdr.state)fprintf(stderr,"[hdr] display %d bits color space %d peak %.0f\n",desc.BitsPerColor,desc.ColorSpace,desc.MaxLuminance);
 return desc.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
}
static int hdrTest(void){
 return getenv("OR2_PROBE")&&getenv("OR2_QA_CFG")&&getenv("LINDBERGH_HIDDEN")&&getenv("OR2_TEST_HDR");
}
/* Split SDR uses the same interop path to present both seats without
   blocking each OpenGL context on a second desktop swap. */
static GLuint twinProgram(void);
static int hdrCreate(HWND parent,int w,int h,int sdr){
 static const GUID texId={0x6f15aaf2,0xd208,0x4e89,{0x9a,0xb4,0x48,0x95,0x35,0xd3,0x4f,0x9c}};
 static const GUID swapId={0x94d99bdb,0xf1f8,0x4ab0,{0xb2,0x36,0x7d,0xa0,0x17,0x0e,0xda,0xb1}};
 static HMODULE lib;
 if(!lib)lib=LoadLibraryExW(L"d3d11.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!lib||!parent)return -2;
 __typeof__(&D3D11CreateDeviceAndSwapChain) create=(void*)GetProcAddress(lib,"D3D11CreateDeviceAndSwapChain");
 if(!create)return -2;
 hdr.child=CreateWindowExW(WS_EX_TRANSPARENT|WS_EX_NOACTIVATE,L"STATIC",L"",WS_CHILD|WS_DISABLED,0,0,w,h,parent,NULL,GetModuleHandle(NULL),NULL);
 if(!hdr.child)return -2;
 DXGI_SWAP_CHAIN_DESC sc={0};
 sc.BufferDesc.Width=w;sc.BufferDesc.Height=h;sc.BufferDesc.Format=sdr?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R16G16B16A16_FLOAT;
 sc.SampleDesc.Count=1;sc.BufferCount=2;sc.Windowed=TRUE;sc.OutputWindow=hdr.child;
 sc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
 /* Both seats share one 4K desktop. Use the same composed SDR path
    for each native half as for a single full-size output. Keep the
    original flip chain for other modes and as a creation fallback. */
 int native4K=split_id?(split_vertical?(w==1920&&h==2160):(w==3840&&h==1080)):
                       (w==3840&&h==2160);
 if(sdr&&current.refresh&&native4K){
  sc.BufferCount=(split_id||native120())?2:1;sc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
  if(SUCCEEDED(create(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,0,NULL,0,D3D11_SDK_VERSION,&sc,&hdr.swap,&hdr.dev,NULL,&hdr.ctx))){
   hdr.composed=1;
   if(getenv("OR2_PROBE"))fprintf(stderr,"[pace] composed SDR %dx%d seat %d\n",w,h,split_id);
  }
 }
 if(!hdr.swap){
  sc.BufferCount=2;sc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  if(FAILED(create(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,0,NULL,0,D3D11_SDK_VERSION,&sc,&hdr.swap,&hdr.dev,NULL,&hdr.ctx)))return -3;
 }
 /* Only the short copy and Present use this device. Give them one
    relative priority step so queued 3D work cannot starve the pair. */
 if(split_id&&hdr.composed&&!native120()){
  const GUID deviceId={0x54ec77fa,0x1377,0x44e6,{0x8c,0x32,0x88,0xfd,0x5f,0x44,0xc8,0x4c}};
  IDXGIDevice *dxDevice=NULL;
  if(SUCCEEDED(ID3D11Device_QueryInterface(hdr.dev,&deviceId,(void**)&dxDevice))){
   HRESULT result=IDXGIDevice_SetGPUThreadPriority(dxDevice,1);
   if(getenv("OR2_PROBE"))fprintf(stderr,"[pace] GPU scheduling %lx\n",result);
   IDXGIDevice_Release(dxDevice);
  }
 }
 if(!sdr){
  if(!hdrEnabled()&&!hdrTest())return -1;
  IDXGISwapChain3 *v3=NULL;
  if(FAILED(IDXGISwapChain_QueryInterface(hdr.swap,&swapId,(void**)&v3)))return -4;
  UINT support=0;DXGI_COLOR_SPACE_TYPE cs=DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;
  HRESULT hr=IDXGISwapChain3_CheckColorSpaceSupport(v3,cs,&support);
  if(SUCCEEDED(hr)&&(support&DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))hr=IDXGISwapChain3_SetColorSpace1(v3,cs);else hr=E_FAIL;
  IDXGISwapChain3_Release(v3);
  if(FAILED(hr))return -4;
 }
 if(FAILED(IDXGISwapChain_GetBuffer(hdr.swap,0,&texId,(void**)&hdr.back)))return -5;
 D3D11_TEXTURE2D_DESC td={0};
 td.Width=w;td.Height=h;td.Format=sc.BufferDesc.Format;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
 td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
 if(FAILED(ID3D11Device_CreateTexture2D(hdr.dev,&td,NULL,&hdr.shared)))return -5;
#define LOAD_DX_PROC(field,name) hdr.field=(void*)wglGetProcAddress("wglDX" name "NV");if(!hdr.field)return -6
 LOAD_DX_PROC(open,"OpenDevice");LOAD_DX_PROC(close,"CloseDevice");
 LOAD_DX_PROC(reg,"RegisterObject");LOAD_DX_PROC(unreg,"UnregisterObject");
 LOAD_DX_PROC(lock,"LockObjects");LOAD_DX_PROC(unlock,"UnlockObjects");
#undef LOAD_DX_PROC
 hdr.dx=hdr.open(hdr.dev);if(!hdr.dx)return -7;
 glGenRenderbuffers(1,&hdr.rb);
 /* DISCARD has a stable buffer 0. Render the whole surface on
    each lock and finishFull() before the next interop acquisition.
    If the driver rejects this target keep the shared texture path. */
 if((split_id||native120())&&hdr.composed){
  hdr.obj=hdr.reg(hdr.dx,hdr.back,hdr.rb,GL_RENDERBUFFER,WGL_ACCESS_WRITE_DISCARD_NV);
  hdr.backDirect=!!hdr.obj;
  if(getenv("OR2_PROBE"))fprintf(stderr,"[pace] back direct %d\n",hdr.backDirect);
 }
 if(!hdr.obj)hdr.obj=hdr.reg(hdr.dx,hdr.shared,hdr.rb,GL_RENDERBUFFER,WGL_ACCESS_WRITE_DISCARD_NV);
 if(!hdr.obj)return -8;
 glGenFramebuffers(1,&hdr.fb);
 if(hdr.backDirect){
  ensureWorker();
  /* Link during course loading, before the first timed midpoint. */
  twinProgram();
  /* The shared texture is already allocated for the interop fallback.
     Reuse it for the full frame while buffer zero holds the midpoint. */
  glGenRenderbuffers(1,&hdr.spareRb);
  hdr.spareObj=hdr.reg(hdr.dx,hdr.shared,hdr.spareRb,GL_RENDERBUFFER,WGL_ACCESS_WRITE_DISCARD_NV);
  /* Probe both locks before deferring the first midpoint. An interop
     driver may only support locking the swap buffer on its own. */
  if(hdr.spareObj){
   HANDLE test[2]={hdr.obj,hdr.spareObj};
   if(!hdr.lock(hdr.dx,2,test)){
    hdr.unreg(hdr.dx,hdr.spareObj);hdr.spareObj=NULL;
   }else if(!hdr.unlock(hdr.dx,2,test))return -11;
  }
  if(getenv("OR2_PROBE"))fprintf(stderr,"[pace] paired lock %d\n",!!hdr.spareObj);
  return PRESENT_SPLIT_SDR;
 }
 if(sdr){
  /* Let the desktop read one texture while GL fills the other. The
     original single surface also works if a second allocation fails. */
  if(SUCCEEDED(ID3D11Device_CreateTexture2D(hdr.dev,&td,NULL,&hdr.spare))){
   glGenRenderbuffers(1,&hdr.spareRb);
   hdr.spareObj=hdr.reg(hdr.dx,hdr.spare,hdr.spareRb,GL_RENDERBUFFER,WGL_ACCESS_WRITE_DISCARD_NV);
  }
  return PRESENT_SPLIT_SDR;
 }
 glGenTextures(1,&hdr.src);
 glBindTexture(GL_TEXTURE_2D,hdr.src);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 const char *shader[]={
 "#version 330 compatibility\nout vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_Vertex.xy*vec2(.5,-.5)+.5;}",
 "#version 330 compatibility\nin vec2 uv;out vec4 color;uniform sampler2D frame,world;uniform float peak;uniform vec2 stretch;"
 "void main(){vec3 c=texture(frame,uv).rgb;vec3 s=texture(world,(uv-.5)*stretch+.5).rgb;"
 "vec3 lin=mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(vec3(.04045),c));"
 "float y=dot(s,vec3(.2126,.7152,.0722));float hot=smoothstep(.72,1.,y)*smoothstep(.42,1.,max(max(c.r,c.g),c.b));"
 "float gain=mix(203.,peak,hot*hot);color=vec4(lin*gain/80.,1.);}"};
 hdr.program=glCreateProgram();GLint ok;
 for(int k=0;k<2;k++){
  GLuint sh=glCreateShader(k?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);
  glShaderSource(sh,1,shader+k,NULL);glCompileShader(sh);glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
  glAttachShader(hdr.program,sh);glDeleteShader(sh);if(!ok)return -9;
 }
 glLinkProgram(hdr.program);glGetProgramiv(hdr.program,GL_LINK_STATUS,&ok);
 return ok?1:-9;
}
/* Render the same final shader directly to the shared SDR surface
   when no host overlay or GL readback needs the window back buffer. */
static GLuint directSource,deferredMid;
static void or2_fxaa(GLuint interpolated,int direct);
static int hdrDraw(int w,int h,int mode,int *limit){
 int paired=deferredMid&&directSource==or2_resolved&&hdr.backDirect&&hdr.spareObj&&
            *limit&&allowOverlap&&mode==PRESENT_SPLIT_SDR;
 HANDLE handles[2]={hdr.obj,hdr.spareObj};
 if(!hdr.lock(hdr.dx,paired?2:1,handles)){
  if(!paired)return -10;
  hdr.unreg(hdr.dx,hdr.spareObj);hdr.spareObj=NULL;
  if(!hdr.lock(hdr.dx,1,handles))return -10;
  paired=0;
 }
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,hdr.fb);
 glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,hdr.rb);
 glDrawBuffer(GL_COLOR_ATTACHMENT0);
 int complete=glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
 if(complete&&mode==PRESENT_SPLIT_SDR&&directSource){
  int dual=0;
  if(paired&&twinProgram()){
   /* Same CRT, pixel centers and mask for both images. Only the source
      samples differ. Leave the old two-pass route for other drivers. */
   GLenum outputs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
   glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT1,GL_RENDERBUFFER,hdr.spareRb);
   glDrawBuffers(2,outputs);
   dual=glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
   if(dual)or2_fxaa(deferredMid,2);
   glDrawBuffer(GL_COLOR_ATTACHMENT0);
   glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT1,GL_RENDERBUFFER,0);
   if(getenv("OR2_PROBE")&&g_frame%300==1)fprintf(stderr,"[pace] twin CRT %d GL %x\n",dual,glGetError());
  }
  if(paired&&!dual){
   or2_fxaa(deferredMid,1);
   glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,hdr.spareRb);
   complete=glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
  }
  if(complete&&!dual)or2_fxaa(directSource,1);
 }else if(complete&&mode==PRESENT_SPLIT_SDR){
  /* The finished image includes the HUD, tube shader and overlays.
     Keep every pixel, reversing the Y axis for DXGI. */
  glBindFramebuffer(GL_READ_FRAMEBUFFER,0);glReadBuffer(GL_BACK);
  glDisable(GL_SCISSOR_TEST);glDisable(GL_FRAMEBUFFER_SRGB);
  glColorMask(1,1,1,1);
  glBlitFramebuffer(0,0,w,h,0,h,w,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);
 }else if(complete){
  glBindFramebuffer(GL_READ_FRAMEBUFFER,0);glReadBuffer(GL_BACK);
  glBindTexture(GL_TEXTURE_2D,hdr.src);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
  glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,coast.tex[D_COLOR]);
  glViewport(0,0,w,h);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_STENCIL_TEST);
  glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);
  glColorMask(1,1,1,1);glUseProgram(hdr.program);
  const float peaks[]={203,400,600,1000};
  float ratio=(float)w*or2_h/(h*or2_w);
  glUniform2f(glGetUniformLocation(hdr.program,"stretch"),fmaxf(1,ratio),fmaxf(1,1/ratio));
  glUniform1i(glGetUniformLocation(hdr.program,"world"),1);
  glUniform1f(glGetUniformLocation(hdr.program,"peak"),peaks[current.advanced[3]]);
  glBegin(GL_QUADS);glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);glEnd();
  glUseProgram(0);
 }
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
 if(!hdr.unlock(hdr.dx,paired?2:1,handles)||!complete)return -11;
 /* The flip chain rotates, so GL writes to a stable interop resource. */
 if(!hdr.backDirect)ID3D11DeviceContext_CopyResource(hdr.ctx,(ID3D11Resource*)hdr.back,(ID3D11Resource*)hdr.shared);
 if(mode==PRESENT_SPLIT_SDR){
  if(!hdr.backDirect&&flowDouble&&(hdr.composed||(!pair&&w==3840&&h==2160))){
   /* Issue the back-buffer copy ahead of the deadline. The GPU can run
      the copy while the CPU waits without synchronizing on completion. */
   ID3D11DeviceContext_Flush(hdr.ctx);
  }
  /* Queue both seats before the clock owner waits. Never pace twice
     if DXGI fails and this frame falls back to the OpenGL swap. */
  if(hdr.spareObj&&!hdr.backDirect){
   ID3D11Texture2D *surface=hdr.shared;hdr.shared=hdr.spare;hdr.spare=surface;
   GLuint rb=hdr.rb;hdr.rb=hdr.spareRb;hdr.spareRb=rb;
   HANDLE obj=hdr.obj;hdr.obj=hdr.spareObj;hdr.spareObj=obj;
  }
  /* WS_VISIBLE records that the initial Present has shown the child.
     IsWindowVisible also tests its ancestors and disables overlap for
     an intentionally hidden test parent. Never show that parent. */
  if(*limit&&allowOverlap&&(hdr.backDirect||hdr.spareObj)&&
     (GetWindowLongW(hdr.child,GWL_STYLE)&WS_VISIBLE)&&queueFull(paired)){
   *limit=0;return PRESENT_SPLIT_SDR;
  }
  if(*limit){
   frameClock.due=nextDeadline();frameClock.ready=SDL_GetPerformanceCounter();
   waitDeadlineLead(frameClock.due,split_id&&!hdr.composed?500:flowDouble?3000:1000);*limit=0;
  }
  frameClock.submit=SDL_GetPerformanceCounter();
  /* The clock still limits the game on high-refresh displays. */
  HRESULT hr=syncPresent((UINT)current.vsync);
  if(flowDouble&&getenv("OR2_PROBE")&&g_frame%300==1)fprintf(stderr,"[motion] Present %lx\n",hr);
  if(FAILED(hr))return -12;
  if(!(GetWindowLongW(hdr.child,GWL_STYLE)&WS_VISIBLE))ShowWindow(hdr.child,SW_SHOWNOACTIVATE);
  return PRESENT_SPLIT_SDR;
 }
 /* Retire the parent OpenGL frame even when the DXGI child covers it. */
 if(!flowDouble)swapGL(g_win.win,1);
 if(*limit){ID3D11DeviceContext_Flush(hdr.ctx);pace();*limit=0;}
 if(FAILED(syncPresent((UINT)current.vsync)))return -12;
 if(!IsWindowVisible(hdr.child)&&!hdrTest())ShowWindow(hdr.child,SW_SHOWNOACTIVATE);
 return 1;
}
static int hdrPresent(int w,int h,int *limit){
 /* Solo SDR at 120 Hz must not switch from the fullscreen GL surface
    to a DXGI child on the starting grid. Keep the same visible surface
    for selection, loading, racing and pause. Simulation is still 60 Hz. */
 int preparing=course_loading();
 int solo=!split_id&&current.refresh&&!env_int("OR2_GL_SWAP",0)&&
          (flow.ready?flow.hz:flowRate())>=119;
 int useFlip=solo||(split_id&&!env_int("OR2_GL_SWAP",0));
 if((!current.advanced[3]&&!useFlip)||(!solo&&!inRace()&&!preparing)||(coast.status!=1&&!useFlip)||w<1||h<1){
  if(hdr.state)hdrFree();
  return 0;
 }
 HWND parent=WindowFromDC(wglGetCurrentDC());
 HMONITOR mon=MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST);
 if((!useFlip&&hdr.state==PRESENT_SPLIT_SDR)||hdr.screen!=mon||w!=hdr.w||h!=hdr.h||hdr.wantedHdr!=!!current.advanced[3])hdrFree();
 if(hdr.state<0)return 0;
 GLint prog,read,buf;
 glGetIntegerv(GL_CURRENT_PROGRAM,&prog);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
 glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&buf);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
 glPushAttrib(GL_ALL_ATTRIB_BITS);glActiveTexture(GL_TEXTURE0);
 int status=hdr.state;
 if(!status){
  if(current.advanced[3]&&coast.status==1)status=hdrCreate(parent,w,h,0);
  if(useFlip&&(!status||status==-1)){
   if(status)hdrFree();
   status=hdrCreate(parent,w,h,1);
  }
 }else if(current.advanced[3]&&coast.status==1&&g_frame%120==0&&!hdrTest()&&
          hdrEnabled()!=(status==PRESENT_HDR)){
  /* Re-negotiate after a Windows HDR toggle. Show GL during the switch. */
  hdrFree();status=0;
 }
 if(native120()&&status==PRESENT_SPLIT_SDR&&hdr.spareObj&&hdr.backDirect)ensureWorker();
 if(solo&&status==PRESENT_SPLIT_SDR){
  preparing=0;
  if(!hdr.state)fprintf(stderr,"[motion] continuous solo SDR output at frame %u\n",g_frame);
 }else if(current.refresh&&flow.ready==1&&flow.hz>=119&&flowWarm<30&&status==PRESENT_SPLIT_SDR)preparing=1;
 if(status>0&&status!=PRESENT_SPLIT_SDR&&directSource)or2_fxaa(directSource,0);
 if(status>0&&!preparing)status=hdrDraw(w,h,status,limit);
 if(preparing&&hdr.child&&IsWindowVisible(hdr.child))ShowWindow(hdr.child,SW_HIDE);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
 glUseProgram(prog);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,buf);glPopAttrib();
 if(status!=hdr.state)fprintf(stderr,"[hdr] presentation status %d %dx%d test=%d GL %x\n",status,w,h,hdrTest(),glGetError());
 if(status<0)hdrFree();
 hdr.w=w;hdr.h=h;hdr.screen=mon;hdr.state=status;hdr.wantedHdr=!!current.advanced[3];
 return status>0&&!preparing;
}

/* EndingAS_Init allocates one colour/depth pair at full render size.
   The scene filter samples only level zero of the colour attachment. */
int or2_credit_target(unsigned tex){
 if(!tex||rd32(GVA(0x8303cf4))!=22)return 0;
 if(tex==rd32(GVA(0x8274590)))return 1;
 return tex==rd32(GVA(0x8274594))?2:0;
}
/* Copy the live scene immediately after its sprite draw, before any text
   or fades. Reading the texture by FBO avoids shader sampling on ARB. */
static void creditInset(void){
 static unsigned last;
 if(!(portVP||portFP)||last==g_frame)return;
 GLuint src=rd32(GVA(0x8274590));
 if(!src)return;
 GLint active=0,tex=0;
 glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
 if(active!=GL_TEXTURE0)glActiveTexture(GL_TEXTURE0);
 glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
 if(active!=GL_TEXTURE0)glActiveTexture(active);
 if(tex!=(GLint)src)return;
 static GLuint readFB;static int reported;
 GLint read=0,draw=0,dst=0;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
 if(!draw)return;
 glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,
                                        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&dst);
 if(!dst||dst==(GLint)src)return;
 glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
 if(!readFB)glGenFramebuffers(1,&readFB);
 if(!readFB)return;
 glBindFramebuffer(GL_READ_FRAMEBUFFER,readFB);
 glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,src,0);
 glReadBuffer(GL_COLOR_ATTACHMENT0);
 GLenum status=glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);
 int ok=status==GL_FRAMEBUFFER_COMPLETE&&glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
 if(ok){
   int width=or2_w*9>or2_h*16?or2_h*16/9:or2_w,x=(or2_w-width)/2;
   GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST),srgb=glIsEnabled(GL_FRAMEBUFFER_SRGB);
   if(scissor)glDisable(GL_SCISSOR_TEST);
   if(srgb)glDisable(GL_FRAMEBUFFER_SRGB);
   glBlitFramebuffer(0,0,or2_w,or2_h,x+width/10,or2_h/4,x+width/2,or2_h*3/4,GL_COLOR_BUFFER_BIT,GL_LINEAR);
   if(scissor)glEnable(GL_SCISSOR_TEST);
   if(srgb)glEnable(GL_FRAMEBUFFER_SRGB);
 }
 glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
 glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
 if(reported!=(ok?1:2)){
   fprintf(stderr,"[credits] %s source %u destination %d status %x\n",ok?"direct blit":"sprite fallback",src,dst,status);
   reported=ok?1:2;
 }
 if(ok)last=g_frame;
}
int or2_stream_race(void){return split_id&&hdr.composed&&current.refresh&&inRace();}
