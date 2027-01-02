/* Native entry point. The .NET Framework loader itself can fail before Main
   for a long image name. Run the managed guide through the same short root
   as the launcher and keep the junction alive until all its work is done. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include "portable_path.h"
#include <stdio.h>
#include <shobjidl.h>

static int fail(const WCHAR *args,const WCHAR *message){
    if(!*args||!wcscmp(args,L"--setup"))MessageBoxW(NULL,message,L"SDX Portable",MB_OK|MB_ICONWARNING);
    else fwprintf(stderr,L"%ls\n",message);
    return 1;
}

/* Explorer may refuse to invoke a deeply nested EXE. An extra copy of
   Start.exe can live on the desktop and use the real installation. */
static int chooseKit(WCHAR *folder){
    HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if(FAILED(hr))return -1;
    IFileOpenDialog *dialog=NULL;
    IShellItem *item=NULL;
    PWSTR name=NULL;
    hr=CoCreateInstance(&CLSID_FileOpenDialog,NULL,CLSCTX_INPROC_SERVER,&IID_IFileOpenDialog,(void**)&dialog);
    if(SUCCEEDED(hr))hr=IFileOpenDialog_SetOptions(dialog,FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
    if(SUCCEEDED(hr))hr=IFileOpenDialog_SetTitle(dialog,L"Choose your SDX folder containing SetupHost.exe");
    if(SUCCEEDED(hr))hr=IFileOpenDialog_Show(dialog,NULL);
    if(SUCCEEDED(hr))hr=IFileOpenDialog_GetResult(dialog,&item);
    if(SUCCEEDED(hr))hr=IShellItem_GetDisplayName(item,SIGDN_FILESYSPATH,&name);
    if(SUCCEEDED(hr)&&name&&wcslen(name)<SDX_WIDE)wcscpy(folder,name);
    if(name)CoTaskMemFree(name);
    if(item)IShellItem_Release(item);
    if(dialog)IFileOpenDialog_Release(dialog);
    CoUninitialize();
    if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return 0;
    return *folder?1:-1;
}

static int selectRoot(SdxRoot *out,WCHAR **args){
    WCHAR host[MAX_PATH],*tail=*args;
    int cli=!wcsncmp(tail,L"--folder ",9);
    if(!cli){
        if(!sdxOpen(out,1))return -1;
        swprintf(host,MAX_PATH,L"%ls\\SetupHost.exe",out->path);
        if(*tail||GetFileAttributesW(host)!=INVALID_FILE_ATTRIBUTES)return 1;
        sdxClose(out);
    }
    WCHAR *path=calloc(SDX_WIDE*2,sizeof(WCHAR));
    if(!path)return -1;
    int ok=-1;
    if(cli){
        tail+=9;while(*tail==L' ')tail++;
        int quoted=*tail==L'"';if(quoted)tail++;
        WCHAR *end=wcschr(tail,quoted?L'"':L' ');
        if(!end&&quoted)goto done;
        if(!end)end=tail+wcslen(tail);
        if(end<=tail||end-tail>=SDX_WIDE)goto done;
        wmemcpy(path,tail,(size_t)(end-tail));
        tail=end+quoted;while(*tail==L' ')tail++;
        *args=tail;
    }else{
        ok=chooseKit(path);
        if(ok<=0)goto done;
    }
    size_t len=wcslen(path);
    while(len>3&&path[len-1]==L'\\')path[--len]=0;
    ok=sdxFromFolder(out,path,path+SDX_WIDE)?1:-1;
    if(ok==1){
        swprintf(host,MAX_PATH,L"%ls\\game.lock",out->path);
        if(GetFileAttributesW(host)==INVALID_FILE_ATTRIBUTES){sdxClose(out);ok=-1;}
    }
done:
    free(path);
    return ok;
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR args,int show){
    SdxRoot root={0};
    const WCHAR *original=args;
    int selected=selectRoot(&root,&args);
    if(selected<=0)return selected==0?0:fail(original,L"Choose a local SDX folder containing SetupHost.exe and game.lock. Check access to the Windows temporary folder.");
    WCHAR host[MAX_PATH];
    swprintf(host,MAX_PATH,L"%ls\\SetupHost.exe",root.path);
    size_t size=wcslen(args)+24;
    WCHAR *line=calloc(size,sizeof(WCHAR));
    if(!line){sdxClose(&root);return 1;}
    swprintf(line,size,L"SetupHost.exe %ls",args);
    STARTUPINFOW si={0};si.cb=sizeof si;
    if(GetStdHandle(STD_OUTPUT_HANDLE)||GetStdHandle(STD_ERROR_HANDLE)){
        si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);
        si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    }
    PROCESS_INFORMATION pi={0};
    DWORD status=1;
    DWORD length=GetCurrentDirectoryW(0,NULL);
    BOOL ok=CreateProcessW(host,line,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,
                          length&&length<MAX_PATH?NULL:root.path,&si,&pi);
    free(line);
    if(ok){
        CloseHandle(pi.hThread);
        if(WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)
            GetExitCodeProcess(pi.hProcess,&status);
        CloseHandle(pi.hProcess);
    }
    sdxClose(&root);
    return ok?(int)status:fail(original,L"Could not start SetupHost.exe. Keep both programs together in the extracted SDX folder.");
}
