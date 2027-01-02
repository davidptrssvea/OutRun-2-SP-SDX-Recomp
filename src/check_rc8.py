"""Reproduce the RC8 renderer, selection, camera and dialogue maths without a dump."""
import os
from pathlib import Path
import subprocess
import tempfile

rt = Path(__file__).resolve().parent / 'lindberghrecomp/src/runtime'

def section(filename, start, stop):
    text = (rt / filename).read_text(encoding="utf-8")
    a = text.index(start)
    return text[a:text.index(stop, a)]

code = r"""
#include <stdint.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
typedef struct {float pcm[96];} SegaBuf;
typedef int SDL_atomic_t;
#define SDL_AtomicSet(a,v) (*(a)=(v))
static float sample(const SegaBuf *b,uint32_t i,int c){
    assert(i<96 && !c);return b->pcm[i];
}
"""
code += section("or2_radio.h", "static int pickFromBank(", "unsigned or2_pick_song(")
code += section("or2_deluxe.h", "typedef struct {float x,y,z,w;unsigned char rgba", "void or2_race_sprite")
code += section("host_sdl.c", "typedef struct {int dir;unsigned start;}", "static int menuArrow")
code += section("or2_viewfinder.h", "static void lensStick", "static int studioLoop")
code += section("hle_segaapi.c", "enum { SPEECH_PHASES", "/* How much of one source channel")
code += r"""
static RaceVertex vertex(float x,float y,float u,float v){
    RaceVertex a={x,y,0,1,{255,255,255,200},u/512,v/512};
    return a;
}
int main(void){
    for(int tile=7;tile<=15;tile+=8)for(int count=0;count<=512;count+=16){
        int base=tile==7?0:7,seen[527]={0};
        for(int i=0;i<7+count;i++){
            int id=pickFromBank(tile,count,i,-1);
            assert((id>=base&&id<base+7)||(id>=15&&id<15+count));
            assert(!seen[id]++);
            for(int j=0;j<7+count;j++)assert(pickFromBank(tile,count,j,id)!=id);
        }
    }
    puts("PASS both radio banks, 0 to 512 custom tracks and no consecutive repeats");
    for(int wide=0;wide<2;wide++)for(int fade=0;fade<=10;fade++)for(int hide=0;hide<4;hide++){
        for(int i=0;i<5;i++){
            int u[]={1,93,185,1,1},v[]={351,351,351,511,355},d[]={90,90,90,210,130};
            RaceVertex q[4]={vertex(270,190,u[i],v[i]),vertex(270,290,0,0),
                            vertex(370,190,u[i]+d[i],v[i]),vertex(370,290,0,0)};
            raceLayout(q,wide,fade,hide);
            assert(q[0].rgba[3]==((hide&1)?0:200)&&q[0].x==270);
        }
        for(int side=-1;side<=1;side++){
            RaceVertex q[4];
            for(int j=0;j<4;j++)q[j]=vertex(320+side*220+(j/2)*15,30,1,52);
            raceLayout(q,wide,fade,hide);
            assert(q[0].rgba[3]==((!side&&(hide&2))?0:200-20*fade));
            assert(q[0].x==320+side*(220+wide*82)&&q[2].x-q[0].x==15);
        }
        RaceVertex other[4]={vertex(0,0,0,0),vertex(0,480,0,0),vertex(640,0,0,0),vertex(640,480,0,0)};
        assert(!raceLayout(other,wide,fade,hide));
    }
    puts("PASS 88 HUD combinations, instrument geometry, three digits, GO, burst and full-screen overlays");
    MenuArrow m={0};
    unsigned frame=UINT_MAX-2;
    for(int i=0;i<60;i++){
        int a=menuPulse(&m,1,frame+i);
        assert(a==((i<7||(i>=25&&(i-25)%12<6))?31000:0));
        assert(a==menuPulse(&m,1,frame+i));
    }
    assert(menuPulse(&m,-1,99)<0&&menuPulse(&m,0,100)==0&&menuPulse(&m,-1,101)<0);
    puts("PASS D-pad tap, hold, reverse, same-tick polling and clock wrap");
    int state=-1;
    for(int i=0;i<2000;i++){
        float x=.8f,y=-.9f;
        lensStick(&x,&y,&state,.22f);
        if(!i)assert(x==0&&y==0);
        else assert(x>0 && y<0 && fabsf(hypotf(x,y)-1)<1e-5f);
        x=.12f;y=.13f;lensStick(&x,&y,&state,.22f);
        assert(x==0&&y==0);
        x=.24f;y=0;lensStick(&x,&y,&state,.22f);
        assert(x==0&&y==0);
    }
    puts("PASS neutral interlock and 2000 two-axis camera movement and release cycles");
    or2_voice_mode(0);
    SegaBuf s;
    for(int j=0;j<96;j++)s.pcm[j]=1;
    for(int a=0;a<=256;a++){
        float f=a/256.f;
        assert(fabsf(speechSample(&s,0,1,0,f)-1)<1e-5f);
        assert(fabsf(speechSample(&s,95,96,0,f)-1)<1e-5f);
    }
    for(int j=0;j<96;j++)s.pcm[j]=.5f*sinf(j*1.570796327f);
    double linear=0,clear=0;
    for(int j=32;j<320;j++){
        float f=(j%4)*.25f,x=.5f*sinf(j*.392699082f);
        float a=s.pcm[j/4],b=s.pcm[j/4+1];
        linear+=pow(a+(b-a)*f-x,2);
        clear+=pow(speechSample(&s,j/4,96,0,f)-x,2);
    }
    assert(clear<linear*.05);
    SpeechTone e={0};
    for(int i=0;i<48000;i++){
        assert(isfinite(speechFilter(&e,0,s.pcm[i%96])));
        assert(speechFilter(&e,1,0)==0);
    }
    printf("PASS voice edges, channel isolation, 12 to 48 kHz resampling of a 3 kHz sine, error change %.1f dB\n",10*log10(clear/linear));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    c = Path(tmp) / 'rc8.c'
    exe = c.with_suffix('.exe')
    c.write_text(code, encoding="utf-8")
    subprocess.run([os.environ.get('SDX_GCC','gcc'),'-std=c11','-O2',c,'-o',exe,'-lm'],check=True)
    subprocess.run([exe],check=True,timeout=15)
