/*
 * hle_segaapi.c - libsegaapi, the Lindbergh's sound card API, as a mixer.
 *
 * The House of the Dead 4 plays everything through SEGAAPI. It creates
 * buffers - 24 mono ones for effects, 4 small stereo rings for the streamed
 * music and voices - writes PCM into the memory each one maps, and starts,
 * stops, loops and repositions them, reading the play position back to know
 * where to refill a ring. So the position has to be the one the listener is
 * actually hearing, and the way to have that is to mix here: an SDL audio
 * callback walks every playing buffer straight out of guest memory, at the
 * buffer's own rate, and advances its position by exactly what it played.
 *
 * Levels: each source channel has a volume and up to seven sends, each send
 * routed to an output (0 front left, 1 front right, 2 centre, 4/5 rear L/R;
 * 0xFFFF0001 is "not routed"). A send's level times the channel's volume is
 * what reaches that output. Volumes and levels are 0..0xFFFFFFFF.
 *
 * The buffer config, as libsegaapi lays it out on i386:
 *      +0   dwPriority      +4  dwSampleRate   +8  dwSampleFormat
 *      +12  byNumChans      +16 dwReserved     +20 hUserData
 *      +24  mapData.dwSize  +28 mapData.dwOffset  +32 mapData.hBufferHdr
 * Sample formats: 0x20 signed 16-bit, 0x04 unsigned 8-bit.
 *
 * Muted (the player's setting, or LINDBERGH_MUTE) the mix still runs - the
 * game depends on positions moving - and only the output is silence.
 * LINDBERGH_SEGA_METER=1 logs the mix's peak level every two seconds, which
 * is how a muted run checks there is sound to hear.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lindbergh_rt.h"

#if !defined(_WIN32) || defined(RECOMP_GUEST_BASE)
#include <SDL.h>
#include "host_settings.h"
#define HAVE_MIXER 1
#if defined(__ANDROID__) && defined(LINDBERGH_VULKAN_OFFSCREEN)
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#endif
#endif

#define SEGA_OK 0
/* flags: 1 a synth (effect) voice, 2 the caller's own memory, 4 mapped memory */
#define HABUF_ALLOC_USER_MEM  2u
#define OUT_RATE 48000
#define NSEND 7
#define NOT_ROUTED 0xFFFF0001u

/* Each buffer is a guest block the game holds a pointer to. */
typedef struct SegaBuf {
    uint32_t user; int bus;
    uint32_t data, size;
    uint32_t rate, format, chans;
    int      playing, paused, looping, release;
    double   pitch;                   /* frequency ratio, 1.0 at zero cents */
    double   pos;                     /* in frames */
    uint32_t loop_start, loop_end, end;   /* bytes */
    float    vol[2];
    float    streamDC[2]; /* subsonic bias on the SDX ADX stream */
    float    lastMotor[2][2]; /* per-channel sends at the previous mix boundary */
    float    atten;                   /* SetSynthParam 0, as a gain */
    float    level[2][NSEND];
    uint32_t route[2][NSEND];
    struct SegaBuf *next;             /* every buffer, for the mixer */
} SegaBuf;

static SegaBuf *g_bufs;
static float    g_io[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };

#ifdef HAVE_MIXER
static SDL_mutex *g_lock;
static SDL_atomic_t busGain[5],songActive;
static SDL_atomic_t cueBus[32],crashGain={100};
enum { HIT_REBOUND=7, HIT_CAR, HIT_LAYER, MIX_BUSES };
/* SDX 1.003 bank 1. CwReboundStatus shares cue 32 with car hits.
   The wall table layers material noise over the heavy impact.
   PlayWall scrapes and PlaySkid loops use separate ICS players. */
static int cue_bus(unsigned bank,unsigned cue){
 if(bank==1){
  if(cue==31||cue==32)return HIT_REBOUND;
  if((cue>=10&&cue<=15)||cue==33)return HIT_CAR;
  if((cue>=20&&cue<=22)||(cue>=37&&cue<=48)||cue==54||cue==55||cue==62)return HIT_LAYER;
 }
 return ((bank>=3&&bank<=6)||bank==8)?3:2;
}
static void impact_levels(float *gain,int percent){
 float impact=gain[2]*(percent*.01f);
 /* +7, +4 and +2 dB before the existing master soft knee. */
 gain[HIT_REBOUND]=impact*2.24f;
 gain[HIT_CAR]=impact*1.585f;
 gain[HIT_LAYER]=impact*1.259f;
}
/* SoundPlay selects one of 32 reusable cue players. Bank 3..6 and
   bank 8 are the five VOICE sheets of SDX 1.003. */
