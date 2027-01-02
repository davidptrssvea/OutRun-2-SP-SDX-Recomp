/* Only the display step runs twice. The game loop and each temporal
   history advance once per arcade tick. */
/* Shared benchmark, one writer per seat. No disk access or frame readback.
   Keep the first 75 seconds of a run. Re-entering the menu excludes paused time. */
static void seatSample(Uint64 stamp){
 static LONG generation;static int running;static Uint64 elapsed;
 SeatTimings *out=&pair->timings[split_id-1];
 if(!inRace()||generation!=pair->resetStats){
  generation=pair->resetStats;running=0;seatPrevious=0;
  if(inRace())InterlockedExchange(&out->count,0);
  return;
 }
 if(!running){
  if(rdss(GVA(0x0827a150))<1)return;
  InterlockedExchange(&out->count,0);running=1;elapsed=0;
 }
 if(pair->pause||g_pause_requested){seatPrevious=0;return;}
 LONG n=out->count;
 if(n>=VS_SAMPLES||elapsed>=75000000ULL)return;
 Uint64 now=stamp?stamp:SDL_GetPerformanceCounter();
 if(seatPrevious){
  unsigned us=(unsigned)((now-seatPrevious)*1000000ULL/SDL_GetPerformanceFrequency());
  elapsed+=us;out->us[n]=us;InterlockedExchange(&out->count,n+1);
 }
 seatPrevious=now;
}
static void flowStamp(int full,Uint64 stamp){
 static FILE *stats;static int checked,detail;
 if(!checked){
  checked=1;
  detail=!!getenv("OR2_CLOCK_DETAILS");
  const char *path=getenv("OR2_MOTION_LOG");
  if(path&&getenv("OR2_QA_CFG")&&getenv("OR2_PROBE"))stats=fopen(path,"w");
 }
 if(stats){
  Uint64 now=stamp?stamp:SDL_GetPerformanceCounter();DXGI_FRAME_STATISTICS display={0};UINT present=0;
  if(hdr.swap){
   if(stamp&&!full)present=flip.midCount;
   else IDXGISwapChain_GetLastPresentCount(hdr.swap,&present);
   HRESULT hr=IDXGISwapChain_GetFrameStatistics(hdr.swap,&display);
   if(full&&g_frame%300==1){
    DWORD fg=0;GetWindowThreadProcessId(GetForegroundWindow(),&fg);
    fprintf(stderr,"[motion] DXGI stats %lx visible %d focus %d present %u\n",hr,!!IsWindowVisible(hdr.child),fg==GetCurrentProcessId(),present);
   }
  }
  fprintf(stats,detail?"%u,%d,%llu,%u,%u,%u,%llu,%u,%u,%ld,%llu,%llu,%llu\n":"%u,%d,%llu,%u,%u,%u,%llu,%u,%u,%ld\n",g_frame-(stamp?1:full),full,(unsigned long long)now,
     present,display.PresentCount,display.PresentRefreshCount,(unsigned long long)display.SyncQPCTime.QuadPart,
     stamp?flip.timer:rd32(GVA(0x830b748)),stamp?flip.score:scorePeak,stamp?flip.packet:serial,(unsigned long long)frameClock.ready,
     (unsigned long long)(stamp&&!full?flip.midDue:frameClock.due),(unsigned long long)(stamp&&!full?flip.midSubmit:frameClock.submit));
 }
}
static void finishFull(void){
 if(!flip.pending)return;
 /* Present can synchronously message the window owner. */
 /* Keep the swap chain owned by the worker until it signals. Log
    long presents even in ordinary installs so a hang can be located. */
 DWORD started=GetTickCount();int reported=0;
 for(;;){
  DWORD status=MsgWaitForMultipleObjects(1,&flip.done,FALSE,2000,QS_SENDMESSAGE);
  if(status==WAIT_OBJECT_0)break;
  if(status==WAIT_OBJECT_0+1){MSG msg;PeekMessageW(&msg,NULL,0,0,PM_NOREMOVE);}
  if(status==WAIT_FAILED){
   fprintf(stderr,"[present] wait failed %lu\n",(unsigned long)GetLastError());
   if(WaitForSingleObject(flip.done,INFINITE)!=WAIT_OBJECT_0)abort();
   break;
  }
  if(!reported&&GetTickCount()-started>=2000){
   fprintf(stderr,"[present] waiting over 2 s at tick %u / %dx%d / paired %d / interval %d\n",
           g_frame,or2_w,or2_h,flip.paired,flip.interval);
   fflush(stderr);reported=1;
  }
 }
 if(reported)fprintf(stderr,"[present] returned after %lu ms\n",(unsigned long)(GetTickCount()-started));
 flip.pending=0;
 if(FAILED(flip.result)){hdrFree();flowReset();return;}
 if(flip.paired){
  flowStamp(0,flip.midStamp);if(pair)seatSample(flip.midStamp);
 }
 flowStamp(1,flip.stamp);if(pair)seatSample(flip.stamp);
}
static int outputReadback(void){
 if(!getenv("LINDBERGH_SHOT"))return 0;
 if(env_int("LINDBERGH_SHOT_EVERY",0)>0)return 1;
 unsigned at=(unsigned)env_int("LINDBERGH_SHOT_FRAME",600);
 return g_frame==at||g_frame+50000==at;
}
static void drawOutput(GLuint mid){
 directSource=0;
 if((split_id||native120())&&flowDouble&&hdr.state==PRESENT_SPLIT_SDR&&hdr.w==or2_w&&hdr.h==or2_h&&
    trackNotice<0&&cardShown<0&&!g_pause_requested&&!outputReadback()&&!getenv("OR2_LEGACY_BLIT")){
  directSource=mid?mid:or2_resolved;
 }
 if(!directSource)or2_fxaa(mid,0);
}
static void sampleBegin(int cut){
 if(!native120()||!current.refresh||!or2_resolved||photoPass||dlActive()||g_pause_requested)return;
 flowInit();
 if(flow.ready!=1||flow.hz<119||!sdx_record_begin())return;
 sampleRecording=1;
 memcpy(sampleView,G2H(lensPtr+0x90),sizeof sampleView);
 sampleCut=cut||sampleTick+1!=g_frame||flow.captured+1!=g_frame;
 /* A discontinuity has no valid previous transform. Draw two fresh
    samples at the new pose, without blending across the cut. */
 if(sampleCut)coast.taa=0;
 sampleTick=g_frame;sampleSlot^=1;
 samples[sampleSlot].n=0;sampleWorldIndex[sampleSlot]=-1;
 memset(samples[sampleSlot].heads,0xff,sizeof samples[sampleSlot].heads);
}
static void sampleMarker(unsigned m){
 if(m==2)coastDraw(1);
 else if(m==3||m==4)or2_tyre_quad(GVA(0x85be980)+4*0x84,m==3);
 else or2_sprite(m);
}
static int sampleMake(void){
 if(!samples[sampleSlot].n||!or2_target||!flow.mid)return 0;
 /* Geometry, depth, shading and HUD are re-issued against the second
    attachment. Each TAA stream reads only its own previous colour. */
 GLint draw,read,program,unit,mode,buf,indices;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
 glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
 glGetIntegerv(GL_MATRIX_MODE,&mode);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buf);glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&indices);
 glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
 glNamedFramebufferTexture(or2_target,GL_COLOR_ATTACHMENT0,flow.mid,0);
 unsigned saved=coast.history;
 int oldAA=coast.taa;
 static unsigned midTick;
 static int midAA;
 GLuint mainPrev=coast.tex[D_PREV];
 coast.tex[D_PREV]=coast.tex[D_MID];coast.history=midTick;coast.taa=sampleCut?0:midAA;
 shadedFrame=~0u;
 sampleDraws=sampleChanges=sampleWorld=0;
 samplePass=1;
 sdx_render_sample(sampleMarker);
 samplePass=0;
 midTick=coast.history;midAA=coast.taa;coast.tex[D_MID]=coast.tex[D_PREV];
 coast.tex[D_PREV]=mainPrev;coast.history=saved;coast.taa=oldAA;
 glNamedFramebufferTexture(or2_target,GL_COLOR_ATTACHMENT0,or2_resolved,0);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
 glPopClientAttrib();glPopAttrib();glUseProgram(program);glActiveTexture(unit);glMatrixMode(mode);
 glBindBuffer(GL_ARRAY_BUFFER,buf);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indices);
 if(getenv("OR2_PROBE")&&(sampleCut||g_frame%60==0||sampleDraws!=samples[sampleSlot].n))
  fprintf(stderr,"[native120] f%u ops %u indexed %u/%d moved %u world %u history %u GL %x reset %d\n",g_frame,sampleCommands,sampleDraws,samples[sampleSlot].n,sampleChanges,sampleWorld,midTick,glGetError(),sampleCut);
 return sampleDraws&&sampleDraws==samples[sampleSlot].n;
}
static void flowInterpose(void){
 directSource=0;
 deferredMid=0;flowDouble=0;
 if(!current.refresh){if(pair)InterlockedExchange(&pair->readyAt[split_id-1],0);flowReset();return;}
 if(course_loading()){flowWarm=0;flowInit();}
 /* Both cabinets are already exchanging packets while the track loads.
    Reserve a common start serial as soon as each swap chain is ready.
    Never change the link packet, or the simulation rate. */
 if(pair){
  volatile LONG *ready=&pair->readyAt[split_id-1];
  if(native120()&&course_loading()&&flow.ready==1&&flow.hz>=119&&
     hdr.state==PRESENT_SPLIT_SDR&&hdr.swap){
   if(!*ready)InterlockedExchange(ready,serial+2);
  }else if(!inRace()||flow.hz<119||flow.ready<0)InterlockedExchange(ready,0);
 }
 if(!inRace()||g_pause_requested||retry_loading()||flow.captured!=g_frame){flowReset();return;}
 /* Native SDR reuses the already prepared swap chain in each seat.
    Other paths can still require a warm-up at race entry. */
 if((!pair||native120())&&hdr.state==PRESENT_SPLIT_SDR&&hdr.swap&&flow.ready==1)flowWarm=30;
 if(flowWarm<30){++flowWarm;return;}
 if(!native120()&&flow.prior+1!=g_frame)return;
 flowNoOutput=hdr.state<=0;
 if(pair){
  /* Each side can have a different local frame index. Use the same
     link packet for the first half-step, never an extra game tick. */
  int i=split_id-1;
  if(flowNoOutput){InterlockedExchange(&pair->readyAt[i],0);return;}
  if(!pair->readyAt[i])InterlockedExchange(&pair->readyAt[i],serial+2);
  LONG a=pair->readyAt[0],b=pair->readyAt[1];
  if(!a||!b||serial<a||serial<b)return;
 }
 if(native120()&&!sampleReady){
  if(getenv("OR2_PROBE"))fprintf(stderr,"[native120] incomplete f%u ops %u indexed %u/%d\n",
    g_frame,sampleCommands,sampleDraws,samples[sampleSlot].n);
  return;
 }
 if(flowNoOutput||(!native120()&&!flowMake())){
  if(pair)InterlockedExchange(&pair->readyAt[split_id-1],0);
  return;
 }
 flowDouble=1;
 drawOutput(flow.mid);draw_track_card();
 /* Only defer the direct, overlay-free path. The current game image
    and its midpoint stay valid until the end of this same guest tick. */
 if(directSource==flow.mid&&hdr.backDirect&&hdr.spareObj&&
    (GetWindowLongW(hdr.child,GWL_STYLE)&WS_VISIBLE)&&ensureWorker()){
  deferredMid=flow.mid;return;
 }
 int limit=1,w,h;SDL_GL_GetDrawableSize(g_win.win,&w,&h);
 if(getenv("OR2_PROBE")&&g_frame==(unsigned)env_int("OR2_MID_SHOT",0))maybe_screenshot(g_frame+50000);
 GLint fb;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);glBindFramebuffer(GL_FRAMEBUFFER,0);
 if(!hdrPresent(w,h,&limit)){
  if(directSource)or2_fxaa(directSource,0);
  if(limit){glFlush();pace();}
  swapGL(g_win.win,0);
 }
 flowStamp(0,0);if(pair)seatSample(0);
 glBindFramebuffer(GL_FRAMEBUFFER,fb);
 if(getenv("OR2_PROBE")&&g_frame%300==0)fprintf(stderr,"[motion] tick %u GL %x\n",g_frame,glGetError());
}
