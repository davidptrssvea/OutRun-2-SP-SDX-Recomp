/* Software column response. Units are fractions of full command, not Nm.
   Keep the signed steering request independent from the vibration carrier.
   This runs under the joystick lock on the output thread. */
typedef struct {
 Uint32 at,sample;
 float last,velocity,phase;
 int valid;
} WTFilter;
typedef struct {float torque,wave,period,axis,centering,road,limited;} WTMix;
static float wtClamp(float x){return fmaxf(-1.f,fminf(1.f,x));}
static float wtLimit(void){return wt.gain>0&&wt.gain<=20?wt.gain*.01f:0;}
static float wtAngle(int model,WTControl o,float position){
 if(model==300&&wt.t300Arc)return position*135.f;
 return position*wtDegrees(model,o)*.5f*wt.range*.01f;
}
/* Zero at rest. Ramp the friction compensation in over the first 6 degrees.
   Use actual configured travel rather than the gameplay sensitivity slider. */
/* Shape the return component only. Zero and full scale stay fixed.
   Drive type is a suggestion, not an instruction to enable effects. */
static int wtCurveFor(int model){
 switch(model){
 case 25:case 27:case 29:case 920:case 923:case WT_DFGT:return 1;
 case 300:case 150:case 248:case WT_TMX:case WT_TSPC:return 2;
 case WT_EVO_MAX:case WT_LINK:case WT_R3:case 5:case 9:case WT_R12:case WT_RS50:case WT_KD3:case WT_FANATEC:return 3;
 default:return 0;
 }
}
static float wtShape(float v,int curve){
 float x=unit(v);
 if(curve==1)return x*(1.f+.72f*(1.f-x));
 if(curve==2)return x*(1.f+.36f*(1.f-x));
 return x;
}
static float wtColumn(int model,WTControl o,float angle,float spring,float saturation,int tune){
 if(angle==0||spring<=0||saturation<=0)return 0;
 float a=fabsf(angle);
 float rise=o.centre==1?85.f:o.centre==2?35.f:55.f;
 if(o.centre==3)return 0;
 float response=a/(a+rise);
 float ratio=unit(spring/.55f);
 float returnForce=fminf(saturation,spring*response*((tune&1)?1.60f:1.10f));
 if(o.curve)returnForce=wtShape(returnForce,o.curve);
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
/* Keep the driver's chosen floor near centre. Fade compensation as
   travel and rack speed grow. No step at zero or extra torque at rest. */
static float wtAdaptiveFloor(float angle,float velocity,float pace){
 float a=fabsf(angle);
 return unit(a/4.f)*(.25f+.75f*unit(pace*4.f))*(1.f-.78f*unit(a/55.f))*
        (1.f-.65f*unit(fabsf(velocity)));
}
static float wtEndStop(float position,int strength){
 if(!strength)return 0;
 float t=unit((fabsf(position)-.90f)*10.f);
 return -copysignf(t*t*(3-2*t)*(.18f*strength),position);
}
static WTMix wtMix(WTFilter *f,int model,WTControl o,const WheelForces *in,
                   float pos,Uint32 now,Uint32 sample,int tune,float cap,int softwareWave){
 WTMix r={0};
 if(!wtOptionsOK(o)||!isfinite(cap)||!isfinite(in->pace)||!isfinite(in->assist)||cap<=0||cap>1.f||!isfinite(pos)||fabsf(pos)>1.001f||
    !isfinite(in->tyre)||!isfinite(in->constant)||!isfinite(in->spring)||!isfinite(in->centre)||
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
 WTControl shape=o;
 int active=in->race&&in->assist>0;
 if(!active)shape.curve=0;
 if(active&&o.adaptive)shape.minimum=1;
 float centre=wtColumn(model,shape,delta,in->spring*k,in->saturation*k,tune);
 if(active&&o.adaptive&&centre!=0){
   float floor=wtMinimum(model,o)*.01f*wtAdaptiveFloor(delta,f->velocity,in->pace)*unit(in->spring*k/.55f);
   float lift=fminf(in->saturation*k,fabsf(centre)+floor*(1-unit(fabsf(centre))));
   centre=copysignf(lift,centre);
 }
 /* Driver-adjusted return gain never multiplies vibration or damping. */
 if(in->race){
  /* EVO Max uses a verified X axis and a fixed 5% ceiling. Give the
     return component more of this budget at small wheel angles, before
     mixing and limiting. Leave menu pulses and the road carrier alone. */
  if(model==WT_EVO_MAX&&active&&cap<=.05001f)
    centre=centre*2.f/(1.f+fabsf(centre));
  centre=wtClamp(centre*wtReturnPercent(o)*.01f);
  if(in->tyre)centre=wtClamp(centre*(1.f+in->tyre));
 }
 float damper=-f->velocity*unit(in->damper)*wt.damper*.01f;
 if(active&&o.damping){
   float speed=unit(in->pace),rate=unit(fabsf(f->velocity));
   damper*=1.f+.36f*o.damping*speed*(.35f+.65f*rate);
 }
 /* Optional T300 arcade travel. The soft stop stays inside the same
    force budget. Never add force when the frame is stale or disabled. */
 int arcade=model==300&&wt.t300Arc&&active;
 float lock=active?wtEndStop(pos,arcade&&!o.stop?2:o.stop)*unit(in->assist)*k:0;
 if(lock!=0){
   /* Blend out outward loads as the configured game lock is reached. */
   float fade=unit((fabsf(pos)-.90f)*10.f);
   if(centre*pos>0)centre*=1.f-fade;
 }
 float road=unit(in->sine);
 if((tune&2)&&in->terrain>0)road=unit(road*(2-unit(in->terrain)));
 /* Reserve space for both directions of the carrier before applying the
    user ceiling once. The result remains bounded even at a wave crest. */
 float axis=centre+damper+wtClamp(in->constant);
 if(lock!=0){
   /* T300 arcade travel: taper outward commands before the stop,
      including board torque on frames with no spring. Leave room for
      the vibration crest only when it cannot drive past the stop. */
   float fade=unit((fabsf(pos)-.90f)*(arcade?20.f:10.f));
   if(axis*pos>0)axis*=1.f-fade;
   axis+=lock;
   if(arcade)road-=fade*fmaxf(0,road-fmaxf(0,-copysignf(1,pos)*axis));
 }
 /* At full lock a hit and the end stop can need the same headroom.
    Compress those peaks together, retaining direction and relative texture.
    Keep the limiter indicator for all over-budget requests. */
 float request=fabsf(axis)+road;
 float scale=wtAmplitude(cap,request,in->race?o.boost:0);
 if(in->race&&in->contact&&request>.78f){
   float peak=.78f+.22f*(request-.78f)/(.22f+request-.78f);
   scale=wtAmplitude(cap,peak,o.boost)*peak/request;
 }
 r.torque=axis*scale;r.wave=road*scale;
 r.axis=r.torque;r.road=r.wave;r.centering=wtClamp(centre+lock)*scale;
 r.limited=fabsf(axis)+road>1.f||in->clipped;
 r.period=fmaxf(4,fminf(in->period,1000));
 if(softwareWave){
  /* 200 Hz writer. Limit the carrier to 50 Hz and keep phase continuous. */
  f->phase=fmodf(f->phase+dt/fmaxf(20,r.period),1.f);
  r.torque+=r.wave*sinf(f->phase*6.283185307f);
  r.torque=fmaxf(-cap,fminf(cap,r.torque));r.wave=0;
 }
 return r;
}