void or2_cue_bank(unsigned player,unsigned bank,unsigned cue){
 if(player<32){
  SDL_AtomicSet(&cueBus[player],cue_bus(bank,cue));
  if(getenv("OR2_PROBE"))fprintf(stderr,"[cue] player %u bank %u owner %x cue %u\n",player,bank,rd32(GVA(0x085a56e0)+4*player),cue);
 }
}
void or2_mix_levels(int music,int engine,int fx,int voice,int skid,int crash){
 SDL_AtomicSet(&crashGain,crash);
 if(getenv("OR2_PROBE"))fprintf(stderr,"[mixer] music %d engine %d voices %d effects %d skid %d crash %d\n",music,engine,voice,fx,skid,crash);
 SDL_AtomicSet(&busGain[4],(fx*skid+50)/100);
 SDL_AtomicSet(&busGain[0],music);SDL_AtomicSet(&busGain[1],engine);SDL_AtomicSet(&busGain[2],fx);SDL_AtomicSet(&busGain[3],voice);
}
void or2_music_active(int on){SDL_AtomicSet(&songActive,on);}
/* PlayRoadCondition receives ICS players 5 and 4. Fade in those two
   loops at the first roll only. Never read guest memory on the mixer
   thread, and never gate the engine, announcer, music or skid bus. */
static SDL_atomic_t roadMute;
/* PlayCheer uses ICS 2. Three loud, sustained crowd voices can
   mask idle on the grid even when neither surface voice is playing.
   Ease the crowd back over about half a second once the car moves. */
static float crowdLevel(float level,int opening,int frames){
 float goal=.125f+.875f*(opening*.01f);
 float step=(float)frames/(level>goal?7200.f:24000.f);
 return level>goal?fmaxf(goal,level-step):fminf(goal,level+step);
}
static int roadOpening(int *rolling,int race,int speed){
 if(!race){*rolling=0;return 100;}
 if(*rolling)return 100;
 if(speed<0||speed>=600)return 0;
 if(speed>=8){*rolling=1;return 100;}
 return (speed*100+4)/8;
}
void or2_road_motion(int race,int speed){
 static int rolling,previous=-1;
 int gain=roadOpening(&rolling,race,speed);
 SDL_AtomicSet(&roadMute,100-gain);
 if(gain!=previous&&getenv("OR2_PROBE"))
  fprintf(stderr,"[road-audio] race %d speed %d surface gain %d%%\n",race,speed,gain);
 previous=gain;
}
/* Jennifer_VGA: stream 0 carries songs and beach ambience. Mono CRI
   voices have an owner at +0x64. PlayEngine uses ICS players 0 and 1.
   Resolve ownership on the guest thread when a voice is (re)assigned. */
static int voice_bus(uint32_t user){
 if(user==GVA(0x08927a68))return 0;
 if(user>=GVA(0x08932000)&&user<GVA(0x08960000)){
   uint32_t owner=rd32(user+0x64);
   if(owner&&owner==rd32(GVA(0x085a5768)))return 6;
   if(owner&&(owner==rd32(GVA(0x085a5770))||owner==rd32(GVA(0x085a5774))))return 5;
   for(int i=0;owner&&i<32;i++)
    if(owner==rd32(GVA(0x085a56e0)+i*4)){
     int bus=SDL_AtomicGet(&cueBus[i]);
     return bus?bus:2;
    }
   /* SDX PlaySkid uses ICS player 3. Players 4/5 handle the road
      surface and must remain audible with tyre squeal turned down. */
   if(owner&&owner==rd32(GVA(0x085a576c)))return 4;
   if(owner&&(owner==rd32(GVA(0x085a5760))||owner==rd32(GVA(0x085a5764))))return 1;
 }
 return 2;
}
static SDL_atomic_t output_device, menu_paused;
static uint64_t mixed_frames;
#define LOCK()   SDL_LockMutex(g_lock)
#define UNLOCK() SDL_UnlockMutex(g_lock)
#else
#define LOCK()   ((void)0)
#define UNLOCK() ((void)0)
#endif

static SegaBuf *buf_of(uint32_t h) { return h ? (SegaBuf *)GP(h) : NULL; }
static uint32_t frame_bytes(const SegaBuf *b) { return (b->format == 0x04 ? 1 : 2) * (b->chans ? b->chans : 1); }
static float level01(uint32_t v) { return (float)(v / 4294967295.0); }

#ifdef HAVE_MIXER
static float sample(const SegaBuf *b, uint32_t frame, int ch)
{
    uint32_t off = frame * frame_bytes(b) + (uint32_t)ch * (b->format == 0x04 ? 1 : 2);
    if (off >= b->size || (b->format != 0x04 && b->size-off < 2)) return 0;
    if (b->format == 0x04) return (((const uint8_t *)GP(b->data))[off] - 128) / 128.0f;
    int16_t s;
    memcpy(&s, (const uint8_t *)GP(b->data) + off, 2);
    return s / 32768.0f;
}

/* Voice cues alone. Prepare a normalised 12-tap Lanczos bank off the
   audio thread. No adjacent memory may bleed into short dialogue clips. */
