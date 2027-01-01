// Portable updates stay beside the kit. Local/portable.version is the activation
// marker and is committed last by the same transaction as the rebuilt game.
using System;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Diagnostics;
using System.Linq;
using System.Text.RegularExpressions;
using System.Drawing;
using System.Windows.Forms;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Threading.Tasks;

static class Releases {
 const string Repo="davidptrssvea/OutRun-2-SP-SDX-Recomp";
 const string Tags="https://github.com/"+Repo+"/releases/";
 const int MaxZip=32*1024*1024;
 [DataContract] internal class Asset {
  [DataMember] public string name {get;set;}
  [DataMember] public string digest {get;set;}
  [DataMember] public long size {get;set;}
 }
 [DataContract] internal class Release {
  [DataMember] public string tag_name {get;set;}
  [DataMember] public bool draft {get;set;}
  [DataMember] public string body {get;set;}
  [DataMember] public Asset[] assets {get;set;}
  public string Version {get{return tag_name.Substring(1);}}
  public string Name {get{return "SDX-Portable-win64-"+Version+".zip";}}
  public Asset Portable {get{return (assets??new Asset[0]).FirstOrDefault(a=>a!=null&&a.name==Name);}}
  public string Page {get{return Tags+"tag/"+tag_name;}}
  public string Url {get{return Tags+"download/"+tag_name+"/"+Name;}}
 }
 static readonly Regex Main=new Regex(@"\A([0-9]{1,5})\.([0-9]{1,5})\.([0-9]{1,5})(?:-rc([1-9][0-9]{0,4}))?\z");
 static Version Key(string version){
  var m=Main.Match(version);
  if(!m.Success)return null;
  return new Version(int.Parse(m.Groups[1].Value),int.Parse(m.Groups[2].Value),
    int.Parse(m.Groups[3].Value),m.Groups[4].Success?int.Parse(m.Groups[4].Value):int.MaxValue);
 }
 internal static bool Newer(string version,string current){
  Version a=Key(version),b=Key(current);return a!=null&&b!=null&&a>b;
 }
 internal static Release Select(byte[] json){
  using(var s=new MemoryStream(json)){
   var rows=(Release[])new DataContractJsonSerializer(typeof(Release[])).ReadObject(s);
   var latest=rows.Where(r=>r!=null&&!r.draft&&r.tag_name!=null&&r.tag_name.StartsWith("v")&&Key(r.Version)!=null)
      .OrderByDescending(r=>Key(r.Version)).FirstOrDefault();
   if(latest==null)throw new IOException("No standard release found. Try again later.");
   return latest;
  }
 }
 internal static string Home(string host,string version){
  var dir=new DirectoryInfo(host);
  if(dir.Name==version&&dir.Parent!=null&&dir.Parent.Name=="SDX-Updates"&&dir.Parent.Parent!=null&&
      File.Exists(Path.Combine(dir.Parent.Parent.FullName,"Start.exe")))return dir.Parent.Parent.FullName;
  return host;
 }
 static string Store {get{return Path.Combine(Kit.Root,"SDX-Updates");}}
 static string Flag {get{return Path.Combine(Kit.Data,"update.available");}}
 static string Stamp {get{return Path.Combine(Kit.Data,"update.checked");}}
 static string Manual {get{return Path.Combine(Kit.Data,"updates.manual");}}
 internal static bool Installed;
 internal static bool Automatic {get{return !Directory.Exists(Kit.Offline)&&!File.Exists(Manual);}}
 internal static void SetAuto(bool value){
  Kit.Plain(Manual);
  if(value)File.Delete(Manual);else{Kit.Save(Manual,"1");File.Delete(Flag);}
 }
 static string Quote(string s){
  return "\""+Regex.Replace(s,@"(\\*)(""|\z)",m=>m.Groups[1].Value+m.Groups[1].Value+
     (m.Groups[2].Value==""?"":"\\\""))+"\"";
 }
 internal static bool Forward(string[] args,out int code){
  code=0;
  if(Kit.Root!=Kit.Host||!File.Exists(Kit.Installer))return false;
  Kit.Plain(Kit.Installer);
  string active=File.ReadAllText(Kit.Installer);
  if(!Newer(active,Kit.Version))return false;
  string folder=Path.Combine(Store,active),exe=Path.Combine(folder,"SetupHost.exe");
  Kit.Plain(Store);Kit.Plain(folder);Kit.Plain(exe);
  if(!File.Exists(exe)||FileVersionInfo.GetVersionInfo(exe).ProductVersion!=active)throw new IOException("The installed update is missing. Restore the matching portable kit for "+active+".");
  var info=new ProcessStartInfo(exe,String.Join(" ",args.Select(Quote))){
    UseShellExecute=false,WorkingDirectory=folder,CreateNoWindow=true,
    RedirectStandardOutput=true,RedirectStandardError=true};
  using(var child=Process.Start(info)){
   var output=child.StandardOutput.ReadToEndAsync();
   var errors=child.StandardError.ReadToEndAsync();
   child.WaitForExit();code=child.ExitCode;
   Console.Out.Write(output.Result);Console.Error.Write(errors.Result);
  }
  return true;
 }
 static byte[] Fetch(string url,int limit){
  for(int hop=0;hop<4;hop++){
   var uri=new Uri(url);
   if(uri.Scheme!="https"||!uri.IsDefaultPort||!(uri.Host=="api.github.com"||uri.Host=="github.com"||
     uri.Host=="release-assets.githubusercontent.com"||uri.Host=="objects.githubusercontent.com"))
     throw new IOException("Unexpected GitHub download address.");
   var req=(HttpWebRequest)WebRequest.Create(uri);
   req.UserAgent="SDX-Portable/"+Kit.Version;req.Timeout=15000;req.ReadWriteTimeout=15000;
   req.AllowAutoRedirect=false;
   using(var res=(HttpWebResponse)req.GetResponse()){
    if((int)res.StatusCode>=300&&(int)res.StatusCode<=399){
     url=new Uri(uri,res.Headers["Location"]).AbsoluteUri;continue;
    }
    if(res.StatusCode!=HttpStatusCode.OK||res.ContentLength>limit)throw new IOException("Unexpected response from GitHub.");
    using(var input=res.GetResponseStream())using(var bytes=new MemoryStream()){
     byte[] block=new byte[32768];int n;
     while((n=input.Read(block,0,block.Length))>0){
      if(bytes.Length+n>limit)throw new IOException("Download too large.");
      bytes.Write(block,0,n);
     }
     return bytes.ToArray();
    }
   }
  }
  throw new IOException("Too many redirects from GitHub.");
 }
 static readonly object gate=new object();
 internal static Release Check(){
  lock(gate){
   var r=Select(Fetch("https://api.github.com/repos/"+Repo+"/releases?per_page=100",8388608));
   Kit.Plain(Flag);Kit.Plain(Stamp);
   if(Newer(r.Version,Kit.Version)&&Valid(r))Kit.Save(Flag,r.Version);else File.Delete(Flag);
   Kit.Save(Stamp,Kit.Version);
   return r;
  }
 }
 internal static void Background(){
  if(!Automatic)return;
  Task.Run(()=>{try{
   Kit.Plain(Stamp);
   if(!File.Exists(Stamp)||File.ReadAllText(Stamp)!=Kit.Version||
       DateTime.UtcNow-File.GetLastWriteTimeUtc(Stamp)>=TimeSpan.FromDays(1))Check();
  }catch(Exception){/* Offline play always works. Manual checks show errors. */}});
 }
 internal static bool Valid(Release r){
  var a=r.Portable;
  return a!=null&&a.size>0&&a.size<=MaxZip&&Regex.IsMatch(a.digest??"",@"\Asha256:[0-9a-f]{64}\z");
 }
 internal static void Unpack(Release r,byte[] bytes,string dir){
  using(var stream=new MemoryStream(bytes)){
   if(!Valid(r)||bytes.Length!=r.Portable.size||"sha256:"+Kit.Hash(stream)!=r.Portable.digest)
     throw new IOException("Package checksum mismatch. Your installation was kept.");
   stream.Position=0;
   using(var zip=new ZipArchive(stream,ZipArchiveMode.Read)){
    if(zip.Entries.Count>2000)throw new IOException("Unexpected package size.");
    string prefix=null;long total=0;
    foreach(var item in zip.Entries){
     string[] parts=item.FullName.Split('/');
     if(prefix==null)prefix=parts[0];
     if(parts.Length<2||parts[0]!=prefix||!prefix.StartsWith("SDX-")||
        parts.Any(x=>!Regex.IsMatch(x,@"\A[A-Za-z0-9_.-]+\z")||x.EndsWith(".")||
          Regex.IsMatch(x,@"(?i)^(con|nul|prn|aux|com[0-9]|lpt[0-9])(\.|$)"))||
        item.Length>MaxZip||(total+=item.Length)>3*MaxZip)
       throw new IOException("Invalid update archive.");
     string file=Path.Combine(dir,String.Join("\\",parts.Skip(1)));
     Directory.CreateDirectory(Path.GetDirectoryName(file));
     using(var dst=new FileStream(file,FileMode.CreateNew,FileAccess.Write))
     using(var src=item.Open()){
      byte[] block=new byte[32768];int n;
      while((n=src.Read(block,0,block.Length))>0){
       if(dst.Length+n>item.Length)throw new IOException("Invalid file length.");
       dst.Write(block,0,n);
      }
      if(dst.Length!=item.Length)throw new IOException("Incomplete update.");
     }
    }
   }
  }
  foreach(var name in new[]{"SetupHost.exe","SetupHost.exe.config","Start.exe","game.lock","release.lock","packages.lock",@"src\build.py",@"src\single.cmd"})
   if(!File.Exists(Path.Combine(dir,name)))throw new IOException("Incomplete portable kit.");
  if(FileVersionInfo.GetVersionInfo(Path.Combine(dir,"SetupHost.exe")).ProductVersion!=r.Version)
   throw new IOException("Package version does not match the release.");
  if(Kit.Hash(Path.Combine(dir,"game.lock"))!=Kit.Hash(Path.Combine(Kit.Host,"game.lock")))
   throw new IOException("This update requires different game files. Install it separately.");
 }
 internal static void Install(Release r){
  if(!Newer(r.Version,Kit.Version)||!Valid(r)||!Kit.Ready)throw new IOException("Cannot apply this release.");
  Kit.Status("Downloading the portable kit from GitHub…");
  Apply(r,Fetch(r.Url,(int)r.Portable.size));
 }
 internal static void Apply(Release r,byte[] bytes){
  if(!Newer(r.Version,Kit.Version)||!Kit.Ready)throw new IOException("Incompatible update.");
  Kit.Plain(Store);Directory.CreateDirectory(Store);
  string final=Path.Combine(Store,r.Version),temp=Path.Combine(Store,"incoming-"+Guid.NewGuid().ToString("N"));
  if(Directory.Exists(final))throw new IOException("An update folder already exists. Check SDX-Updates before retrying.");
  Directory.CreateDirectory(temp);
  bool moved=false;
  try{
   Kit.Status("Verifying SHA-256 and preparing the update…");
   Unpack(r,bytes,temp);
   Directory.Move(temp,final);moved=true;
   Kit.Bundle=final;
   Kit.Install(null,null,Kit.Number(Kit.Monitor,0),-1,-1,-1,r.Version);
   Installed=true;
   try{File.Delete(Flag);}catch(IOException){}catch(UnauthorizedAccessException){}
  }finally{
   Kit.Bundle=Kit.Host;
   if(!Installed&&(!File.Exists(Kit.Installer)||File.ReadAllText(Kit.Installer)!=r.Version)){
    string owned=moved?final:temp;
    if(Directory.Exists(owned)){Kit.PlainTree(owned);Directory.Delete(owned,true);}
   }
  }
 }
}

