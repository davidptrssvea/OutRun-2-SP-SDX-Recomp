/* How the game is shown: flat, side by side for a 3D screen, or in a headset.
   The runtime learns it from the environment as it starts. Start-3D.cmd and
   Start-VR.cmd ask for theirs the same way, and are heeded until another is
   picked here; a plain start takes the last one picked. */
enum { SHOW_FLAT, SHOW_SIDES, SHOW_HEADSET, SHOW_MODES };
static int shown;
static wchar_t shownPath[MAX_PATH];
static void displayUse(int mode){
 SetEnvironmentVariableW(L"LINDBERGH_STEREO",mode?L"1":NULL);
 SetEnvironmentVariableW(L"OR2_VR",mode==SHOW_HEADSET?L"1":NULL);
}
static int displayAsked(const wchar_t *name){
 wchar_t v[16]={0};
 return GetEnvironmentVariableW(name,v,16)&&*v&&*v!=L'0';
}
static void displayLoad(void){
 DWORD n=GetModuleFileNameW(NULL,shownPath,MAX_PATH);
 if(!n||n>MAX_PATH-24)*shownPath=0;
 else{*wcsrchr(shownPath,L'\\')=0;wcscat(shownPath,L"\\..\\display-mode.txt");}
 shown=SHOW_FLAT;
 FILE *f=*shownPath?_wfopen(shownPath,L"r"):NULL;
 if(f){int v;if(fscanf(f,"%d",&v)==1&&v>=0&&v<SHOW_MODES)shown=v;fclose(f);}
 if(displayAsked(L"LINDBERGH_STEREO"))shown=displayAsked(L"OR2_VR")?SHOW_HEADSET:SHOW_SIDES;
}
static void displayPick(int step){
 shown=(shown+SHOW_MODES+step)%SHOW_MODES;
 FILE *f=*shownPath?_wfopen(shownPath,L"w"):NULL;
 if(f){fprintf(f,"%d\n0 flat, 1 side by side, 2 headset\n",shown);fclose(f);}
}