enum { SPEECH_PHASES=256, SPEECH_TAPS=12 };
static float speechWeights[SPEECH_PHASES+1][SPEECH_TAPS];
static SDL_atomic_t voiceOriginal={1};
static void speechInit(void){
 for(int i=0;i<=SPEECH_PHASES;i++){
  double sum=0;
  for(int j=0;j<SPEECH_TAPS;j++){
   double a=3.141592653589793*(j-5-i/(double)SPEECH_PHASES);
   double k=a==0?1:sin(a)/a*sin(a/6)/(a/6);
   sum+=k;speechWeights[i][j]=(float)k;
  }
  for(int j=0;j<SPEECH_TAPS;j++)speechWeights[i][j]/=(float)sum;
 }
}
void or2_voice_mode(int original){
 static int ready;
 if(!ready){speechInit();ready=1;}
 SDL_AtomicSet(&voiceOriginal,original);
}
static float speechSample(const SegaBuf *b,uint32_t f,uint32_t end,int ch,float frac){
 if(!end||f>=end)return 0;
 const float *k=speechWeights[(int)(frac*SPEECH_PHASES+.5f)];
 float v=0;
 for(int j=0;j<SPEECH_TAPS;j++){
   int64_t at=(int64_t)f+j-5;
   uint32_t i=at<0?0:at>=end?end-1:(uint32_t)at;
   v+=sample(b,i,ch)*k[j];
 }
 return v;
}
/* Gentle low cut for rumble, then ease the brittle top octave.
   No envelope compressor or auto gain. Independent histories per channel. */
typedef struct {float bass[2],body[2];} SpeechTone;
static float speechFilter(SpeechTone *e,int c,float x){
 e->bass[c]+=.01042f*(x-e->bass[c]);
 float clean=x-e->bass[c];
 e->body[c]+=.493f*(clean-e->body[c]);
 return .96f*(clean+.29f*(e->body[c]-clean));
}
/* How much of one source channel reaches the left and right outputs. */
static void gains(const SegaBuf *b, int ch, float *l, float *r)
{
    *l = *r = 0;
    for (int s = 0; s < NSEND; s++) {
        float g = b->level[ch][s];
        if (g <= 0) continue;
        switch (b->route[ch][s]) {
        /* the usual stereo downmix: centre and rears at -3 dB, the
         * subwoofer's own feed left out (Let's Go Jungle sends a voice to
         * every speaker at once, which at full level tripled it) */
        case 0: *l += g; break;
        case 1: *r += g; break;
        case 4: *l += g * 0.707f; break;
        case 5: *r += g * 0.707f; break;
        case 2: *l += g * 0.707f; *r += g * 0.707f; break;
        case 3: break;
        default: break;
        }
    }
    *l *= b->vol[ch] * b->atten * g_io[0];
    *r *= b->vol[ch] * b->atten * g_io[1];
}

/* The game's whole mix, before the limiter: Let's Go Jungle plays a dozen
 * voices near full scale at once, which the cabinet's amplifier had the
 * headroom for and a soft limit at 1.0 does not (segaapi_master_gain). */
static float g_master = 1.0f;
void segaapi_master_gain(float g) { if (g > 0) g_master = g; }

#include "or2_decoder.h"
/* Only the two PlayEngine players use this path. Work on the sum of
   their layers so changing the number of voices doesn't change the EQ.
   Peaking filters at 48 kHz: 540 Hz -3.2 dB Q .92, 3100 Hz +1.8 dB Q .82.
   The original PCM, loop points, pitch and playback clocks are unchanged. */
typedef struct {float z[2][2][2];} MotorEQ;
static float motorTone(MotorEQ *eq,int ch,float x)
{
    static const float c[2][5]={
      {.986405955f,-1.907001304f,.925369441f,-1.907001304f,.911775396f},
      {1.041059522f,-1.509920723f,.602317891f,-1.509920723f,.643377414f}
    };
    for(int k=0;k<2;k++){
        float *s=eq->z[ch][k];
        float y=c[k][0]*x+s[0];
        s[0]=c[k][1]*x-c[k][3]*y+s[1];
        s[1]=c[k][2]*x-c[k][4]*y;
        x=y;
    }
    return x;
}
static float motorRamp(float before,float target,int i)
{
    return i>=127?target:before+(target-before)*((i+1)*(1.f/128.f));
}

/* The CRI writer calculates free space from the reported byte position.
   Reporting exactly the ring size lets it refill a second time at offset
   zero. At 44.1 -> 48 kHz this can happen every 2560 SDL blocks. */
static double loopCursor(double pos, uint32_t start, uint32_t limit)
{
    return pos >= limit && limit > start
        ? start + fmod(pos - limit, limit - start) : pos;
}

/* Subtract the running mean before the game's gains and limiter. The
   5 Hz corner leaves bass intact and removes the DC offset in SDX songs. */
static float streamSample(float *dc, float sample)
{
    float y=sample-*dc;
    *dc+=0.0006542843f*y;
    return y;
}

