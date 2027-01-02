/* The cabinet's wheel boards, for the game's own force feedback.

   Adapted from njz3's force feedback in njz3/linuxloader
   (src/loader/hardware/lindbergh/driveBoard.c and forceFeedback.c).
   https://github.com/njz3/linuxloader
   Linux Loader is licensed under CC BY-NC-SA 4.0, and this file is offered
   under the same terms: https://creativecommons.org/licenses/by-nc-sa/4.0/
   Changes: models both boards of the SDX cabinet, keeps only what this game
   uses, and lets the game run its own start-up.

   An SDX cabinet has two seats. A Sega servo board turns each wheel, both on
   one serial line, /dev/tts/0. The game writes a command, then two 7-bit
   values and a checksum for each board. Each board answers with a status.
   The commands set a spring, a damper, a torque and a sine. The game also
   stores 16 pages of samples on the board, and one command plays a page:
   kerbs, knocks and hits. */
#ifndef OR2_BOARD_H
#define OR2_BOARD_H
/* What a board does with its wheel. Torque, level and knock: + turns left.
   Centre: -1 left .. 1 right. The rest: 0..1, and milliseconds. */
typedef struct {
 int page;             /* the page being played, -1 for none */
 float level,knock;    /* its sample as stored, and within the game's limits */
 float torque,spring,saturation,centre,damper,sine,period;
 int next;             /* time until the page's next sample */
} BoardFeel;
void or2_board_enable(void);
int or2_board_on(void);
int or2_board_starting(void);
void or2_board_tick(int race,int seat);
void or2_board_feel(int board,unsigned now,BoardFeel *out);
int or2_board_open(const char *path);
int or2_board_is(int fd);
int or2_board_read(unsigned char *p,unsigned n);
int or2_board_write(const unsigned char *p,unsigned n);
void or2_board_flush(void);
int or2_board_select(unsigned n,uint32_t reads,uint32_t writes,uint32_t errors);
int or2_board_ioctl(uint32_t request,uint32_t arg);
/* host_sdl.c */
int or2_board_guard(int begin);
void or2_wheel_wake(void);
#endif

#ifdef OR2_BOARD_MODEL
#include <math.h>
#include <SDL.h>
/* The game puts the port in an fd_set, so the number must stay below 1024. */
enum {BOARD_FD=1000,BOARD_FD_LIMIT=1024,BOARD_STEP=0x866d460,BOARD_DONE=12};
/* A real board takes four seconds to find its index. The start-up lasts about
   12 seconds, 720 frames, when the build could not shorten its waits. */
enum {SEARCH_MS=100,START_FRAMES=900};
typedef struct {
 int enabled,brief,cap,gain,torque;
 int sineRate,sineSize,damperSpeed,damperSize;
 int springOn,springSize,springOffset;
 int ready,searching;
 int index,page;       /* the sample the next 9E stores */
 int playing,played,sign;
 Uint32 found,started,heard;
 unsigned short pages[16][16]; /* a sample's length in ms, then 15 samples */
} ServoBoard;
static ServoBoard servo[2];
typedef struct {unsigned commands,plays[16];int low,high;} BoardStats;
static BoardStats tally[2];
static SDL_SpinLock servoLock;
static int boardOn,startFrames;
static unsigned char frame[7],statuses[32];
static unsigned frameLength,waiting,fresh,idleReads;

static void servoReset(ServoBoard *b){
 memset(b,0,sizeof *b);
 b->cap=b->gain=0x40;b->damperSpeed=1;b->springOn=1;b->index=-1;
 for(int p=0;p<16;p++)for(int i=0;i<16;i++)b->pages[p][i]=i?0x80:0x10;
}
static void tallyReset(void){
 memset(tally,0,sizeof tally);tally[0].low=tally[1].low=127;
}
void or2_board_enable(void){
 servoReset(&servo[0]);servoReset(&servo[1]);tallyReset();boardOn=1;
}
int or2_board_on(void){return boardOn;}

/* Ready, searching for the index, or not started. Past its start-up the game
   takes 11 for a fault of the encoder. */
