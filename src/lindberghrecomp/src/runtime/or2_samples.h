/* Per-seat SDX mesh history. Only the clip transform uploaded to the
 * vertex stage changes. Positions in guest memory stay at arcade time. */
enum { SAMPLE_MAX=2048, SAMPLE_HASH=1024 };
typedef struct {
 GLuint ibo, vbo; const void *offset;
 GLsizei count; GLenum mode,type;
 int next,used,matched;
 float clip[16];
} SampleMesh;
static struct { SampleMesh mesh[SAMPLE_MAX]; int heads[SAMPLE_HASH],n; } samples[2];
static float sampleView[16];
static int sampleWorldIndex[2],sampleSlot;
static unsigned sampleTick;
static int sampleMesh(GLenum mode,GLsizei count,GLenum type,const void *indices){
 const GLfloat *c=or2_nv_pose;
 if(samplePass){
  int i=sampleDraws++;
  if(i>=samples[sampleSlot].n)return 0;
  SampleMesh *m=&samples[sampleSlot].mesh[i];
  if(m->matched<0||m->offset!=indices||m->count!=count||m->mode!=mode||m->type!=type||
     m->ibo!=gl_bound_buffer(GL_ELEMENT_ARRAY_BUFFER)||m->vbo!=gl_bound_buffer(GL_ARRAY_BUFFER)||
     memcmp(c,m->clip,64))return 0;
  const float *prev=samples[sampleSlot^1].mesh[m->matched].clip;
  if(!memcmp(c,prev,64))return 0;
  GLfloat mid[16];
  for(int j=0;j<16;j++){
   mid[j]=.5f*(c[j]+prev[j]);
   if(!isfinite(mid[j]))return 0;
  }
  glProgramParameters4fvNV(GL_VERTEX_PROGRAM_NV,8,4,mid);
  sampleChanges++;
  if(m->matched==sampleWorldIndex[sampleSlot^1])sampleWorld++;
  return 1;
 }
 if(samples[sampleSlot].n>=SAMPLE_MAX)return 0;
 GLuint v=gl_bound_buffer(GL_ARRAY_BUFFER),b=gl_bound_buffer(GL_ELEMENT_ARRAY_BUFFER);
 unsigned hash=(v*131u+b*31u+count+((uintptr_t)indices>>2))&(SAMPLE_HASH-1);
 int i=samples[sampleSlot].n++;
 SampleMesh *m=&samples[sampleSlot].mesh[i];
 *m=(SampleMesh){b,v,indices,count,mode,type,samples[sampleSlot].heads[hash],0,-1};
 samples[sampleSlot].heads[hash]=i;
 memcpy(m->clip,c,64);
 /* The road is a collection of meshes with the same world camera.
    Match that camera once even as new sections enter the frustum or
    the origin moves a long way in clip space on a bend. */
 if(fabsf(c[15]+sampleView[14])<.001f&&fabsf(c[12]+sampleView[2])<.001f&&
    fabsf(c[13]+sampleView[6])<.001f&&fabsf(c[14]+sampleView[10])<.001f){
  sampleWorldIndex[sampleSlot]=i;
  if(!sampleCut)m->matched=sampleWorldIndex[sampleSlot^1];
  return 0;
 }
 if(sampleCut||!b||!v)return 0;
 float best=36.f;
 for(int k=samples[sampleSlot^1].heads[hash];k>=0;k=samples[sampleSlot^1].mesh[k].next){
  SampleMesh *p=&samples[sampleSlot^1].mesh[k];
  if(p->used||p->ibo!=b||p->vbo!=v||p->offset!=indices||p->count!=count||p->mode!=mode||p->type!=type)continue;
  float d=0;
  for(int j=0;j<16;j++){
   float e=c[j]-p->clip[j];
   d+=e*e*((j&3)==3?1.f:25.f);
  }
  if(d<best){best=d;m->matched=k;}
 }
 if(m->matched>=0)samples[sampleSlot^1].mesh[m->matched].used=1;
 return 0;
}