static void mix(void *ud, Uint8 *stream, int len)
{
    (void)ud;
    float *out = (float *)stream;
    int frames = len / (int)(2 * sizeof(float));
    /* The SDL callback requests 1024 frames. Keep the same processing
       if a diagnostic sink provides a larger block. */
    enum { CHUNK=1024, CHUNK_BYTES=CHUNK*2*sizeof(float) };
    while(len>CHUNK_BYTES){
        mix(ud,stream,CHUNK_BYTES);
        stream+=CHUNK_BYTES;len-=CHUNK_BYTES;
    }
    frames=len/(2*sizeof(float));
    float motor[CHUNK*2]={0};
    static MotorEQ tone;
    static SpeechTone voiceTone;
    float speech[CHUNK*2]={0};
    int clear=!SDL_AtomicGet(&voiceOriginal),spoken=0;
    int engineActive=0;
    mixed_frames += (unsigned)frames;
    memset(stream, 0, (size_t)len);
    LOCK();
    float gain[MIX_BUSES];for(int i=0;i<5;i++)gain[i]=SDL_AtomicGet(&busGain[i])*.01f;
    int opening=100-SDL_AtomicGet(&roadMute);
    gain[5]=gain[2]*opening*.01f;
    static float crowd=1.f;
    crowd=crowdLevel(crowd,opening,frames);
    gain[6]=gain[2]*crowd;
    impact_levels(gain,SDL_AtomicGet(&crashGain));
    radioMix(out,frames,gain[0]*.63f);
    if(!SDL_AtomicGet(&songActive))gain[0]=gain[2];
    else if(deck.wanted)gain[0]=0;
    for (SegaBuf *b = g_bufs; b; b = b->next) {
        if (!b->playing || b->paused || !b->data || !b->size) continue;
        uint32_t fb = frame_bytes(b), total = b->size / fb;
        uint32_t end = (b->end && b->end <= b->size ? b->end : b->size) / fb;
        uint32_t lend = (b->loop_end && b->loop_end <= b->size ? b->loop_end : b->size) / fb;
        uint32_t lstart = b->loop_start / fb;
        double step = b->pitch * (b->rate ? b->rate : OUT_RATE) / (double)OUT_RATE;
        int chans = b->chans >= 2 ? 2 : 1;
        float gl[2], gr[2];
        for (int ch = 0; ch < chans; ch++) {gains(b,ch,&gl[ch],&gr[ch]);gl[ch]*=gain[b->bus];gr[ch]*=gain[b->bus];}
        int engine=b->bus==1;
        if(engine&&gain[1]>0)engineActive=1;
        int voice=clear&&b->bus==3&&gain[3]>0;
        if(voice)spoken=1;
        float *dst=engine?motor:voice?speech:out;
        for (int i = 0; i < frames; i++) {
            uint32_t f = (uint32_t)b->pos;
            if (b->looping && !b->release ? f >= lend : f >= end) {
                if (b->looping && !b->release && lend > lstart) { b->pos = loopCursor(b->pos,lstart,lend); f = (uint32_t)b->pos; }
                else { b->playing = 0; b->pos = end; break; }
            }
            if (f >= total) { b->playing = 0; break; }
            /* Interpolate fractional positions across the playback loop, never
               into the unused tail of the mapped sample buffer. */
            uint32_t next = f + 1;
            if (b->looping && !b->release && next >= lend) next = lstart;
            else if (next >= end || next >= total) next = f;
            float fraction = (float)(b->pos - f);
            for (int ch = 0; ch < chans; ch++) {
                float s;
                if(voice&&fraction&&!b->looping&&step<1.0)
                    s=speechSample(b,f,end<total?end:total,ch,fraction);
                else {
                    s=sample(b,f,ch);
                    if(fraction)s+=(sample(b,next,ch)-s)*fraction;
                }
                if(b->bus==0)s=streamSample(&b->streamDC[ch],s);
                float left=gl[ch],right=gr[ch];
                if(engine&&i<127&&gain[1]>0){
                    left=motorRamp(b->lastMotor[ch][0],left,i);
                    right=motorRamp(b->lastMotor[ch][1],right,i);
                }
                dst[2*i]+=s*left;
                dst[2*i+1]+=s*right;
            }
            b->pos += step;
        }
        /* Publish a wrapped position even if the last sample of this
           callback was the end of the loop. Preserve sub-frame phase. */
        if(b->looping && !b->release)b->pos=loopCursor(b->pos,lstart,lend);
        if(engine)for(int ch=0;ch<chans;ch++){
            float *v=b->lastMotor[ch];
            v[0]=gain[1]>0?motorRamp(v[0],gl[ch],frames-1):0;
            v[1]=gain[1]>0?motorRamp(v[1],gr[ch],frames-1):0;
        }
    }
    if(!spoken)memset(&voiceTone,0,sizeof voiceTone);
    else for(int i=0;i<frames*2;i++)out[i]+=speechFilter(&voiceTone,i&1,speech[i]);
    if(!engineActive)memset(&tone,0,sizeof tone);
    else for(int i=0;i<frames*2;i++)out[i]+=motorTone(&tone,i&1,motor[i]);
    UNLOCK();

    for (int i = 0; i < frames * 2; i++) out[i] *= g_master;
    static float peak; static unsigned blocks;
    static int meter = -1;
    if (meter < 0) { const char *v = getenv("LINDBERGH_SEGA_METER"); meter = v && *v == '1'; }
    HostSettings *st = settings();
    float vol = st->muted ? 0.0f : st->volume / 100.0f;
    for (int i = 0; i < frames * 2; i++) {
        float a = fabsf(out[i]);
        if (a > peak) peak = a;
        /* soft knee: untouched below 0.8, then eased towards 1.0, so a
         * firefight of a dozen voices compresses instead of clipping */
        float v = out[i], m = fabsf(v);
        if (m > 0.8f) v = copysignf(0.8f + 0.2f * tanhf((m - 0.8f) / 0.2f), v);
        out[i] = v * vol;
    }
    if (meter && ++blocks * (unsigned)frames >= 2 * OUT_RATE) {
        int playing = 0, made = 0;
        LOCK();
        for (SegaBuf *b = g_bufs; b; b = b->next) { made++; if (b->playing && !b->paused) playing++; }
        UNLOCK();
        fprintf(stderr, "[sega-api] mix peak %.3f%s, %d of %d voices playing\n", peak, st->muted ? " (muted)" : "", playing, made);
        peak = 0; blocks = 0;
    }
}

