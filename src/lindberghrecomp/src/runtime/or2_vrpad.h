/* The headset's controllers in the game. Included by host_sdl.c.
 *
 * Held like a wheel they steer, when that is switched on. For the rest a
 * streaming app may already turn them into a pad, and then every press would
 * count twice: a press the pad shows as well says so. When no pad follows
 * them they are the pad, with OutRun 2006's buttons (or2_vrguide.h has them as
 * a picture): left stick, triggers, grips for gears, A and Y view, Y held the
 * seat, X coin, B start, and in a race Pit stop, as is the menu button.
 * The right stick to the side changes the track either way. */
static LgVrPad vrPad;
static int vrLive,vrUsed,vrPads,vrMirror=-1;     /* the pad repeats them: 1 yes, 0 no, -1 not seen yet */
static float vrSteer;
static volatile LONG vrOwn;                      /* they are the pad: read by the headset's thread */

static int vrPadShows(int bit){
 static const int button[]={SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y};
 for(int i=0;i<2;i++)if(g_pad[i]){
  if(bit<4&&SDL_GameControllerGetButton(g_pad[i],button[bit]))return 1;
  if(bit>=4&&SDL_GameControllerGetAxis(g_pad[i],bit==4?SDL_CONTROLLER_AXIS_TRIGGERRIGHT:SDL_CONTROLLER_AXIS_TRIGGERLEFT)>9000)return 1;
 }
 return 0;
}
/* The line from the left hand to the right one, seen from the driver, and
   followed past the vertical. Degrees, to the right. */
static float vrWheelAngle(const LgVrPad *p){
 static float at;static unsigned lost;
 float x=p->hand[1][0]-p->hand[0][0],y=p->hand[1][1]-p->hand[0][1],z=p->hand[1][2]-p->hand[0][2];
 float across=x*p->right[0]+z*p->right[1];
 if(!p->hands||sqrtf(across*across+y*y)<.07f){   /* out of sight, or one behind the other: hold, then let go */
  if(++lost>20)at*=.9f;
  return at;
 }
 float a=atan2f(-y,across)*57.29578f;
 if(lost>60)at=0;
 lost=0;
 while(a-at>180)a-=360;
 while(a-at< -180)a+=360;
 a=fminf(300,fmaxf(-300,a));
 return at+=(a-at)*.6f;                          /* takes the tremble out, a frame behind */
}
static void vrpad_poll(void){
 static unsigned was;static int wait[6],missed,click;
 vrLive=stereo_vr_pad(&vrPad);
 vrPads=g_pad[0]||g_pad[1];
 unsigned now=vrPad.buttons&15;
 if(vrPad.gas>.6f)now|=16;
 if(vrPad.brake>.6f)now|=32;
 if(now||vrPad.buttons)vrUsed=1;
 for(int i=0;i<6;i++){
  if(now&~was&(1u<<i))wait[i]=vrPads?10:0;
  if(!wait[i])continue;
  if(vrPadShows(i)){vrMirror=1;missed=wait[i]=0;}
  else if(!--wait[i]&&(vrMirror!=1||++missed>=3)){
   if(vrMirror)fprintf(stderr,"[vr] the controllers are the pad\n");
   vrMirror=missed=0;
  }
 }
 was=now;
 InterlockedExchange(&vrOwn,vrLive&&(!vrPads||vrMirror==0));
 int down=vrLive&&(vrPad.buttons&32);            /* left stick pressed in: the wheel on and off */
 if(down&&!click&&!g_pause_requested){
  stereo_wheel_set(!stereo_wheel());
  fprintf(stderr,"[vr] steering: %s\n",stereo_wheel()?"the controllers held as a wheel":"stick");
 }
 click=down;
 vrSteer=0;
 if(vrLive&&stereo_wheel()){
  float d=vrWheelAngle(&vrPad),a=fabsf(d)-1.5f;
  a=a<0?0:a/(stereo_wheel_lock()-1.5f)*(current.sensitivity*.01f);
  vrSteer=(d<0?-1:1)*fminf(1,a);
 }else if(vrOwn){
  float x=vrPad.stick[0][0],dz=current.dead*.01f,a=fabsf(x)<=dz?0:(fabsf(x)-dz)/(1-dz);
  vrSteer=(x<0?-1:1)*fminf(1,a);
  if(current.sensitivity!=100)vrSteer=(x<0?-1:1)*powf(fabsf(vrSteer),100.f/current.sensitivity);
 }
}
/* Y: let go again it is the next view; held it gives the right stick to the
   seat, and with the right grip that goes ahead and back. */
