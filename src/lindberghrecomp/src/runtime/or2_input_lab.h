/* Single Player operator pages. Read the active station without running
   pad_poll, cabinet_action, the gearbox sequencer or a force test. */
static ORSettings labSetup;
static WTProfile labProfile;
static int labWheel,labSlot,labKeys;
static Uint32 labTime;
static SDL_GameController *labPad(void){return g_pad[pad_slot(driver_id())];}
static void labEnter(int calibrate){
 page=calibrate?INPUT_CAL:INPUT_TEST;row=0;
 labSetup=current;labProfile=wt;labWheel=wtPad(labPad());labSlot=-1;
 labTime=SDL_GetTicks();labKeys=0;
 if(labWheel&&calibrate){
  WTBank bank;
  if(wtReadBank(wtGuid,&bank))labSlot=bank.selected;
 }
}
static const wchar_t *labLabel(int i,wchar_t *v){
 static const wchar_t *wheel[]={L"Steering range",L"Steering dead zone",L"Pedal dead zone",L"Undo changes",L"Save wheel calibration"};
 static const wchar_t *pad[]={L"Steering stick",L"Stick dead zone",L"Steering sensitivity",L"Keyboard ramp",L"Undo changes",L"Save calibration"};
 if(labWheel){
  if(i<3)swprintf(v,64,L"%d%%",i==0?labProfile.range:i==1?labProfile.steerDead:labProfile.pedalDead);
  return wheel[i];
 }
 if(i==0)wcscpy(v,labSetup.stick?L"Right":L"Left");
 if(i==1||i==2)swprintf(v,64,L"%d%%",i==1?labSetup.dead:labSetup.sensitivity);
 if(i==3){
  if(labSetup.ramp)swprintf(v,64,L"%d frames",labSetup.ramp);
  else wcscpy(v,L"Instant");
 }
 return pad[i];
}
static int labSave(void){
 if(labWheel){
  /* Update only the selected wheel slot. Keep force limits, bindings,
     axis endpoints and separate USB assignments exactly as saved. */
  WTBank b;
  if(!wtPad(labPad())||!wtReadBank(wtGuid,&b)||b.selected!=labSlot)return 0;
  WTProfile *p=&b.slot[labSlot];
  if(p->steer!=wt.steer||p->gas!=wt.gas||p->brake!=wt.brake||strcmp(p->pedals,wt.pedals)||
     p->range!=wt.range||p->steerDead!=wt.steerDead||p->pedalDead!=wt.pedalDead)return 0;
  p->range=labProfile.range;p->steerDead=labProfile.steerDead;p->pedalDead=labProfile.pedalDead;
  if(!wtSaveAt(wtGuid,p,labSlot))return 0;
  wt.range=p->range;wt.steerDead=p->steerDead;wt.pedalDead=p->pedalDead;
  return 1;
 }
 /* This page may have been opened with unsaved arcade edits. Keep
    them as drafts until Apply settings on the parent page. */
 ORSettings parent=draft;
 draft=current;
 draft.stick=labSetup.stick;draft.dead=labSetup.dead;
 draft.sensitivity=labSetup.sensitivity;draft.ramp=labSetup.ramp;
 int ok=commit_settings();
 draft=parent;
 if(ok){
  draft.stick=current.stick;draft.dead=current.dead;
  draft.sensitivity=current.sensitivity;draft.ramp=current.ramp;
 }
 return ok;
}
static void labControl(int back,int select,int delta){
 int end=labWheel?4:5;
 if(back||(select&&page==INPUT_TEST)){
  row=page==INPUT_TEST?7:8;page=ARCADE;return;
 }
 if(page!=INPUT_CAL||(!select&&!delta))return;
 if(row==end){
  if(select){if(labSave()){page=ARCADE;row=8;}else saveError=1;}
 }else if(row==end-1){
  if(select){labSetup=current;labProfile=wt;}
 }else{
  int d=delta?delta:1;
  if(labWheel){
   if(row==0)labProfile.range=SDL_clamp(labProfile.range+d*5,25,100);
   if(row==1)labProfile.steerDead=SDL_clamp(labProfile.steerDead+d,0,15);
   if(row==2)labProfile.pedalDead=SDL_clamp(labProfile.pedalDead+d,0,15);
  }else{
   if(row==0)labSetup.stick^=1;
   if(row==1)labSetup.dead=SDL_clamp(labSetup.dead+2*d,0,40);
   if(row==2)labSetup.sensitivity=SDL_clamp(labSetup.sensitivity+d*5,50,150);
   if(row==3)labSetup.ramp=SDL_clamp(labSetup.ramp+d,0,20);
  }
 }
}
static void labDraw(HDC dc,HFONT item,HFONT hint){
 COLORREF ice=RGB(128,235,248),gold=RGB(255,209,71),ink=RGB(34,40,79),white=RGB(252,251,255);
 SDL_GameController *p=labPad();
 int wheel=wtPad(p);
 const WTProfile *profile=labWheel?&labProfile:&wt;
 wchar_t title[96];
 swprintf(title,96,L"Driver %d    /    %ls",driver_id()+1,
          wheel?(*wt.pedals?L"Wheel + USB pedals":L"Steering wheel"):p?L"Gamepad + keyboard":L"Keyboard");
 if(!split_id&&vrDrives())swprintf(title,96,L"Driver %d    /    VR controllers%ls",driver_id()+1,stereo_wheel()?L" held as a wheel":L"");
 pause_text(dc,hint,34,98,title,ice);
 Uint32 now=SDL_GetTicks(),ticks=SDL_min(now-labTime,350u)*60/1000;
 if(ticks)labTime=now;
 for(Uint32 k=0;k<ticks;k++)labKeys=keyboardSteering(labKeys,labSetup.ramp);
 int values[3]={labKeys?labKeys:mappedSteering(p,&labSetup,profile),0,0};
 for(int k=0;k<2;k++){
  int v=pedal(p,k);
  /* Only preview a changed dead zone on the calibration page. The
     input test always includes the real pedal release interlock. */
  if(page==INPUT_CAL&&wheel&&labWheel&&profile->pedalDead!=wt.pedalDead){
   SDL_Joystick *js=*wt.pedals?wtPedalUnit:SDL_GameControllerGetJoystick(p);
   int axis=k?wt.brake:wt.gas;
   if(js&&axis<SDL_JoystickNumAxes(js))v=wtPedal(profile,k,SDL_JoystickGetAxis(js,axis));
  }
  values[k+1]=race_key(k+2)?32767:SDL_max(0,v);
 }
 const unsigned vrHeld=split_id?0:vrpad_show(&labSetup,values);
 const wchar_t *axes[]={L"Steering",L"Throttle",L"Brake"};
 const COLORREF colors[]={ice,RGB(90,245,183),RGB(255,98,133)};
 for(int k=0;k<3;k++){
  int y=150+k*42,base=k?198:378,span=k?360:180;
  int width=values[k]*span/32767;
  pause_text(dc,item,40,y,axes[k],white);
  pause_fill(dc,198,y+7,360,14,ink);
  if(width)pause_fill(dc,base+SDL_min(0,width),y+7,abs(width),14,colors[k]);
  if(!k)pause_fill(dc,377,y+2,2,24,white);
  int pct=(int)lrintf(values[k]*100.f/32767.f);
  swprintf(title,96,L"%d%%",pct);pause_text(dc,item,579,y,title,colors[k]);
 }
 if(page==INPUT_CAL){
  pause_text(dc,hint,40,277,labWheel?L"Live preview    /    Use W in the launcher to capture axis endpoints":L"Live preview    /    Stick movement does not change settings",ice);
  return;
 }
 int up=0,down=0;
 if(wheel&&wtLever&&SDL_JoystickGetAttached(wtLever)&&wt.lever[0]){
  up=SDL_JoystickGetButton(wtLever,wt.lever[0]-1);
  down=SDL_JoystickGetButton(wtLever,wt.lever[1]-1);
 }
 const wchar_t *labels[]={L"Coin",L"Start",L"View",L"Pause",L"Gear +",L"Gear -",L"Track -",L"Track +",L"Test",L"Service",L"Left",L"Right"};
 int held[]={race_key(4)||pedal(p,2)>16000,race_key(5)||pedal(p,3)>16000,race_key(8)||pedal(p,5)>16000,
  pedal(p,4)>16000||(p&&inRace()&&SDL_GameControllerGetButton(p,SDL_CONTROLLER_BUTTON_START)),
  up||race_key(6)||pedal(p,6)>16000,down||race_key(7)||pedal(p,7)>16000,pedal(p,8)>16000,pedal(p,9)>16000,
  race_key(OR_TEST),race_key(OR_SERVICE),race_key(0),race_key(1)};
 for(int i=0;i<8;i++)if(vrHeld>>i&1)held[i]=1;
 pause_text(dc,hint,40,277,L"M A P P E D   S W I T C H E S",gold);
 for(int i=0;i<12;i++){
  int x=39+(i%4)*157,y=308+(i/4)*46;
  pause_fill(dc,x,y,150,39,held[i]?gold:ink);
  pause_text(dc,item,x+14,y+5,labels[i],held[i]?RGB(13,16,45):ice);
 }
 const wchar_t *note=L"Live inputs only    /    No credits, shifts or force effects sent";
 if(wheel&&*wt.pedals&&!wtPedalUnit)note=L"USB pedals disconnected";
 else if(wheel&&(wt.gate[0]||wt.lever[0])&&(!wtLever||!SDL_JoystickGetAttached(wtLever)))note=L"USB shifter disconnected";
 else if(wheel&&wt.gate[0]&&wtLever&&SDL_JoystickGetAttached(wtLever)){
  int gear=wtGateRead(wtLever,&wt);
  swprintf(title,96,L"USB shifter    /    %d",gear);
  note=gear>0?title:gear<0?L"USB shifter    /    Check switch mapping":L"USB shifter    /    Neutral";
 }
 pause_text(dc,hint,40,462,note,white);
}