#if defined(__ANDROID__) && defined(LINDBERGH_VULKAN_OFFSCREEN)
/* Even SDL's dummy audio driver calls Android_JNI_AudioSetThreadPriority
 * from SDL_RunAudio. A CLI has no JavaVM. Keep the real mix/voice clock on
 * an owned pthread with discarded output; this is diagnostic audio only. */
static pthread_t diagnostic_audio;
static atomic_int diagnostic_audio_running;
static void *diagnostic_mix(void *unused)
{
    (void)unused;float discarded[1024*2];struct timespec next;
    clock_gettime(CLOCK_MONOTONIC,&next);
    while(atomic_load(&diagnostic_audio_running)) {
        mix(NULL,(Uint8 *)discarded,sizeof discarded);
        next.tv_nsec+=1000000000LL*1024/OUT_RATE;
        if(next.tv_nsec>=1000000000){next.tv_nsec-=1000000000;++next.tv_sec;}
        clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&next,NULL);
    }
    return NULL;
}
static void close_diagnostic_audio(void)
{
    atomic_store(&diagnostic_audio_running,0);pthread_join(diagnostic_audio,NULL);
}
#endif
/* Switch the sink without rebuilding CRI buffers or resetting playheads.
   SDL may migrate its default WASAPI stream itself. Also handle unplug,
   changed defaults and a missing endpoint at boot. */
static int outputStarted;
static void openSink(void){
 SDL_AudioSpec want={0},got;
 want.freq=OUT_RATE;want.format=AUDIO_F32SYS;want.channels=2;
 want.samples=1024;want.callback=mix;
 SDL_AudioDeviceID dev=SDL_OpenAudioDevice(NULL,0,&want,&got,0);
 if(!dev){fprintf(stderr,"[sega-api] no audio device: %s\n",SDL_GetError());return;}
 SDL_AtomicSet(&output_device,(int)dev);
 SDL_PauseAudioDevice(dev,SDL_AtomicGet(&menu_paused));
 fprintf(stderr,"[sega-api] mixing at %d Hz\n",got.freq);
}
/* Keep COM enumeration off the presentation thread. Only the game
   thread owns device replacement. The monitor publishes a change bit. */
