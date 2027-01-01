/* OutRun 2 SP launch screen. Render in 1280x720 logical coordinates at 3x. */
#include <math.h>
#include "../../../wheel_input.h"
#define SLATE RGB(38,44,87)
#define NAVY RGB(13,16,45)
#define ICE RGB(128,235,248)
#define GOLD RGB(255,209,71)
#define PINK RGB(253,56,112)
#define WHITE RGB(252,251,255)
static void pause_fill(HDC d,int x,int y,int w,int h,COLORREF c){
 RECT r={x,y,x+w,y+h}; SetDCBrushColor(d,c);FillRect(d,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
#include "coast.h"
static void label(HDC d,int x,int y,int sz,int bold,COLORREF c,const wchar_t *s){
 HFONT f=CreateFontW(-sz,0,0,0,bold?900:600,bold,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
 HFONT old=SelectObject(d,f);SetTextColor(d,c);TextOutW(d,x,y,s,wcslen(s));SelectObject(d,old);DeleteObject(f);
}
static COLORREF blend(COLORREF a,COLORREF b,float f){
 return RGB(GetRValue(a)*(1-f)+GetRValue(b)*f,GetGValue(a)*(1-f)+GetGValue(b)*f,GetBValue(a)*(1-f)+GetBValue(b)*f);
}
static void sunset_drive(HDC d){
 for(int i=0;i<388;i++){
   float t=i/388.f;
   pause_fill(d,0,i,1280,1,t<.62f?blend(RGB(73,32,151),RGB(239,63,131),t/.62f):blend(RGB(239,63,131),RGB(255,158,78),(t-.62f)/.38f));
   int k=i-255;
   if(abs(k)<165&&(i<240||(i-240)%22<18-(i-240)/19)){
      int r=sqrtf(165*165-k*k);pause_fill(d,954-r,i,r*2,1,blend(RGB(255,250,166),RGB(255,148,42),(i-90)/330.f));
   }
 }
 for(int y=388;y<720;y++)pause_fill(d,0,y,1280,1,blend(RGB(48,215,224),RGB(27,30,112),(y-388)/332.f));
 for(int i=0;i<80;i++){
   int y=(i*41)%186;
   pause_fill(d,950+(i*83%137)-70-y/3,y+390,8+(i*71)%54+y/3,1+i%3,blend(RGB(255,215,141),RGB(53,130,204),y/186.f));
   pause_fill(d,650+(i*77)%600,391+i*3,40+i%37,1,RGB(84,200,234));
 }
 POINT ridge[]={{610,290},{750,329},{779,350},{831,356},{873,381},{911,389},{566,389}};
 polyInk(d,ridge,7,RGB(107,46,130));
 POINT cliff[]={{1280,304},{1227,324},{1156,338},{1117,367},{1082,374},{1048,391},{1280,397}};
 polyInk(d,cliff,7,RGB(84,36,117));
 POINT shore[]={{1280,357},{1220,367},{1173,390},{1121,392},{1089,405},{1280,411}};
 polyInk(d,shore,6,RGB(40,25,82));
 palm(d,1167,99,3.8f);palm(d,1270,214,2.4f);palm(d,760,291,1.15f);
 POINT ledge[]={{1280,395},{1190,408},{1172,424},{1136,430},{1110,448},{1052,460},{1280,464}};
 polyInk(d,ledge,7,RGB(34,21,74));
 POINT shelf[]={{1280,442},{1251,444},{1190,461},{1142,464},{1124,470},{1280,474}};
 polyInk(d,shelf,6,RGB(21,19,58));
 /* A hairpin bending down from the coastal headland. */
 for(int y=0;y<269;y++){
   float z=y/268.f;
   float x=742+490*z+118*sinf(z*5.2f)-62*sinf(z*3.1f);
   float w=12+z*z*446;
   pause_fill(d,505,393+y,x+w-505,1,RGB(23,18,61));
   pause_fill(d,x-w,393+y,2*w,1,blend(RGB(91,53,124),RGB(28,27,73),z));
   for(int side=-1;side<=1;side+=2){
     pause_fill(d,x+side*w,393+y,1+z*13,1,(int)(24.f/(z+.24f))%2?PINK:WHITE);
     pause_fill(d,x+side*w*.91f,393+y,1+z*5,1,ICE);
     if((int)(7.f/(z+.12f))%2)pause_fill(d,x+side*w*.33f,393+y,1+z*6,1,GOLD);
   }
 }
 POINT left[]={{0,0},{888,0},{448,660},{0,660}};
 polyInk(d,left,4,NAVY);
 for(int i=0;i<3;i++){
   int x=888+i*15;POINT stripe[]={{x,0},{x+10,0},{x-430,660},{x-440,660}};
   polyInk(d,stripe,4,i==0?PINK:i==1?GOLD:WHITE);
 }
 pause_fill(d,0,658,1280,62,RGB(10,13,39));pause_fill(d,0,658,1280,3,ICE);
}
enum { START, SPLIT, PROFILES, EDIT_NAME, STANDINGS };
static int sub,row,vertical,keyboard,pads,bad,custom,focus,bestFive;
/* Release checks belong to the portable host. */
static int updateReady,updateHover,canUpdate;
static void updateLabel(HDC d){
 COLORREF key=updateHover?WHITE:updateReady?GOLD:ICE;
 POINT flag[]={{962,30},{1220,30},{1195,80},{937,80}};
 polyInk(d,flag,4,NAVY);
 POINT tab[]={{955,30},{962,30},{937,80},{930,80}};
 polyInk(d,tab,4,updateReady?PINK:ICE);
 pause_fill(d,974,42,37,26,key);
 label(d,981,44,16,1,NAVY,L"F3");
 label(d,1026,42,20,1,key,updateReady?L"Update ready":L"Updates");
}

static int coffeeHover,coffeeFailed;
static int coffeeHit(int x,int y){
 return sub==START&&x>=587&&x<900&&y>=669&&y<711;
}
static void coffeeLink(void){
 if(probe||sub!=START)return;
 coffeeFailed=SDL_OpenURL("https://ko-fi.com/sveakungen")<0;
 coffeeHover=0;
}
static void coffeeLabel(HDC d){
 COLORREF key=coffeeHover?GOLD:SLATE,ink=coffeeHover?NAVY:WHITE;
 pause_fill(d,597,677,34,26,key);
 label(d,604,679,16,1,ink,L"F2");
 /* Enamel cup, handle and a small pixel heart. */
 pause_fill(d,661,682,9,10,WHITE);
 pause_fill(d,662,685,5,4,RGB(10,13,39));
 pause_fill(d,643,681,20,13,WHITE);
 pause_fill(d,645,694,16,2,WHITE);
 pause_fill(d,642,698,23,2,coffeeHover?GOLD:ICE);
 pause_fill(d,648,684,4,2,PINK);pause_fill(d,654,684,4,2,PINK);
 for(int j=0;j<3;j++)pause_fill(d,648+2*j,686+2*j,10-4*j,2,PINK);
 label(d,679,678,18,0,coffeeHover?GOLD:WHITE,L"Support my work on Ko-fi");
}
static wchar_t entry[LETTERS+1];
static int fresh;
static const wchar_t alphabet[]=L"ABCDEFGHIJKLMNOPQRSTUVWXYZÅÄÖ0123456789 ";
static int rows(void){
 const int count[]={5,5,5,42,2};
 return count[sub];
}
static int ry(int n){return sub==STANDINGS?484+n*74:204+n*76;}
static int rh(void){return 62;}
static int rw(int n){return sub==STANDINGS?623:sub==PROFILES?551:665-(ry(n)-204)*2/3;}
static int hit(int x,int y){
 if(sub==EDIT_NAME){
   if(x>=80&&x<580&&y>=287&&y<511)return (y-287)/56*10+(x-80)/50;
   if(y>=525&&y<588&&x>=80&&x<580)return x<315?40:41;
   return -1;
 }
 for(int i=0;i<rows();i++)if(x>60&&x<rw(i)&&y>=ry(i)&&y<ry(i)+rh())return i;
 return -1;
}
static void fit(HDC d,int x,int y,int sz,int width,COLORREF c,const wchar_t *s){
 SIZE m;
 while(sz>14){
   HFONT f=CreateFontW(-sz,0,0,0,900,1,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
   HFONT old=SelectObject(d,f);GetTextExtentPoint32W(d,s,wcslen(s),&m);
   SelectObject(d,old);DeleteObject(f);if(m.cx<=width)break;
   --sz;y+=sz%2;
 }
 label(d,x,y,sz,1,c,s);
}
static void panel(HDC d,int x,int y,int w,int h,COLORREF c){
 pause_fill(d,x+8,y+8,w,h,RGB(55,20,73));pause_fill(d,x,y,w,h,NAVY);
 pause_fill(d,x,y,w,5,c);
 for(int i=0;i<3;i++){
   int u=x+w-18-15*i;
   POINT stripe[]={{u,y},{u+10,y},{u-3,y+21},{u-13,y+21}};
   polyInk(d,stripe,4,i==0?PINK:i==1?GOLD:ICE);
 }
}
static void badgeCard(HDC d){
 Driver *p=seat(focus);
 wchar_t s[128];int x=641;
 panel(d,x,94,550,509,focus?GOLD:ICE);
 swprintf(s,128,L"0%d    /    PLAYER  %d",garage.pick[focus]+1,focus+1);
 label(d,x+32,121,18,0,ICE,s);
 fit(d,x+28,145,48,475,WHITE,p->name);
 swprintf(s,128,L"%.1f km     /     %u km/h",p->km,p->peak);
 label(d,x+32,218,23,1,GOLD,s);
 swprintf(s,128,L"%u race%ls       %u win%ls       %u cup%ls",p->races,p->races==1?L"":L"s",
   p->wins,p->wins==1?L"":L"s",p->cups,p->cups==1?L"":L"s");
 fit(d,x+32,259,24,490,WHITE,s);
 swprintf(s,128,L"Favourite car     /     %ls",favorite(p));label(d,x+32,302,23,1,WHITE,s);
 pause_fill(d,x+32,359,486,2,SLATE);
 label(d,x+32,381,18,0,ICE,L"A C H I E V E M E N T S");
 const wchar_t *names[]={L"First race",L"300 km/h",L"100 km",L"First win",L"Cup champion",L"10 wins"};
 for(int i=0;i<6;i++){
   int a=x+32+(i%2)*246,b=418+i/2*52,on=badges(p)&(1u<<i);
   pause_fill(d,a,b,232,42,on?GOLD:SLATE);
   label(d,a+14,b+6,21,1,on?NAVY:RGB(166,176,208),names[i]);
   if(on)pause_fill(d,a,b,6,42,PINK);
 }
}
static void editCard(HDC d){
 pause_fill(d,60,184,545,432,NAVY);
 pause_fill(d,80,203,494,63,SLATE);
 label(d,96,212,31,1,fresh?ICE:WHITE,entry);
 for(int i=0;i<42;i++){
   int x=i<40?80+i%10*50:i==40?80:319,y=i<40?287+i/10*56:525;
   wchar_t letter[2]={i<40?alphabet[i]:0,0};
   pause_fill(d,x,y,i<40?45:i==40?227:255,i<40?49:60,row==i?GOLD:SLATE);
   label(d,x+12,y+9,23,1,row==i?NAVY:WHITE,i==39?L"_":i==40?L"Delete":i==41?L"Save name":letter);
 }
}
static void trophy(HDC d,int x,int y){
 for(int s=-1;s<=1;s+=2){
   POINT handle[]={{x+s*36,y+9},{x+s*71,y+9},{x+s*64,y+46},{x+s*22,y+72},{x+s*27,y+57},{x+s*55,y+39},{x+s*58,y+19},{x+s*35,y+19}};
   polyInk(d,handle,8,GOLD);
 }
 POINT bowl[]={{x-48,y},{x+48,y},{x+30,y+64},{x+9,y+77},{x+9,y+89},{x+36,y+98},{x-36,y+98},{x-9,y+89},{x-9,y+77},{x-30,y+64}};
 polyInk(d,bowl,10,GOLD);
 POINT rim[]={{x-37,y+7},{x-23,y+7},{x-14,y+60},{x-24,y+53}};
 polyInk(d,rim,4,WHITE);
 pause_fill(d,x-39,y+99,78,10,PINK);
 label(d,x-10,y+10,36,1,NAVY,L"1");
}
static void results(HDC d){
 int a=cup.winner;
 wchar_t s[128];
 swprintf(s,128,cup.target==1?L"SINGLE RACE":L"VERSUS CUP     /     ROUND  %02d     /     FIRST TO  %d",cup.leg,cup.target);
 label(d,78,65,21,0,ICE,s);
 const wchar_t *headline=a<0?L"No decision":cup.done&&cup.target>1?L"Cup champion":L"Race winner";
 label(d,77,104,62,1,PINK,headline);label(d,74,98,62,1,WHITE,headline);
 fit(d,78,194,61,545,GOLD,a<0?L"Race again":seat(a)->name);
 if(cup.done){
   for(int j=0;j<57;j++){
     int x=810+(j*97)%326,y=55+(j*43)%218;
     if(abs(x-954)<94&&abs(y-162)<78)continue;
     POINT confetti[]={{x,y},{x+5,y+2},{x+1,y+13},{x-4,y+11}};
     polyInk(d,confetti,4,j%3==0?PINK:j%3==1?ICE:WHITE);
   }
   POINT crest[]={{954,76},{1040,100},{1033,202},{954,260},{875,202},{868,100}};
   polyInk(d,crest,6,NAVY);
   trophy(d,954,112);
 }
 for(int i=0;i<2;i++){
   int x=74+i*554,y=292;RaceLane *r=cup.result+i;
   panel(d,x,y,518,158,i==a?GOLD:ICE);
   swprintf(s,128,L"P%d    /    %ls",i+1,r->goal?L"FINISH":L"TIME UP");
   label(d,x+22,y+17,18,0,ICE,s);
   fit(d,x+21,y+40,38,343,i==a?GOLD:WHITE,seat(i)->name);
   swprintf(s,128,L"%ls    /    %.1f km    /    %u km/h",r->car<CARS?models[r->car]:L"—",r->km,r->peak);
   fit(d,x+23,y+105,21,360,WHITE,s);
   swprintf(s,128,L"%d",cup.score[i]);label(d,x+411,y+17,74,1,i==a?GOLD:WHITE,s);
   if(cup.unlocked[i])label(d,x+199,y+18,15,0,GOLD,L"NEW ACHIEVEMENT");
   for(int k=0;k<cup.target;k++)pause_fill(d,x+403+k*29,y+119,23,9,k<cup.score[i]?GOLD:SLATE);
 }
 panel(d,708,491,457,126,ICE);
 if(a<0){
   label(d,733,512,24,1,GOLD,L"No points awarded");
   label(d,733,553,21,0,WHITE,!cup.result[0].goal&&!cup.result[1].goal?L"Both drivers ran out of time.":L"No confirmed winner.");
 }else{
   label(d,733,512,24,1,GOLD,cup.done?L"Rematch resets the score":L"Keep the score");
   label(d,733,553,21,0,WHITE,L"Choose your cars before the next race.");
 }
}
static void draw(HDC d){
 sunset_drive(d);
 wchar_t s[128];
 if(sub==STANDINGS)results(d);
 else{
   label(d,82,33,19,0,ICE,L"S E G A    /    A R C A D E     •     S D X");
   const wchar_t *h=sub==START?L"OutRun 2 SP":sub==SPLIT?L"Split Screen":sub==PROFILES?L"Driver Profiles":L"Driver name";
   label(d,79,63,69,1,PINK,h);label(d,75,57,69,1,WHITE,h);
   if(sub==PROFILES||sub==EDIT_NAME)badgeCard(d);
   if(sub==EDIT_NAME)editCard(d);
   else if(sub==PROFILES){
     swprintf(s,128,L"Editing Player %d     /     Driver %02d",focus+1,garage.pick[focus]+1);
     label(d,82,154,21,1,ICE,s);
   }else{
     swprintf(s,128,sub?L"%ls     vs     %ls":L"Player 1     /     %ls",seat(0)->name,seat(1)->name);
     fit(d,82,151,24,555,ICE,s);
   }
 }
 const wchar_t *mainNames[]={L"Single Player",L"Split Screen",L"Driver Profiles",L"Wheel setup",L"Exit"};
 const wchar_t *vsNames[]={L"Layout",L"Player 2",L"Single Race",L"Versus Cup",L"Back"};
 const wchar_t *profileNames[]={L"Player 1",L"Player 2",L"Rename driver",L"Road Records",L"Back"};
 const wchar_t *endNames[]={cup.done?L"Rematch":cup.winner<0?L"Replay round":L"Next race",L"Start menu"};
 for(int i=0;sub!=EDIT_NAME&&i<rows();i++){
    int y=ry(i),w=rw(i),h=rh(),on=i==row;
    const wchar_t *name=sub==START?mainNames[i]:sub==SPLIT?vsNames[i]:sub==PROFILES?profileNames[i]:endNames[i];
    POINT b[]={{76,y},{w+16,y},{w-21,y+h},{42,y+h}};
    polyInk(d,b,4,on?GOLD:SLATE);
    if(on)for(int j=0;j<3;j++){
      int x=70-11*j;POINT z[]={{x,y},{x-7,y},{x-41,y+h},{x-34,y+h}};
      polyInk(d,z,4,j==0?PINK:j==1?RGB(255,153,43):ICE);
    }
    label(d,96,y+10,sub?30:32,1,on?NAVY:WHITE,name);
    const wchar_t *value=NULL;
    if(sub==SPLIT)value=i==0?(vertical?L"Vertical":L"Horizontal"):i==1?(keyboard?L"Keyboard":wtActive&&wt.seat?L"Wheel":L"Gamepad"):i==3?(bestFive?L"Best of 5":L"Best of 3"):NULL;
    if(sub==PROFILES&&i<2)value=seat(i)->name;
    if(value){
      swprintf(s,128,L"<  %ls  >",value);
      fit(d,sub==PROFILES?251:w-206,y+14,24,sub==PROFILES?260:184,on?NAVY:ICE,s);
    }else if(on)label(d,w-71,y+8,32,1,NAVY,L">");
 }
 if(sub==SPLIT){
    pause_fill(d,828,475,363,143,NAVY);
    for(int i=0;i<2;i++){
      int x=836+(vertical?176*i:0),y=483+(vertical?0:66*i);
      int w=vertical?171:347,h=vertical?127:61;
      pause_fill(d,x,y,w,h,i?GOLD:PINK);
      fit(d,x+14,y+h/2-18,24,w-25,NAVY,seat(i)->name);
    }
 }
 if(sub==PROFILES&&row==3){
    panel(d,641,94,550,509,GOLD);
    label(d,673,130,38,1,GOLD,L"Road Records");
    label(d,675,201,22,0,ICE,L"Single Player    /    Shared history");
    if(history){
      swprintf(s,128,L"%07u",oldScore);label(d,671,265,59,1,WHITE,s);
      swprintf(s,128,L"%u runs     /     %.1f km",oldRuns,oldKm);label(d,675,378,27,1,WHITE,s);
      swprintf(s,128,L"%u km/h",oldPeak);label(d,675,435,28,1,ICE,s);
    }else label(d,675,281,24,1,WHITE,L"No records yet");
 }
 const wchar_t *hint=sub==START?(row==2?L"Choose drivers and view records":row==3?L"W   Wheel setup     /     B at preview binds buttons and paddles":row==4?L"Return to desktop":row?L"Two players   /   One screen":L"Classic arcade modes"):
   sub==SPLIT?(row==3?L"← →   Best of 3 or 5     /     A   Start cup":row==2?L"One race with a rematch option":L"Choose the layout and controls"):
   sub==EDIT_NAME?L"Type a name or choose letters.  _   Space":
   sub==PROFILES?(row==3?L"Shared records are kept separately":L"← →   Select driver     /     A   Rename"):L"";
 if(sub==START&&updateHover)hint=L"Check for new releases on GitHub";
 if(sub==START&&coffeeHover)hint=L"Help cover subscriptions and coding time.";
 if(sub==START&&coffeeFailed)hint=L"Visit ko-fi.com/sveakungen in your browser.";
 if(bad)hint=keyboard?L"Connect a gamepad for Player 1.":L"Connect two pads or choose Keyboard.";
 if(saveFailed||readOnly)hint=readOnly?L"Profile file unreadable. Session only.":L"Save failed. Changes in memory only.";
 if(*hint)label(d,78,sub==STANDINGS?625:610,19,0,bad||readOnly||saveFailed?GOLD:ICE,hint);
 label(d,76,678,19,0,WHITE,sub==EDIT_NAME?L"Enter   Save      A   Select      X   Delete      Esc / B   Cancel":
   sub==STANDINGS?L"↑ ↓   Choose           Enter / A   Select           Esc / B   Start menu":sub?L"← →   Change           Enter / A   Select           Esc / B   Back":L"↑ ↓   Choose           Enter / A   Select           Esc / B   Exit");
 if(wtActive&&wt.gain)swprintf(s,128,L"WHEEL   /   P%d   /   FFB LIMIT %d%%",sub==SPLIT&&!keyboard?wt.seat+1:1,wt.gain);
 else if(wtActive)swprintf(s,128,L"WHEEL   /   P%d   /   GAME FFB OFF",sub==SPLIT&&!keyboard?wt.seat+1:1);
 else swprintf(s,128,L"W    /    WHEEL SETUP");
 label(d,955,678,18,0,ICE,s);
 if(sub==START){coffeeLabel(d);if(canUpdate)updateLabel(d);}
}
static SDL_GameController *device[8];
static void scan(void){
 for(int i=0;i<pads;i++)SDL_GameControllerClose(device[i]);
 pads=0;
 for(int i=0;i<SDL_NumJoysticks()&&pads<8;i++)if(!wtPeripheral(i)&&SDL_IsGameController(i)){
   SDL_GameController *p=SDL_GameControllerOpen(i);if(p)device[pads++]=p;
 }
 wtBoxClose();
 for(int i=0;i<pads;i++)if(wtPad(device[i])){wtBoxRefresh(device[i]);break;}
 if(!custom)keyboard=pads<2;
 bad=0;
}
static void addLetter(wchar_t c){
 if(c<32||c>=0xd800)return;
 if(fresh){entry[0]=0;fresh=0;}
 size_t n=wcslen(entry);
 if(n<LETTERS&&(n||c!=32)){entry[n]=c;entry[n+1]=0;}
}
static int choose(int key){
 bad=0;
 int dir=key=='L'?-1:key=='R'?1:0;
 if(sub==EDIT_NAME){
   if(key=='Q'||key=='S'||(row==41&&key=='E')){
      size_t n=wcslen(entry);
      while(n&&entry[n-1]==32)entry[--n]=0;
      if(key!='Q'){
        if(!n)return -1;
        wcscpy(seat(focus)->name,entry);saveGarage();
      }
      SDL_StopTextInput();sub=PROFILES;row=focus;
   }else if(key=='X'||(row==40&&key=='E')){
     size_t n=wcslen(entry);if(n)entry[n-1]=0;fresh=0;
   }else if(key=='E')addLetter(alphabet[row]);
   else if(dir)row=row>=40?81-row:row/10*10+(row%10+dir+10)%10;
   else if(key=='D')row=row>=40?(row==40?0:5):row>=30?40+(row>=35):row+10;
   else if(key=='U')row=row>=40?(row==40?30:35):row<10?40+(row>=5):row-10;
   return -1;
 }
 if(key=='Q'){
   if(!sub)return 0;
   row=sub==PROFILES?2:1;sub=START;cup.show=0;return -1;
 }
 if(key=='D'||key=='U')row=(row+rows()+(key=='D'?1:-1))%rows();
 if(sub==PROFILES&&row<2)focus=row;
 if(!dir&&key!='E')return -1;
 if(sub==START){
   if(dir)return -1;
   if(row==0){again=0;newCup(0);return 1;}
   if(row==3)return 3;
   if(row==4)return 0;
   sub=row==1?SPLIT:PROFILES;row=focus=0;
 }else if(sub==PROFILES){
   if(row<2&&dir){
     do garage.pick[row]=(garage.pick[row]+dir+DRIVERS)%DRIVERS;while(garage.pick[row]==garage.pick[1-row]);
     saveGarage();
   }else if(key=='E'&&row<3){
     wcscpy(entry,seat(focus)->name);fresh=1;
     sub=EDIT_NAME;row=0;SDL_StartTextInput();
   }else if(key=='E'&&row==4){sub=START;row=2;}
   else if(key=='E'&&row==3)row=focus;
 }else if(sub==SPLIT){
   if(row==0)vertical^=1;
   else if(row==1){keyboard^=1;custom=1;}
   else if(row==3&&dir)bestFive^=1;
   else if(key=='E'){
     if(row==4){sub=START;row=1;}
     else if(pads<(keyboard?1:2)&&!(probe&&getenv("OR2_VIRTUAL")))bad=1;
     else{again=0;newCup(row==2?1:bestFive?3:2);return 2;}
   }
 }else if(key=='E'){
   if(row){sub=START;row=1;cup.show=0;}
   else if(pads<(keyboard?1:2)&&!(probe&&getenv("OR2_VIRTUAL")))bad=1;
   else{
     cup.show=0;
     again=1;if(cup.done)newCup(cup.target);
     return 2;
   }
 }
 return -1;
}
#include "wheel_setup.h"
static int menu(void){
 coffeeHover=coffeeFailed=0;
 sub=cup.show?STANDINGS:START;row=bad=pads=0;
 SDL_SetMainReady();SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS,"permonitorv2");
 SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"linear");
 if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER))return -2;
 int monitor=getenv("OR2_SCREEN")?atoi(getenv("OR2_SCREEN")):0;
 if(monitor<0||monitor>=SDL_GetNumVideoDisplays())monitor=0;
 int center=SDL_WINDOWPOS_CENTERED_DISPLAY(monitor);
 SDL_Window *w=SDL_CreateWindow("OutRun 2 SP",center,center,1280,720,probe?SDL_WINDOW_HIDDEN:SDL_WINDOW_FULLSCREEN_DESKTOP);
 if(!w)return -2;

 SDL_Renderer *renderer=SDL_CreateRenderer(w,-1,0);if(!renderer)return -2;
 SDL_RenderSetLogicalSize(renderer,3840,2160);
 SDL_Texture *tex=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STATIC,3840,2160);
 HDC d=CreateCompatibleDC(NULL);
 BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 bi.bmiHeader.biWidth=3840;bi.bmiHeader.biHeight=-2160;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
 void *pixels=NULL;HBITMAP bmp=CreateDIBSection(d,&bi,DIB_RGB_COLORS,&pixels,NULL,0);
 if(!pixels||!tex)return -2;
 HBITMAP old=SelectObject(d,bmp);SetMapMode(d,MM_ANISOTROPIC);SetWindowExtEx(d,1,1,NULL);SetViewportExtEx(d,3,3,NULL);SetBkMode(d,TRANSPARENT);
 for(int i=0;i<SDL_NumJoysticks();i++)if(wtModel(i)==WT_LINK){
   if(!SDL_WasInit(SDL_INIT_HAPTIC))SDL_InitSubSystem(SDL_INIT_HAPTIC);
   break;
 }
 wtActive=0;SetEnvironmentVariableA("OR2_WHEEL_GUID",NULL);
 int wheelIndex=wtFind(),autoSetup=0;
 if(wheelIndex>=0&&!probe){
   char guid[33];WTProfile cfg;wtDeviceGuid(wheelIndex,guid);
   if(wtLoad(guid,&cfg))wtInstall(guid,&cfg);
   if(!wtActive)autoSetup=1;
 }
 if(autoSetup&&wtSetup(d,renderer,tex,pixels)<0)SDL_PushEvent(&(SDL_Event){.type=SDL_QUIT});
 scan();Uint32 opened=SDL_GetTicks();int action=-1,dirty=1,latch[2]={0};
 static const char *script;
 static int first=1;
 if(first&&probe)script=getenv("OR2_LAUNCH_TEST");
 first=0;
 canUpdate=getenv("SDX_UPDATES")!=NULL;
 Uint32 nextCheck=SDL_GetTicks();
 while(action==-1){
   if(canUpdate&&sub==START&&SDL_TICKS_PASSED(SDL_GetTicks(),nextCheck)){
     int available=GetFileAttributesW(L"update.available")!=INVALID_FILE_ATTRIBUTES;
     if(available!=updateReady){updateReady=available;dirty=1;}
     nextCheck=SDL_GetTicks()+1500;
   }
   if(dirty){
     draw(d);GdiFlush();SDL_UpdateTexture(tex,NULL,pixels,3840*4);
     SDL_RenderClear(renderer);SDL_RenderCopy(renderer,tex,NULL,NULL);SDL_RenderPresent(renderer);dirty=0;
   }
   SDL_Event e;int k=0;
   if(script){
     if(!*script){action=0;break;}
     k=*script++;
     if(k=='!'){
       SDL_Surface *s=SDL_CreateRGBSurfaceWithFormatFrom(pixels,3840,2160,32,3840*4,SDL_PIXELFORMAT_RGB888);
       char file[48];snprintf(file,sizeof file,"menu-%d-%d.bmp",sub,row);SDL_SaveBMP(s,file);SDL_FreeSurface(s);continue;
     }
   }else if(!SDL_WaitEventTimeout(&e,250))continue;
   else if(e.type==SDL_QUIT){action=0;break;}
   else if((e.type==SDL_JOYDEVICEADDED||e.type==SDL_JOYDEVICEREMOVED)&&wtActive&&*wt.box){scan();dirty=1;}
   else if(wtBoxEvent(&e))continue;
   else if(e.type==SDL_WINDOWEVENT&&(e.window.event==SDL_WINDOWEVENT_LEAVE||e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
     coffeeHover=updateHover=0;dirty=1;
   }
   else if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_EXPOSED)dirty=1;
   else if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_CONTROLLERDEVICEREMOVED){scan();dirty=1;}
   else if(e.type==SDL_TEXTINPUT&&sub==EDIT_NAME){
     wchar_t chars[40];
     if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,e.text.text,-1,chars,40))
       for(int i=0;chars[i];i++)addLetter(chars[i]);
     dirty=1;
   }else if(e.type==SDL_KEYDOWN&&!e.key.repeat){
     SDL_Keycode b=e.key.keysym.sym;
     k=b==SDLK_DOWN?'D':b==SDLK_UP?'U':b==SDLK_LEFT?'L':b==SDLK_RIGHT?'R':b==SDLK_RETURN||b==SDLK_KP_ENTER||b==SDLK_SPACE?'E':b==SDLK_ESCAPE?'Q':0;
     if(b==SDLK_F2&&sub==START&&!(e.key.keysym.mod&(KMOD_CTRL|KMOD_ALT|KMOD_GUI|KMOD_SHIFT))){coffeeLink();dirty=1;continue;}
     if(canUpdate&&sub==START&&b==SDLK_F3&&!e.key.repeat){action=86;break;}
     if(b==SDLK_w&&sub==START){row=3;k='E';}
     if(sub==EDIT_NAME){
       if(b==SDLK_BACKSPACE)k='X';
       if(b==SDLK_SPACE)k=0;
       if(b==SDLK_RETURN||b==SDLK_KP_ENTER)k='S';
     }
   }else if(e.type==SDL_JOYHATMOTION&&SDL_GetTicks()-opened>220){
     int move=wtMenuPOV(&e);k=move<0?'U':move>0?'D':0;
   }else if(e.type==SDL_CONTROLLERBUTTONDOWN&&SDL_GetTicks()-opened>220){
     int b=e.cbutton.button;
     k=b==SDL_CONTROLLER_BUTTON_DPAD_DOWN?'D':b==SDL_CONTROLLER_BUTTON_DPAD_UP?'U':b==SDL_CONTROLLER_BUTTON_DPAD_LEFT?'L':b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT?'R':b==SDL_CONTROLLER_BUTTON_A||b==SDL_CONTROLLER_BUTTON_START?'E':b==SDL_CONTROLLER_BUTTON_B?'Q':b==SDL_CONTROLLER_BUTTON_X?'X':0;
   }else if(e.type==SDL_CONTROLLERAXISMOTION&&e.caxis.axis<=1){
     int a=e.caxis.axis,v=e.caxis.value;
     if(abs(v)<10000)latch[a]=0;
     if(!latch[a]&&abs(v)>21000){latch[a]=1;k=a?(v>0?'D':'U'):(v>0?'R':'L');}
   }else if(e.type==SDL_MOUSEMOTION||e.type==SDL_MOUSEBUTTONDOWN){
     int click=e.type==SDL_MOUSEBUTTONDOWN;
     int x=(click?e.button.x:e.motion.x)/3,y=(click?e.button.y:e.motion.y)/3;
     int u=canUpdate&&sub==START&&x>=945&&x<1210&&y>=30&&y<80;
     if(updateHover!=u){updateHover=u;dirty=1;}
     if(u&&click&&e.button.button==SDL_BUTTON_LEFT){action=86;break;}
     int hover=coffeeHit(x,y);
     if(hover!=coffeeHover){coffeeHover=hover;dirty=1;}
     if(click&&hover&&e.button.button==SDL_BUTTON_LEFT){coffeeLink();dirty=1;continue;}
     int i=hit(x,y);
     if(i>=0&&row!=i){row=i;if(sub==PROFILES&&row<2)focus=row;dirty=1;bad=0;}
     if(click&&i>=0&&e.button.button==SDL_BUTTON_LEFT)k='E';
     if(click&&e.button.button==SDL_BUTTON_RIGHT)k='Q';
   }
   if(k=='Z'&&probe&&canUpdate&&sub==START){action=86;break;}
   if(k){updateHover=coffeeHover=coffeeFailed=0;action=choose(k);dirty=1;}
   if(action==3){
     wtBoxClose();
     int r=wtSetup(d,renderer,tex,pixels);
     action=r<0?0:-1;dirty=1;if(r==1)row=0;
     opened=SDL_GetTicks();scan();
   }
 }
 if(action>0&&wtActive){
   int ok=0;
   for(int i=0;i<pads;i++)if(wtPad(device[i]))ok++;
   if(ok==1)SetEnvironmentVariableA("OR2_WHEEL_GUID",wtGuid);
 }
 for(int i=0;i<pads;i++)SDL_GameControllerClose(device[i]);
 wtBoxClose();pads=0;
 SelectObject(d,old);DeleteObject(bmp);DeleteDC(d);
 SDL_DestroyTexture(tex);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(w);SDL_Quit();
 return action;
}

