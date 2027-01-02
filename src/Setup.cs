using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;

// The legacy FolderBrowserDialog copies its result through a MAX_PATH
// buffer. Request the shell item's allocated Unicode path instead.
static class GameFolder {
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]
 static extern uint GetLongPathNameW(string shortPath,System.Text.StringBuilder path,uint size);
 [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
 interface Item {
    void BindToHandler(IntPtr context,ref Guid handler,ref Guid iid,out IntPtr value);
    void GetParent(out Item parent);
    void GetDisplayName(uint kind,[MarshalAs(UnmanagedType.LPWStr)]out string path);
 }
 [ComImport, Guid("D57C7288-D4AD-4768-BE02-9D969532D960"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
 interface Picker {
    [PreserveSig] int Show(IntPtr owner);
    void SetFileTypes(uint count,IntPtr specs);
    void SetFileTypeIndex(uint i);
    void GetFileTypeIndex(out uint i);
    void Advise(IntPtr listener,out uint token);
    void Unadvise(uint token);
    void SetOptions(uint flags);
    void GetOptions(out uint flags);
    void SetDefaultFolder(Item item);
    void SetFolder(Item item);
    void GetFolder(out Item item);
    void GetCurrentSelection(out Item item);
    void SetFileName([MarshalAs(UnmanagedType.LPWStr)]string name);
    void GetFileName([MarshalAs(UnmanagedType.LPWStr)]out string name);
    void SetTitle([MarshalAs(UnmanagedType.LPWStr)]string text);
    void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)]string text);
    void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)]string text);
    void GetResult(out Item item);
 }
 internal static string Choose(IntPtr owner){
    var cls=Type.GetTypeFromCLSID(new Guid("DC1C5A9C-E88A-4DDE-A5A1-60F82A20AEF7"),true);
    var picker=(Picker)Activator.CreateInstance(cls);
    Item item=null;
    try{
       const uint folders=0x20,fileSystem=0x40,pathExists=0x800;
       uint flags;picker.GetOptions(out flags);
       picker.SetOptions(flags|folders|fileSystem|pathExists);
       picker.SetTitle("Choose or2g, disk0 or Jennifer");
       int result=picker.Show(owner);
       if(result==unchecked((int)0x800704C7))return null;
       Marshal.ThrowExceptionForHR(result);
       picker.GetResult(out item);
       string path;item.GetDisplayName(0x80058000,out path);
       // Some shell versions return the DOS spelling for deep folders.
       var full=new System.Text.StringBuilder(32768);
       uint count=GetLongPathNameW(path,full,(uint)full.Capacity);
       return count>0&&count<full.Capacity?full.ToString():path;
    }finally{
       if(item!=null)Marshal.ReleaseComObject(item);
       Marshal.ReleaseComObject(picker);
    }
 }
}