static int vrSeatHeld,vrViewNext;
static void vrpad_view(void){
 static int moved,centre;const int mine=vrLive&&vrOwn&&inRace()&&!g_pause_requested,y=mine&&(vrPad.buttons&8),c=vrLive&&(vrPad.buttons&64);
 if(c&&!centre&&!g_pause_requested){stereo_vr_centre();fprintf(stderr,"[vr] recentred by the right stick\n");}
 centre=c;
 if(vrViewNext>0)vrViewNext--;
 if(y&&!vrSeatHeld){vrSeatHeld=1;moved=0;}
 if(!vrSeatHeld)return;
 if(y&&stereo_vr_world()){
  const float sx=vrPad.stick[1][0],sy=vrPad.stick[1][1],ax=fabsf(sx),ay=fabsf(sy),most=fmaxf(ax,ay);
  if(most>.3f){
   int view;float at[3],d[3]={0,0,0};stereo_seat_get(&view,at);
   const float by=copysignf((most-.3f)/.7f,ax>ay?sx:sy)*(view?.2f:.8f)/60;      /* metres a second */
   if(vrPad.grip[1]>.5f){if(ay>=ax)d[2]=-by;}else if(ax>ay)d[0]=by;else d[1]=by;
   stereo_seat_move(d);moved=1;
  }
 }
 if(!y){vrSeatHeld=0;if(moved)stereo_seat_keep();else if(mine)vrViewNext=3;}
}
static int vrDrives(void){return vrLive&&(vrOwn||stereo_wheel());}
/* cabinet bits; the coin apart */
static unsigned vrpad_bits(int *coin){
 unsigned b=0;*coin=0;
 if(!vrDrives())return 0;
 if(!vrSeatHeld&&vrPad.stick[1][1]>.6f)b|=CAB_P1_UP;
 if(!vrSeatHeld&&vrPad.stick[1][1]< -.6f)b|=CAB_P1_DOWN;
 if(!vrOwn)return b;
 if(!vrSeatHeld&&vrPad.grip[1]>.6f)b|=CAB_P1_UP;
 if(vrPad.grip[0]>.6f)b|=CAB_P1_DOWN;
 if((vrPad.buttons&1)||vrViewNext)b|=CAB_P1_TRIGGER;
 if((vrPad.buttons&2)&&!inRace())b|=CAB_P1_START;
 *coin=(vrPad.buttons&4)!=0;
 return b;
}
/* Input test and Calibration: what they hold now, with the settings on trial,
   into the meters and the switches in that page's order. */
