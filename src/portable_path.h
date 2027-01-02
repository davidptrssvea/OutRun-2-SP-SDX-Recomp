/* Keep the path seen by the legacy toolchain and game short and ANSI-safe.
   The user's files stay in the real directory. A temporary NTFS junction is
   held by one non-inheritable delete-on-close handle for this process only. */
#ifndef SDX_PORTABLE_PATH
#define SDX_PORTABLE_PATH
#include <windows.h>
#include <winioctl.h>
#include <objbase.h>
#include <wchar.h>
#include <stdlib.h>

enum { SDX_WIDE=32768, SDX_SHORT=80 };
typedef struct {
    WCHAR path[SDX_SHORT+1];
    HANDLE link;
} SdxRoot;

static int sdxPlain(const WCHAR *s){
    if(!s[0] || wcslen(s)>SDX_SHORT || s[1]!=L':' || s[2]!=L'\\')return 0;
    for(;*s;s++)if(*s>127 || *s==L'%' || *s==L'!')return 0;
    return 1;
}

static void sdxClose(SdxRoot *root){
    if(root->link){CloseHandle(root->link);root->link=NULL;}
}

/* The four offsets and lengths in a mount point are byte counts. */
typedef struct {
    DWORD tag;
    WORD size,reserved,subOffset,subBytes,printOffset,printBytes;
    WCHAR names[(MAXIMUM_REPARSE_DATA_BUFFER_SIZE-16)/sizeof(WCHAR)];
} SdxMount;

static int sdxLink(SdxRoot *out,const WCHAR *target,WCHAR *temp){
    WCHAR shortTemp[SDX_SHORT+1];
    DWORD n=GetShortPathNameW(temp,shortTemp,SDX_SHORT+1);
    if(n && n<=SDX_SHORT && sdxPlain(shortTemp))temp=shortTemp;
    if(!sdxPlain(temp))return 0;
    GUID id;
    if(FAILED(CoCreateGuid(&id)))return 0;
    int len=swprintf(out->path,SDX_SHORT+1,L"%ls%lsSDX-%08lx%04x%04x",temp,
                     temp[wcslen(temp)-1]==L'\\'?L"":L"\\",id.Data1,(unsigned)id.Data2,(unsigned)id.Data3);
    if(len<0||len>SDX_SHORT)return 0;
    SdxMount point={0};
    size_t chars=wcslen(target)+4;
    if(chars+2>sizeof(point.names)/sizeof(WCHAR))return 0;
    point.tag=IO_REPARSE_TAG_MOUNT_POINT;
    point.subBytes=(WORD)(chars*sizeof(WCHAR));
    point.printOffset=point.subBytes+2;
    point.size=8+point.printOffset+2;
    wcscpy(point.names,L"\\??\\");wcscat(point.names,target);
    if(!CreateDirectoryW(out->path,NULL))return 0;
    HANDLE h=CreateFileW(out->path,GENERIC_WRITE|DELETE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         NULL,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS|
                         FILE_FLAG_DELETE_ON_CLOSE,NULL);
    if(h==INVALID_HANDLE_VALUE){RemoveDirectoryW(out->path);return 0;}
    DWORD bytes=0;
    if(!DeviceIoControl(h,FSCTL_SET_REPARSE_POINT,&point,8+point.size,NULL,0,&bytes,NULL)){
        CloseHandle(h);return 0;
    }
    out->link=h;
    return 1;
}

static int sdxFromFolder(SdxRoot *out,const WCHAR *path,WCHAR *temp){
    int ok=0;
    DWORD n;
    if(!wcsncmp(path,L"\\\\?\\",4))path+=4;
    if(wcslen(path)<4||path[1]!=L':'||path[2]!=L'\\')return 0;
    if(sdxPlain(path)){wcscpy(out->path,path);return 1;}
    n=GetTempPathW(SDX_WIDE,temp);
    if(n&&n<SDX_WIDE)ok=sdxLink(out,path,temp);
    if(!ok){
        n=GetWindowsDirectoryW(temp,SDX_WIDE);
        if(n&&n<SDX_WIDE-6){wcscat(temp,L"\\Temp");ok=sdxLink(out,path,temp);}
    }
    return ok;
}

static int sdxOpen(SdxRoot *out,int parents){
    WCHAR *buf=(WCHAR*)calloc(SDX_WIDE*2,sizeof(WCHAR));
    if(!buf)return 0;
    WCHAR *path=buf,*temp=buf+SDX_WIDE;
    int ok=0;
    DWORD n=GetModuleFileNameW(NULL,path,SDX_WIDE);
    if(!n||n>=SDX_WIDE)goto done;
    if(!wcsncmp(path,L"\\\\?\\",4))path+=4;
    if(wcslen(path)<4||path[1]!=L':'||path[2]!=L'\\')goto done;
    for(int k=0;k<parents;k++){
        WCHAR *slash=wcsrchr(path,L'\\');
        if(!slash||slash<=path+2)goto done;
        *slash=0;
    }
    ok=sdxFromFolder(out,path,temp);
done:
    free(buf);
    return ok;
}
#endif
