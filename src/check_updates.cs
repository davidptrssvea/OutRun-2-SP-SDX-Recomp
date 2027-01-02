// Compile alongside Kit.cs, Updates.cs and Setup.cs with /main:UpdateChecks.
// Run the resulting console EXE from an empty temporary folder, passing the portable ZIP.
using System;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Linq;

static class UpdateChecks {
 static void Test(bool ok,string name){
  if(!ok)throw new Exception(name);
  Console.WriteLine("PASS "+name);
 }
 static void Reject(Action action,string name){
  try{action();}catch(IOException){Test(true,name);return;}
  throw new Exception(name);
 }
 static byte[] Fixture(params string[] names){
  using(var bytes=new MemoryStream()){
   using(var zip=new ZipArchive(bytes,ZipArchiveMode.Create,true)){
    foreach(var name in names)using(var data=zip.CreateEntry(name).Open())data.WriteByte(42);
   }
   return bytes.ToArray();
  }
 }
 static Releases.Release Describe(byte[] b){
  var r=new Releases.Release{tag_name="v"+Kit.Version};
  using(var s=new MemoryStream(b))
   r.assets=new[]{new Releases.Asset{name=r.Name,size=b.Length,digest="sha256:"+Kit.Hash(s)}};
  return r;
 }
 // Packaging runs from an empty, disposable directory. Simulate a
 // directory handle that blocks renames and an exclusive file lock.
 static void CheckCommit(string temp,string kit){
  Test(Kit.Root==Kit.Host&&!Directory.Exists(Kit.Data),"isolated installer root");
  Kit.Bundle=kit;
  string work=Path.Combine(temp,"work"),bin=Path.Combine(work,"win64");
  string stage=Path.Combine(work,"game");
  Directory.CreateDirectory(bin);Directory.CreateDirectory(stage);
  File.WriteAllText(Path.Combine(stage,"marker"),"unchanged");
  File.WriteAllText(Path.Combine(work,"OutRun.ini"),"my settings");
  File.WriteAllText(Path.Combine(bin,"or2.exe"),"first");
  bool keep=false;
  string cwd=Directory.GetCurrentDirectory();
  try{
   Directory.SetCurrentDirectory(bin);
   Kit.Commit(work,stage,bin,false,1,ref keep,"first");
  }finally{Directory.SetCurrentDirectory(cwd);}
  string installed=Path.Combine(Kit.Bin,"or2.exe");
  Test(!keep&&File.ReadAllText(installed)=="first","open staging directory");
  File.WriteAllText(Path.Combine(work,"OutRun.ini"),"new settings");
  File.WriteAllText(Path.Combine(bin,"or2.exe"),"second");
  bool blocked=false;
  using(var held=File.Open(Kit.Ini,FileMode.Open,FileAccess.Read,FileShare.None)){
   try{Kit.Commit(work,stage,bin,false,2,ref keep,"second");}
   catch(IOException){blocked=true;}
   catch(UnauthorizedAccessException){blocked=true;}
  }
  Test(blocked&&!keep&&File.ReadAllText(installed)=="first"&&File.ReadAllText(Kit.Ini)=="my settings"
   &&File.ReadAllText(Kit.Installer)=="first","locked settings roll back binaries and metadata");
  File.WriteAllText(Path.Combine(bin,"or2.exe"),"second");
  Kit.Commit(work,stage,bin,false,2,ref keep,"second");
  Test(!keep&&File.ReadAllText(installed)=="second"&&File.ReadAllText(Kit.Installer)=="second"
   &&File.ReadAllText(Path.Combine(Kit.Game,"marker"))=="unchanged","upgrade after unlock");
 }
 static void Main(string[] args){
  string temp=Path.Combine(Kit.Host,"cases-"+Guid.NewGuid().ToString("N"));
  Directory.CreateDirectory(temp);
  Test(Releases.Newer("0.8.0-rc10","0.8.0-rc9"),"RC numbers");
  Test(Releases.Newer("0.8.0","0.8.0-rc10"),"stable after RC");
  Test(!Releases.Newer("0.8.0-rc9","0.8.0")&&!Releases.Newer("0.8.0","0.8.0"),"no downgrade or repeat");
  Test(!Releases.Newer("0.8.1-rc9-wheel22","0.8.0")&&!Releases.Newer("../8.0.0","0.8.0"),"skip experimental and malformed tags");
  string json="[{\"tag_name\":\"v0.9.0-rc1-wheel3\"},{\"tag_name\":\"v1.0.0\",\"draft\":true},{\"tag_name\":\"v0.8.0-rc9\"},{\"tag_name\":\"v0.8.0-rc7\"}]";
  Test(Releases.Select(Encoding.UTF8.GetBytes(json)).Version=="0.8.0-rc9","mixed release list");
  string kit=Path.Combine(temp,"kit");
  var b=File.ReadAllBytes(args[0]);var r=Describe(b);
  var a=r.Portable;string digest=a.digest;
  a.digest=null;
  Reject(()=>Releases.Unpack(r,b,kit),"missing digest");
  a.digest=digest;b[0]^=1;
  Reject(()=>Releases.Unpack(r,b,kit),"changed ZIP");
  b[0]^=1;
  Test(!Directory.Exists(kit),"no writes before checksum");
  foreach(string name in new[]{"SDX-RC9/../escape","SDX-RC9/Local:stream","SDX-RC9/..\\escape","SDX-RC9/CON","SDX-RC9//root"}){
   byte[] malformed=Fixture(name);
   Reject(()=>Releases.Unpack(Describe(malformed),malformed,kit),"reject "+name);
  }
  var dup=Fixture("SDX-RC9/a","SDX-RC9/A");
  Reject(()=>Releases.Unpack(Describe(dup),dup,Path.Combine(temp,"duplicate")),"duplicate entry");
  var partial=Fixture("SDX-RC9/SetupHost.exe");
  Reject(()=>Releases.Unpack(Describe(partial),partial,Path.Combine(temp,"partial")),"incomplete kit");
  Test(!File.Exists(Path.Combine(temp,"escape")),"no write outside destination");
  Releases.Unpack(r,b,kit);
  Test(File.Exists(Path.Combine(kit,"Start.exe"))&&!Directory.Exists(Path.Combine(kit,"Local")),"portable archive");
  CheckCommit(temp,kit);
  r.tag_name="v9.9.9";a.name=r.Name;
  Reject(()=>Releases.Unpack(r,b,Path.Combine(temp,"mismatch")),"wrong version");
 }
}
