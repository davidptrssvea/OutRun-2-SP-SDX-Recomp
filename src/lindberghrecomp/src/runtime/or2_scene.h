/* Optional scene detail for the SDX 1.003 guest. Only rendering sees
   the distance bias. Never modify a car's world position or event flags. */
int or2_detail[5];
static unsigned trafficBoost,nodeBoost,rangeBoost,sprites,depthChanges;
static int sceneProbe;
static void sceneUpdate(void){
 int race=inRace();
 if(!race){memset(or2_detail,0,sizeof or2_detail);return;}
 if(or2_detail[2]!=current.detail[2]||or2_detail[3]!=current.detail[3])coast.taa=0;
 memcpy(or2_detail,current.detail,sizeof or2_detail);
 if(!sceneProbe)sceneProbe=getenv("OR2_PROBE")?1:-1;
 if(sceneProbe==1&&g_frame%300==0)
  fprintf(stderr,"[scene] %u detail %d%d%d%d%d traffic %u nodes %u range %u depth %u particles %u near %.3f\n",
   g_frame,or2_detail[0],or2_detail[1],or2_detail[2],or2_detail[3],or2_detail[4],
   trafficBoost,nodeBoost,rangeBoost,depthChanges,sprites,rdss(GVA(0x8713af0)));
}
float or2_traffic_lod(float z){
 if(z>=0||!or2_detail[1])return z;
 trafficBoost++;
 /* Max selects the nearest available traffic mesh. SDX does not
    include a universal LOD 0 for every model. Keep visibility separate. */
 if(or2_detail[1]==3)return 0.f;
 return z*(or2_detail[1]==1?.66666667f:.5f);
}
int or2_visible_level(int level,int limit){
 if(level<limit)return 1;
 if(or2_detail[0]&&limit>0&&limit<24&&level-limit<or2_detail[0]){
  rangeBoost++;return 1;
 }
 return 0;
}
int or2_model_level(int level){
 if(level>0&&or2_detail[1]){nodeBoost++;return or2_detail[1]==3?0:level-or2_detail[1];}
 return level;
}
float or2_clip_near(float nearZ,float farZ){
 if(or2_detail[2]&&nearZ==.1f&&farZ==4000.f){
  depthChanges++;return nearZ*(1<<or2_detail[2]);
 }
 return nearZ;
}
/* Duplicate a subset of initialized road particles in their own stock
   pool. Use no game randomness, leave at least half the pool free and
   let the original callbacks handle animation, expiry and recycling. */
void or2_particle_detail(uint32_t src,uint32_t init){
 if(!or2_detail[4]||!src)return;
 int smoke=init==0x80f9f26u||init==0x80f9fa8u;
 int kind=smoke?4:init==0x80fab08u?3:init==0x80faf78u?1:init==0x80fb87cu?5:0;
 if(!kind)return;
 uint32_t pool=GVA(0x85be980)+kind*0x84;
 if(rd32(GVA(0x85bef34))!=pool||!rd32(src+0x1c))return;
 unsigned cap=rd32(pool+4),stride=rd32(pool+0x68),active=rd32(pool+0x6c);
 uint32_t base=rd32(pool+8),list=rd32(pool+0x60),dst=0;
 if(!base||cap<4||cap>16384||stride<0x40||stride>512||active>=cap/2||
    src<base||src-base>=stride*cap||(src-base)%stride)return;
 static unsigned seq,step,budget;
 if(step!=g_frame){step=g_frame;budget=0;}
 unsigned h=++seq*2654435761u;
 if(budget>=12||(or2_detail[4]==1&&(h>>31)))return;
 if(list){
  unsigned n=rd32(pool+0x64);
  if(n<=cap/2||n>cap)return;
  dst=rd32(list+4*(n-1));
  if(dst<base||dst-base>=stride*cap||(dst-base)%stride||dst==src)return;
  wr32(pool+0x64,n-1);
 }else{
  for(unsigned i=0;i<cap;i++)if(!rd32(base+i*stride+0x1c)){dst=base+i*stride;break;}
  if(!dst)return;
 }
 memcpy(G2H(dst),G2H(src),stride);
 float a=((int)((h>>8)&255)-127)*.0078125f;
 float b=((int)((h>>16)&255)-127)*.0078125f;
 wrss(dst+4,rdss(src+4)+a*(smoke?.16f:.045f));
 wrss(dst+12,rdss(src+12)+b*(smoke?.16f:.045f));
 wrss(dst+16,rdss(src+16)*.82f+a*.016f);
 wrss(dst+20,rdss(src+20)*(1.08f+.19f*a));
 wrss(dst+24,rdss(src+24)*.86f+b*.016f);
 wr32(pool+0x6c,active+1);budget++;sprites++;
}
