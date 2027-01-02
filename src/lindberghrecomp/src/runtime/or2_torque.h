/* Software column response. Units are fractions of full command, not Nm.
   Keep the signed steering request independent from the vibration carrier.
   This runs under the joystick lock on the output thread. */
typedef struct {
 Uint32 at,sample;
 float last,velocity,phase;
 int valid;
} WTFilter;
typedef struct {float torque,wave,period;} WTMix;
static float wtClamp(float x){return fmaxf(-1.f,fminf(1.f,x));}
static float wtLimit(void){return wt.gain>0&&wt.gain<=20?wt.gain*.01f:0;}
static float wtAngle(int model,WTControl o,float position){
 return position*wtDegrees(model,o)*.5f*wt.range*.01f;
}
/* Zero at rest. Ramp the friction compensation in over the first 6 degrees.
   Use actual configured travel rather than the gameplay sensitivity slider. */
static float wtColumn(int model,WTControl o,float angle,float spring,float saturation,int tune){
 if(angle==0||spring<=0||saturation<=0)return 0;
 float a=fabsf(angle);
 float rise=o.centre==1?85.f:o.centre==2?35.f:55.f;
 if(o.centre==3)return 0;
 float response=a/(a+rise);
 float ratio=unit(spring/.55f);
 float returnForce=fminf(saturation,spring*response*((tune&1)?1.60f:1.10f));
 float floor=wtMinimum(model,o)*.01f*unit(a/6.f)*ratio;
 return copysignf(fminf(saturation,returnForce+floor*(1-unit(returnForce))),angle);
}
/* Lift small driving cues smoothly. Preserve the driver-selected ceiling,
   the ratio of torque to vibration and the zero and full-scale endpoints.
   No gain on the independent menu tests or selection clicks. */
static float wtAmplitude(float cap,float sum,int boost){
 if((unsigned)boost>4||!isfinite(sum)||sum<0)return 0;
 if(sum>=1.f)return cap/sum;
 float extra=.25f*boost;
 return cap*(1.f+extra)/(1.f+extra*sum);
}
static WTMix wtMix(WTFilter *f,int model,WTControl o,const WheelForces *in,
                   float pos,Uint32 now,Uint32 sample,int tune,float cap,int softwareWave){
 WTMix r={0};
 if(!wtOptionsOK(o)||cap<=0||cap>.201f||!isfinite(pos)||fabsf(pos)>1.001f||
    !isfinite(in->constant)||!isfinite(in->spring)||!isfinite(in->centre)||
    !isfinite(in->saturation)||!isfinite(in->damper)||!isfinite(in->sine)||!isfinite(in->period)){
  *f=(WTFilter){0};return r;
 }
 float angle=wtAngle(model,o,pos);
 Uint32 dt=now-f->at,elapsed=sample-f->sample;
 if(!f->valid||dt>125||elapsed>125){
  *f=(WTFilter){.at=now,.sample=sample,.last=angle,.valid=1};
  dt=elapsed=0;
 }
 if(elapsed){
  float v=wtClamp((angle-f->last)*1000.f/(elapsed*480.f));
  f->velocity+=(v-f->velocity)*(elapsed/(24.f+elapsed));
  f->last=angle;f->sample=sample;
 }
 f->at=now;
 float delta=wtAngle(model,o,wtClamp(in->centre))-angle;
 float k=wt.spring*.01f;
 float centre=wtColumn(model,o,delta,in->spring*k,in->saturation*k,tune);
 /* Driver-adjusted return gain never multiplies vibration or damping. */
 if(in->race)centre=wtClamp(centre*wtReturnPercent(o)*.01f);
 float damper=-f->velocity*unit(in->damper)*wt.damper*.01f;
 float road=unit(in->sine);
 if((tune&2)&&in->terrain>0)road=unit(road*(2-unit(in->terrain)));
 /* Reserve space for both directions of the carrier before applying the
    user ceiling once. The result remains bounded even at a wave crest. */
 float axis=centre+damper+wtClamp(in->constant);
 float scale=wtAmplitude(cap,fabsf(axis)+road,in->race?o.boost:0);
 r.torque=axis*scale;r.wave=road*scale;
 r.period=fmaxf(4,fminf(in->period,1000));
 if(softwareWave){
  /* 200 Hz writer. Limit the carrier to 50 Hz and keep phase continuous. */
  f->phase=fmodf(f->phase+dt/fmaxf(20,r.period),1.f);
  r.torque+=r.wave*sinf(f->phase*6.283185307f);
  r.torque=fmaxf(-cap,fminf(cap,r.torque));r.wave=0;
 }
 return r;
}
