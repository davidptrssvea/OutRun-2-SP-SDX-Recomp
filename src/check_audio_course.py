"""Check the real mixer helpers and both seats' late-frame policy with synthetic input."""
from pathlib import Path
import tempfile, os, subprocess

here = Path(__file__).resolve().parent
rt = here / 'lindberghrecomp/src/runtime'
sound = (rt/'hle_segaapi.c').read_text(encoding="utf-8")
host = (rt/'host_sdl.c').read_text(encoding="utf-8")
glut = (rt/'hle_glut.c').read_text(encoding="utf-8")
def section(text, start, end):
    return text[text.index(start):text.index(end,text.index(start))]

code = r"""
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
static unsigned mode, state[3], split_id;
static unsigned car, ready, previous, phase;
#define GVA(a) (a)
static unsigned rd32(unsigned a) {
    if(a == 0x08303CF4) return mode;
    if(a == 0x824dac8) return car;
    if(a == 0x8303cf8) return previous;
    if(a == 0x8303fe8) return phase;
    if(car<10 && a==0x834c3a0+4*car) return ready;
    assert(a >= 0x08264540 && a <= 0x08264548);
    return state[(a-0x08264540)/4];
}
typedef uint32_t Uint32;
typedef struct {unsigned reg;} CPU;
static unsigned calls, clockMs, cost;
static Uint32 SDL_GetTicks(void){return clockMs;}
static void guest_call(CPU *c,unsigned pc,const uint32_t *args,int n){
    if(calls%2){
        assert(pc==0x08122658 && n==1 && args && *args==0);
        clockMs+=cost;
    }else assert(pc==0x0816c9c1 && !n && !args);
    c->reg++; calls++;
}
"""
code += section(glut,"static void or2_service_load(","void or2_after_swap(")
code += section(host,"static unsigned courseLate,courseBudget;","/* The renderer may finish")
code += section(sound,"typedef struct {float z[2][2][2];} MotorEQ;","static void mix(")
code += section(sound,"static float crowdLevel(","void or2_road_motion(")
code += r"""
static double response(double freq) {
    MotorEQ eq={0};
    double a=0,b=0;
    for(int i=0;i<48000;i++){
        float x=.5f*sinf((float)(6.28318530718*freq*i/48000.));
        float y=motorTone(&eq,0,x);
        assert(isfinite(y) && motorTone(&eq,1,0)==0);
        if(i>1000){a+=x*x;b+=y*y;}
    }
    return 10*log10(b/a);
}
int main(void){
    double mid=response(540),detail=response(3100),bass=response(80);
    printf("Engine response at 80, 540, 3100 Hz: %+.2f / %+.2f / %+.2f dB\n",bass,mid,detail);
    assert(mid < -2.95 && mid > -3.4 && detail>1.5 && detail<2 && fabs(bass)<.2);
    for(int i=0;i<128;i++){
        float l=motorRamp(0,1,i),r=motorRamp(1,0,i);
        assert(fabsf(l+r-1)<1e-6f && l==(i+1)/128.f);
    }
    assert(motorRamp(1,0,500)==0);
    int moving=0;
    assert(roadOpening(&moving,1,0)==0);
    assert(roadOpening(&moving,1,8)==100 && roadOpening(&moving,1,0)==100);
    assert(roadOpening(&moving,0,0)==100 && roadOpening(&moving,1,0)==0);
    float c=1;
    for(int i=0;i<20;i++)c=crowdLevel(c,0,1024);
    assert(c==.125f);
    for(int i=0;i<30;i++)c=crowdLevel(c,100,1024);
    assert(c==1);
    puts("PASS engine ramp, stereo isolation, grid and moving surface mix");
    for(split_id=0;split_id<=2;split_id++)
      for(mode=0;mode<20;mode++)
        for(int mask=0;mask<8;mask++){
            for(int i=0;i<3;i++)state[i]=(mask&(1<<i))?9:18;
            int steps=0;
            while(!or2_stream_yield(steps)){assert(++steps<=32);}
            const unsigned expected=(mode==10||mode==13)?32:mode==15?(split_id&&mask?32:16):0;
            assert(steps==expected);
            assert(or2_stream_yield(steps+1));
        }
    puts("PASS 480 loader cases including car previews, start/retry, P1 and P2 with expired deadlines");
    for(mode=0;mode<20;mode++)for(car=0;car<=10;car++)for(ready=0;ready<3;ready++)
      for(previous=14;previous<=15;previous++)for(phase=3;phase<=4;phase++)for(cost=0;cost<=1;cost++){
        CPU c={17};calls=0;clockMs=UINT32_MAX-1;
        or2_service_load(&c);
        unsigned preview=mode==10&&car<10&&ready==1;
        unsigned retry=mode==13&&previous==15&&phase==4;
        assert(c.reg==17);
        assert(calls==2*(preview?(cost?3:7):retry?(cost?6:23):0));
      }
    puts("PASS 5280 preview/retry dispatch cases including timer wrap, read order and CPU restore");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'check.c'
    p.write_text(code,encoding="utf-8")
    exe=p.with_suffix(".exe")
    subprocess.run([os.environ.get("SDX_GCC","gcc"),"-std=c11","-O2",p,"-o",exe,"-lm"],check=True)
    subprocess.run([exe],check=True,timeout=20)