static SDL_atomic_t sinkChanged;
static SDL_Thread *sinkThread;
static SDL_sem *sinkFinish;
static int watchDefault(void *arg){
 (void)arg;
 HRESULT init=CoInitializeEx(NULL,COINIT_MULTITHREADED);
 IMMDeviceEnumerator *list=NULL;
 if(SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_INPROC_SERVER,&IID_IMMDeviceEnumerator,(void**)&list))){
  wchar_t last[512]={0};
  do{
   IMMDevice *endpoint=NULL;LPWSTR id=NULL;
   if(SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(list,eRender,eMultimedia,&endpoint))){
    if(SUCCEEDED(IMMDevice_GetId(endpoint,&id))){
     if(*last&&wcscmp(last,id))SDL_AtomicSet(&sinkChanged,1);
     wcsncpy(last,id,511);CoTaskMemFree(id);
    }
    IMMDevice_Release(endpoint);
   }
  }while(SDL_SemWaitTimeout(sinkFinish,1250)==SDL_MUTEX_TIMEDOUT);
  IMMDeviceEnumerator_Release(list);
 }
 if(SUCCEEDED(init))CoUninitialize();
 return 0;
}
static void finishMonitor(void){
 SDL_SemPost(sinkFinish);SDL_WaitThread(sinkThread,NULL);SDL_DestroySemaphore(sinkFinish);
}
void or2_sink_poll(int event){
 if(!outputStarted)return;
 static Uint32 next;static int pending;
 Uint32 now=SDL_GetTicks();
 SDL_AudioDeviceID dev=SDL_AtomicGet(&output_device);
 if(event){
  if(event<0||event==(int)dev){pending=1;next=now+300;}
  return;
 }
 if(SDL_AtomicSet(&sinkChanged,0)){pending=1;next=now+150;}
 if(next&&!SDL_TICKS_PASSED(now,next))return;
 next=now+1250;
 if(dev&&!pending&&SDL_GetAudioDeviceStatus(dev)!=SDL_AUDIO_STOPPED)return;
 pending=0;
 if(dev){SDL_AtomicSet(&output_device,0);SDL_CloseAudioDevice(dev);}
 if(getenv("OR2_PROBE"))fprintf(stderr,"[sink] reopen paused=%d radio=%llu\n",SDL_AtomicGet(&menu_paused),(unsigned long long)deck.played);
 openSink();
}
static void open_output(void)
{
    static int done;
    if (done) return;
    done = 1;
    g_lock = SDL_CreateMutex();
#if defined(__ANDROID__) && defined(LINDBERGH_VULKAN_OFFSCREEN)
    atomic_store(&diagnostic_audio_running,1);
    if(pthread_create(&diagnostic_audio,NULL,diagnostic_mix,NULL)) {
        atomic_store(&diagnostic_audio_running,0);fprintf(stderr,"[sega-api] diagnostic mixer thread failed\n");return;
    }
    if(atexit(close_diagnostic_audio)){close_diagnostic_audio();return;}
    fprintf(stderr,"[sega-api] diagnostic mix at %d Hz; discarded output, no JavaVM\n",OUT_RATE);
    return;
#endif
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "[sega-api] no audio: %s\n", SDL_GetError());
        return;
    }
    openSink();
    sinkFinish=SDL_CreateSemaphore(0);
    if(sinkFinish){
     sinkThread=SDL_CreateThread(watchDefault,"Audio endpoint",NULL);
     if(sinkThread)atexit(finishMonitor);else SDL_DestroySemaphore(sinkFinish);
    }
    outputStarted=1;
}
#else
static void open_output(void) { }
#endif

/* Stop the SDL callback, including ring-buffer playheads. Keep the user's
 * mute and volume settings and individual guest voice states untouched.
 * Do not hold g_lock while SDL waits for an in-flight mix to finish. */
void segaapi_pause_output(int pause)
{
#ifdef HAVE_MIXER
    SDL_AtomicSet(&menu_paused, pause);
    SDL_AudioDeviceID dev = (SDL_AudioDeviceID)SDL_AtomicGet(&output_device);
    if (!dev) return;
    if (pause) SDL_PauseAudioDevice(dev, 1);
    if (getenv("OR2_PROBE")) {
        SDL_LockAudioDevice(dev);
        unsigned long long frames = mixed_frames;
        fprintf(stderr,"[radio-pause] %s played %llu queued %u\n",pause?"enter":"leave",(unsigned long long)deck.played,deck.size);
        SDL_UnlockAudioDevice(dev);
        fprintf(stderr, "[audio-pause] %s time=%u frames=%llu paused=%d\n",
                pause ? "enter" : "leave", SDL_GetTicks(), frames,
                SDL_GetAudioDeviceStatus(dev) == SDL_AUDIO_PAUSED);
    }
    if (!pause) SDL_PauseAudioDevice(dev, 0);
#else
    (void)pause;
#endif
}

/* ---- the API ---- */

/* SEGAAPI_CreateBuffer(config, callback, flags, *handle) */
static void h_create(CPU *c)
{
    open_output();
    uint32_t cfg = A32(0), flags = A32(2), out = A32(3);
    SegaBuf *b = (SegaBuf *)guest_alloc(sizeof *b, 16);
    memset(b, 0, sizeof *b);
    b->rate = rd32(cfg + 4); b->format = rd32(cfg + 8); b->chans = rd32(cfg + 12);
    b->user = rd32(cfg + 20); b->size = rd32(cfg + 24);
    if (flags & HABUF_ALLOC_USER_MEM) {
        b->data = rd32(cfg + 32);
    } else {
        void *mem = guest_alloc(b->size ? b->size : 16, 16);
        memset(mem, 0, b->size ? b->size : 16);
        b->data = H2G(mem);
        wr32(cfg + 32, b->data);
    }
    b->end = b->loop_end = b->size;
    b->vol[0] = b->vol[1] = 1;
    b->pitch = 1.0;
    b->atten = 1;
    for (int ch = 0; ch < 2; ch++)
        for (int s = 0; s < NSEND; s++) b->route[ch][s] = NOT_ROUTED;
    /* until told otherwise: channel 0 left (and right, if mono), 1 right */
    b->route[0][0] = 0; b->level[0][0] = 1;
    if (b->chans >= 2) { b->route[1][1] = 1; b->level[1][1] = 1; }
    else               { b->route[0][1] = 1; b->level[0][1] = 1; }
    LOCK(); b->next = g_bufs; g_bufs = b; UNLOCK();
    if (out) wr32(out, H2G(b));
    RET(SEGA_OK);
}