sealed class Setup:Form {
 static readonly Color night=Color.FromArgb(14,17,45), ice=Color.FromArgb(107,231,245),
  gold=Color.FromArgb(255,210,76), pink=Color.FromArgb(255,79,122), tile=Color.FromArgb(34,40,78);
 readonly TextBox path=new TextBox();
 readonly ComboBox display=new ComboBox(), preset=new ComboBox(), resolution=new ComboBox(), rate=new ComboBox();
 readonly Label pad=new Label(), status=new Label(), step=new Label();
 readonly Timer timer=new Timer();
 Button play,install,restore,bench;
 bool busy; float scale;
 [StructLayout(LayoutKind.Sequential)] struct State {
  public uint packet;public ushort buttons;public byte brake,gas;public short x,y,rx,ry;
 }
 [DllImport("xinput1_4.dll")]static extern int XInputGetState(int index,out State state);
 [DllImport("user32.dll")]static extern short GetAsyncKeyState(int key);
 int px(float n){return (int)Math.Round(n*scale);}
 Font Face(float n,bool bold){return new Font("Segoe UI",n*scale,bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel);}
 T Place<T>(T c,int x,int y,int w,int h) where T:Control{
  c.Bounds=new Rectangle(px(x),px(y),px(w),px(h));Controls.Add(c);return c;
 }
 Label LabelAt(Label c,string text,int x,int y,int w,int h,Color ink,int size=15){
  c.UseMnemonic=false;c.Text=text;c.ForeColor=ink;c.Font=Face(size,true);c.TextAlign=ContentAlignment.MiddleLeft;
  return Place(c,x,y,w,h);
 }
 Button ActionAt(string text,int x,int y,int w,Color color,Action action){
  Button b=new Button{Text=text,UseMnemonic=false,FlatStyle=FlatStyle.Flat,BackColor=color,ForeColor=color==tile?Color.White:night,Font=Face(15,true),Cursor=Cursors.Hand};
  b.FlatAppearance.BorderSize=0;b.Click+=(s,e)=>action();return Place(b,x,y,w,42);
 }
 void Choices(ComboBox c,string label,int x,int w,string[] options,int selected){
  LabelAt(new Label(),label,x,291,w,26,ice,14);
  c.DropDownStyle=ComboBoxStyle.DropDownList;c.Font=Face(16,true);c.FlatStyle=FlatStyle.Flat;
  c.BackColor=tile;c.ForeColor=Color.White;c.Items.AddRange(options);
  c.SelectedIndex=Math.Max(0,Math.Min(options.Length-1,selected));Place(c,x,321,w,36);
 }
 int Read(string key,int def){
  if(File.Exists(Kit.Ini))foreach(string line in File.ReadLines(Kit.Ini)){
   int n;if(line.StartsWith(key+"=")&&int.TryParse(line.Substring(key.Length+1).Split(' ')[0],out n))return n;
  }
  return def;
 }
 protected override void OnHandleCreated(EventArgs e){
  base.OnHandleCreated(e);
  SveaTitleBar.Apply(Handle,SystemInformation.HighContrast);
 }
 protected override void OnSystemColorsChanged(EventArgs e){
  base.OnSystemColorsChanged(e);
  if(IsHandleCreated)SveaTitleBar.Apply(Handle,SystemInformation.HighContrast);
 }
 internal Setup(){
  using(Graphics g=CreateGraphics())scale=Math.Min(g.DpiX/96f,Math.Min(Screen.PrimaryScreen.WorkingArea.Height/704f,Screen.PrimaryScreen.WorkingArea.Width/860f));
  AutoScaleMode=AutoScaleMode.None;DoubleBuffered=true;StartPosition=FormStartPosition.CenterScreen;
  FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;BackColor=night;ForeColor=Color.White;
  Text="SDX  /  Portable setup";Font=Face(15,false);ClientSize=new Size(px(820),px(654));
  LabelAt(step,"01    YOUR GAME     /     SDX 1.003",34,143,750,28,gold);
  LabelAt(new Label(),"Browse or paste the folder containing Jennifer_VGA. Your original stays read-only.",34,174,760,26,Color.White,15);
  path.Font=Face(17,false);path.BackColor=tile;path.ForeColor=Color.White;path.BorderStyle=BorderStyle.FixedSingle;
  Place(path,34,214,508,32);
  ActionAt("Browse",556,206,106,tile,()=>{
   try{
     string dir=GameFolder.Choose(Handle);
     if(dir!=null){path.Text=dir;path.SelectionStart=dir.Length;path.ScrollToCaret();}
   }catch(COMException){status.Text="Paste the full path to your extracted game folder.";path.Focus();}
  });
  ActionAt("Verify",674,206,112,ice,()=>{
   string input=path.Text;
   if(String.IsNullOrWhiteSpace(input)&&File.Exists(Kit.Installer))
    Work(()=>Kit.Doctor(),"Verified game files, settings and graphics driver.");
   else Work(()=>Kit.Status(Kit.CheckSource(input)),"");
  });
  LabelAt(new Label(),"02    DISPLAY & GRAPHICS",34,260,750,26,gold);
  Choices(display,"DISPLAY",34,214,Screen.AllScreens.Select((s,i)=>(i+1)+"   /   "+s.Bounds.Width+" x "+s.Bounds.Height).ToArray(),Kit.Number(Kit.Monitor,0));
  Choices(preset,"PROFILE",263,206,new[]{"Arcade Original","Arcade Plus","Deluxe","Sunset Edition"},Read("coast",2));
  Choices(resolution,"INTERNAL SIZE",484,175,new[]{"1280 x 720","1600 x 900","1920 x 1080","2560 x 1440","3200 x 1800","3840 x 2160","2560 x 1080","3440 x 1440","3840 x 1600","3840 x 1080","5120 x 1440","5120 x 2160","7680 x 1440"},Read("resolution",2));
  Choices(rate,"REFRESH",674,112,new[]{"60 Hz","120 Hz 3D"},Read("frame_rate",60)==120?1:0);
  LabelAt(new Label(),"03    INPUT CHECK     /     PRESS A BUTTON OR AN ARROW KEY",34,371,760,24,gold,14);
  LabelAt(pad,"",34,403,752,32,Color.White,15);
  LabelAt(status,"",34,451,752,61,ice,15);
  install=ActionAt("Build & install",34,529,184,gold,()=>Go(false));
  restore=ActionAt("Restore settings",229,529,166,tile,()=>Work(()=>Kit.Restore(),"Settings restored.",true));
  bench=ActionAt("Run benchmark",407,529,173,tile,()=>Go(true));
  play=ActionAt("Save & play",593,529,193,ice,()=>Go(false,true));
  LabelAt(new Label(),"Hold Shift when opening Start.exe to return to setup.",34,597,520,29,Color.FromArgb(175,189,222),14);
  ActionAt("Check for updates",593,590,193,tile,()=>{if(UpdateWindow.Open())Close();});
  timer.Interval=90;timer.Tick+=(s,e)=>Input();timer.Start();
  FormClosing+=(s,e)=>{if(busy)e.Cancel=true;};
  FormClosed+=(s,e)=>timer.Dispose();
  Kit.Status=msg=>{if(IsHandleCreated&&!IsDisposed)BeginInvoke(new Action(()=>status.Text=msg));};
  UpdateButtons();
  status.Text=Kit.Issue().Length>0?Kit.Issue():Kit.Ready?"Ready. Run benchmark to test the selected settings during a short automatic drive.":
    Directory.Exists(Kit.Offline)?"Offline setup. Packages beside Start.exe will be verified before installation.":
    "Setup downloads verified tools from MSYS2 (about 117 MB). Allow 3.2 GB free. The first local build takes several minutes.";
 }
 void UpdateButtons(){
  bool ok=Kit.Ready;
  play.Enabled=bench.Enabled=ok;
  install.Text=ok||File.Exists(Kit.Installer)&&File.ReadAllText(Kit.Installer)==Kit.Version?"Rebuild":File.Exists(Path.Combine(Kit.Game,"Jennifer_VGA"))?"Upgrade":"Build & install";
  restore.Enabled=Directory.Exists(Kit.Backup);
  if(File.Exists(Path.Combine(Kit.Game,"Jennifer_VGA")))step.Text="01    LOCAL COPY     /     LEAVE BLANK TO REUSE";
 }
 void Go(bool test,bool launch=false){
  int s=display.SelectedIndex,p=preset.SelectedIndex,r=resolution.SelectedIndex,h=rate.SelectedIndex==1?120:60;
  string input=path.Text;
  bool changed=p!=Read("coast",2)||s!=Kit.Number(Kit.Monitor,0)||r!=Read("resolution",2)||h!=Read("frame_rate",60);
  if(File.Exists(Kit.Ini)&&p==Read("coast",2))p=-1;
  if(test||launch){
    Work(()=>{if(changed)Kit.Apply(s,p,r,h);
       if(launch)Start.Launch();else Kit.Status(Start.Test());},
       launch?"Ready to drive":"");
  }else Work(()=>{Kit.Install(input,null,s,p,r,h);Kit.Graphics();},"Installation and graphics check complete. Choose Save & play or Run benchmark.");
 }
 async void Work(Action task,string done,bool reload=false){
  if(busy)return;busy=true;status.ForeColor=ice;status.Text="Working...";timer.Stop();
  foreach(Control c in Controls)if(!(c is Label))c.Enabled=false;
  try{
   await Task.Run(task);
   if(Releases.Installed){busy=false;Close();return;}
   if(done.Length>0)status.Text=done;
   if(reload){
    display.SelectedIndex=Math.Max(0,Math.Min(display.Items.Count-1,Kit.Number(Kit.Monitor,0)));
    preset.SelectedIndex=Read("coast",2);resolution.SelectedIndex=Read("resolution",2);rate.SelectedIndex=Read("frame_rate",60)==120?1:0;
   }
  }catch(Exception e){status.ForeColor=pink;status.Text=e.Message;Kit.Report(e.ToString());}
  finally{
   busy=false;
   if(!IsDisposed){foreach(Control c in Controls)c.Enabled=true;UpdateButtons();timer.Start();}
  }
 }
 void Input(){
  string t="";int n=0;
  if(ContainsFocus)for(int i=37;i<=40;i++)if(GetAsyncKeyState(i)<0)t+=((Keys)i).ToString()+"  ";
  for(int i=0;i<4;i++){
   State s;if(XInputGetState(i,out s)!=0)continue;
   if(n++<2){
    string button=(s.buttons&4096)!=0?"A":(s.buttons&8192)!=0?"B":(s.buttons&16384)!=0?"X":(s.buttons&32768)!=0?"Y":s.buttons==0?"—":s.buttons.ToString("X4");
    t+=String.Format("P{0}   Steer {1:+0;-0;0}%   LT {2}   RT {3}   {4}      ",i+1,s.x*100/32768,s.brake,s.gas,button);
   }
  }
  pad.Text=String.IsNullOrEmpty(t)?"Wheel setup    /    Press W in the game menu after installation":t;
 }
 protected override void OnPaint(PaintEventArgs e){
  base.OnPaint(e);Banner(e.Graphics,scale,"OutRun 2 SP");
 }
 internal static void Banner(Graphics g,float scale,string title){
  g.ScaleTransform(scale,scale);g.SmoothingMode=SmoothingMode.AntiAlias;
  using(var sky=new LinearGradientBrush(new Rectangle(0,0,820,130),Color.FromArgb(78,36,153),pink,90f))g.FillRectangle(sky,0,0,820,130);
  using(var sun=new SolidBrush(gold))for(int y=0;y<88;y++)if(y<52||y%8<5){
    float w=(float)Math.Sqrt(48*48-(y-48)*(y-48));g.FillRectangle(sun,648-w,y+9,w*2,1.3f);
  }
  using(var water=new SolidBrush(Color.FromArgb(20,152,191)))g.FillRectangle(water,0,97,820,36);
  using(var dark=new SolidBrush(night)){
   g.FillPolygon(dark,new[]{new Point(0,0),new Point(524,0),new Point(438,132),new Point(0,132)});
   foreach(int x in new[]{744,790}){
    g.FillPolygon(dark,new[]{new Point(x,38),new Point(x+4,38),new Point(x+27,129),new Point(x+15,129)});
    for(int i=0;i<9;i++){
     double a=i*.60-3.98;float dx=(float)Math.Cos(a)*54,dy=(float)Math.Sin(a)*31;
     using(GraphicsPath leaf=new GraphicsPath()){
       leaf.AddBezier(x,40,x+dx*.5f,22+dy,x+dx,35+dy,x+dx,47+dy);
       leaf.AddBezier(x+dx,47+dy,x+dx,35+dy,x+dx*.5f,38+dy,x,40);g.FillPath(dark,leaf);
     }
    }
   }
  }
  int j=0;foreach(Color c in new[]{pink,gold,Color.White})using(var stripe=new Pen(c,6))g.DrawLine(stripe,525+11*j,0,439+11*j++,132);
  using(var a=new SolidBrush(ice))using(var b=new SolidBrush(pink))using(var f=new Font("Segoe UI",14,FontStyle.Bold,GraphicsUnit.Pixel))using(var big=new Font("Segoe UI",39,FontStyle.Bold|FontStyle.Italic,GraphicsUnit.Pixel)){
    g.FillRectangle(a,0,130,820,3);g.DrawString("S D X     /     P O R T A B L E      +      "+Kit.Version,f,a,31,18);
    g.DrawString(title,big,b,31,47);g.DrawString(title,big,Brushes.White,29,44);
  }
 }
}

internal static class SveaTitleBar
{
    // Windows uses COLORREF (BGR). Keep native system buttons and hit testing.
    [System.Runtime.InteropServices.DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(System.IntPtr hwnd, int attribute, ref int value, int bytes);
    public static int LastResult = int.MinValue;
    public static void Apply(System.IntPtr hwnd, bool contrast)
    {
        if (hwnd == System.IntPtr.Zero) return;
        try {
            int dark = contrast ? 0 : 1;
            int caption = contrast ? -1 : 0x140502;
            int text = contrast ? -1 : 0xFFFAF8;
            int border = contrast ? -1 : 0x543C26;
            DwmSetWindowAttribute(hwnd, 20, ref dark, 4);
            LastResult = DwmSetWindowAttribute(hwnd, 35, ref caption, 4)
                       | DwmSetWindowAttribute(hwnd, 36, ref text, 4)
                       | DwmSetWindowAttribute(hwnd, 34, ref border, 4);
        } catch (System.DllNotFoundException) {
        } catch (System.EntryPointNotFoundException) {}
    }
}
