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
 static void Main(string[] args){
  string temp=Path.Combine(Kit.Host,"cases-"+Guid.NewGuid().ToString("N"));
  Directory.CreateDirectory(temp);
  Test(Releases.Newer("0.8.0-rc10","0.8.0-rc9"),"RC numbers");
  Test(Releases.Newer("0.8.0","0.8.0-rc10"),"stable after RC");
  Test(!Releases.Newer("0.8.0-rc8","0.8.0")&&!Releases.Newer("0.8.0","0.8.0"),"no downgrade or repeat");
  Test(!Releases.Newer("0.8.1-rc9-wheel22","0.8.0")&&!Releases.Newer("../8.0.0","0.8.0"),"skip experimental and malformed tags");
  string json="[{\"tag_name\":\"v0.9.0-rc1-wheel3\"},{\"tag_name\":\"v1.0.0\",\"draft\":true},{\"tag_name\":\"v0.8.0-rc8\"},{\"tag_name\":\"v0.8.0-rc7\"}]";
  Test(Releases.Select(Encoding.UTF8.GetBytes(json)).Version=="0.8.0-rc8","mixed release list");
  string kit=Path.Combine(temp,"kit");
  var b=File.ReadAllBytes(args[0]);var r=Describe(b);
  var a=r.Portable;string digest=a.digest;
  a.digest=null;
  Reject(()=>Releases.Unpack(r,b,kit),"missing digest");
  a.digest=digest;b[0]^=1;
  Reject(()=>Releases.Unpack(r,b,kit),"changed ZIP");
  b[0]^=1;
  Test(!Directory.Exists(kit),"no writes before checksum");
  foreach(string name in new[]{"SDX-RC8/../escape","SDX-RC8/Local:stream","SDX-RC8/..\\escape","SDX-RC8/CON","SDX-RC8//root"}){
   byte[] malformed=Fixture(name);
   Reject(()=>Releases.Unpack(Describe(malformed),malformed,kit),"reject "+name);
  }
  var dup=Fixture("SDX-RC8/a","SDX-RC8/A");
  Reject(()=>Releases.Unpack(Describe(dup),dup,Path.Combine(temp,"duplicate")),"duplicate entry");
  var partial=Fixture("SDX-RC8/SetupHost.exe");
  Reject(()=>Releases.Unpack(Describe(partial),partial,Path.Combine(temp,"partial")),"incomplete kit");
  Test(!File.Exists(Path.Combine(temp,"escape")),"no write outside destination");
  Releases.Unpack(r,b,kit);
  Test(File.Exists(Path.Combine(kit,"Start.exe"))&&!Directory.Exists(Path.Combine(kit,"Local")),"portable archive");
  r.tag_name="v9.9.9";a.name=r.Name;
  Reject(()=>Releases.Unpack(r,b,Path.Combine(temp,"mismatch")),"wrong version");
 }
}
