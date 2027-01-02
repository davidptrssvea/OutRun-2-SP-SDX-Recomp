/* Pit stop's live seat adjustment for the headset. The race stays frozen, but
   its last picture is drawn again from the seat being moved, and from wherever
   the head is, until the player is done. */
static int seatPainted=-1;
static int seatCard(int view,const float *at){
 enum {scale=2,W=700*scale,H=214*scale};
 static const wchar_t *const names[]={L"Exterior",L"Interior",L"Dash",L"Front of car"};
 BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 bi.bmiHeader.biWidth=W;bi.bmiHeader.biHeight=-H;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
 void *pixels=NULL;HDC dc=CreateCompatibleDC(NULL);if(!dc)return 0;
 HBITMAP image=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,NULL,0);
 HGDIOBJ original=image?SelectObject(dc,image):NULL,oldFont=GetCurrentObject(dc,OBJ_FONT);
 SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,1,1,NULL);SetViewportExtEx(dc,scale,scale,NULL);SetBkMode(dc,TRANSPARENT);
 HFONT big=CreateFontW(-36,0,0,0,FW_HEAVY,TRUE,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
 HFONT small=CreateFontW(-21,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
 int ok=original&&pixels&&big&&small;
 if(ok){
  COLORREF white=RGB(252,251,255),ice=RGB(128,235,248),gold=RGB(255,209,71);wchar_t line[96];
  pause_fill(dc,0,0,700,214,RGB(13,16,45));pause_fill(dc,0,0,700,4,RGB(253,56,112));
  swprintf(line,96,L"VR view    /    %ls",names[view]);
  pause_text(dc,big,24,12,line,white);
  int x=(int)lrintf(at[0]*100),y=(int)lrintf(at[1]*100),z=(int)lrintf(at[2]*100);
  swprintf(line,96,L"Side %+d cm      Height %+d cm      Back %+d cm",x,y,z);
  pause_text(dc,small,26,64,line,gold);
  pause_text(dc,small,26,98,L"Left stick / D-pad     move          Triggers     up and down",ice);
  pause_text(dc,small,26,126,L"X   next view          Y   reset          RB   recentre",ice);
  pause_text(dc,small,26,170,L"A   save and race                 B   undo and race",white);
  GdiFlush();
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGB8,W,H,0,GL_BGRA,GL_UNSIGNED_BYTE,pixels);
 }
 SelectObject(dc,oldFont);if(original)SelectObject(dc,original);
 if(big)DeleteObject(big);if(small)DeleteObject(small);if(image)DeleteObject(image);DeleteDC(dc);
 return ok;
}
static void seatOverlay(int winW,int winH){
 static GLuint tex;
 GLint fb,program,unpack;int view;float at[3];
 stereo_seat_get(&view,at);
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);glPushAttrib(GL_ALL_ATTRIB_BITS);glUseProgram(0);
 glDrawBuffer(GL_BACK);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);
 glDisable(GL_ALPHA_TEST);glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_FRAMEBUFFER_SRGB);
 glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
 glColorMask(1,1,1,1);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 for(int i=7;i>=0;i--){glActiveTexture(GL_TEXTURE0+i);glDisable(GL_TEXTURE_2D);glDisable(GL_TEXTURE_CUBE_MAP);}
 glEnable(GL_TEXTURE_2D);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
 if(!tex){glGenTextures(1,&tex);pause_texture_setup(tex);}
 glBindTexture(GL_TEXTURE_2D,tex);
 int key=view;for(int i=0;i<3;i++)key=key*1201+(int)lrintf(at[i]*100)+600;
 if(key!=seatPainted){
  glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
  glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
  if(seatCard(view,at))seatPainted=key;
  glPopClientAttrib();glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
 }
 unsigned to;int port[4];float eye[16];
 for(int pass=0;stereo_overlay(pass,winW,winH,&to,port,eye);pass++){
  int w=to?or2_w:winW,h=to?or2_h:winH;
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER,to);glDrawBuffer(to?GL_COLOR_ATTACHMENT0:GL_BACK);
  glViewport(port[0],port[1],port[2],port[3]);
  glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
  glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadMatrixf(eye);glOrtho(0,w,h,0,-1,1);
  glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
  float width=1.02f*h,height=width*214/700;
  glColor4f(1,1,1,.92f);pause_quad((w-width)*.5f,.03f*h,width,height,0);
  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_TEXTURE);glPopMatrix();
 }
 glPopAttrib();glUseProgram(program);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);
}
/* With the game's own GL state in place, as at the end of its frame. */
static int seatMode(int w,int h){
 int done=0,keep=0,action=RESUME;Uint32 last=SDL_GetTicks(),ending=0;GLint mode;
 glGetIntegerv(GL_MATRIX_MODE,&mode);
 stereo_seat_begin();seatPainted=-1;host_guest_clock_pause(1);
 fprintf(stderr,"[seat] adjusting at frame %u\n",g_frame);
 while(!done||SDL_GetTicks()-ending<1500){
  SDL_Event e;int view=0,reset=0,centre=0,finish=0;float nudge[3]={0},held[3]={0};
  while(SDL_PollEvent(&e)){
   if(e.type==SDL_QUIT||(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_CLOSE)){finish=2;action=MAIN_MENU;}
   if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_CONTROLLERDEVICEREMOVED)pad_event(&e);
   if(e.type==SDL_CONTROLLERBUTTONDOWN){
    int k=e.cbutton.button;
    if(k==SDL_CONTROLLER_BUTTON_A||k==SDL_CONTROLLER_BUTTON_START)finish=1;
    if(k==SDL_CONTROLLER_BUTTON_B)finish=2;
    view+=k==SDL_CONTROLLER_BUTTON_X;reset|=k==SDL_CONTROLLER_BUTTON_Y;centre|=k==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
   }
   if(e.type==SDL_KEYDOWN&&!e.key.repeat){
    SDL_Keycode k=e.key.keysym.sym;
    if(k==SDLK_RETURN||k==SDLK_KP_ENTER)finish=1;
    if(k==SDLK_ESCAPE)finish=2;
    view+=k==SDLK_v;reset|=k==SDLK_r;centre|=k==SDLK_c;
   }
  }
  const Uint8 *key=SDL_GetKeyboardState(NULL);
  held[0]=key[SDL_SCANCODE_RIGHT]-key[SDL_SCANCODE_LEFT];held[2]=key[SDL_SCANCODE_DOWN]-key[SDL_SCANCODE_UP];held[1]=key[SDL_SCANCODE_PAGEUP]-key[SDL_SCANCODE_PAGEDOWN];
  int down=0;
  for(int i=0;i<2;i++){
   SDL_GameController *p=g_pad[i];if(!p)continue;
#define B(b) SDL_GameControllerGetButton(p,SDL_CONTROLLER_BUTTON_##b)
#define A(a) (SDL_GameControllerGetAxis(p,SDL_CONTROLLER_AXIS_##a)/32767.f)
   held[0]+=B(DPAD_RIGHT)-B(DPAD_LEFT);held[2]+=B(DPAD_DOWN)-B(DPAD_UP);
   float x=A(LEFTX),y=A(LEFTY);if(fabsf(x)>.25f)held[0]+=x;if(fabsf(y)>.25f)held[2]+=y;
   float u=A(TRIGGERRIGHT),d=A(TRIGGERLEFT);if(u>.1f)held[1]+=u;if(d>.1f)held[1]-=d;
   down|=B(A)|B(B)|B(START);
#undef A
#undef B
  }
  down|=key[SDL_SCANCODE_RETURN]|key[SDL_SCANCODE_ESCAPE];
  Uint32 now=SDL_GetTicks();float dt=fminf(.05f,(now-last)/1000.f);last=now;
  if(finish&&!done){done=1;keep=finish==1;ending=now;}
  if(!done){
   for(int i=0;i<view;i++)stereo_seat_view(1);
   if(reset)stereo_seat_reset();
   for(int i=0;i<3;i++)nudge[i]=fminf(1,fmaxf(-1,held[i]))*.22f*dt;
   stereo_seat_move(nudge);
  }else if(!down)break;                    /* the button is not for the race */
  if(stereo_seat_show(centre)){
   stereo_show_one(w,h);seatOverlay(w,h);stereo_publish();
  }
  GLint fb;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fb);
  glBindFramebuffer(GL_FRAMEBUFFER,0);SDL_GL_SwapWindow(g_win.win);glBindFramebuffer(GL_FRAMEBUFFER,fb);
  Uint32 spent=SDL_GetTicks()-now;if(spent<12)SDL_Delay(12-spent);
 }
 stereo_seat_end(keep);host_guest_clock_pause(0);
 glMatrixMode(mode);
 for(int i=0;i<2;i++)track_poll(i,1);
 g_held=g_pad_held=g_cab_latch=0;g_buttons=0;g_in_tail=g_in_head;
 fprintf(stderr,"[seat] %s\n",keep?"kept":"put back");
 return action;
}