static unsigned char servoStatus(ServoBoard *b){
 if(b->searching&&(int)(SDL_GetTicks()-b->found)>=0){b->searching=0;b->ready=1;}
 return b->ready?0:b->searching?0x44:0x11;
}
static void answer_status(unsigned char status){
 if(waiting==sizeof statuses)memmove(statuses,statuses+1,--waiting);
 statuses[waiting++]=status;fresh++;
}
static void servoCommand(int n,int op,int b1,int b2){
 static unsigned char met[256];
 ServoBoard *b=&servo[n];
 int centred=(b1<<7|b2)-0x80;
 unsigned char before=servoStatus(b);
 b->heard=SDL_GetTicks();
 switch(op){
  case 0x80:b->brief=b1!=0;b->enabled=b2!=0;break;
  case 0x81:b->cap=b1;break;
  case 0x83:b->gain=b1;break;
  case 0x84:b->torque=centred;break;
  case 0x85:b->sineRate=b1;b->sineSize=b2;break;
  case 0x86:b->damperSpeed=b1?b1:1;b->damperSize=b2;break;
  case 0x87:b->springOffset=centred;break;
  case 0x88:b->springOn=!b1;break;
  case 0x8B:b->springSize=b1;
   if(b1<tally[n].low)tally[n].low=b1;
   if(b1>tally[n].high)tally[n].high=b1;
   break;
  case 0x9D:b->index=b1<16&&b2<16?b1:-1;b->page=b2;break;
  case 0x9E:if(b->index>=0)b->pages[b->page][b->index]=b1<<7|b2;break;
  case 0xFB:b->playing=1;b->played=b2&15;b->sign=b2&16?-1:1;b->started=b->heard;
   tally[n].plays[b2&15]++;
   break;
  case 0xFC:if(!b->searching){b->ready=0;b->searching=1;b->found=b->heard+SEARCH_MS;}break;
  case 0xFF:servoReset(b);b->heard=SDL_GetTicks();break;
 }
 tally[n].commands++;
 /* A reset is answered with the status from before it. */
 answer_status(op==0xFF?before:servoStatus(b));
 if(!n&&!met[op]){met[op]=1;fprintf(stderr,"[board] first %02X: %02X %02X\n",op,b1,b2);}
}

/* A value on the board's scale of 127, times the gain, within the cap. The
   game asks for half the gain because the cabinet's motor is strong. A desktop
   wheel gets that half back. */
static float servoOutput(const ServoBoard *b,float v){
 if(!b->gain)return 0;
 return fminf(b->cap,fmaxf(-b->cap,v*b->gain/127))/b->gain;
}
void or2_board_feel(int n,unsigned now,BoardFeel *out){
 memset(out,0,sizeof *out);out->page=-1;
 SDL_AtomicLock(&servoLock);
 ServoBoard *b=&servo[n&1];
 int sample=0,on=boardOn&&b->enabled;
 if(b->playing){
  /* The game may have started the page after the caller read the time. */
  int age=(int)(now-b->started),length=b->pages[b->played][0];
  if(age<0)age=0;
  length=!length?16:length>1000?1000:length;
  int i=age/length;
  if(i<15){
   out->page=b->played;out->next=(i+1)*length-age;
   sample=b->sign*(b->pages[b->played][1+i]-0x80);
  }else b->playing=0;
 }
 out->level=sample/127.f;
 out->knock=on?servoOutput(b,sample):0;
 /* In the brief mode a torque lasts 240 ms after the last command. */
 out->torque=on&&!(b->brief&&(int)(now-b->heard)>240)?servoOutput(b,b->torque):0;
 out->spring=on&&b->springOn?servoOutput(b,b->springSize):0;
 out->saturation=servoOutput(b,127);
 /* 128 steps are about 90 degrees, two thirds of the way on a 270 degree wheel. */
 out->centre=-b->springOffset/128.f*2/3;
 out->damper=on?servoOutput(b,b->damperSize*16.f/b->damperSpeed):0;
 out->sine=on&&b->sineRate?servoOutput(b,b->sineSize*3.f):0;
 out->period=b->sineRate?2000.f/b->sineRate:40;
 SDL_AtomicUnlock(&servoLock);
}

int or2_board_open(const char *path){
 if(!boardOn||!path||strcmp(path,"/dev/tts/0"))return -1;
 frameLength=waiting=0;
 fprintf(stderr,"[board] %s has the wheel boards\n",path);
 return BOARD_FD;
}
int or2_board_is(int fd){return fd==BOARD_FD;}
int or2_board_write(const unsigned char *p,unsigned n){
 SDL_AtomicLock(&servoLock);
 fresh=idleReads=0;
 for(unsigned i=0;i<n;i++){
  /* Only a command has its top bit set. */
  if(p[i]&0x80)frameLength=0;
  else if(!frameLength)continue;
  frame[frameLength++]=p[i];
  if(frameLength==4)servoCommand(0,frame[0],frame[1],frame[2]);
  if(frameLength==7){servoCommand(1,frame[0],frame[4],frame[5]);frameLength=0;}
 }
 /* Without the start-up the boards stay silent, as if there were none. */
 if(!boardOn)waiting=fresh=0;
 SDL_AtomicUnlock(&servoLock);
 or2_wheel_wake();
 return (int)n;
}
/* A read with nothing waiting gets the status as it is now. Left alone, the
   game's buffer could hold what it takes for a fault. */