static void h_destroy(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    LOCK();
    for (SegaBuf **p = &g_bufs; b && *p; p = &(*p)->next)
        if (*p == b) { *p = b->next; break; }
    UNLOCK();
    RET(SEGA_OK);
}
static void h_play(CPU *c){
    SegaBuf *b=buf_of(A32(0));
    LOCK();
    if(b){
        memset(b->lastMotor,0,sizeof b->lastMotor);
        b->bus=voice_bus(b->user);
        if(getenv("OR2_PROBE")){
            if(b->bus==3)fprintf(stderr,"[speech] rate=%u channels=%u loop=%d original=%d\n",
                b->rate,b->chans,b->looping,SDL_AtomicGet(&voiceOriginal));
            fprintf(stderr,"[or2-bus] %d user %x owner %x\n",b->bus,b->user,
                b->user>=GVA(0x08932000)&&b->user<GVA(0x08960000)?rd32(b->user+0x64):0);
        }
        b->playing=1;b->paused=0;b->release=0;
    }
    UNLOCK();
    RET(SEGA_OK);
}
static void h_stop(CPU *c)  { SegaBuf *b = buf_of(A32(0)); LOCK(); if (b) { b->playing = 0; b->paused = 0; } UNLOCK(); RET(SEGA_OK); }
static void h_pause(CPU *c) { SegaBuf *b = buf_of(A32(0)); LOCK(); if (b) b->paused = 1; UNLOCK(); RET(SEGA_OK); }
/* status: 0 stop, 1 active, 2 pause */
static void h_status(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    RET(!b || !b->playing ? 0 : b->paused ? 2 : 1);
}
static void h_get_pos(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    if (!b) { RET(0); return; }
    LOCK();
    uint32_t bytes=(uint32_t)b->pos * frame_bytes(b);
    UNLOCK();
    RET(bytes);
}
static void h_set_pos(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    LOCK();
    if (b) {
        b->pos = A32(1) / (double)frame_bytes(b);
        memset(b->streamDC,0,sizeof b->streamDC);
    }
    UNLOCK();
    RET(SEGA_OK);
}
static void h_get_user(CPU *c) { SegaBuf *b = buf_of(A32(0)); RET(b ? b->user : 0); }
static void h_set_user(CPU *c) { SegaBuf *b = buf_of(A32(0)); if(b){LOCK();if(b->user!=A32(1))memset(b->lastMotor,0,sizeof b->lastMotor);b->user=A32(1);b->bus=voice_bus(b->user);UNLOCK();} RET(SEGA_OK); }
static void h_set_loop(CPU *c) { SegaBuf *b = buf_of(A32(0)); if (b) b->looping = A32(1) != 0; RET(SEGA_OK); }
static void h_set_release(CPU *c) { SegaBuf *b = buf_of(A32(0)); if (b) b->release = A32(1) != 0; RET(SEGA_OK); }
static void h_set_start(CPU *c) { SegaBuf *b = buf_of(A32(0)); if (b) b->loop_start = A32(1); RET(SEGA_OK); }
static void h_set_endloop(CPU *c) { SegaBuf *b = buf_of(A32(0)); if (b) b->loop_end = A32(1); RET(SEGA_OK); }
static void h_set_end(CPU *c)  { SegaBuf *b = buf_of(A32(0)); if (b) b->end = A32(1); RET(SEGA_OK); }
static void h_set_rate(CPU *c) { SegaBuf *b = buf_of(A32(0)); if (b) b->rate = A32(1); RET(SEGA_OK); }
/* SetChannelVolume(h, channel, volume) */
static void h_vol(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    if (b && A32(1) < 2) b->vol[A32(1)] = level01(A32(2));
    RET(SEGA_OK);
}
/* SetSendRouting(h, channel, send, destination) */
static void h_route(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    if (b && A32(1) < 2 && A32(2) < NSEND) b->route[A32(1)][A32(2)] = A32(3);
    RET(SEGA_OK);
}
/* SetSendLevel(h, channel, send, level) */
static void h_send(CPU *c)
{
    SegaBuf *b = buf_of(A32(0));
    if (b && A32(1) < 2 && A32(2) < NSEND) b->level[A32(1)][A32(2)] = level01(A32(3));
    RET(SEGA_OK);
}
/* SetIOVolume(port, volume): the card's outputs */
static void h_iovol(CPU *c) { if (A32(0) < 8) g_io[A32(0)] = level01(A32(1)); RET(SEGA_OK); }
/* The data is read where the game wrote it, so an update needs nothing. */
static void h_ok(CPU *c) { RET(SEGA_OK); }

/* libkswapapi: the cabinet's key-swap helper. Nothing to collect. */
static void h_kswap_collect(CPU *c) { RET(0); }

