// Portable setup for the SDX 1.003 desktop port. .NET Framework 4.8.
using System;
using System.IO;
using System.Text;
using System.Collections.Generic;
using System.Linq;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;
using System.Drawing;
using System.Drawing.Drawing2D;

[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]

[assembly: System.Reflection.AssemblyInformationalVersion(Kit.Version)]
static class Kit {
 internal const string Version="0.8.0-rc9";
 internal static readonly string Host=AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
 internal static readonly string Root=Releases.Home(Host,Version);
 internal static string Bundle=Host;
 internal static readonly string Data=Path.Combine(Root,"Local"), Bin=Path.Combine(Data,"win64"),
    Game=Path.Combine(Data,@"test\disk0\Jennifer"), Ini=Path.Combine(Data,"OutRun.ini"),
    Installer=Path.Combine(Data,"portable.version"), Menu=Path.Combine(Bin,"OutRun-Launcher.exe"),
    Backup=Path.Combine(Data,"Backups"), Monitor=Path.Combine(Data,"display.txt");
 internal static Action<string> Status=delegate{};
 internal static int Number(string path,int def){
    int n;return File.Exists(path)&&int.TryParse(File.ReadAllText(path),out n)?n:def;
 }
 static readonly string[] Native={"or2.exe","OutRun-Launcher.exe","glew32.dll","SDL2.dll",
    "libgcc_s_seh-1.dll","libopenal-1.dll","libstdc++-6.dll","libwinpthread-1.dll","libz-1.dll"};
 static readonly string Single=Path.Combine(Data,"Start OutRun 2 SP.cmd");
 static IEnumerable<string> Required(){
    foreach(var name in Native)yield return Path.Combine(Bin,name);
    yield return Single;
    yield return Path.Combine(Game,"Jennifer_VGA");
    yield return Ini;
 }
 internal static bool Ready { get {return File.Exists(Installer)&&File.ReadAllText(Installer)==Version&&Required().All(File.Exists);} }
 internal static string Issue(){
    if(!File.Exists(Installer))return "";
    if(File.ReadAllText(Installer)!=Version)return "Upgrade available. Leave the folder blank to reuse the local copy.";
    string absent=Required().FirstOrDefault(f=>!File.Exists(f));
    if(absent==null)return "";
    return "Missing "+Path.GetFileName(absent)+". "+(absent.StartsWith(Game)?"Select the original dump to repair.":"Choose Rebuild to repair the installation.");
 }
 internal static void Graphics(){
    Run(Path.Combine(Bin,"or2.exe"),"Jennifer_VGA --graphics",Game);
 }
 internal static void Doctor(){
    CheckRoot();
    Require(File.Exists(Installer),"No local installation. Use Build & install first.");
    Require(Ready,Issue());
    PlainTree(Bin);Verify(Game,null,false);
    Run(Path.Combine(Bin,"or2.exe"),"Jennifer_VGA --check-profile",Game);
    Graphics();
    Status("Verified game files, runtime, settings and graphics driver.");
 }
 internal static string Hash(string file){
    using(var stream=File.OpenRead(file))return Hash(stream);
 }
 internal static string Hash(Stream stream){
    using(var h=SHA256.Create())
        return BitConverter.ToString(h.ComputeHash(stream)).Replace("-","").ToLowerInvariant();
 }
 static void Require(bool good,string message){if(!good)throw new IOException(message);}
 static string Child(string dir,string relative){
    relative=relative.Replace('/','\\');
    Require(!Path.IsPathRooted(relative)&&!relative.Split('\\').Any(s=>s==".."||s==".")&&relative.IndexOf(':')<0,"Invalid relative path.");
    string f=Path.GetFullPath(Path.Combine(dir,relative));
    Require(f.StartsWith(dir.TrimEnd('\\')+"\\",StringComparison.OrdinalIgnoreCase),"Invalid relative path.");
    return f;
 }
 internal static void Plain(string file){
    if(Directory.Exists(file)||File.Exists(file))
      Require((File.GetAttributes(file)&FileAttributes.ReparsePoint)==0,"Use regular files and folders. Link found at "+file);
 }
 internal static void PlainTree(string dir){
    if(!Directory.Exists(dir))return;
    Plain(dir);
    foreach(var f in Directory.EnumerateFileSystemEntries(dir)){
      Plain(f);if(Directory.Exists(f))PlainTree(f);
    }
 }
 static void Clean(string dir){
    if(Directory.Exists(dir)){
      Require(Path.GetFullPath(dir).StartsWith(Data+"\\work-",StringComparison.OrdinalIgnoreCase),"Unexpected work path");
      PlainTree(dir);
      foreach(string f in Directory.EnumerateFiles(dir,"*",SearchOption.AllDirectories))
        if((File.GetAttributes(f)&FileAttributes.ReadOnly)!=0)File.SetAttributes(f,FileAttributes.Normal);
      Directory.Delete(dir,true);
    }
 }
 internal static void Save(string path,string value){
    string tmp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
    File.WriteAllText(tmp,value,new UTF8Encoding(false));
    try{if(File.Exists(path))File.Replace(tmp,path,null);else File.Move(tmp,path);}
    finally{if(File.Exists(tmp))File.Delete(tmp);}
 }
 internal static void CheckRoot(){
    Require(Environment.Is64BitOperatingSystem&&Environment.Is64BitProcess,"Requires x64 Windows.");
    Require(!Root.StartsWith(@"\\"),"Use a local folder for the SDX kit.");
    Plain(Data);Plain(Ini);Plain(Monitor);Plain(Backup);Plain(Bin);Plain(Path.Combine(Data,"test"));Plain(Path.Combine(Data,@"test\disk0"));Plain(Game);Plain(Path.Combine(Data,"test","disk1"));
 }
 // Compare real directories even when Start.exe has opened the kit via a
 // temporary junction. Keep the existing source/Local separation checks.
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
 static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFileW(string path,uint access,uint share,
     IntPtr security,uint disposition,uint flags,IntPtr template);
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
 static extern uint GetFinalPathNameByHandleW(Microsoft.Win32.SafeHandles.SafeFileHandle handle,
     StringBuilder path,uint size,uint flags);
 static string RealDir(string path){
    string full=InputPath(path);
    using(var handle=CreateFileW(full,0,7,IntPtr.Zero,3,0x02000000,IntPtr.Zero)){
      var result=new StringBuilder(32768);
      uint n=handle.IsInvalid?0:GetFinalPathNameByHandleW(handle,result,(uint)result.Capacity,0);
      Require(n>0&&n<result.Capacity,"Cannot determine the folder location. Check permissions.");
      string name=result.ToString().TrimEnd('\\');
      return name.StartsWith(@"\\?\UNC\",StringComparison.OrdinalIgnoreCase)?@"\\"+name.Substring(8):
             name.StartsWith(@"\\?\")?name.Substring(4):name;
    }
 }
 static string InputPath(string path){
    string full=Path.GetFullPath(path.Replace('/','\\'));
    if(full.StartsWith(@"\\?\"))return full;
    return full.StartsWith(@"\\")?@"\\?\UNC\"+full.Substring(2):@"\\?\"+full;
 }
 internal static string Find(string path){
    Require(!String.IsNullOrWhiteSpace(path),"Choose your own extracted dump.");
    path=InputPath(path.Trim().Trim('"'));
    if(File.Exists(path)&&Path.GetFileName(path).Equals("Jennifer_VGA",StringComparison.OrdinalIgnoreCase))path=Path.GetDirectoryName(path);
    foreach(string sub in new[]{"","Jennifer",@"disk0\Jennifer",@"or2g\disk0\Jennifer"}){
      string dir=Path.GetFullPath(Path.Combine(path,sub)).TrimEnd('\\');
      if(!File.Exists(Path.Combine(dir,"Jennifer_VGA")))continue;
      string actual=RealDir(dir)+"\\",kit=RealDir(Root)+"\\";
      Require(!kit.StartsWith(actual,StringComparison.OrdinalIgnoreCase)&&
              !actual.StartsWith(kit+"Local\\",StringComparison.OrdinalIgnoreCase),
              "Keep the kit outside the original game folder. Select the original dump, not Local.");
      Plain(dir);return dir;
    }
    throw new IOException(@"Missing Jennifer_VGA. Choose the extracted or2g, disk0 or Jennifer folder. A disc image or ZIP alone cannot be used.");
 }
 // SDX 1.003 uses LF or CRLF except for this one mixed shader. Line numbers
 // are one-based. Never decode the text or add a missing final newline.
 static readonly int[] MixedCrlf={50,58,65,85,86,87,88,89,90,91,92,93,94,95};
 static byte[] RestoreShader(string file,string rel,long size,string sha){
    if(!rel.StartsWith("shader/",StringComparison.Ordinal)||
       !(rel.EndsWith(".fp",StringComparison.Ordinal)||rel.EndsWith(".vp",StringComparison.Ordinal)||
         rel.EndsWith(".txt",StringComparison.Ordinal))||size<=0||size>65536)return null;
    byte[] input;
    using(var stream=File.OpenRead(file)){
      if(stream.Length*2<size||stream.Length>size*2)return null;
      using(var reader=new BinaryReader(stream))input=reader.ReadBytes((int)stream.Length);
    }
    var lf=new List<byte>(input.Length);
    for(int i=0;i<input.Length;i++){
      byte b=input[i];
      if(b==0)return null;
      if(b==13){
        if(i+1<input.Length&&input[i+1]==10)i++;
        b=10;
      }
      lf.Add(b);
    }
    if(lf.Count>size)return null;
    bool mixed=rel=="shader/vs/vs_test3.vp",crlf=lf.Count<size;
    using(var candidate=new MemoryStream((int)size)){
      int line=0;
      foreach(byte b in lf){
        if(b==10){
          line++;
          if(mixed?Array.IndexOf(MixedCrlf,line)>=0:crlf)candidate.WriteByte(13);
        }
        candidate.WriteByte(b);
      }
      candidate.Position=0;
      return candidate.Length==size&&Hash(candidate)==sha?candidate.ToArray():null;
    }
 }
 internal static string CheckSource(string input){
    int count=Verify(Find(input),null,true);
    return count==0?"Original files verified.":
      "Verified. Install will restore line endings in "+count+" shader file"+(count==1?"":"s")+
      " in the local copy. Your dump stays unchanged.";
 }
 // Source checks can preview a repair. An installed copy must match on disk.
 internal static int Verify(string dir,string dest,bool allowLineEndings){
    var rows=File.ReadAllLines(Path.Combine(Bundle,"game.lock"));
    int n=0,restored=0;
    foreach(string line in rows.OrderBy(x=>x.EndsWith(" Jennifer_VGA")?0:1)){
      string[] col=line.Split(new[]{' '},3);
      string rel=col[2],f=Child(dir,rel);
      for(string up=Path.GetDirectoryName(f);up.Length>dir.Length;up=Path.GetDirectoryName(up))Plain(up);
      Plain(f);
      Require(File.Exists(f),"Missing "+rel+". Restore the file from your original SDX dump and try again.");
      string copy=f;
      if(dest!=null){
        copy=Child(dest,rel);Directory.CreateDirectory(Path.GetDirectoryName(copy));File.Copy(f,copy);
        File.SetAttributes(copy,FileAttributes.Normal);
      }
      long size=Int64.Parse(col[1]);
      if(new FileInfo(copy).Length!=size||Hash(copy)!=col[0]){
        byte[] fixedBytes=allowLineEndings?RestoreShader(copy,rel,size,col[0]):null;
        Require(fixedBytes!=null,rel=="Jennifer_VGA"?"Unsupported revision. Select the unmodified SDX 1.003 Jennifer_VGA.":
          "Wrong file: "+rel+". "+(allowLineEndings?"Restore the original SDX 1.003 file.":"Select the original dump and rebuild to repair."));
        // File.Copy above creates a new staging file and refuses to overwrite.
        if(dest!=null){
          File.WriteAllBytes(copy,fixedBytes);
          Require(new FileInfo(copy).Length==size&&Hash(copy)==col[0],"Failed to verify restored shader: "+rel);
          Report("Restored shader line endings in staging: "+rel);
        }
        restored++;
      }
      n++;if(n%100==0||n==rows.Length)Status("Verified "+n+" / "+rows.Length+" files");
    }
    Require(n==2063,"Incomplete release manifest. Extract a fresh kit.");
    return restored;
 }
 internal static void Report(string line){
    lock(Data)File.AppendAllText(Path.Combine(Data,"setup.log"),line+Environment.NewLine);
 }
 static string Q(string s){return "\""+s+"\"";}
 sealed class MissingZstd : IOException {}
 internal static int Run(string file,string args,string cwd,Dictionary<string,string> extra=null){
    var info=new ProcessStartInfo(file,args){WorkingDirectory=cwd,UseShellExecute=false,CreateNoWindow=true,
     RedirectStandardOutput=true,RedirectStandardError=true};
    foreach(string name in info.EnvironmentVariables.Keys.Cast<string>().ToArray())
      if(name.StartsWith("OR2_")||name.StartsWith("LINDBERGH_")||name.StartsWith("HOTD4_")||name.StartsWith("PYTHON"))
         info.EnvironmentVariables.Remove(name);
    info.EnvironmentVariables["PATH"]=Environment.SystemDirectory+";"+Environment.GetFolderPath(Environment.SpecialFolder.Windows);
    if(extra!=null)foreach(var pair in extra)info.EnvironmentVariables[pair.Key]=pair.Value;
    using(var proc=new Process{StartInfo=info}){
      string graphicsError=null;
      bool missingZstd=false,revocationOffline=false;
      proc.ErrorDataReceived+=(s,e)=>{
        if(e.Data!=null && (e.Data.IndexOf("CRYPT_E_REVOCATION_OFFLINE",StringComparison.OrdinalIgnoreCase)>=0 ||
           e.Data.IndexOf("0x80092013",StringComparison.OrdinalIgnoreCase)>=0))revocationOffline=true;
        if(e.Data!=null && e.Data.IndexOf("zstd",StringComparison.OrdinalIgnoreCase)>=0 &&
           e.Data.IndexOf("unable to run program",StringComparison.OrdinalIgnoreCase)>=0)missingZstd=true;
      };
      DataReceivedEventHandler log=(s,e)=>{if(e.Data==null)return;Report(e.Data);
       if(e.Data.StartsWith("[graphics-error] "))graphicsError=e.Data.Substring(17);
       if(e.Data.StartsWith("Compiled ")||e.Data.StartsWith("Linking "))Status(e.Data);};
      proc.OutputDataReceived+=log;proc.ErrorDataReceived+=log;
      proc.Start();proc.BeginOutputReadLine();proc.BeginErrorReadLine();proc.WaitForExit();
      if(proc.ExitCode==5&&graphicsError!=null)throw new IOException(graphicsError);
      if(proc.ExitCode==4&&args.StartsWith("Jennifer_VGA --"))
         throw new IOException("Invalid OutRun.ini. Restore settings or move the file aside. Your file was kept.");
      if(proc.ExitCode!=0&&revocationOffline&&Path.GetFileName(file)=="curl.exe")
         throw new IOException("Windows could not reach a certificate revocation server (0x80092013). Run Prepare-Offline.cmd. If the error repeats, open Local\\Download-tools.html and follow the manual steps.");
      if(proc.ExitCode!=0&&missingZstd&&Path.GetFileName(file)=="tar.exe")throw new MissingZstd();
      if(file==Menu&&proc.ExitCode==86)return 86;
      Require(proc.ExitCode==0,Path.GetFileName(file)+" failed ("+proc.ExitCode+"). Check Local\\setup.log for details.");
      return 0;
    }
 }
 // Some Windows tar builds need an external zstd filter. Use a verified,
 // work-local executable only on those systems. Keep offline installs offline.
 static string PrepareZstd(string work,string cache,string tar){
    const string name=ZstdName;
    const string sha=ZstdSha;
    const string url=ZstdUrl;
    const string member="zstd-v1.6.0-win64/zstd.exe";
    Status("Windows tar needs Zstandard. Preparing the verified extractor.");
    if(cache!=null)Require(File.Exists(Child(InputPath(cache),name)),
       "Windows tar needs Zstandard. Add "+name+" to your offline package folder from "+url);
    string zip=Fetch(work,cache,name,sha,url);
    Run(tar,"-xf "+Q(zip)+" "+member,work);
    File.Delete(zip);
    return Child(work,member);
 }
 static string Fetch(string work,string cache,string name,string sha,string url){
    string path=Child(work,name);
    if(cache!=null){
      string source=Child(InputPath(cache),name);
      Require(File.Exists(source),"Missing "+name+" in the offline folder. Run Prepare-Offline.cmd again or move Offline away to use online setup.");
      Plain(source);File.Copy(source,path);
      File.SetAttributes(path,FileAttributes.Normal);
    }else if(!TryCached(path,name,sha))Run(Path.Combine(Environment.SystemDirectory,"curl.exe"),
       "-q -fsSL --proto =https --proto-redir =https --max-time 300 --retry 2 -o "+Q(path)+" "+Q(url),work);
    Require(Hash(path)==sha,"Package verification failed. Get a fresh copy of "+name);
    return path;
 }
 const string ZstdName="zstd-v1.6.0-win64.zip";
 const string ZstdSha="d1b4337932739f4dca65c9e98517d1dc6724d6f378dfff2ebb0ead81b9e6d4f2";
 const string ZstdUrl="https://github.com/meta/zstd/releases/download/v1.6.0/"+ZstdName;
 const string RepoUrl="https://repo.msys2.org/mingw/mingw64/";
 internal static readonly string Offline=Path.Combine(Root,"Offline");
 // Check the package archives only. Never invoke a system MSYS2 toolchain
 // or depend on its version. Fetch rechecks our private copy before use.
 static bool TryCached(string path,string name,string sha){
    foreach(string folder in new[]{Environment.GetEnvironmentVariable("SDX_PACKAGE_CACHE"),
                                @"C:\msys64\var\cache\pacman\pkg",@"D:\msys64\var\cache\pacman\pkg"}){
      if(String.IsNullOrWhiteSpace(folder)||!Directory.Exists(folder))continue;
      try{
        string from=Child(InputPath(folder),name);
        if(!File.Exists(from))continue;
        Plain(from);
        if(Hash(from)!=sha)continue;
        File.Copy(from,path);
        File.SetAttributes(path,FileAttributes.Normal);
        Report("Reused verified package "+name);
        return true;
      }catch(UnauthorizedAccessException){if(File.Exists(path))throw;}
       catch(IOException){if(File.Exists(path))throw;}
    }
    return false;
 }
 static IEnumerable<string[]> RequiredPackages(){
    foreach(string row in File.ReadAllLines(Path.Combine(Bundle,"packages.lock"))){
       var col=row.Split(' ');string name=col[1];
       Require(name.Length>0&&name.All(c=>Char.IsLetterOrDigit(c)||"._+-".Contains(c))&&
               col[0].Length==64&&col[0].All(Uri.IsHexDigit),"Invalid package entry.");
       yield return new[]{name,col[0],RepoUrl+name};
    }
    yield return new[]{ZstdName,ZstdSha,ZstdUrl};
 }
 internal static void ManualLinks(){
    string file=Child(Data,"Download-tools.html");Plain(file);
    var html=new StringBuilder("<!doctype html><meta charset=utf-8><title>SDX offline setup</title>"+
      "<style>body{font:17px/1.5 Segoe UI,sans-serif;max-width:950px;margin:3em auto;background:#10152e;color:#eef6ff}"+
      "a{color:#7feafa}h1{color:#ffd05c}li{margin:1em 0;overflow-wrap:anywhere}code{font-size:14px}</style>"+
      "<h1>SDX &middot; Offline setup</h1><p>Download each missing file from its official link. Keep the filenames and save the archives "+
      "without unpacking them in <b>Offline</b> beside <b>Start.exe</b>. Use a different PC if certificate checks fail. "+
      "Run <b>Prepare-Offline.cmd /local</b> again to verify without downloading. "+
      "If the list is empty, the tools are ready. Run <b>Start.exe</b>.</p><ol>");
    foreach(var item in RequiredPackages()){
       string name=item[0],source=Child(Offline,name);
       Plain(source);
       if(File.Exists(source)&&Hash(source)==item[1])continue;
       html.Append("<li><a href=\"").Append(item[2]).Append("\">").Append(name)
           .Append("</a><br><code>SHA-256 ").Append(item[1]).Append("</code></li>");
    }
    File.WriteAllText(file,html.Append("</ol>").ToString(),Encoding.UTF8);
 }
 static void CachePackage(string work,string name,string sha,string url){
    string dest=Child(Offline,name);
    Plain(dest);
    if(File.Exists(dest)){
       Require(Hash(dest)==sha,"Wrong checksum. Move "+name+" out of Offline and retry.");
       return;
    }
    Console.WriteLine("Preparing "+name);
    string file=Fetch(work,null,name,sha,url);
    File.Move(file,dest);
 }
 internal static void PrepareOffline(bool localOnly=false){
    Plain(Offline);Directory.CreateDirectory(Offline);
    string work=Path.Combine(Data,"fetch-"+Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(work);
    try{
       // Scan the entire local cache first. A TLS failure on one package
       // should not leave other, already available packages on the list.
       var missing=new List<string[]>();
       foreach(var item in RequiredPackages()){
          string dest=Child(Offline,item[0]);Plain(dest);
          if(File.Exists(dest)){
             Require(Hash(dest)==item[1],"Wrong checksum. Move "+item[0]+" out of Offline and retry.");
             continue;
          }
          string candidate=Child(work,item[0]);
          if(!TryCached(candidate,item[0],item[1])){missing.Add(item);continue;}
          Require(Hash(candidate)==item[1],"Cached package changed. Retry with a verified copy.");
          File.Move(candidate,dest);
       }
       if(localOnly&&missing.Count>0)
          throw new IOException("Missing "+missing.Count+@" archives. Open Local\Download-tools.html. No network request was made.");
       foreach(var item in missing)CachePackage(work,item[0],item[1],item[2]);
       if(File.Exists(Child(Data,"Download-tools.html")))ManualLinks();
       Report("Offline package set verified.");
    }catch(Exception){
       try{ManualLinks();Report(@"Open Local\Download-tools.html for the remaining downloads.");}
       catch(Exception e){Report("Could not write manual links. "+e.Message);}
       throw;
    }finally{
       foreach(string file in Directory.GetFiles(work))File.Delete(file);
       Directory.Delete(work);
    }
 }
 static void Tools(string work,string cache){
    string tar=Path.Combine(Environment.SystemDirectory,"tar.exe"),zstd=null;
    foreach(string row in File.ReadAllLines(Path.Combine(Bundle,"packages.lock"))){
      var col=row.Split(' ');string name=col[1];
      Require(name.All(c=>Char.IsLetterOrDigit(c)||"._+-".Contains(c)),"Invalid package name.");
      Status("Preparing "+name.Substring(17).Split('-')[0]);
      string path=Fetch(work,cache,name,col[0],RepoUrl+name);
      if(zstd==null){
        try{Run(tar,"-xf "+Q(path)+" mingw64",work);}
        catch(MissingZstd){zstd=PrepareZstd(work,cache,tar);}
      }
      if(zstd!=null){
        string plain=Child(work,"package.tar");
        Run(zstd,"-q -d "+Q(path)+" -o "+Q(plain),work);
        Run(tar,"-xf "+Q(plain)+" mingw64",work);
        File.Delete(plain);
      }
      File.Delete(path);
    }
 }
 internal static void Snapshot(){
    if(!File.Exists(Ini))return;
    Plain(Backup);Directory.CreateDirectory(Backup);
    string dir=Path.Combine(Backup,DateTime.UtcNow.ToString("yyyyMMdd-HHmmss-fffffff"));
    Directory.CreateDirectory(dir);
    File.Copy(Ini,Path.Combine(dir,"OutRun.ini"));
    if(File.Exists(Monitor))File.Copy(Monitor,Path.Combine(dir,"display.txt"));
 }
 internal static void Restore(){
    Require(Directory.Exists(Backup),"No settings backup yet.");
    var dir=Directory.GetDirectories(Backup).OrderByDescending(x=>x).FirstOrDefault(d=>File.Exists(Path.Combine(d,"OutRun.ini")));
    Require(dir!=null,"No settings backup yet.");
    Snapshot();Save(Ini,File.ReadAllText(Path.Combine(dir,"OutRun.ini")));
    string f=Path.Combine(dir,"display.txt");
    Save(Monitor,File.Exists(f)?File.ReadAllText(f):"0");
    Status("Settings restored. Your previous settings are backed up.");
 }
 static void Configure(string bin,string game,int style,int res,int hz){
    Run(Path.Combine(bin,"or2.exe"),"Jennifer_VGA --configure "+style+" "+res+" "+hz,game);
    Require(File.Exists(Path.Combine(Path.GetDirectoryName(bin),"OutRun.ini")),"No settings were created.");
 }
 internal static void Apply(int screen,int style,int res,int hz){
    Snapshot();Configure(Bin,Game,style,res,hz);Save(Monitor,screen.ToString());
 }
 // Keep rollback copies on the same volume. Never clean a recovery directory
 // if a locked file prevents restoring it. The installer owns only game.lock paths.
 internal static void Commit(string work,string staging,string newBin,bool repair,int screen,ref bool keep,string targetVersion){
    string undo=Path.Combine(work,"undo");
    var rollback=new Stack<Action>();
    Directory.CreateDirectory(undo);
    Action<string,string> put=(incoming,target)=>{
      Plain(target);
      Directory.CreateDirectory(Path.GetDirectoryName(target));
      if(File.Exists(target)){
        string saved=Path.Combine(undo,Guid.NewGuid().ToString("N"));
        File.Replace(incoming,target,saved);
        rollback.Push(()=>File.Replace(saved,target,null));
      }else{
        File.Move(incoming,target);
        rollback.Push(()=>File.Move(target,incoming));
      }
    };
    string cmd=Path.Combine(work,"launch.cmd");
    Save(cmd,File.ReadAllText(Path.Combine(Bundle,@"src\single.cmd")).Replace("\r\n","\n").Replace("\n","\r\n"));
    string display=Path.Combine(work,"display.txt"),version=Path.Combine(work,"portable.version");
    Save(display,screen.ToString());Save(version,targetVersion);
    Directory.CreateDirectory(Path.GetDirectoryName(Game));
    foreach(string d in new[]{"rankingdata","recordedata"})
      Directory.CreateDirectory(Path.Combine(Data,"test","disk1",d));
    try{
      if(!Directory.Exists(Game)){
        Directory.Move(staging,Game);
        rollback.Push(()=>Directory.Move(Game,staging));
      }else if(repair){
        PlainTree(Game);
        foreach(var line in File.ReadLines(Path.Combine(Bundle,"game.lock"))){
          string[] fields=line.Split(new[]{' '},3);
          string target=Child(Game,fields[2]);
          if(!File.Exists(target)||Hash(target)!=fields[0])put(Child(staging,fields[2]),target);
        }
      }
      // A scanner or Explorer may keep a handle on the staging directory
      // after --configure exits. Commit each owned file with its own undo.
      PlainTree(newBin);
      if(Directory.Exists(Bin))PlainTree(Bin);
      else{
        Directory.CreateDirectory(Bin);
        rollback.Push(()=>Directory.Delete(Bin));
      }
      foreach(string file in Directory.GetFiles(newBin)){
        string target=Path.Combine(Bin,Path.GetFileName(file));
        for(int attempt=0;;attempt++){
          try{put(file,target);break;}
          catch(Exception ex){
            int code=ex.HResult&65535;
            if(attempt>=5||!(ex is UnauthorizedAccessException||
               (ex is IOException&&(code==32||code==33)))||!File.Exists(file))throw;
            System.Threading.Thread.Sleep(60<<attempt);
          }
        }
      }
      put(cmd,Single);put(Path.Combine(work,"OutRun.ini"),Ini);put(display,Monitor);
      put(version,Installer);
    }catch(Exception failure){
      Exception blocked=null;
      while(rollback.Count>0){
        try{rollback.Pop()();}catch(Exception e){blocked=e;}
      }
      if(blocked!=null){
        keep=true;
        throw new IOException("Rollback blocked. Recovery files kept in "+RealDir(work)+". "+blocked.Message,failure);
      }
      throw;
    }
 }
 internal static void Install(string input,string cache,int screen,int style,int res,int hz,string targetVersion=Version){
    if(cache==null&&Directory.Exists(Offline)){
      Plain(Offline);cache=Offline;Report("Using Offline beside Start.exe. Downloads disabled.");
    }
    CheckRoot();bool upgrade=File.Exists(Path.Combine(Game,"Jennifer_VGA"));
    string source=String.IsNullOrWhiteSpace(input)&&upgrade?Game:Find(input);
    Require(new DriveInfo(Path.GetPathRoot(RealDir(Root))).AvailableFreeSpace>3200000000L,"Allow at least 3.2 GB free for setup.");
    if(upgrade)PlainTree(Game);
    string work=Path.Combine(Data,"work-"+Guid.NewGuid().ToString("N").Substring(0,10));
    bool keep=false;
    Directory.CreateDirectory(work);
    try{
      string staging=Path.Combine(work,@"test\disk0\Jennifer"),newBin=Path.Combine(work,"win64");
      int restored=Verify(source,staging,true);
      foreach(string d in new[]{"rankingdata","recordedata","shader/fs/out","shader/fs/psd"})Directory.CreateDirectory(Path.Combine(staging,d));
      Tools(work,cache);
      string tool=Path.Combine(work,@"mingw64\bin\python.exe");
      Status("Building from your dump. This can take several minutes.");
      Run(tool,"-IBu "+Q(Path.Combine(Bundle,@"src\build.py"))+" "+Q(Path.Combine(staging,"Jennifer_VGA"))+" "+Q(work),work);
      Snapshot();
      if(File.Exists(Ini)){
        string old=File.ReadAllText(Ini);
        Require(old.StartsWith("[OutRun]")&&old.Contains("keyboard=")&&old.Contains("controller="),
            "Unrecognized settings format. Back up your INI and move it aside.");
        File.Copy(Ini,Path.Combine(work,"OutRun.ini"));
      }
      Configure(newBin,staging,style,res,hz);
      Status("Installing the verified build");
      if(Directory.Exists(Bin)){
        var names=new HashSet<string>(Directory.GetFiles(newBin).Select(Path.GetFileName),StringComparer.OrdinalIgnoreCase);
        Require(Directory.GetFileSystemEntries(Bin).All(f=>File.Exists(f)&&names.Contains(Path.GetFileName(f))),
          @"Keep personal files outside Local\win64. Move extra items before upgrading.");
      }
      Commit(work,staging,newBin,source!=Game||restored>0,screen,ref keep,targetVersion);
    }finally{
      if(!keep){
        try{Clean(work);}
        catch(Exception e){
          if(!(e is IOException||e is UnauthorizedAccessException))throw;
          string warning="Close programs using the temporary folder, then remove "+work+". "+e.Message;
          try{Report(warning);}catch(IOException){}catch(UnauthorizedAccessException){}
          Console.Error.WriteLine(warning);
        }
      }
    }
    Status("Ready to drive");
 }
}
static class Start {
 [DllImport("user32.dll")]static extern bool SetProcessDpiAwarenessContext(IntPtr c);
 [STAThread]static int Main(string[] args){
  try{
   AppContext.SetSwitch("Switch.System.IO.UseLegacyPathHandling",false);
   AppContext.SetSwitch("Switch.System.IO.BlockLongPaths",false);
   SetProcessDpiAwarenessContext(new IntPtr(-4));
   Application.EnableVisualStyles();
   Kit.CheckRoot();
   int forwarded;
   if(Releases.Forward(args,out forwarded))return forwarded;
   using(var guard=new Mutex(false,@"Local\SDXPortableSetup")){
    if(!guard.WaitOne(0))throw new IOException("Close the running game or setup and try again.");
    try{
     if(args.Length>0&&args[0]=="--check"){Console.WriteLine(Kit.CheckSource(args[1]));return 0;}
     Directory.CreateDirectory(Kit.Data);
     Kit.Status=s=>{if(!s.StartsWith("Compiled ")&&!s.StartsWith("Linking "))Kit.Report(s);};
     // Arcade passes --setup only for Open game settings. Shift is a
     // shortcut for standalone starts, never a request from the arcade.
     if(args.Length==0){
      string mode=Environment.GetEnvironmentVariable("SVEA_LAUNCH_MODE");
      bool arcade=mode=="menu"||mode=="direct";
      if(Kit.Ready&&(arcade||(Control.ModifierKeys&Keys.Shift)==0)){Launch();return 0;}
      if(arcade)throw new IOException("OutRun is not ready. Choose Open game settings in Sveakungen Arcade to check the installation. "+Kit.Issue());
     }
     if(args.Length==0||args[0]=="--setup"){Application.Run(new Setup());return 0;}
     switch(args[0]){
      case "--list-tools": Kit.ManualLinks();Console.WriteLine(@"Open Local\Download-tools.html");break;
      case "--download-tools": Kit.PrepareOffline();break;
      case "--local-tools": Kit.PrepareOffline(true);break;
      case "--install": Kit.Install(args[1],args.Length>2?args[2]:null,0,2,2,60);break;
      case "--upgrade": Kit.Install(null,args.Length>1?args[1]:null,Kit.Number(Kit.Monitor,0),-1,-1,-1);break;
      case "--graphics": Kit.Graphics();Console.WriteLine("Graphics check passed.");break;
      case "--doctor": Kit.Doctor();Console.WriteLine("SDX portable checks passed.");break;
      case "--restore": Kit.Restore();break;
      case "--configure": Kit.Apply(int.Parse(args[1]),int.Parse(args[2]),int.Parse(args[3]),int.Parse(args[4]));break;
      case "--benchmark": Kit.Report(Test());break;
      default:throw new IOException("Unknown command");
     }
     return 0;
    }finally{guard.ReleaseMutex();}
   }
  }catch(Exception e){
   if(args.Length==0||args[0]=="--setup")MessageBox.Show(e.Message,"SDX Portable",MessageBoxButtons.OK,MessageBoxIcon.Warning);
   else Console.Error.WriteLine(e.Message);
   return 1;
  }
 }
 internal static Dictionary<string,string> ScreenEnv(){
  return new Dictionary<string,string>{{"OR2_SCREEN",Kit.Number(Kit.Monitor,0).ToString()}};
 }
 internal static void Launch(){
  Kit.Graphics();
  var env=ScreenEnv();env["SDX_UPDATES"]="1";
  Releases.Background();
  while(Kit.Run(Kit.Menu,"",Kit.Data,env)==86){
   if(UpdateWindow.Open())return;
  }
 }
 internal static string Test(){
  Kit.Graphics();
  string dir=Path.Combine(Kit.Data,"qaMenu");
  if(Directory.Exists(dir))throw new IOException("Remove the old Local\\qaMenu test directory first.");
  Directory.CreateDirectory(dir);
  string stats=Path.Combine(dir,"frames.csv");
  try{
   File.Copy(Kit.Ini,Path.Combine(dir,"test.ini"));
   foreach(string sub in new[]{"rankingdata","recordedata"})Directory.CreateDirectory(Path.Combine(dir,"disk1",sub));
   var env=ScreenEnv();
   foreach(string s in "OR2_PROBE OR2_QA_CFG OR2_TEST OR2_DRIVE OR2_LAUNCHED LINDBERGH_AUTOSTART LINDBERGH_REGION LINDBERGH_COUNTRY".Split(' '))env[s]="1";
   env["LINDBERGH_NVRAM"]=Path.Combine(dir,"solo.bin");env["OR2_MOTION_LOG"]=stats;
   env["LINDBERGH_ARB_GLSL"]="0";env["LINDBERGH_RAW_MOUSE"]="0";env["LINDBERGH_UNPACED"]="0";
   env["LINDBERGH_WINDOW"]="3840x2160";
   env["LINDBERGH_EXIT_AFTER"]="3520";
   env["LINDBERGH_KEYS"]=String.Join(",",Enumerable.Range(0,7).Select(i=>(360+120*i)+":\r"));
   Kit.Run(Path.Combine(Kit.Bin,"or2.exe"),"Jennifer_VGA",Kit.Game,env);
   var rows=File.ReadLines(stats).Select(t=>t.Split(',')).Where(x=>x.Length>=9&&int.Parse(x[0])>=2550&&int.Parse(x[7])>0).ToArray();
   if(rows.Length<240)throw new IOException("No complete driving sample. Retry after the game finishes loading.");
   var delta=rows.Skip(1).Select((r,i)=>(long.Parse(r[2])-long.Parse(rows[i][2]))*1000.0/Stopwatch.Frequency).OrderBy(x=>x).ToArray();
   return String.Format("Single Player  /  {0:0.0} FPS  /  p99 {1:0.0} ms  /  {2:0.0} s",1000/delta.Average(),delta[(int)(delta.Length*.99)],delta.Sum()/1000);
  }finally{
   foreach(string file in new[]{"frames.csv","test.ini","test.ini.qa.records","solo.bin"})File.Delete(Path.Combine(dir,file));
   string scratch=Path.Combine(dir,"disk1");
   foreach(string sub in new[]{"rankingdata","recordedata"}){
     string part=Path.Combine(scratch,sub);
     if(!Directory.Exists(part))continue;
     foreach(string file in Directory.GetFiles(part,"*.bin"))File.Delete(file);
     if(!Directory.EnumerateFileSystemEntries(part).Any())Directory.Delete(part);
   }
   if(Directory.Exists(scratch)&&!Directory.EnumerateFileSystemEntries(scratch).Any())Directory.Delete(scratch);
   if(!Directory.EnumerateFileSystemEntries(dir).Any())Directory.Delete(dir);
  }
 }
}
