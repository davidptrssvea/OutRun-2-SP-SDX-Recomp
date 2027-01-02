/* SDX 1.003. Only alter the camera for SceneControl. Keep the driver's
   camera, its look target and the car's simulation in guest coordinates. */
typedef struct {float pos[3],angle[3],fov;} Lens;
static CPU *lensCPU;
static uint32_t lensPtr;
static Lens baseLens,liveLens,prevLens;
static unsigned lensTick;
static int lensHot,wasAdjusted;
static unsigned char stockCamera[0x150];
static Lens getLens(void){
 Lens v;
 for(int k=0;k<3;k++){
   v.pos[k]=rdss(lensPtr+0x50+4*k);
   v.angle[k]=rdss(lensPtr+0x80+4*k);
 }
 v.fov=rdss(lensPtr+4);
 return v;
}
void or2_camera_work(uint32_t addr){lensPtr=addr;}
static void setLens(Lens v){
 for(int i=0;i<3;i++){
   wrss(lensPtr+0x50+4*i,v.pos[i]);
   wrss(lensPtr+0x80+4*i,v.angle[i]);
 }
 wrss(lensPtr+4,v.fov);
 CPU nested=*lensCPU;
 guest_call(&nested,0x810f510,&lensPtr,1);
}
static float lensDelta(float a,float b){return remainderf(a-b,6.283185307f);}
static void taCamera(void);
/* A headset sees far more than the race camera, so the game has to draw and
   keep far more. Its angle is that of a 4:3 picture's width, not the drawn
   one's; the ratio to the drawn height is measured before it is changed. */
static float headsetLens(float fov){
 static float ratio;static int told;
 const float tall=1.75f;
 if(!stereo_vr_world())return 0;
 if(ratio<=0){
   float x,y;stereo_or2_lens(&x,&y);
   if(x<=0||y<=0||fov<.3f||fov>2.6f)return 0;
   float k=tanf(fov*.5f)*y;
   int good=k>.8f&&k<2.f;
   if(good||!told)fprintf(stderr,"[vr] camera angle %.3f, drawn lens %.3f x %.3f, ratio %.3f%s\n",fov,x,y,k,good?"":": not widened yet");
   told=1;
   if(!good)return 0;
   ratio=k;
 }
 return fminf(2.35f,2*atanf(tall*ratio));
}
void or2_lens(CPU *c,int before){
 if(!before){
   if(wasAdjusted)memcpy(G2H(lensPtr),stockCamera,sizeof stockCamera);
   wasAdjusted=0;
   return;
 }
 if(!lensPtr||!inRace()){lensHot=0;return;}
 lensCPU=c;
 taCollect();

 baseLens=getLens();liveLens=baseLens;
 int cut=!lensHot||lensTick+1!=g_frame;
 for(int i=0;i<3;i++)
   if(fabsf(baseLens.pos[i]-prevLens.pos[i])>4||fabsf(lensDelta(baseLens.angle[i],prevLens.angle[i]))>.25f)cut=1;
 lensHot=1;lensTick=g_frame;
 if(g_frame%150==0&&getenv("OR2_PROBE"))fprintf(stderr,"[lens] f%u work %x xyz %.3f %.3f %.3f rot %.4f %.4f %.4f fov %.4f clip %.3f %.3f\n",g_frame,lensPtr,baseLens.pos[0],baseLens.pos[1],baseLens.pos[2],baseLens.angle[0],baseLens.angle[1],baseLens.angle[2],baseLens.fov,rdss(lensPtr+0x14),rdss(lensPtr+0x18));
 int *v=current.lens;
 float spd=fminf(1,fmaxf(0,rdss(GVA(0x827a150))/300.f));
 static float lean,lag[3],pace;
 float turn=lensDelta(baseLens.angle[1],prevLens.angle[1]);
 if(cut){memset(lag,0,sizeof lag);lean=0;pace=spd;}
 else{
   lean+=.12f*(fmaxf(-.055f,fminf(.055f,turn*2.7f))-lean);
   pace+=.065f*(spd-pace);
   for(int k=0;k<3;k++){
     float delta=lensDelta(baseLens.angle[k],prevLens.angle[k]);
     lag[k]=(lag[k]-delta)*(.36f+v[2]*.039f);
     lag[k]=fminf(.055f,fmaxf(-.055f,lag[k]));
   }
 }
 prevLens=baseLens;
 const float wide=headsetLens(baseLens.fov);
 if(!(v[0]|v[1]|v[2])&&wide<=0){taCamera();dlCamera(lensPtr,cut);stereo_or2_camera((const float*)G2H(lensPtr+0x90));return;}
 liveLens.fov*=1+.0175f*v[0]*pace*pace;
 liveLens.angle[2]+=lean*spd*.10f*v[1];
 for(int i=0;i<3;i++)liveLens.angle[i]+=lag[i]*.10f*v[2];
 if(wide>0)liveLens.fov=wide;
 memcpy(stockCamera,G2H(lensPtr),sizeof stockCamera);wasAdjusted=1;
 setLens(liveLens);taCamera();dlCamera(lensPtr,cut);
 stereo_or2_camera((const float*)G2H(lensPtr+0x90));
}
