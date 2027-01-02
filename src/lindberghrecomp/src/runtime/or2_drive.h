/* SDX 1.003, first EVWORK_CAR. Gear and drift use the same fields as
   DispGearPosition and HamIsDrift. Surface codes and wall contact come
   from the two tyre inputs and contact input of MakePlcarParam. */
static int testResult, rumbling=-1,triggerSlot=-1;
static int driver_id(void){return rd32(GVA(0x08670fe0))==1;}
static int pad_slot(int seat){
 if(split_id)return split_id-1;
 if(!g_pad[0])return 1;
 return !current.shared && g_pad[1] && seat;
}
#include "or2_wheel.h"
static void stop_rumble(void){
 if(rumbling>=0&&g_pad[rumbling])SDL_GameControllerRumble(g_pad[rumbling],0,0,0);
 if(triggerSlot>=0&&g_pad[triggerSlot])SDL_GameControllerRumbleTriggers(g_pad[triggerSlot],0,0,0);
 rumbling=triggerSlot=-1;
}
static void stop_motors(void){stop_rumble();wheelStop();}
static Uint16 strength(float v){return (Uint16)(65535*fminf(1,fmaxf(0,v)));}
static int pulse(int slot,float low,float high,Uint32 duration){
 SDL_GameController *p=g_pad[slot];
 /* SDL's DirectInput rumble resets the device and would drop a wheel's effects. */
 if(!p||wtPad(p)||wheelReady(slot)||!SDL_GameControllerHasRumble(p))return 0;
 int ok=!SDL_GameControllerRumble(p,strength(low),strength(high),duration);
 if(ok)rumbling=slot;
 return ok;
}
static int impulse(int slot,float left,float right,Uint32 duration){
 SDL_GameController *p=g_pad[slot];
 if(!p||wtPad(p)||!SDL_GameControllerHasRumbleTriggers(p))return 0;
 int ok=!SDL_GameControllerRumbleTriggers(p,strength(left),strength(right),duration);
 if(ok)triggerSlot=slot;
 return ok;
}
static void drive_effects(void){
 static float recent[6],hit,shift;
 static unsigned cursor;
 static Uint32 next;
 static int prior=-1,oldGear=-1,contact;
 int seat=driver_id(),slot=pad_slot(seat);
 float speed=rdss(GVA(0x0827a150));
 if(!inRace()||!(speed>=0&&speed<600)||retry_loading()){
  prior=-1;stop_rumble();return;
 }
 unsigned car=GVA(0x8279da0);
 int gear=rd32(car+0x3c0),drift=(signed char)rd8(car+0xde6)>0;
 unsigned left=rd32(car+0x404),right=rd32(car+0x408);
 int wall=rd32(car+0x460)!=0;
 if(prior!=seat||(rumbling>=0&&rumbling!=slot)||(triggerSlot>=0&&triggerSlot!=slot)){
  stop_rumble();for(int i=0;i<6;i++)recent[i]=speed;
  hit=shift=0;prior=seat;oldGear=gear;contact=wall;next=0;
 }
 float drop=recent[cursor]-speed;recent[cursor]=speed;cursor=(cursor+1)%6;
 int changed=gear!=oldGear&&gear>=0&&gear<=6&&speed>5;
 shift=changed?1:shift*.70f;oldGear=gear;
 hit=fmaxf(hit*.83f,wall&&!contact&&speed>8?.65f:fminf(1,(drop-6.f)/17.f));contact=wall;
 float v=fminf(speed/235.f,1);
 float turn=fminf(1,fabsf((int32_t)rd32(GVA(0x08670f64+seat*64))/127.f));
 float force=current.force*.1f*v*turn,master=current.vibration*.1f;
 int *h=current.haptic;
 float change=shift*h[0]*.1f,slide=drift*v*h[1]*.1f,impact=hit*h[2]*.1f;
 float texture=v*h[3]*.1f*(left!=right?1.9f:(left||right)?1.35f:1);
 float grain=.14f+.065f*sinf(g_frame*.39f)+.035f*sinf(g_frame*1.17f);
 float low=.79f*force+master*(.19f*texture+.78f*impact+.28f*slide+.49f*change);
 float high=.23f*force+master*(grain*texture+impact+.46f*slide+.65f*change);
 float brake=pedal(g_pad[slot],1)/32767.f,gas=pedal(g_pad[slot],0)/32767.f;
 float lt=h[4]*.1f*(.36f*brake*v+.5f*impact+.24f*slide);
 float rt=h[4]*.1f*(.15f*gas*texture+.74f*change+.38f*slide+.38f*impact);
 if(getenv("OR2_PROBE")&&(g_frame%180==0||changed||drop>6))
  fprintf(stderr,"[drive] f%u pad%d gear%d shift%d drift%d surface%u/%u hit%.2f motors %.2f %.2f triggers %.2f %.2f\n",g_frame,slot+1,gear,changed,drift,left,right,hit,low,high,lt,rt);
 if(!g_pad[slot]||(!split_id&&!(SDL_GetWindowFlags(g_win.win)&SDL_WINDOW_INPUT_FOCUS))||
    low+high+lt+rt<.012f){stop_rumble();return;}
 Uint32 now=SDL_GetTicks();
 if(changed||!next||SDL_TICKS_PASSED(now,next)){
  if(low+high>0||rumbling>=0)pulse(slot,low,high,95);
  if(lt+rt>0||triggerSlot>=0)impulse(slot,lt,rt,95);
  next=now+32;
 }
}