sealed class UpdateWindow:Form {
 readonly Color night=Color.FromArgb(14,17,45),tile=Color.FromArgb(34,40,78),
   gold=Color.FromArgb(255,210,76),ice=Color.FromArgb(107,231,245);
 readonly Label headline=new Label(),info=new Label(),status=new Label();
 readonly Button primary=new Button(),notes=new Button(),back=new Button();
 readonly CheckBox auto=new CheckBox();
 readonly ProgressBar bar=new ProgressBar();
 readonly float scale;
 Releases.Release release;
 bool installing,checking;
 int Px(int n){return (int)Math.Round(n*scale);}
 void Place(Control c,int x,int y,int w,int h,Color ink,int size,bool bold){
  c.Bounds=new Rectangle(Px(x),Px(y),Px(w),Px(h));c.ForeColor=ink;
  c.Font=new Font("Segoe UI",Px(size),bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel);
  Controls.Add(c);
 }
 void ButtonAt(Button b,string caption,int x,int w,Color fill){
  b.Text=caption;b.FlatStyle=FlatStyle.Flat;b.FlatAppearance.BorderSize=0;
  b.BackColor=fill;b.Cursor=Cursors.Hand;Place(b,x,423,w,46,fill==tile?Color.White:night,16,true);
 }
 protected override void OnPaint(PaintEventArgs e){
  base.OnPaint(e);Setup.Banner(e.Graphics,scale,"Release updates");
 }
 internal UpdateWindow(){
  using(Graphics g=CreateGraphics())scale=Math.Min(g.DpiX/96f,Math.Min(Screen.PrimaryScreen.WorkingArea.Height/556f,Screen.PrimaryScreen.WorkingArea.Width/860f));
  AutoScaleMode=AutoScaleMode.None;DoubleBuffered=true;StartPosition=FormStartPosition.CenterScreen;
  FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;MinimizeBox=false;
  BackColor=night;Text="OutRun 2 SP    /    Updates";ClientSize=new Size(Px(820),Px(500));
  Place(headline,34,159,752,46,gold,28,true);
  Place(info,35,212,750,83,Color.White,17,false);info.UseMnemonic=false;
  Place(status,35,302,750,48,ice,15,true);status.UseMnemonic=false;
  Place(bar,35,359,750,8,ice,14,false);bar.Style=ProgressBarStyle.Marquee;bar.Visible=false;
  Place(auto,35,360,750,31,Color.White,15,false);
  auto.Checked=Releases.Automatic;auto.Enabled=!Directory.Exists(Kit.Offline);
  auto.Text=auto.Enabled?"Check GitHub once a day when I launch the game":"Offline kit    /    Automatic checks disabled";
  auto.Click+=(s,e)=>{try{Releases.SetAuto(auto.Checked);}catch(Exception ex){auto.Checked=Releases.Automatic;status.Text=ex.Message;}};
  ButtonAt(back,"Back",34,154,tile);ButtonAt(notes,"Release notes",202,191,tile);ButtonAt(primary,"Check now",496,290,gold);
  back.Click+=(s,e)=>Close();CancelButton=back;
  notes.Click+=(s,e)=>{try{Process.Start(new ProcessStartInfo(release.Page){UseShellExecute=true});}catch{status.Text=release.Page;}};
  primary.Click+=async(s,e)=>{if(release!=null&&Releases.Newer(release.Version,Kit.Version)&&Releases.Valid(release)&&Kit.Ready)await Install();else await RefreshRelease();};
  FormClosing+=(s,e)=>{if(installing)e.Cancel=true;};
  Shown+=async(s,e)=>{SveaTitleBar.Apply(Handle,SystemInformation.HighContrast);await RefreshRelease();};
 }
 async Task RefreshRelease(){
  if(checking)return;
  checking=true;notes.Enabled=primary.Enabled=false;
  headline.Text="Checking GitHub…";info.Text="Standard releases and release candidates";
  status.Text="Wheel tests and experimental builds are kept separate.";
  try{
   var r=await Task.Run(()=>Releases.Check());
   if(IsDisposed)return;
   ShowRelease(r);
  }catch(Exception ex){
   if(IsDisposed)return;
   headline.Text="Couldn’t check for updates";info.Text="Keep playing offline or try again later.";
   status.Text=ex.Message;release=null;primary.Text="Try again";
  }finally{checking=false;if(!IsDisposed)primary.Enabled=true;}
 }
 internal void ShowRelease(Releases.Release r){
  release=r;notes.Enabled=true;
  bool newer=Releases.Newer(r.Version,Kit.Version);
  headline.Text=newer?"New release    /    "+r.Version:"You’re up to date";
  primary.Text="Check again";
  if(!newer){
   info.Text="You have "+Kit.Version+". There’s no newer standard release on GitHub.";
   status.Text="Wheel tests and experimental builds are kept separate.";return;
  }
  info.Text=Regex.Replace(r.body??"",@"[\x00-\x20#*_]+"," ").Trim();
  if(info.Text.Length>195)info.Text=info.Text.Substring(0,192)+"…";
  if(!Kit.Ready)status.Text="Finish setup first, or open Release notes for the new kit.";
  else if(!Releases.Valid(r))status.Text="No verified Windows package available yet. Try again later.";
  else{
   status.Text="Rebuilds from your local game files. Keeps settings and records. Allow several minutes.";
   primary.Text="Download and install";
  }
 }
 async Task Install(){
  installing=true;auto.Visible=primary.Enabled=notes.Enabled=back.Enabled=false;bar.Visible=true;
  headline.Text="Updating to "+release.Version;
  info.Text="Keep this window open. The new build becomes active when installation finishes.";
  var previous=Kit.Status;
  Kit.Status=msg=>{if(installing&&IsHandleCreated)BeginInvoke(new Action(()=>{if(installing)status.Text=msg;}));};
  try{
   await Task.Run(()=>Releases.Install(release));
   headline.Text="Update installed";info.Text="Open Start.exe again to play "+release.Version+".";
   status.Text="Your settings and records are ready.";primary.Visible=notes.Visible=false;
   back.Text="Close";
  }catch(Exception ex){
   headline.Text="Update stopped";info.Text=ex.Message;status.Text="Check Local\\setup.log for build details.";
   primary.Enabled=notes.Enabled=true;
  }finally{
   Kit.Status=previous;installing=false;back.Enabled=true;bar.Visible=false;auto.Visible=!Releases.Installed;
  }
 }
 internal static bool Open(){
  using(var form=new UpdateWindow())form.ShowDialog();
  return Releases.Installed;
 }
}
