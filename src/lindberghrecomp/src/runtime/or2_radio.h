/* 0..14 are guest ADX songs. Host tracks are never passed to adxPlay. */
enum { LOCAL_MAX=512, RADIO_STOP=-1, RADIO_RETRY=1000 };
static wchar_t libraryRoot[640],localFiles[LOCAL_MAX][260],localTitles[LOCAL_MAX][80];
static int fileCount,localTrack=-1,failCount,radioError;
extern int or2_local_start(const wchar_t *);
extern int or2_local_state(void);
extern void or2_sink_poll(int event);
static int byTitle(const void *a,const void *b){
 int d=_wcsicmp(a,b);return d?d:wcscmp(a,b);
}
static void radioScan(void){
 DWORD len=GetModuleFileNameW(NULL,libraryRoot,540);if(!len||len>=540)return;
 wchar_t *slash=wcsrchr(libraryRoot,L'\\');if(!slash)return;
 wcscpy(slash,getenv("OR2_PROBE")&&getenv("OR2_QA_CFG")?L"\\..\\qaMenu\\Music\\":L"\\..\\Custom Radio\\");
 wchar_t mask[680];swprintf(mask,680,L"%ls*",libraryRoot);
 WIN32_FIND_DATAW f;HANDLE h=FindFirstFileW(mask,&f);
 if(h==INVALID_HANDLE_VALUE)return;
 do{
  if(f.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))continue;
  const wchar_t *dot=wcsrchr(f.cFileName,L'.');
  if(!dot||(_wcsicmp(dot,L".flac")&&_wcsicmp(dot,L".wav")))continue;
  wcscpy(localFiles[fileCount++],f.cFileName);
 }while(fileCount<LOCAL_MAX&&FindNextFileW(h,&f));
 FindClose(h);
 qsort(localFiles,fileCount,sizeof localFiles[0],byTitle);
 for(int i=0;i<fileCount;i++){
  int n=(int)(wcsrchr(localFiles[i],L'.')-localFiles[i]);
  if(n>31)n=31;
  if(n>0&&IS_HIGH_SURROGATE(localFiles[i][n-1]))--n;
  wmemcpy(localTitles[i],localFiles[i],n);localTitles[i][n]=0;
  if(localFiles[i][n]!=L'.')wcscpy(localTitles[i]+n,L"...");
 }
 fprintf(stderr,"[custom] %d tracks\n",fileCount);
}
static const wchar_t *trackTitle(int id){
 if(id<0||id>=fileCount+15)return L"Off";
 return id<15?songs[id]:localTitles[id-15];
}
static int radioLive(void){
 if(split_id==2)return pair->onAir-1;
 return localTrack>=0?localTrack:playing();
}
static int trackNotice=-1,announced=-1;
/* Race music starts in the countdown before controls go live. */
static int radioCountdown(void){
 unsigned mode=rd32(GVA(0x8303cf4));
 return mode==13||mode==14;
}
static void tuneTrack(int id){
 if((!inRace()&&!(id>=15&&radioCountdown()))||id< -1||id>=fileCount+15)return;
 if(split_id==2){InterlockedExchange(&pair->station,id+2);return;}
 if(id>=15){
  radioError=0;
  wchar_t file[1024];swprintf(file,1024,L"%ls%ls",libraryRoot,localFiles[id-15]);
  if(!or2_local_start(file)){radioError=1;return;}
  announced=-1;localTrack=id;or2_request=-1;trackNotice=-1;
 }else{
  if(localTrack>=0)or2_local_start(NULL);
  localTrack=-1;trackNotice=id;or2_request=id<0?15:id;
 }
 if(getenv("OR2_PROBE"))fprintf(stderr,"[custom] request %d seat %d\n",id,split_id);
}
/* Keep each arcade bank's seven songs, plus the local library.
   A host file never becomes a guest song index. Start it at race entry. */
static int queuedLocal=-1;
static int pickFromBank(unsigned tile,int count,unsigned entropy,int last){
 int base=tile==15?7:0;
 int skip=last>=base&&last<base+7?last-base:last>=15&&last<15+count?last-15+7:-1;
 int i=entropy%(7+count-(skip>=0));
 if(skip>=0&&i>=skip)i++;
 return i<7?base+i:15+i-7;
}
unsigned or2_pick_song(unsigned tile,unsigned stock){
 static int last=-1;
 queuedLocal=-1;
 if(split_id==2||(tile!=7&&tile!=15))return stock;
 LARGE_INTEGER t;QueryPerformanceCounter(&t);
 unsigned x=t.LowPart^t.HighPart^(GetCurrentProcessId()*2654435761u);
 x^=x>>16;x*=0x7feb352du;x^=x>>15;
 last=pickFromBank(tile,fileCount,x,last);
 if(getenv("OR2_PROBE"))fprintf(stderr,"[radio] random tile %u selected %d library %d\n",tile,last,fileCount);
 if(last<15)return (unsigned)last;
 queuedLocal=last;
 return stock; /* keep an arcade fallback if the decoder fails */
}
static void radioTick(void){
 if(split_id==2)return;
 if(queuedLocal>=15){
  unsigned mode=rd32(GVA(0x8303cf4));
  if(inRace()||radioCountdown()){int picked=queuedLocal;queuedLocal=-1;tuneTrack(picked);}
  else if(mode<10||mode>15)queuedLocal=-1;
 }
 if(pair){
  LONG cmd=InterlockedExchange(&pair->station,0);if(cmd)tuneTrack(cmd-2);
 }
 if(!inRace()&&!radioCountdown()){
  if(localTrack>=0)or2_local_start(NULL);
  localTrack=-1;failCount=0;trackNotice=-1;or2_request=-1;
 }else if(localTrack>=0){
  
  int status=or2_local_state();
  if(status==0)announced=-1;
  if(status==1){
   if(inRace()&&announced!=localTrack){trackNotice=announced=localTrack;}
   failCount=radioError=0;
  }else if(status!=0){
   announced=-1;
   if(status<0&&++failCount>=fileCount){
    or2_local_start(NULL);localTrack=-1;failCount=0;radioError=1;
    fprintf(stderr,"[custom] no readable local track, returning to game audio\n");
   }else tuneTrack(15+(localTrack-15+1)%fileCount);
  }
 }
 if(pair)InterlockedExchange(&pair->onAir,radioLive()+1);
}
