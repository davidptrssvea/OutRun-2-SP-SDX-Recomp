/* Each seat owns its GL context. The pause owner sends only camera
   parameters. The other process does the render and PNG write locally. */
static void remoteStudio(int close){
 if(close){if(studio.fb)studioRelease();return;}
 LONG op=InterlockedCompareExchange(&pair->photoOp,0,0);
 if(!op)return;
 Viewfinder request=pair->request;
 int ok=studioFrame(&request,op&1,op&2);
 if(ok){
   GLint read,draw;int w,h;SDL_GL_GetDrawableSize(g_win.win,&w,&h);
   glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
   glPushAttrib(GL_ALL_ATTRIB_BITS);glDisable(GL_SCISSOR_TEST);glDisable(GL_FRAMEBUFFER_SRGB);
   glBindFramebuffer(GL_READ_FRAMEBUFFER,studio.fb);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);glDrawBuffer(GL_BACK);
   glBlitFramebuffer(0,0,studio.w,studio.h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
   glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
   glPopAttrib();if(hdr.child)ShowWindow(hdr.child,SW_HIDE);swapGL(g_win.win,0);
 }
 InterlockedExchange(&pair->photoResult,ok);
 InterlockedExchange(&pair->photoOp,0);
}
static int studioRequest(const Viewfinder *p,int update,int save){
 if(!pair||finder.slot==split_id-1)return studioFrame(p,update,save);
 if(pair->photoOp)return 0;
 pair->request=*p;
 InterlockedExchange(&pair->photoOp,4|update|(save<<1));
 ULONGLONG until=GetTickCount64()+6000;
 while(InterlockedCompareExchange(&pair->photoOp,0,0)){
   split_wait_peer();if(GetTickCount64()>until)return 0;Sleep(1);
 }
 return pair->photoResult;
}
static float lensClamp(float x,float a,float b){return fminf(b,fmaxf(a,x));}
static float lensAxis(SDL_GameController *pad,int a){
 float x=SDL_GameControllerGetAxis(pad,a)/32768.f;
 return copysignf(fmaxf(0,(fabsf(x)-.19f)/.81f),x);
}
static int studioLoop(PauseMenu *menu,const char **script){
 memset(&finder,0,sizeof finder);
 finder.slot=split_id==2;finder.view[0]=finder.view[1]=standardView();
 menu->photo=menu->photo_help=1;
 int dirty=1,update=1,save=0,refresh=1,run=1,drag=0;
 Uint32 last=SDL_GetTicks();
 for(;;){
   if(dirty){
     if(refresh||save){
       int ok=studioRequest(finder.view+finder.slot,update,save);
       finder.status=!ok?-1:save;
     }
     menu->photo_frame=studio.result;
     menu->photo_ready=studio.ready;
     menu->photo_guide=!finder.hide;
     if(menu->photo_guide)pause_panel(menu);
     pause_draw(menu);dirty=refresh=save=update=0;
   }
   if(pair)split_wait_peer();
   SDL_Event e;int code=0,delta=0,step=0,click=0;
   float x=0,z=0,y=0,dx=0,dy=0;
   if(*script){
     int k=**script;if(!k)break;(*script)++;
     if(k=='!'){dirty=1;continue;}
     if(k=='~'){SDL_Delay(200);continue;}
     if(k=='m'){x=1;dx=.5f;}
     code=k=='D'?SDLK_DOWN:k=='U'?SDLK_UP:k=='R'?SDLK_RIGHT:k=='L'?SDLK_LEFT:k=='Q'?SDLK_ESCAPE:
          k=='E'?SDLK_RETURN:k=='X'?SDLK_F12:k=='T'?SDLK_TAB:k;
   }else if(SDL_WaitEventTimeout(&e,12)){
     if(e.type==SDL_QUIT||(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_CLOSE)){run=0;break;}
     if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_CONTROLLERDEVICEREMOVED){pad_event(&e);if(lostPads())break;}
     if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_EXPOSED)dirty=1;
     if(e.type==SDL_KEYDOWN&&(!e.key.repeat||(e.key.keysym.sym>=SDLK_RIGHT&&e.key.keysym.sym<=SDLK_UP)))code=e.key.keysym.sym;
     if(e.type==SDL_CONTROLLERBUTTONDOWN){
       int b=e.cbutton.button;
       code=b==SDL_CONTROLLER_BUTTON_A?SDLK_RETURN:b==SDL_CONTROLLER_BUTTON_B?SDLK_ESCAPE:
            b==SDL_CONTROLLER_BUTTON_X?SDLK_F12:b==SDL_CONTROLLER_BUTTON_Y?SDLK_g:
            b==SDL_CONTROLLER_BUTTON_DPAD_UP?SDLK_UP:b==SDL_CONTROLLER_BUTTON_DPAD_DOWN?SDLK_DOWN:
            b==SDL_CONTROLLER_BUTTON_DPAD_LEFT?SDLK_LEFT:b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT?SDLK_RIGHT:
            b==SDL_CONTROLLER_BUTTON_BACK?SDLK_TAB:b==SDL_CONTROLLER_BUTTON_RIGHTSTICK?SDLK_h:0;
     }
     if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT)drag=1;
     if(e.type==SDL_MOUSEBUTTONUP)drag=0;
     if(e.type==SDL_MOUSEMOTION&&drag){dx=e.motion.xrel*.003f;dy=e.motion.yrel*.003f;}
     if(e.type==SDL_MOUSEWHEEL){finder.index=ZOOM6;delta=e.wheel.y>0?1:-1;}
   }
   if(code==SDLK_ESCAPE)break;
   if(code==SDLK_UP||code==SDLK_DOWN)step=code==SDLK_DOWN?1:-1;
   if(code==SDLK_RIGHT||code==SDLK_LEFT)delta=code==SDLK_RIGHT?1:-1;
   if(code==SDLK_g){finder.hide^=1;dirty=1;}
   if(code==SDLK_F12){save=dirty=1;finder.hide=0;}
   if(code==SDLK_RETURN||code==SDLK_KP_ENTER||code==SDLK_SPACE)click=1;
   if(step||delta||click){finder.hide=0;dirty=1;finder.status=0;}
   int count=pair?8:7;
   finder.index=(finder.index+step+count)%count;
   if(pair&&(code==SDLK_TAB||(finder.index==VIEW6&&(click||delta)))){
     finder.slot^=1;dirty=refresh=update=1;finder.hide=0;
   }
   Viewfinder *p=finder.view+finder.slot;
   if((click||delta)&&finder.index<HUD6){
     if(!delta)delta=1;
     if(finder.index==ZOOM6){p->zoom=lensClamp(p->zoom+.1f*delta,.5f,4);update=1;}
     if(finder.index==EV6)p->ev=lensClamp(p->ev+.2f*delta,-3,3);
     if(finder.index==FOCUS6)p->focus=lensClamp(p->focus+delta*(p->focus>15?2:.5f),.5f,150);
     if(finder.index==BLUR6)p->blur=lensClamp(p->blur+delta,0,10);
     refresh=1;
   }
   if(code==SDLK_h||(finder.index==HUD6&&(delta||click))){p->hud^=1;dirty=refresh=update=1;}
   if(code==SDLK_r||(click&&finder.index==RESET6)){*p=standardView();dirty=refresh=update=1;}
   if(click&&finder.index==SAVE6)save=1;
   Uint32 now=SDL_GetTicks();float dt=lensClamp((now-last)*.001f,0,.065f);last=now;
   if(!*script){
     const Uint8 *keys=SDL_GetKeyboardState(NULL);
     x=keys[SDL_SCANCODE_D]-keys[SDL_SCANCODE_A];z=keys[SDL_SCANCODE_W]-keys[SDL_SCANCODE_S];y=keys[SDL_SCANCODE_E]-keys[SDL_SCANCODE_Q];
     SDL_GameController *pad=g_pad[split_id==2];
     if(pad){
       x+=lensAxis(pad,0);z-=lensAxis(pad,1);
       dx+=lensAxis(pad,2)*dt*1.35f;dy+=lensAxis(pad,3)*dt*1.35f;
       y+=SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)-SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
     }
     float rate=dt*(keys[SDL_SCANCODE_LSHIFT]?14.f:4.f);
     x*=rate;z*=rate;y*=rate;
   }
   if(x||y||z||dx||dy){
     p->yaw-=dx;p->pitch=lensClamp(p->pitch-dy,-1.45f,1.45f);
     float a=liveLens.angle[1]+p->yaw,b=liveLens.angle[0]+p->pitch;
     float f=z*cosf(b);
     p->offset[0]+=x*cosf(a)-f*sinf(a);p->offset[1]+=y+z*sinf(b);
     p->offset[2]+=-x*sinf(a)-f*cosf(a);
     dirty=refresh=update=1;
   }
 }
 menu->photo=menu->photo_ready=menu->photo_frame=menu->photo_help=menu->photo_guide=0;
 studioRelease();coast.taa=0;
 SDL_FlushEvent(SDL_MOUSEMOTION);
 return run;
}