/* LINDBERGH_SEGA_LOG=1: every call but the constant refills, with arguments. */
static void seg_log(const char *name, CPU *c)
{
    static int on = -1;
    static unsigned n;
    if (on < 0) { const char *v = getenv("LINDBERGH_SEGA_LOG"); on = v && *v == '1'; }
    if (!on || n++ > 4000) return;
    fprintf(stderr, "[sega-api] %s(%#x, %#x, %#x, %#x)\n", name, A32(0), A32(1), A32(2), A32(3));
}
#define LOGGED(name, fn) static void L_##fn(CPU *c) { seg_log(name, c); fn(c); }
LOGGED("CreateBuffer", h_create)   LOGGED("DestroyBuffer", h_destroy)
LOGGED("Play", h_play)             LOGGED("Stop", h_stop)            LOGGED("Pause", h_pause)
LOGGED("SetPlaybackPosition", h_set_pos)  LOGGED("SetLoopState", h_set_loop)
LOGGED("SetReleaseState", h_set_release)  LOGGED("SetStartLoopOffset", h_set_start)
LOGGED("SetEndLoopOffset", h_set_endloop) LOGGED("SetEndOffset", h_set_end)
LOGGED("SetSampleRate", h_set_rate)       LOGGED("SetChannelVolume", h_vol)
LOGGED("SetSendRouting", h_route)         LOGGED("SetSendLevel", h_send)
LOGGED("SetIOVolume", h_iovol)
/* SDX controls individual engine layers in signed cents while keeping
 * their sample rates fixed. Retuning must not restart the loop. */
static void synth_value(SegaBuf *b,uint32_t param,int value)
{
    if (!param) b->atten = value <= 0 ? 1.0f : (float)pow(10.0, -value / 200.0);
    else if (param == 1) {
        if (value < -12000) value = -12000;
        if (value > 12000) value = 12000;
        b->pitch = exp2(value / 1200.0);
    }
}
static void h_synth(CPU *c)
{
    seg_log("SetSynthParam", c);
    SegaBuf *b = buf_of(A32(0));
    if (b) { LOCK(); synth_value(b,A32(1),AI32(2)); UNLOCK(); }
    RET(SEGA_OK);
}

/* SetSynthParamMultiple(h, count, pairs): the same, for an array of
 * { int param; int value; } (Let's Go Jungle sets several at once) */
static void h_synth_multi(CPU *c)
{
    seg_log("SetSynthParamMultiple", c);
    SegaBuf *b = buf_of(A32(0));
    uint32_t n = A32(1), p = A32(2);
    {
        static int on = -1, shown;
        if (on < 0) { const char *v = getenv("LINDBERGH_SEGA_LOG"); on = v && *v == '1'; }
        for (uint32_t i = 0; on && p && i < n && i < 16 && shown < 400; i++, shown++)
            fprintf(stderr, "[sega-api]   param %d = %d\n", (int)rd32(p + 8 * i), (int)rd32(p + 8 * i + 4));
    }
    if (b && p) {
        LOCK();
        for (uint32_t i = 0; i < n && i < 64; i++)
            synth_value(b,rd32(p + 8*i),(int32_t)rd32(p + 8*i + 4));
        UNLOCK();
    }
    RET(SEGA_OK);
}

void hle_register_segaapi(void)
{
    hle_bind("SEGAAPI_Init", h_ok);
    hle_bind("SEGAAPI_Exit", h_ok);
    hle_bind("SEGAAPI_Reset", h_ok);
    hle_bind("SEGAAPI_SetGlobalEAXProperty", h_ok);     /* the room reverb: not modelled */
    hle_bind("SEGAAPI_UpdateBuffer", h_ok);
    hle_bind("SEGAAPI_CreateBuffer", L_h_create);
    hle_bind("SEGAAPI_DestroyBuffer", L_h_destroy);
    hle_bind("SEGAAPI_Play", L_h_play);
    hle_bind("SEGAAPI_Stop", L_h_stop);
    hle_bind("SEGAAPI_Pause", L_h_pause);
    hle_bind("SEGAAPI_GetPlaybackStatus", h_status);
    hle_bind("SEGAAPI_GetPlaybackPosition", h_get_pos);
    hle_bind("SEGAAPI_SetPlaybackPosition", L_h_set_pos);
    hle_bind("SEGAAPI_GetUserData", h_get_user);
    hle_bind("SEGAAPI_SetUserData", h_set_user);
    hle_bind("SEGAAPI_SetLoopState", L_h_set_loop);
    hle_bind("SEGAAPI_SetReleaseState", L_h_set_release);
    hle_bind("SEGAAPI_SetStartLoopOffset", L_h_set_start);
    hle_bind("SEGAAPI_SetEndLoopOffset", L_h_set_endloop);
    hle_bind("SEGAAPI_SetEndOffset", L_h_set_end);
    hle_bind("SEGAAPI_SetSampleRate", L_h_set_rate);
    hle_bind("SEGAAPI_SetChannelVolume", L_h_vol);
    hle_bind("SEGAAPI_SetSendRouting", L_h_route);
    hle_bind("SEGAAPI_SetSendLevel", L_h_send);
    hle_bind("SEGAAPI_SetIOVolume", L_h_iovol);
    hle_bind("SEGAAPI_SetSynthParam", h_synth);
    hle_bind("SEGAAPI_SetSynthParamMultiple", h_synth_multi);
    hle_bind("kswap_collect", h_kswap_collect);
}
