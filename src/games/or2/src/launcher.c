#define SDL_MAIN_HANDLED
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <SDL.h>
#include <stdio.h>
#include <wchar.h>
static int probe;
static const wchar_t *title=L"OutRun 2 SP";
static int warn(const wchar_t *s){
 if(!probe)MessageBoxW(NULL,s,title,MB_ICONWARNING|MB_OK);
 return 1;
}
#include "../../../portable_path.h"
static SdxRoot localRoot;
static void releaseRoot(void){sdxClose(&localRoot);}
#include "drivers.h"
#include "start_menu.h"
/* 75 is the graphics restart handled by the single-player script.
   76 returns to this still-running launcher from either view. */
enum { SHOW_START_MENU=76 };
static int runSession(int action){
 const wchar_t *base=localRoot.path;
 wchar_t exe[MAX_PATH],cwd[MAX_PATH],name[120];
 swprintf(exe,MAX_PATH,L"%ls\\win64\\or2.exe",base);
 swprintf(cwd,MAX_PATH,L"%ls\\test\\disk0\\Jennifer",base);
 if(action==1){
   wchar_t sys[MAX_PATH],command[]=L"cmd.exe /d /c call \"Start OutRun 2 SP.cmd\"";
   GetSystemDirectoryW(sys,MAX_PATH);wcscat(sys,L"\\cmd.exe");
   PROCESS_INFORMATION pi={0};STARTUPINFOW si={0};si.cb=sizeof si;
   if(!CreateProcessW(sys,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,base,&si,&pi))return warn(L"Kunde inte starta Single Player.");
   CloseHandle(pi.hThread);while(WaitForSingleObject(pi.hProcess,250)==WAIT_TIMEOUT)collectSolo();
   collectSolo();loadGarage(1);
   DWORD status=1;GetExitCodeProcess(pi.hProcess,&status);CloseHandle(pi.hProcess);
   if(status==SHOW_START_MENU)return SHOW_START_MENU;
   return status?warn(L"Spelet avslutades oväntat. Se runtime.log."):0;
 }
 SetEnvironmentVariableW(L"OR2_VERTICAL",vertical?L"1":NULL);
 SetEnvironmentVariableW(L"OR2_KEYBOARD",keyboard?L"1":NULL);
 HANDLE job=CreateJobObjectW(NULL,NULL);
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim={0};
 lim.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
 if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&lim,sizeof lim))return warn(L"Kunde inte skapa en lokal spelsession.");
 swprintf(name,120,L"Local\\OR2Pair_%lu_%llu",GetCurrentProcessId(),GetTickCount64());
 SetEnvironmentVariableW(L"OR2_PAIR",name);
 SetEnvironmentVariableW(L"LINDBERGH_WINDOW",vertical?L"1920x2160":L"3840x1080");
 SetEnvironmentVariableW(L"LINDBERGH_ARB_GLSL",L"0");
 SetEnvironmentVariableW(L"LINDBERGH_RAW_MOUSE",L"0");
 SetEnvironmentVariableW(L"LINDBERGH_UNPACED",L"0");
 SetEnvironmentVariableW(L"OR2_FULL",L"1");
 HANDLE children[2]={0};
 wchar_t testFrame[64]={0};
 if(probe)GetEnvironmentVariableW(L"OR2_MENU_TEST",testFrame,64);
 for(int i=0;i<2;i++){
   wchar_t nv[MAX_PATH],log[MAX_PATH],cmd[]=L"or2.exe Jennifer_VGA";
   swprintf(nv,MAX_PATH,L"%ls\\%lsversus-p%d.bin",base,probe?L"qaMenu\\":L"",i+1);
   swprintf(log,MAX_PATH,L"%ls\\%lsversus-p%d.log",base,probe?L"qaMenu\\":L"",i+1);
   SetEnvironmentVariableW(L"OR2_SEAT",i?L"2":L"1");
   SetEnvironmentVariableW(L"LINDBERGH_NVRAM",nv);
   if(probe)SetEnvironmentVariableW(L"OR2_MENU_TEST",*testFrame&&i==(getenv("OR2_TEST_P2")?1:0)?testFrame:NULL);
   if(!probe){
    wchar_t previous[MAX_PATH];
    int len=swprintf(previous,MAX_PATH,L"%ls\\versus-p%d.previous.log",base,i+1);
    if(len>0&&len<MAX_PATH)CopyFileW(log,previous,FALSE);
   }
   SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
   HANDLE file=CreateFileW(log,GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
   HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,NULL);
   STARTUPINFOW si={0};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
   si.hStdInput=input;si.hStdOutput=si.hStdError=file;
   PROCESS_INFORMATION pi={0};
   if(file==INVALID_HANDLE_VALUE||!CreateProcessW(exe,cmd,NULL,NULL,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW,NULL,cwd,&si,&pi)){
     CloseHandle(job);return warn(L"Kunde inte starta or2.exe. Kontrollera sökvägen och loggfilerna.");
   }
   CloseHandle(file);CloseHandle(input);
   if(!AssignProcessToJobObject(job,pi.hProcess)||ResumeThread(pi.hThread)==(DWORD)-1){
     TerminateProcess(pi.hProcess,1);CloseHandle(job);return warn(L"Kunde inte starta båda vyerna.");
   }
   CloseHandle(pi.hThread);children[i]=pi.hProcess;
 }
 DWORD first=WaitForMultipleObjects(2,children,FALSE,INFINITE);
 DWORD code=1;
 if(first<2){
   GetExitCodeProcess(children[first],&code);
   /* The peer may finish first with exit code zero. Inspect both. */
   DWORD other=0;
   if(WaitForSingleObject(children[1-first],5000)==WAIT_OBJECT_0){
      GetExitCodeProcess(children[1-first],&other);
      if(other==SHOW_START_MENU||!code)code=other;
   }
 }
 CloseHandle(job);
 WaitForMultipleObjects(2,children,TRUE,5000);
 CloseHandle(children[0]);CloseHandle(children[1]);
 if(code==77&&collectPair())return SHOW_START_MENU;
 if(code==SHOW_START_MENU)return SHOW_START_MENU;
 if(code&&code!=74)return warn(L"Spelet avslutades oväntat. Se versus-p1.log och versus-p2.log i Recomp.");
 return 0;
}

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE prev,LPWSTR args,int show){
 probe=GetEnvironmentVariableW(L"OR2_PROBE",NULL,0)&&GetEnvironmentVariableW(L"LINDBERGH_HIDDEN",NULL,0);
 if(!sdxOpen(&localRoot,2))return warn(L"Could not open Local. Check access to the Windows temporary folder.");
 atexit(releaseRoot);
 /* SDL and the graphics driver inspect the image path themselves. Start
    through the short name before loading a profile or taking the mutex. */
 if(localRoot.link){
   wchar_t exe[MAX_PATH],line[]=L"OutRun-Launcher.exe --short-root";
   swprintf(exe,MAX_PATH,L"%ls\\win64\\OutRun-Launcher.exe",localRoot.path);
   STARTUPINFOW si={0};si.cb=sizeof si;
   PROCESS_INFORMATION pi={0};
   if(!wcscmp(args,L"--short-root")||
      !CreateProcessW(exe,line,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,localRoot.path,&si,&pi))
     return warn(L"Cannot start the menu from the local game folder.");
   CloseHandle(pi.hThread);
   DWORD code=1;
   if(WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
   CloseHandle(pi.hProcess);return (int)code;
 }
 HANDLE guard=CreateMutexW(NULL,FALSE,L"Local\\OR2SP_SplitScreen_Guard");
 if(!guard||GetLastError()==ERROR_ALREADY_EXISTS)return warn(L"OutRun 2 SP körs redan.");
 if(!loadGarage(0))return warn(L"Kunde inte öppna profilmappen.");
 SetEnvironmentVariableW(L"OR2_LAUNCHED",L"1");
 wchar_t nvram[1024]={0},trigger[64]={0};
 GetEnvironmentVariableW(L"LINDBERGH_NVRAM",nvram,1024);
 GetEnvironmentVariableW(L"OR2_MENU_TEST",trigger,64);
 for(;;){
   /* Do not leak cabinet identity, pad ownership or a versus save into solo. */
   const wchar_t *keys[]={L"OR2_PAIR",L"OR2_SEAT",L"OR2_VERTICAL",L"OR2_KEYBOARD",L"OR2_FULL",NULL};
   for(int i=0;keys[i];i++)SetEnvironmentVariableW(keys[i],NULL);
   SetEnvironmentVariableW(L"LINDBERGH_NVRAM",*nvram?nvram:NULL);
   SetEnvironmentVariableW(L"OR2_MENU_TEST",*trigger?trigger:NULL);
   int action=menu();
   if(action<0)return warn(L"Kunde inte öppna startmenyn.");
   if(!action||action==86)return action;
   if(!openSheet())return warn(L"Kunde inte öppna resultatlistan.");
   int result=runSession(action);
   UnmapViewOfFile(sheet);CloseHandle(sheetHandle);sheet=NULL;
   SetEnvironmentVariableW(L"OR2_SHEET",NULL);
   if(saveFailed)warn(L"Kunde inte spara förarprofilerna. Kontrollera ledigt utrymme.");
   if(probe){
     FILE *f=fopen("return-test.log","a");
     if(f){fprintf(f,"launcher %lu mode %d result %d\n",GetCurrentProcessId(),action,result);fclose(f);}
   }
   if(result!=SHOW_START_MENU)return result;
 }
}