int or2_board_read(unsigned char *p,unsigned n){
 if(!n||!boardOn)return 0;
 SDL_AtomicLock(&servoLock);
 unsigned got=n<waiting?n:waiting;
 waiting-=got;
 memcpy(p,statuses,got);memmove(statuses,statuses+got,waiting);
 if(!got){*p=servoStatus(&servo[0]);got=idleReads++<64;}
 SDL_AtomicUnlock(&servoLock);
 return (int)got;
}
/* On the cabinet, the answer to the last command only arrives after a flush. */
void or2_board_flush(void){
 SDL_AtomicLock(&servoLock);
 if(fresh<waiting){memmove(statuses,statuses+waiting-fresh,fresh);waiting=fresh;}
 frameLength=0;
 SDL_AtomicUnlock(&servoLock);
}
/* Readable while a status waits, always writable. With 0, select waits. */
int or2_board_select(unsigned n,uint32_t reads,uint32_t writes,uint32_t errors){
 uint32_t sets[]={reads,writes,errors},bit=1u<<BOARD_FD%32;
 int ready[3],asked=0,count=0;
 /* Only service guest fd_sets when the serial board is in use. A count
    outside the guest ABI must never determine a write beyond 128 bytes. */
 if(!boardOn||n<=BOARD_FD||n>BOARD_FD_LIMIT)return 0;
 for(int i=0;i<3;i++){
  int in=sets[i]&&(rd32(sets[i]+BOARD_FD/32*4)&bit);
  ready[i]=in&&(i==1||(i==0&&waiting));
  asked+=in;count+=ready[i];
 }
 if(asked)for(int i=0;i<3;i++)if(sets[i]){
  for(unsigned w=0;w<(n+31)/32;w++)wr32(sets[i]+4*w,0);
  if(ready[i])wr32(sets[i]+BOARD_FD/32*4,bit);
 }
 return count;
}
int or2_board_ioctl(uint32_t request,uint32_t arg){
 if(request==0x540B){or2_board_flush();return 0;}     /* TCFLSH */
 if(request==0x541B&&arg){wr32(arg,waiting);return 0;} /* FIONREAD */
 return -1;
}

/* Called at the start of CabinetCtrl_InitDriver, each frame until the game has
   its boards. 1 leaves the start-up out, as on a desktop without motors. */
int or2_board_start(void){
 static int last=-1;
 int step=rd32(GVA(BOARD_STEP));
 if(!boardOn)return 1;
 if(step==BOARD_DONE)return 0;
 if(!startFrames&&!or2_board_guard(1)){
  fprintf(stderr,"[board] the last start ended during the wheel start-up, left out this time\n");
  boardOn=0;return 1;
 }
 if(step!=last)fprintf(stderr,"[board] start-up step %d, frame %d\n",step,startFrames);
 last=step;
 if(startFrames++<START_FRAMES)return 0;
 fprintf(stderr,"[board] start-up stopped at step %d, left out\n",step);
 boardOn=0;or2_board_guard(0);
 return 1;
}
/* The game sends no forces in some camera views. 1 skips that check. */
int or2_board_any_view(void){
 static int told;
 if(boardOn&&!told){told=1;fprintf(stderr,"[board] forces in every view\n");}
 return boardOn;
}
int or2_board_starting(void){return boardOn&&startFrames&&rd32(GVA(BOARD_STEP))!=BOARD_DONE;}
void or2_board_tick(int race,int seat){
 static int done;static unsigned frames;
 if(!boardOn)return;
 if(!done&&startFrames&&!or2_board_starting()){
  done=1;or2_board_guard(0);
  fprintf(stderr,"[board] ready after %d frames\n",startFrames);
 }
 /* Count actual cabinet commands in five-second race windows. */
 if(!race){if(frames)frames=0;return;}
 if(!frames){SDL_AtomicLock(&servoLock);tallyReset();SDL_AtomicUnlock(&servoLock);}
 if(++frames%300)return;
 SDL_AtomicLock(&servoLock);
 BoardStats stats=tally[seat];
 const ServoBoard *b=&servo[seat];
 int enabled=b->enabled,held=b->springSize,damper=b->damperSize,divisor=b->damperSpeed;
 tallyReset();
 SDL_AtomicUnlock(&servoLock);
 /* The game can keep a spring set earlier without resending its size. */
 fprintf(stderr,"[wheel] board seat %d: %u commands, spring %d..%d, damper %d/%d%s, pages",seat+1,stats.commands,
  stats.low==127&&!stats.high?held:stats.low,stats.low==127&&!stats.high?held:stats.high,damper,divisor,enabled?"":", effects off");
 for(int i=0;i<16;i++)if(stats.plays[i])fprintf(stderr," %d x%u",i,stats.plays[i]);
 fputc('\n',stderr);
}
#endif
