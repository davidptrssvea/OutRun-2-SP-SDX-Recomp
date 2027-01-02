/* Driver data belongs to the launcher. No access to arcade save memory. */
#include "../../../lindberghrecomp/src/runtime/or2_finish.h"
enum { DRIVERS=8, CARS=10, LETTERS=12 };
typedef struct {
 wchar_t name[LETTERS+1];
 unsigned races,wins,cups,peak,car[CARS];
 double km;
} Driver;
typedef struct { DWORD version; int pick[2]; Driver driver[DRIVERS]; } Garage;
static Garage garage;
static wchar_t garagePath[MAX_PATH];
static int readOnly,saveFailed,history,again;
static double oldKm;
static unsigned oldRuns,oldPeak,oldScore;
static const wchar_t *models[CARS]={L"F50",L"Enzo",L"360 Spider",L"F40",L"Testarossa",L"288 GTO",L"512 BB",L"Dino",L"Daytona",L"250 GTO"};
static Driver *seat(int i){return garage.driver+garage.pick[i];}
static const wchar_t *favorite(const Driver *p){
 unsigned n=0;const wchar_t *s=L"—";
 for(int i=0;i<CARS;i++)if(p->car[i]>n){n=p->car[i];s=models[i];}
 return s;
}
static unsigned badges(const Driver *p){
 return (p->races>0)|((p->peak>=300)<<1)|((p->km>=100)<<2)|((p->wins>0)<<3)|((p->cups>0)<<4)|((p->wins>=10)<<5);
}
static void saveGarage(void){
 if(readOnly)return;
 wchar_t tmp[MAX_PATH+8];swprintf(tmp,MAX_PATH+8,L"%ls.tmp",garagePath);
 HANDLE h=CreateFileW(tmp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
 saveFailed=1;
 if(h==INVALID_HANDLE_VALUE)return;
 DWORD n=0;
 int ok=WriteFile(h,&garage,sizeof garage,&n,NULL)&&n==sizeof garage&&FlushFileBuffers(h);
 if(CloseHandle(h)&&ok&&MoveFileExW(tmp,garagePath,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))saveFailed=0;
 else DeleteFileW(tmp);
}
static int loadGarage(int historyOnly){
 wchar_t dir[MAX_PATH],path[MAX_PATH];
 wcscpy(dir,localRoot.path);
 if(probe)wcscat(dir,L"\\qaMenu");
 swprintf(path,MAX_PATH,L"%ls\\OutRun.ini.records",dir);
 FILE *f=_wfopen(path,L"r");
 if(f){
   unsigned b,c;
   history=fscanf(f,"OR2-1 %u %u %u %u %u %lf",&oldScore,&b,&c,&oldRuns,&oldPeak,&oldKm)==6;
   fclose(f);
 }
 if(historyOnly)return 1;
 swprintf(garagePath,MAX_PATH,L"%ls\\Drivers.dat",dir);
 garage.version=0x3544524f;garage.pick[1]=1;
 for(int i=0;i<DRIVERS;i++)swprintf(garage.driver[i].name,LETTERS+1,L"Driver %d",i+1);
 f=_wfopen(garagePath,L"rb");
 if(!f){readOnly=GetFileAttributesW(garagePath)!=INVALID_FILE_ATTRIBUTES;return 1;}
 Garage g;
 int ok=fread(&g,sizeof g,1,f)==1&&fgetc(f)==EOF&&g.version==garage.version&&
   (unsigned)g.pick[0]<DRIVERS&&(unsigned)g.pick[1]<DRIVERS&&g.pick[0]!=g.pick[1];
 fclose(f);
 for(int i=0;ok&&i<DRIVERS;i++){
   Driver *p=g.driver+i;
   ok=p->name[0]&&!p->name[LETTERS]&&p->km>=0&&p->km<1e10&&p->peak<=600&&p->wins<=p->races&&p->cups<=p->wins;
 }
 if(ok)garage=g;else readOnly=1;
 return 1;
}
static struct {
 int target,score[2],winner,done,show,leg;
 RaceLane result[2];
 unsigned unlocked[2];
} cup;
static void newCup(int target){
 memset(&cup,0,sizeof cup);cup.target=target;
}
static void logRace(int i,RaceLane r,int win,int champion){
 Driver *p=seat(i);unsigned before=badges(p);
 p->races++;p->km+=r.km;
 if(r.peak>p->peak)p->peak=r.peak;
 if(r.car<CARS)p->car[r.car]++;
 p->wins+=win;p->cups+=champion;
 cup.unlocked[i]=badges(p)&~before;
}
/* A lone finisher beats a timeout. Two finishers require confirmed,
   distinct local ranks. A tie, broken link or double DNF never scores. */
static int verdict(RaceLane a,RaceLane b){
 if(!a.linked||!b.linked||a.slot>=2||b.slot>=2||a.slot==b.slot)return -1;
 if(a.goal!=b.goal)return a.goal?0:1;
 if(!a.goal||!a.decided||!b.decided||a.rank>1||b.rank>1||a.rank==b.rank)return -1;
 return a.rank<b.rank?0:1;
}
static RaceSheet *sheet;
/* Keep the named section handle alive until both clients have opened it. */
static HANDLE sheetHandle;
static int openSheet(void){
 static unsigned seq;
 wchar_t name[96];
 swprintf(name,96,L"Local\\OR2Finish_%lu_%llu_%u",GetCurrentProcessId(),GetTickCount64(),++seq);
 HANDLE h=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof *sheet,name);
 if(!h)return 0;
 if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(h);return 0;}
 sheet=MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof *sheet);
 if(!sheet){CloseHandle(h);return 0;}
 sheetHandle=h;
 sheet->target=cup.target;sheet->again=again;
 for(int i=0;i<2;i++){
   sheet->score[i]=cup.score[i];wcscpy(sheet->names[i],seat(i)->name);
 }
 if(!SetEnvironmentVariableW(L"OR2_SHEET",name)){UnmapViewOfFile(sheet);CloseHandle(h);sheet=NULL;return 0;}
 return 1;
}
static void collectSolo(void){
 RaceLane *r=&sheet->lane[0];
 if(InterlockedCompareExchange(&r->ready,2,1)!=1)return;
 logRace(0,*r,r->goal!=0,0);
 InterlockedExchange(&r->ready,0);saveGarage();
}
/* A second consume of this sheet is impossible, even after a rematch. */
static int collectPair(void){
 RaceLane *r=sheet->lane;
 if(InterlockedCompareExchange(&r[1].ready,1,1)!=1||InterlockedCompareExchange(&r[0].ready,2,1)!=1)return 0;
 cup.winner=verdict(r[0],r[1]);cup.show=1;
 cup.leg=cup.score[0]+cup.score[1]+1;
 if(cup.winner>=0)cup.done=++cup.score[cup.winner]>=cup.target;
 for(int i=0;i<2;i++){
   cup.result[i]=r[i];
   logRace(i,r[i],cup.winner==i,cup.done&&cup.target>1&&cup.winner==i);
 }
 saveGarage();return 1;
}