static unsigned vrpad_show(const ORSettings *trial,int *meters){
 const int dead=current.dead,feel=current.sensitivity;unsigned held=0;int coin;
 current.dead=trial->dead;current.sensitivity=trial->sensitivity;vrpad_poll();
 current.dead=dead;current.sensitivity=feel;
 if(!vrDrives())return 0;
 if(!meters[0])meters[0]=(int)(32767*vrSteer);
 meters[1]=max(meters[1],(int)(32767*vrPad.gas));meters[2]=max(meters[2],(int)(32767*vrPad.brake));
 unsigned b=vrpad_bits(&coin);const float *s=vrPad.stick[1];
 if(coin)held|=1;
 if(b&CAB_P1_START)held|=2;
 if(b&CAB_P1_TRIGGER)held|=4;
 if(vrOwn&&(vrPad.buttons&(8|16)))held|=8;
 if(b&CAB_P1_UP)held|=16;
 if(b&CAB_P1_DOWN)held|=32;
 if(fabsf(s[0])>.7f&&fabsf(s[1])<.6f)held|=s[0]<0?64:128;
 return held;
}
/* From the headset's thread: what a pad would have sent the menus. */
void host_vr_pressed(unsigned buttons,int way){
 static const int button[]={SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_START};
 static const int dpad[]={0,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT};
 if(!vrOwn)return;
 if(!g_pause_requested&&inRace()){              /* B is Pit stop there, and Y the view */
  if(buttons&2)buttons|=16;
  buttons&=~10u;
 }
 SDL_Event e;
 for(int i=0;i<6;i++){
  int k=i<5?(buttons>>i&1?button[i]:-1):way?dpad[way]:-1;
  if(k<0)continue;
  memset(&e,0,sizeof e);e.type=SDL_CONTROLLERBUTTONDOWN;e.cbutton.button=(Uint8)k;e.cbutton.state=SDL_PRESSED;e.cbutton.which=-1;
  SDL_PushEvent(&e);
 }
}
/* Drift, walls and other cars, gear changes, and kerbs and rough ground under
   each side in its own hand; by the strengths of Drivers & feedback. */
static void vrpad_feel(void){
 static float recent[6],hit,shift,noise[2];
 static unsigned cursor,seed=0x9e3779b9u;
 static int racing,oldGear,oldCrash,touching;
 float out[2]={0,0},speed=rdss(GVA(0x0827a150)),master=current.vibration*.1f;
 if(!stereo_rumble()||!vrLive||!(vrUsed||stereo_wheel())||g_pause_requested||!inRace()||!(speed>=0&&speed<600)){racing=0;stereo_vr_shake(0,0);return;}
 unsigned car=GVA(0x08279da0);const int *h=current.haptic;
 int gear=rd32(car+0x3c0),crash=rd8(car+0x43b),wall=rd32(car+0x460)!=0,drift=(signed char)rd8(car+0xde6)>0;
 float slide=fabsf((int16_t)rd16(car+0x172)*(360.f/65536));
 unsigned ground[2]={rd32(car+0x404),rd32(car+0x408)};
 if(!racing){racing=1;oldGear=gear;oldCrash=crash;touching=wall;hit=shift=0;for(int i=0;i<6;i++)recent[i]=speed;}
 float drop=recent[cursor]-speed;recent[cursor]=speed;cursor=(cursor+1)%6;
 float pace=fminf(speed/160,1),roll=fminf(speed/80,1);
 shift=gear!=oldGear&&gear>0&&gear<=6&&speed>5?.55f:shift*.72f;oldGear=gear;
 float now=fminf(1,(drop-(vrPad.brake>.1f||pedal(g_pad[0],1)>3000?13:6))/17);
 if(wall&&!touching&&speed>8)now=fmaxf(now,.65f);
 if(crash>oldCrash+5)now=fmaxf(now,.6f+.4f*pace);
 touching=wall;oldCrash=crash;
 hit=fmaxf(hit*.86f,now);
 float sliding=speed>25?fminf(1,fmaxf(0,(slide-4)/26)):0;
 if(drift)sliding=fmaxf(sliding,.35f);
 for(int i=0;i<2;i++){
  seed=seed*1664525u+1013904223u;
  noise[i]+=((float)(seed>>8)/(1u<<24)-noise[i])*.6f;
  float rough=0,v=sliding*(.18f+.30f*sliding+.30f*noise[i])*(.5f+.5f*pace)*h[1]/6.f;
  if(ground[i]&0x8014)rough=roll*(g_frame&2?.55f:.15f);
  else if(ground[i]&0x2000008)rough=roll*(.15f+.45f*noise[i]);
  else if(ground[i]&0xc00)rough=roll*.16f;
  v=fmaxf(v,fmaxf(rough*h[3]/5.f,fmaxf(hit*h[2]/9.f,shift*h[0]/7.f)));
  out[i]=fminf(1,v*master);
 }
 stereo_vr_shake(out[0],out[1]);
}
