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

static class Kit {
 internal const string Version="0.8.0-rc4";
 internal static readonly string Root=AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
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
    PlainTree(Bin);Verify(Game,null);
    Run(Path.Combine(Bin,"or2.exe"),"Jennifer_VGA --check-profile",Game);
    Graphics();
    Status("Verified game files, runtime, settings and graphics driver.");
 }
 static string Hash(string file){
    using(var h=SHA256.Create())using(var stream=File.OpenRead(file))
        return BitConverter.ToString(h.ComputeHash(stream)).Replace("-","").ToLowerInvariant();
 }
 static void Require(bool good,string message){if(!good)throw new IOException(message);}
 static string Child(string dir,string relative){
    string f=Path.GetFullPath(Path.Combine(dir,relative));
    Require(f.StartsWith(dir.TrimEnd('\\')+"\\",StringComparison.OrdinalIgnoreCase),"Invalid relative path.");
    return f;
 }
 static void Plain(string file){
    if(Directory.Exists(file)||File.Exists(file))
      Require((File.GetAttributes(file)&FileAttributes.ReparsePoint)==0,"Use regular files and folders. Link found at "+file);
 }
 static void PlainTree(string dir){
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
    Require(Root.Length<=90&&!Root.StartsWith(@"\\")&&Root.All(c=>c<128&&c!='%'&&c!='!'),
            @"Unpack to a short local path such as D:\Arcade\SDX. Use plain ASCII for the installation path.");
    Plain(Data);Plain(Ini);Plain(Monitor);Plain(Backup);Plain(Bin);Plain(Path.Combine(Data,"test"));Plain(Path.Combine(Data,@"test\disk0"));Plain(Game);Plain(Path.Combine(Data,"test","disk1"));
 }
 internal static string Find(string path){
    Require(!String.IsNullOrWhiteSpace(path),"Choose your own extracted dump.");
    path=Path.GetFullPath(path.Trim().Trim('"'));
    if(File.Exists(path)&&Path.GetFileName(path).Equals("Jennifer_VGA",StringComparison.OrdinalIgnoreCase))path=Path.GetDirectoryName(path);
    foreach(string sub in new[]{"","Jennifer",@"disk0\Jennifer",@"or2g\disk0\Jennifer"}){
      string dir=Path.GetFullPath(Path.Combine(path,sub)).TrimEnd('\\');
      if(!File.Exists(Path.Combine(dir,"Jennifer_VGA")))continue;
      Require(!(Root+"\\").StartsWith(dir+"\\",StringComparison.OrdinalIgnoreCase)&&
              !(dir+"\\").StartsWith(Data+"\\",StringComparison.OrdinalIgnoreCase),
              "Keep the kit outside the original game folder. Select the original dump, not Local.");
      Plain(dir);return dir;
    }
    throw new IOException(@"Missing Jennifer_VGA. Choose the extracted or2g, disk0 or Jennifer folder. A disc image or ZIP alone cannot be used.");
 }
 internal static void Verify(string dir,string dest){
    var rows=File.ReadAllLines(Path.Combine(Root,"game.lock"));
    int n=0;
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
      Require(new FileInfo(copy).Length==Int64.Parse(col[1])&&Hash(copy)==col[0],
       rel=="Jennifer_VGA"?"Unsupported revision. Select the unmodified SDX 1.003 Jennifer_VGA.":"Wrong file: "+rel+". Restore the original SDX 1.003 file.");
      n++;if(n%100==0||n==rows.Length)Status("Verified "+n+" / "+rows.Length+" files");
    }
    Require(n==2063,"Incomplete release manifest. Extract a fresh kit.");
 }
 internal static void Report(string line){
    lock(Data)File.AppendAllText(Path.Combine(Data,"setup.log"),line+Environment.NewLine);
 }
 static string Q(string s){return "\""+s+"\"";}
 sealed class MissingZstd : IOException {}
 internal static void Run(string file,string args,string cwd,Dictionary<string,string> extra=null){
    var info=new ProcessStartInfo(file,args){WorkingDirectory=cwd,UseShellExecute=false,CreateNoWindow=true,
     RedirectStandardOutput=true,RedirectStandardError=true};
    foreach(string name in info.EnvironmentVariables.Keys.Cast<string>().ToArray())
      if(name.StartsWith("OR2_")||name.StartsWith("LINDBERGH_")||name.StartsWith("HOTD4_")||name.StartsWith("PYTHON"))
         info.EnvironmentVariables.Remove(name);
    info.EnvironmentVariables["PATH"]=Environment.SystemDirectory+";"+Environment.GetFolderPath(Environment.SpecialFolder.Windows);
    if(extra!=null)foreach(var pair in extra)info.EnvironmentVariables[pair.Key]=pair.Value;
    using(var proc=new Process{StartInfo=info}){
      string graphicsError=null;
      bool missingZstd=false;
      proc.ErrorDataReceived+=(s,e)=>{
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
      if(proc.ExitCode!=0&&missingZstd&&Path.GetFileName(file)=="tar.exe")throw new MissingZstd();
      Require(proc.ExitCode==0,Path.GetFileName(file)+" failed ("+proc.ExitCode+"). Check Local\\setup.log for details.");
    }
 }
 // Some Windows tar builds need an external zstd filter. Use a verified,
 // work-local executable only on those systems. Keep offline installs offline.
 static string PrepareZstd(string work,string cache,string tar){
    const string name="zstd-v1.6.0-win64.zip";
    const string sha="d1b4337932739f4dca65c9e98517d1dc6724d6f378dfff2ebb0ead81b9e6d4f2";
    const string url="https://github.com/meta/zstd/releases/download/v1.6.0/"+name;
    const string member="zstd-v1.6.0-win64/zstd.exe";
    Status("Windows tar needs Zstandard. Preparing the verified extractor.");
    if(cache!=null)Require(File.Exists(Child(cache,name)),
       "Windows tar needs Zstandard. Add "+name+" to your offline package folder from "+url);
    string zip=Fetch(work,cache,name,sha,url);
    Run(tar,"-xf "+Q(zip)+" "+member,work);
    File.Delete(zip);
    return Child(work,member);
 }
 static string Fetch(string work,string cache,string name,string sha,string url){
    string path=Child(work,name);
    if(cache!=null){
      File.Copy(Child(cache,name),path);
      File.SetAttributes(path,FileAttributes.Normal);
    }else Run(Path.Combine(Environment.SystemDirectory,"curl.exe"),
       "-q -fsSL --proto =https --proto-redir =https --max-time 300 --retry 2 -o "+Q(path)+" "+Q(url),work);
    Require(Hash(path)==sha,"Package verification failed. Get a fresh copy of "+name);
    return path;
 }
 static void Tools(string work,string cache){
    string tar=Path.Combine(Environment.SystemDirectory,"tar.exe"),zstd=null;
    foreach(string row in File.ReadAllLines(Path.Combine(Root,"packages.lock"))){
      var col=row.Split(' ');string name=col[1];
      Require(name.All(c=>Char.IsLetterOrDigit(c)||"._+-".Contains(c)),"Invalid package name.");
      Status("Preparing "+name.Substring(17).Split('-')[0]);
      string path=Fetch(work,cache,name,col[0],"https://repo.msys2.org/mingw/mingw64/"+name);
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
 internal static void Commit(string work,string staging,string newBin,bool repair,int screen,ref bool keep){
    string previous=Path.Combine(work,"old-bin"), undo=Path.Combine(work,"undo");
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
    Save(cmd,File.ReadAllText(Path.Combine(Root,@"src\single.cmd")).Replace("\r\n","\n").Replace("\n","\r\n"));
    string display=Path.Combine(work,"display.txt"),version=Path.Combine(work,"portable.version");
    Save(display,screen.ToString());Save(version,Version);
    Directory.CreateDirectory(Path.GetDirectoryName(Game));
    foreach(string d in new[]{"rankingdata","recordedata"})
      Directory.CreateDirectory(Path.Combine(Data,"test","disk1",d));
    try{
      if(!Directory.Exists(Game)){
        Directory.Move(staging,Game);
        rollback.Push(()=>Directory.Move(Game,staging));
      }else if(repair){
        PlainTree(Game);
        foreach(var line in File.ReadLines(Path.Combine(Root,"game.lock"))){
          string[] fields=line.Split(new[]{' '},3);
          string target=Child(Game,fields[2]);
          if(!File.Exists(target)||Hash(target)!=fields[0])put(Child(staging,fields[2]),target);
        }
      }
      if(Directory.Exists(Bin)){
        PlainTree(Bin);Directory.Move(Bin,previous);
        rollback.Push(()=>Directory.Move(previous,Bin));
      }
      Directory.Move(newBin,Bin);
      rollback.Push(()=>Directory.Move(Bin,newBin));
      put(cmd,Single);put(Path.Combine(work,"OutRun.ini"),Ini);put(display,Monitor);
      put(version,Installer);
    }catch(Exception failure){
      Exception blocked=null;
      while(rollback.Count>0){
        try{rollback.Pop()();}catch(Exception e){blocked=e;}
      }
      if(blocked!=null){
        keep=true;
        throw new IOException("Rollback blocked. Recovery files kept in "+work+". "+blocked.Message,failure);
      }
      throw;
    }
 }
 internal static void Install(string input,string cache,int screen,int style,int res,int hz){
    CheckRoot();bool upgrade=File.Exists(Path.Combine(Game,"Jennifer_VGA"));
    string source=String.IsNullOrWhiteSpace(input)&&upgrade?Game:Find(input);
    Require(new DriveInfo(Path.GetPathRoot(Data)).AvailableFreeSpace>3200000000L,"Allow at least 3.2 GB free for setup.");
    if(upgrade)PlainTree(Game);
    string work=Path.Combine(Data,"work-"+Guid.NewGuid().ToString("N").Substring(0,10));
    bool keep=false;
    Directory.CreateDirectory(work);
    try{
      string staging=Path.Combine(work,@"test\disk0\Jennifer"),newBin=Path.Combine(work,"win64");
      Verify(source,staging);
      foreach(string d in new[]{"rankingdata","recordedata","shader/fs/out","shader/fs/psd"})Directory.CreateDirectory(Path.Combine(staging,d));
      Tools(work,cache);
      string tool=Path.Combine(work,@"mingw64\bin\python.exe");
      Status("Building from your dump. This can take several minutes.");
      Run(tool,"-IBu "+Q(Path.Combine(Root,@"src\build.py"))+" "+Q(Path.Combine(staging,"Jennifer_VGA")),work);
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
      Commit(work,staging,newBin,source!=Game,screen,ref keep);
    }finally{if(!keep)Clean(work);}
    Status("Ready to drive");
 }
}
static class Start {
 [DllImport("user32.dll")]static extern bool SetProcessDpiAwarenessContext(IntPtr c);
 [STAThread]static int Main(string[] args){
  try{
   SetProcessDpiAwarenessContext(new IntPtr(-4));
   Application.EnableVisualStyles();
   Kit.CheckRoot();
   using(var guard=new Mutex(false,@"Local\SDXPortableSetup")){
    if(!guard.WaitOne(0))throw new IOException("Close the running game or setup and try again.");
    try{
     if(args.Length>0&&args[0]=="--check"){Kit.Verify(Kit.Find(args[1]),null);return 0;}
     Directory.CreateDirectory(Kit.Data);
     Kit.Status=s=>{if(!s.StartsWith("Compiled ")&&!s.StartsWith("Linking "))Kit.Report(s);};
     if(args.Length==0&&Kit.Ready&&(Control.ModifierKeys&Keys.Shift)==0){Launch();return 0;}
     if(args.Length==0||args[0]=="--setup"){Application.Run(new Setup());return 0;}
     switch(args[0]){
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
 internal static void Launch(){Kit.Graphics();Kit.Run(Kit.Menu,"",Kit.Data,ScreenEnv());}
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
