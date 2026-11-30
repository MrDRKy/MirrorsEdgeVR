using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Diagnostics;
using System.Windows.Forms;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text;
using Microsoft.Win32;

static class Program {
    public static string LocalData() { string p=Environment.GetEnvironmentVariable("LOCALAPPDATA"); return String.IsNullOrEmpty(p) ? Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData) : p; }
    [STAThread] static void Main(string[] args) {
        Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
        if (RecoverBeforeLaunch(args)) return;
        Application.Run(new Launcher(args));
    }
    public static string Q(string value) {
        var b=new StringBuilder("\""); int slashes=0;
        foreach(char c in value) { if(c=='\\') { slashes++; continue; } if(c=='\"') { b.Append('\\',slashes*2+1); b.Append(c); slashes=0; continue; } b.Append('\\',slashes); slashes=0; b.Append(c); }
        b.Append('\\',slashes*2); b.Append('"'); return b.ToString();
    }
    public static string CopyUpdater(string root) {
        string dir=Path.Combine(Path.GetTempPath(),"mevr-updater-"+Guid.NewGuid().ToString("N")); Directory.CreateDirectory(dir);
        foreach(string f in new[]{"Update-MirrorEdgeVR.ps1","UpdateApply.ps1","UpdateTransaction.ps1","UpdateZipSafety.ps1","UpdateChild.ps1"}) File.Copy(Path.Combine(root,"tools",f),Path.Combine(dir,f));
        return Path.Combine(dir,"Update-MirrorEdgeVR.ps1");
    }
    static bool RecoverBeforeLaunch(string[] args) {
        try {
            string root=AppDomain.CurrentDomain.BaseDirectory;
            string normalized=Path.GetFullPath(root).TrimEnd('\\','/').ToLowerInvariant(); string key;
            using(var sha=SHA256.Create()) key=BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(normalized))).Replace("-","").Substring(0,24);
            string journal=Path.Combine(LocalData(),"MeVR","tx",key,"journal.json");
            int testIndex=Array.IndexOf(args,"--test-recovery");
            if (!File.Exists(journal)) { if (testIndex>=0 && testIndex+1<args.Length) { File.WriteAllText(args[testIndex+1],"missing journal: "+journal); return true; } return false; }
            var data=new JavaScriptSerializer().Deserialize<Dictionary<string,object>>(File.ReadAllText(journal));
            if (Convert.ToBoolean(data["restored"])) { if (testIndex>=0 && testIndex+1<args.Length) { File.WriteAllText(args[testIndex+1],"journal already restored"); return true; } return false; }
            string runtime=Path.Combine(Path.GetDirectoryName(journal),"runtime","Update-MirrorEdgeVR.ps1");
            if (!File.Exists(runtime)) throw new IOException("The update recovery files are missing.");
            string parameters="-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+Q(runtime)+" -Recover -Root "+Q(root)+" -WaitPid "+Process.GetCurrentProcess().Id;
            int test=Array.IndexOf(args,"--test-recovery");
            if (test>=0 && test+1<args.Length) {
                string temp=Path.GetFullPath(Path.GetTempPath()).TrimEnd('\\')+"\\", result=Path.GetFullPath(args[test+1]);
                if (!Path.GetFullPath(root).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !result.StartsWith(temp,StringComparison.OrdinalIgnoreCase)) throw new IOException("Recovery test paths are not isolated.");
                parameters += " -TestResult "+Q(result);
            } else parameters += " -RestartLauncher";
            Process.Start(new ProcessStartInfo("powershell.exe",parameters){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=root}); return true;
        } catch(Exception ex) { int test=Array.IndexOf(args,"--test-recovery"); if(test>=0 && test+1<args.Length) { try { File.WriteAllText(args[test+1],"error: "+ex.Message); } catch {} } else MessageBox.Show("An interrupted update needs attention: "+ex.Message,"Mirror's Edge VR",MessageBoxButtons.OK,MessageBoxIcon.Error); return true; }
    }
}
static class Shapes {
    public static GraphicsPath Rounded(RectangleF r,float radius) {
        var p=new GraphicsPath(); float d=Math.Min(radius*2,Math.Min(r.Width,r.Height));
        p.AddArc(r.X,r.Y,d,d,180,90); p.AddArc(r.Right-d,r.Y,d,d,270,90); p.AddArc(r.Right-d,r.Bottom-d,d,d,0,90); p.AddArc(r.X,r.Bottom-d,d,d,90,90); p.CloseFigure(); return p;
    }
}
static class SurfacePaint {
    public static void Draw(Control control,Graphics graphics) {
        var state=graphics.Save();
        try {
            Control c=control; int x=0,y=0;
            while(c.Parent!=null) { x+=c.Left; y+=c.Top; c=c.Parent; }
            if(c.BackgroundImage!=null && c.ClientSize.Width>0 && c.ClientSize.Height>0)
                graphics.DrawImage(c.BackgroundImage,new Rectangle(-x,-y,c.ClientSize.Width,c.ClientSize.Height));
            else using(var b=new SolidBrush(c.BackColor)) graphics.FillRectangle(b,control.ClientRectangle);
            var panel=control.Parent as SupportPanel;
            if(panel!=null) {
                graphics.SmoothingMode=SmoothingMode.AntiAlias;
                using(var path=Shapes.Rounded(new RectangleF(1-control.Left,1-control.Top,panel.Width-2,panel.Height-2),12)) {
                    using(var fill=new SolidBrush(Color.FromArgb(238,255,255,255))) graphics.FillPath(fill,path);
                    using(var pen=new Pen(Color.FromArgb(175,185,195))) graphics.DrawPath(pen,path);
                }
            }
        } finally { graphics.Restore(state); }
    }
}
sealed class SurfaceLabel : Label {
    protected override void OnPaint(PaintEventArgs e) { SurfacePaint.Draw(this,e.Graphics); base.OnPaint(e); }
}
sealed class SurfaceLinkLabel : LinkLabel {
    protected override void OnPaint(PaintEventArgs e) { SurfacePaint.Draw(this,e.Graphics); base.OnPaint(e); }
}
sealed class StyledButton : Button {
    readonly bool red, slanted; bool hover; public bool Neutral;
    public StyledButton(bool useRed,bool useSlant) {
        red=useRed; slanted=useSlant; SetStyle(ControlStyles.UserPaint|ControlStyles.AllPaintingInWmPaint|ControlStyles.OptimizedDoubleBuffer|ControlStyles.SupportsTransparentBackColor,true);
        FlatStyle=FlatStyle.Flat; FlatAppearance.BorderSize=0; BackColor=Color.Transparent; ForeColor=red?Color.White:Color.Black;
    }
    protected override void OnMouseEnter(EventArgs e) { hover=true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { hover=false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnPaint(PaintEventArgs e) {
        var g=e.Graphics; SurfacePaint.Draw(this,g); g.SmoothingMode=SmoothingMode.AntiAlias;
        RectangleF r=new RectangleF(1,1,Math.Max(1,Width-2),Math.Max(1,Height-2));
        using(var p=slanted ? new GraphicsPath() : Shapes.Rounded(r,Math.Max(5,Height*.13f))) {
            if(slanted) { float skew=Math.Min(Height*.42f,Width*.07f); p.AddPolygon(new[]{new PointF(r.Left+skew,r.Top),new PointF(r.Right,r.Top),new PointF(r.Right-skew,r.Bottom),new PointF(r.Left,r.Bottom)}); }
            Color fill=red ? (hover?Color.FromArgb(190,0,0):Color.FromArgb(218,0,0)) : (Neutral ? (hover?Color.FromArgb(216,223,232):Color.FromArgb(232,237,244)) : (hover?Color.FromArgb(242,242,242):Color.White));
            using(var brush=new SolidBrush(Enabled?fill:Color.LightGray)) g.FillPath(brush,p);
            if(!red) using(var pen=new Pen(Neutral?Color.FromArgb(115,120,125):Color.FromArgb(190,0,0),1.2f)) g.DrawPath(pen,p);
        }
        string[] lines=Text.Split(new[]{'\n'},2); Color color=Enabled?(red?Color.White:Color.Black):Color.DimGray;
        using(var brush=new SolidBrush(color)) using(var format=new StringFormat { Alignment=StringAlignment.Center, LineAlignment=StringAlignment.Center, Trimming=StringTrimming.EllipsisCharacter }) {
            if(lines.Length==1) g.DrawString(lines[0],Font,brush,new RectangleF(4,0,Width-8,Height),format);
            else { using(var small=new Font(Font.FontFamily,Math.Max(7,Font.Size*.66f),FontStyle.Regular)) { g.DrawString(lines[0],Font,brush,new RectangleF(4,3,Width-8,Height*.48f),format); g.DrawString(lines[1],small,brush,new RectangleF(5,Height*.48f,Width-10,Height*.44f),format); } }
        }
        if(Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(g,new Rectangle(5,5,Math.Max(1,Width-10),Math.Max(1,Height-10)),color,Color.Transparent);
    }
}
sealed class WindowGlyph : Control {
    readonly bool close; bool hover;
    public WindowGlyph(bool isClose) { close=isClose; SetStyle(ControlStyles.UserPaint|ControlStyles.SupportsTransparentBackColor|ControlStyles.OptimizedDoubleBuffer,true); BackColor=Color.Transparent; Cursor=Cursors.Hand; TabStop=true; AccessibleRole=AccessibleRole.PushButton; }
    protected override void OnMouseEnter(EventArgs e) { hover=true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { hover=false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnKeyDown(KeyEventArgs e) { if(e.KeyCode==Keys.Enter || e.KeyCode==Keys.Space) { OnClick(EventArgs.Empty); e.Handled=true; } base.OnKeyDown(e); }
    protected override void OnPaint(PaintEventArgs e) {
        var g=e.Graphics; SurfacePaint.Draw(this,g); g.SmoothingMode=SmoothingMode.AntiAlias;
        float cx=Width/2f,cy=Height/2f,half=Math.Min(Width,Height)*.22f;
        using(var pen=new Pen(hover?Color.FromArgb(210,0,0):Color.Black,Math.Max(1.5f,Width*.065f))) { pen.StartCap=LineCap.Round; pen.EndCap=LineCap.Round; if(close) { g.DrawLine(pen,cx-half,cy-half,cx+half,cy+half); g.DrawLine(pen,cx+half,cy-half,cx-half,cy+half); } else g.DrawLine(pen,cx-half,cy,cx+half,cy); }
    }
}
sealed class SupportPanel : Panel {
    public SupportPanel() { SetStyle(ControlStyles.UserPaint|ControlStyles.SupportsTransparentBackColor|ControlStyles.OptimizedDoubleBuffer,true); BackColor=Color.Transparent; }
    protected override void OnPaint(PaintEventArgs e) { SurfacePaint.Draw(this,e.Graphics); e.Graphics.SmoothingMode=SmoothingMode.AntiAlias; using(var p=Shapes.Rounded(new RectangleF(1,1,Width-2,Height-2),12)) { using(var b=new SolidBrush(Color.FromArgb(238,255,255,255))) e.Graphics.FillPath(b,p); using(var pen=new Pen(Color.FromArgb(175,185,195))) e.Graphics.DrawPath(pen,p); } base.OnPaint(e); }
}
sealed class RunnerMark : Control {
    public RunnerMark() { SetStyle(ControlStyles.UserPaint|ControlStyles.SupportsTransparentBackColor|ControlStyles.OptimizedDoubleBuffer,true); BackColor=Color.Transparent; }
    protected override void OnPaint(PaintEventArgs e) {
        SurfacePaint.Draw(this,e.Graphics); e.Graphics.SmoothingMode=SmoothingMode.AntiAlias; float w=Width,h=Height;
        using(var b=new SolidBrush(Color.FromArgb(218,0,0))) using(var top=new GraphicsPath()) using(var lower=new GraphicsPath()) {
            top.StartFigure(); top.AddLine(w*.08f,h*.04f,w*.97f,h*.04f); top.AddLine(w*.97f,h*.04f,w*.80f,h*.49f); top.AddBezier(w*.80f,h*.49f,w*.53f,h*.34f,w*.10f,h*.23f,w*.08f,h*.04f); top.CloseFigure(); e.Graphics.FillPath(b,top);
            lower.StartFigure(); lower.AddBezier(w*.01f,h*.29f,w*.24f,h*.39f,w*.58f,h*.53f,w*.78f,h*.61f); lower.AddLine(w*.78f,h*.61f,w*.63f,h*.98f); lower.AddLine(w*.63f,h*.98f,w*.42f,h*.98f); lower.AddLine(w*.42f,h*.98f,w*.35f,h*.76f); lower.AddLine(w*.35f,h*.76f,w*.16f,h*.98f); lower.AddLine(w*.16f,h*.98f,w*.07f,h*.98f); lower.AddLine(w*.07f,h*.98f,w*.28f,h*.67f); lower.AddLine(w*.28f,h*.67f,w*.20f,h*.52f); lower.CloseFigure(); e.Graphics.FillPath(b,lower);
        }
    }
}
sealed class AccentSlash : Control {
    public AccentSlash() { SetStyle(ControlStyles.UserPaint|ControlStyles.SupportsTransparentBackColor,true); BackColor=Color.Transparent; }
    protected override void OnPaint(PaintEventArgs e) { SurfacePaint.Draw(this,e.Graphics); e.Graphics.SmoothingMode=SmoothingMode.AntiAlias; using(var p=new Pen(Color.FromArgb(218,0,0),Math.Max(2,Width*.25f))) e.Graphics.DrawLine(p,Width*.75f,2,Width*.25f,Height-2); }
}
sealed class RibbonLabel : Control {
    public RibbonLabel() { SetStyle(ControlStyles.UserPaint|ControlStyles.SupportsTransparentBackColor|ControlStyles.OptimizedDoubleBuffer,true); BackColor=Color.Transparent; ForeColor=Color.White; }
    protected override void OnPaint(PaintEventArgs e) {
        var g=e.Graphics; SurfacePaint.Draw(this,g); g.SmoothingMode=SmoothingMode.AntiAlias; float w=Width,h=Height,skew=Math.Min(h*.4f,w*.06f);
        using(var b=new SolidBrush(Color.FromArgb(218,0,0))) g.FillPolygon(b,new[]{new PointF(skew,0),new PointF(w,0),new PointF(w-skew,h),new PointF(0,h)});
        using(var b=new SolidBrush(ForeColor)) using(var f=new StringFormat { Alignment=StringAlignment.Near,LineAlignment=StringAlignment.Center,Trimming=StringTrimming.EllipsisCharacter }) g.DrawString(Text,Font,b,new RectangleF(skew+10,0,w-skew*2-10,h),f);
    }
}
sealed class RedCheckBox : CheckBox {
    public RedCheckBox() { SetStyle(ControlStyles.UserPaint|ControlStyles.SupportsTransparentBackColor|ControlStyles.OptimizedDoubleBuffer,true); BackColor=Color.Transparent; }
    protected override void OnPaint(PaintEventArgs e) {
        var g=e.Graphics; SurfacePaint.Draw(this,g); g.SmoothingMode=SmoothingMode.AntiAlias; float side=Math.Min(Height-4,Height*.8f),top=(Height-side)/2f;
        using(var p=Shapes.Rounded(new RectangleF(1,top,side,side),3)) {
            using(var b=new SolidBrush(Checked?Color.FromArgb(218,0,0):Color.White)) g.FillPath(b,p);
            if(!Checked) using(var pen=new Pen(Color.Gray,1)) g.DrawPath(pen,p);
        }
        if(Checked) using(var pen=new Pen(Color.White,Math.Max(2,side*.12f))) { pen.StartCap=LineCap.Round; pen.EndCap=LineCap.Round; g.DrawLines(pen,new[]{new PointF(side*.23f,top+side*.50f),new PointF(side*.43f,top+side*.70f),new PointF(side*.78f,top+side*.30f)}); }
        using(var b=new SolidBrush(Enabled?ForeColor:Color.Gray)) using(var f=new StringFormat { Alignment=StringAlignment.Near,LineAlignment=StringAlignment.Center,Trimming=StringTrimming.EllipsisCharacter }) g.DrawString(Text,Font,b,new RectangleF(side+15,0,Math.Max(1,Width-side-15),Height),f);
    }
}
sealed class Launcher : Form {
    readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    readonly string settings = Path.Combine(Program.LocalData(), "MeVR", "launcher.json");
    readonly string[] args; readonly Image backdrop;
    Button main, update; CheckBox auto, english; TextBox game; Label version; bool installed, installScreen, available;
    string latest = ""; bool noNetwork;
    public Launcher(string[] arguments) {
        args = arguments; noNetwork = Array.IndexOf(args, "--no-network") >= 0;
        string versionFile=Path.Combine(root,"VERSION"); string launchVersion=File.Exists(versionFile) ? File.ReadAllText(versionFile).Trim() : "Development";
        Text = "Mirror's Edge VR by MrDRKy · " + launchVersion; Log("Launcher version="+launchVersion); FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.CenterScreen; ClientSize = new Size(1200, 500);
        if (Value("--test-live-paint")!=null) { StartPosition=FormStartPosition.Manual; Location=new Point(-1500,-800); ShowInTaskbar=false; }
        DoubleBuffered = true; Font = new Font("Segoe UI", 10); BackColor = Color.White;
        using (var s = typeof(Launcher).Assembly.GetManifestResourceStream("background.png")) using (var loaded = Image.FromStream(s)) backdrop = new Bitmap(loaded);
        BackgroundImage = backdrop; BackgroundImageLayout = ImageLayout.Stretch;
        try { using (var si = typeof(Launcher).Assembly.GetManifestResourceStream("logo.ico")) if (si != null) Icon = new Icon(si); } catch {}
        MouseDown += Drag; installed = File.Exists(Path.Combine(root, @"build\installed-vr\state.json"));
        installScreen = Value("--screen") == "install" || Value("--test-install") != null; Build();
        float testScale; if (float.TryParse(Value("--test-scale"),System.Globalization.NumberStyles.Float,System.Globalization.CultureInfo.InvariantCulture,out testScale) && testScale>=1 && testScale<=2) { Scale(new SizeF(testScale,testScale)); ScaleTestFonts(this,testScale); }
        Shown += async delegate {
            string live=Value("--test-live-paint");
            if (live!=null) {
                await Task.Delay(300); Invalidate(true); Update(); CaptureNativeWindow(Path.Combine(live,"initial.png"));
                installScreen=true; Build(); Invalidate(true); Update(); await Task.Delay(200);
                installed=true; installScreen=false; Build(); Invalidate(true); Update(); await Task.Delay(300);
                CaptureNativeWindow(Path.Combine(live,"play.png")); Close(); return;
            }
            string screenshot = Value("--screenshot");
            if (screenshot != null) { if (!installScreen && Value("--feed")!=null) await CheckUpdates(); string state=Value("--state-result"); if (state!=null) File.WriteAllText(state,update.Text); string layout=Value("--layout-result"); if(layout!=null) { var items=new List<Dictionary<string,object>>(); CollectLayout(this,0,0,items); File.WriteAllText(layout,new JavaScriptSerializer().Serialize(items)); } using (var bitmap = new Bitmap(Width, Height)) { DrawToBitmap(bitmap, ClientRectangle); bitmap.Save(screenshot); } Close(); return; }
            string testGame=Value("--test-install");
            if (testGame!=null) { game.Text=testGame; bool ok=await RunInstall(); string result=Value("--test-result"); if (result!=null) File.WriteAllText(result,ok ? "ok" : "failed"); Close(); return; }
            if (Array.IndexOf(args,"--test-update")>=0) { await ApplyUpdate(); return; }
            if (Array.IndexOf(args,"--test-play")>=0) {
                bool ok=false; string temp=Path.GetFullPath(Path.GetTempPath()).TrimEnd('\\')+"\\";
                try { var st=new JavaScriptSerializer().Deserialize<Dictionary<string,object>>(File.ReadAllText(Path.Combine(root,@"build\installed-vr\state.json"))); string g=Path.GetFullPath(Convert.ToString(st["Game"])); if (Path.GetFullPath(root).StartsWith(temp,StringComparison.OrdinalIgnoreCase) && g.StartsWith(temp,StringComparison.OrdinalIgnoreCase)) ok=await RunScript("",false); } catch(Exception ex) { Log(ex.Message); }
                string result=Value("--test-result"); if (result!=null) File.WriteAllText(result,ok ? "ok" : "failed"); Close(); return;
            }
            if (!noNetwork && auto != null && auto.Checked) await CheckUpdates();
        };
    }
    string Value(string key) { int i = Array.IndexOf(args, key); return i >= 0 && i + 1 < args.Length ? args[i + 1] : null; }
    static void ScaleTestFonts(Control parent,float scale) { foreach(Control c in parent.Controls) { c.Font=new Font(c.Font.FontFamily,c.Font.Size*scale,c.Font.Style); ScaleTestFonts(c,scale); } }
    static void CollectLayout(Control parent,int x,int y,List<Dictionary<string,object>> items) { foreach(Control c in parent.Controls) { int cx=x+c.Left,cy=y+c.Top; items.Add(new Dictionary<string,object> { {"text",c.Text},{"x",cx},{"y",cy},{"width",c.Width},{"height",c.Height} }); CollectLayout(c,cx,cy,items); } }
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool ReleaseCapture();
    [System.Runtime.InteropServices.DllImport("user32.dll",SetLastError=true)] static extern bool PrintWindow(IntPtr hwnd,IntPtr hdc,uint flags);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, int m, int w, int l);
    void Drag(object s, MouseEventArgs e) { if (e.Button == MouseButtons.Left) { ReleaseCapture(); SendMessage(Handle, 0xA1, 2, 0); } }
    void CaptureNativeWindow(string path) { using(var bitmap=new Bitmap(ClientSize.Width,ClientSize.Height)) using(var g=Graphics.FromImage(bitmap)) { IntPtr dc=g.GetHdc(); bool ok; try { ok=PrintWindow(Handle,dc,2); } finally { g.ReleaseHdc(dc); } if(!ok) throw new IOException("Native window capture failed."); bitmap.Save(path); } }
    Label LabelAt(string text, int x, int y, int w, int h, float size, FontStyle style) {
        var l = new SurfaceLabel { Text = text, Location = new Point(x,y), Size = new Size(w,h), BackColor = Color.Transparent, ForeColor = Color.Black, Font = new Font("Segoe UI", size, style), AutoEllipsis = true };
        Controls.Add(l); return l;
    }
    Button ButtonAt(string text,int x,int y,int w,int h,bool red,EventHandler action) {
        var b = new StyledButton(red,red && w>=250 && h>=50) { Text=text, Location=new Point(x,y), Size=new Size(w,h), Cursor=Cursors.Hand, Font=new Font("Segoe UI", 11, FontStyle.Bold), Neutral=(text=="Check for updates" || text=="Browse" || text=="Back") };
        b.Click += action; Controls.Add(b); return b;
    }
    void Build() {
        SuspendLayout();
        var previous=new List<Control>(); foreach(Control c in Controls) previous.Add(c);
        Controls.Clear(); foreach(Control c in previous) c.Dispose();
        int headerY=installScreen?61:98, titleX=installScreen?232:246;
        var mark=new RunnerMark { Location=new Point(installScreen?110:115,headerY), Size=new Size(90,90) }; Controls.Add(mark);
        var slash=new AccentSlash { Location=new Point(installScreen?201:211,headerY), Size=new Size(12,90) }; Controls.Add(slash);
        LabelAt("Mirror's Edge VR",titleX,headerY-14,610,64,37,FontStyle.Bold);
        LabelAt("by MrDRKy",titleX,headerY+50,390,40,23,FontStyle.Bold);
        var min = new WindowGlyph(false) { Location=new Point(1104,13), Size=new Size(30,30), AccessibleName="Minimize" }; Controls.Add(min); min.Click += delegate { WindowState=FormWindowState.Minimized; };
        var close = new WindowGlyph(true) { Location=new Point(1152,13), Size=new Size(30,30), AccessibleName="Close" }; Controls.Add(close); close.Click += delegate { Close(); };
        if (installScreen) {
            var ribbon=new RibbonLabel { Text="Install Mirror's Edge VR", Location=new Point(50,186), Size=new Size(520,62), Font=new Font("Segoe UI",26,FontStyle.Bold) }; Controls.Add(ribbon);
            LabelAt("Choose your Mirror's Edge game folder",50,269,510,28,13,FontStyle.Bold);
            game = new TextBox { Location=new Point(50,305), Width=370, Font=new Font("Segoe UI", 14) }; Controls.Add(game);
            var saved=Path.Combine(Program.LocalData(),"MeVR","game_path.txt");
            if (File.Exists(saved)) game.Text=File.ReadAllText(saved).Trim();
            ButtonAt("Browse",431,305,95,35,false,delegate { using (var dlg=new FolderBrowserDialog()) if (dlg.ShowDialog(this)==DialogResult.OK) game.Text=dlg.SelectedPath; });
            main=ButtonAt("INSTALL",40,366,392,62,true,async delegate { await RunInstall(); }); main.Font=new Font("Segoe UI",34,FontStyle.Bold);
            var back=new SurfaceLinkLabel { Text="Back", Location=new Point(50,447), Size=new Size(80,28), BackColor=Color.Transparent, LinkColor=Color.DimGray, ActiveLinkColor=Color.FromArgb(218,0,0), Font=new Font("Segoe UI",12,FontStyle.Bold), LinkBehavior=LinkBehavior.AlwaysUnderline }; back.Click += delegate { installScreen=false; Build(); }; Controls.Add(back);
        } else {
            main=ButtonAt(installed ? "PLAY" : "INSTALL",54,214,382,78,true,async delegate { if (!installed) { installScreen=true; Build(); } else await RunScript("", false); }); main.Font = new Font("Segoe UI", 40, FontStyle.Bold);
            update=ButtonAt("Check for updates",54,308,217,39,false,async delegate { if (available) await ApplyUpdate(); else await CheckUpdates(); }); update.Font=new Font("Segoe UI",13,FontStyle.Regular);
            var v=Path.Combine(root,"VERSION"); version=LabelAt(File.Exists(v) ? "v"+File.ReadAllText(v).Trim() : "Development",299,313,170,28,12,FontStyle.Regular);
            auto=new RedCheckBox { Text="Check for updates on launch", Location=new Point(54,362), Size=new Size(420,30), BackColor=Color.Transparent, Font=new Font("Segoe UI",13,FontStyle.Bold), Checked=LoadAuto() }; Controls.Add(auto); auto.CheckedChanged += delegate { SaveAuto(auto.Checked); };
            if (EngRegKey()!=null) { english=new RedCheckBox { Text="Play in English", Location=new Point(54,392), Size=new Size(420,30), BackColor=Color.Transparent, Font=new Font("Segoe UI",13,FontStyle.Bold), Checked=File.Exists(LangOrig) || LoadLang() }; Controls.Add(english); english.CheckedChanged += delegate { SaveLang(english.Checked); }; }
            var support=new SupportPanel { Location=new Point(723,298), Size=new Size(299,124) }; Controls.Add(support);
            var supportTitle=new SurfaceLabel { Text="Support My Vision for VR", TextAlign=ContentAlignment.MiddleCenter, BackColor=Color.Transparent, Location=new Point(8,7), Size=new Size(285,32), Font=new Font("Segoe UI",13,FontStyle.Bold) }; support.Controls.Add(supportTitle);
            var boost=new StyledButton(true,false) { Text="Boosty\nSubscribe and help\nchoose what's next", Location=new Point(10,47), Size=new Size(140,65), Font=new Font("Segoe UI",12,FontStyle.Bold), Cursor=Cursors.Hand }; boost.Click += delegate { Open("https://boosty.to/mrdrky"); }; support.Controls.Add(boost);
            var lava=new StyledButton(false,false) { Text="Lava.top\nSay thanks with a\none-time donation", Location=new Point(157,47), Size=new Size(132,65), Font=new Font("Segoe UI",12,FontStyle.Bold), Cursor=Cursors.Hand }; lava.Click += delegate { Open("https://app.lava.top/mrdrky?tabId=donate"); }; support.Controls.Add(lava);
            ButtonAt("GitHub",54,466,70,25,false,delegate { Open("https://github.com/MrDRKy/MirrorsEdgeVR"); });
            ButtonAt("YouTube",129,466,75,25,false,delegate { Open("https://www.youtube.com/channel/UCkByDCkfDbI4nD3qOif7-sQ"); });
            if (installed) ButtonAt("Uninstall",209,466,95,25,false,async delegate { if (MessageBox.Show(this,"Uninstall Mirror's Edge VR?","Uninstall",MessageBoxButtons.YesNo)==DialogResult.Yes) { if (await RunScript("-Uninstall", true)) { installed=false; Build(); } } });
        }
        float sx=ClientSize.Width/1200f, sy=ClientSize.Height/500f;
        if (Math.Abs(sx-1f)>.001f || Math.Abs(sy-1f)>.001f) { foreach(Control c in Controls) c.Scale(new SizeF(sx,sy)); ScaleTestFonts(this,sx); }
        min.TabIndex=Controls.Count+1; close.TabIndex=Controls.Count+2; // window glyphs last in Tab order
        AcceptButton=main; if (Visible) ActiveControl=main; // Enter activates the main button
        ResumeLayout(true); Invalidate(true); Update();
    }
    static void Open(string url) { try { Process.Start(url); } catch (Exception ex) { MessageBox.Show(ex.Message); } }
    bool LoadAuto() { try { return !File.Exists(settings) || File.ReadAllText(settings).Trim() != "false"; } catch { return true; } }
    void SaveAuto(bool b) { try { Directory.CreateDirectory(Path.GetDirectoryName(settings)); File.WriteAllText(settings,b ? "true" : "false"); } catch (Exception ex) { Log(ex.Message); } }
    // Язык игры (Steam-версия): игра берёт его из HKLM\SOFTWARE\WOW6432Node\EA Games\Mirror's Edge (Language/Locale), а не из настройки Steam. Запись в HKLM требует прав администратора — один запрос UAC при смене.
    const string EngKey=@"SOFTWARE\WOW6432Node\EA Games\Mirror's Edge";
    string LangFile { get { return Path.Combine(Path.GetDirectoryName(settings),"language.txt"); } }
    string LangOrig { get { return Path.Combine(Path.GetDirectoryName(settings),"language.orig"); } }
    static string[] EngRead() { try { using (var k=Registry.LocalMachine.OpenSubKey(EngKey)) { if (k==null) return null; return new[]{ (k.GetValue("Language") ?? "").ToString(), (k.GetValue("Locale") ?? "").ToString() }; } } catch { return null; } }
    static string[] EngRegKey() { return EngRead(); }
    bool LoadLang() { try { return File.Exists(LangFile) && File.ReadAllText(LangFile).Trim()=="english"; } catch { return false; } }
    void SaveLang(bool b) { try { Directory.CreateDirectory(Path.GetDirectoryName(settings)); File.WriteAllText(LangFile,b ? "english" : "default"); } catch (Exception ex) { Log(ex.Message); } }
    // Выставляет язык по галочке; исходные значения запоминает в language.orig и возвращает при снятии галочки. Отказ в UAC не мешает запуску игры.
    void ApplyLanguage() {
        try {
            if (english==null) return; var cur=EngRead(); if (cur==null) return;
            string lang, loc;
            if (english.Checked) { if (cur[0].Equals("English",StringComparison.OrdinalIgnoreCase) && cur[1]=="en_US") return; if (!File.Exists(LangOrig)) File.WriteAllText(LangOrig,cur[0]+"|"+cur[1]); lang="English"; loc="en_US"; }
            else { if (!File.Exists(LangOrig)) return; var o=File.ReadAllText(LangOrig).Split('|'); if (o.Length<2) { File.Delete(LangOrig); return; } lang=o[0]; loc=o[1]; }
            string cmd="Set-ItemProperty -LiteralPath 'HKLM:\\"+EngKey.Replace("'","''")+"' -Name Language -Value '"+lang+"'; Set-ItemProperty -LiteralPath 'HKLM:\\"+EngKey.Replace("'","''")+"' -Name Locale -Value '"+loc+"'";
            var psi=new ProcessStartInfo("powershell.exe","-NoProfile -ExecutionPolicy Bypass -EncodedCommand "+Convert.ToBase64String(Encoding.Unicode.GetBytes(cmd))) { Verb="runas", UseShellExecute=true, WindowStyle=ProcessWindowStyle.Hidden };
            using (var p=Process.Start(psi)) p.WaitForExit();
            var after=EngRead(); Log("Language: "+cur[0]+"/"+cur[1]+" -> "+(after==null?"?":after[0]+"/"+after[1]));
            if (!english.Checked && after!=null && after[0]==lang) File.Delete(LangOrig);
        } catch (Exception ex) { Log("Language change skipped: "+ex.Message); }
    }
    void Log(string text) { try { Directory.CreateDirectory(Path.GetDirectoryName(settings)); File.AppendAllText(Path.Combine(Path.GetDirectoryName(settings),"launcher.log"),DateTime.Now+" "+text+Environment.NewLine); } catch {} }
    async Task<bool> RunInstall() {
        if (!File.Exists(Path.Combine(game.Text,@"Binaries\MirrorsEdge.exe"))) { if (Value("--test-install")==null) MessageBox.Show(this,"Choose the folder containing Binaries\\MirrorsEdge.exe."); return false; }
        string arguments="-Install -Game " + Quote(game.Text);
        if (Value("--test-install")!=null) {
            string desktop=Value("--test-desktop"), config=Value("--test-config");
            if (desktop==null || config==null) return false;
            string temp=Path.GetFullPath(Path.GetTempPath()).TrimEnd('\\')+"\\";
            if (!Path.GetFullPath(game.Text).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !Path.GetFullPath(desktop).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !Path.GetFullPath(config).StartsWith(temp,StringComparison.OrdinalIgnoreCase)) return false;
            arguments += " -DesktopDirectory "+Quote(desktop)+" -ConfigDir "+Quote(config);
        }
        bool ok=await RunScript(arguments,true); if (ok) { installed=true; installScreen=false; Build(); } return ok;
    }
    static string Quote(string s) { return Program.Q(s); }
    const string VcLink="https://aka.ms/vs/17/release/vc_redist.x64.exe", VigemLink="https://github.com/nefarius/ViGEmBus/releases/latest";
    static bool Has(string text,string part) { return text.IndexOf(part,StringComparison.OrdinalIgnoreCase)>=0; }
    // Turns installer/launch output into "what happened + what to do". link: optional page to offer.
    static string Explain(int code,string output,bool play,out string link) {
        link=null; string o=output??"";
        if (Has(o,"another desktop shortcut")) return "There is another desktop shortcut named \"Mirror's Edge VR\" that belongs to a different copy of the mod.\n\nWhat to do: rename or delete that shortcut on your desktop, then click Install again.";
        if (Has(o,"Another d3d9.dll")) return "Another d3d9.dll (probably another mod) is already in the game's Binaries folder.\n\nWhat to do: remove that mod, or let this installer replace it (a backup is kept and restored on Uninstall).";
        if (Has(o,"Close Mirror's Edge") || Has(o,"already running")) return "Mirror's Edge or the VR host is already running.\n\nWhat to do: close the game (and any other Mirror's Edge VR window), wait a few seconds and try again.";
        if (Has(o,"MirrorsEdge.exe was not found")) return "The game was not found in the saved folder. It may have been moved or uninstalled.\n\nWhat to do: "+(play ? "click Uninstall, then Install and choose the folder that contains Binaries\\MirrorsEdge.exe." : "choose the folder that contains Binaries\\MirrorsEdge.exe.");
        if (Has(o,"Game folder not given") || Has(o,"Game folder not found") || Has(o,"No game folder selected")) return "The game folder was not found.\n\nWhat to do: click Browse and choose the folder that contains Binaries\\MirrorsEdge.exe.";
        if (Has(o,"Visual C++ Redistributable")) { link=VcLink; return "Microsoft Visual C++ Redistributable 2015-2022 (x64) is not installed, and the VR host cannot start without it.\n\nWhat to do: install it from\n"+VcLink+"\nand try again."; }
        if (Has(o,"update is in progress")) return "An update is in progress.\n\nWhat to do: wait for it to finish, then try again.";
        if (Has(o,"interrupted update")) return "An earlier update was interrupted.\n\nWhat to do: close the launcher and open MirrorsEdgeVR.exe again; it restores the previous version automatically.";
        if (Has(o,"install record is damaged") || Has(o,"VR files did not pass") || Has(o,"saved VR files were changed") || Has(o,"Run Install-MirrorEdgeVR.cmd first") || Has(o,"VR files changed while copying")) return "The installed VR files are missing or were changed (an antivirus may have touched them).\n\nWhat to do: click Uninstall, then Install again. If it repeats, check that your antivirus did not quarantine files from this folder.";
        if (Has(o,"UnauthorizedAccess") || Has(o,"Access to the path") || Has(o,"Access is denied")) return "Windows did not allow writing to the game folder.\n\nWhat to do: close the game and other programs that use it. If the game is in Program Files, run MirrorsEdgeVR.exe as administrator.";
        if (play && code==2) return "The VR host stopped right after start, so the game was not launched.\n\nWhat to do: put on the headset and start the PC link first (Quest Link / Air Link, or SteamVR / Oculus app), make sure it is the active OpenXR runtime, then click Play again.";
        return null;
    }
    static bool ViGEmInstalled() {
        try { using(var k=Microsoft.Win32.Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Services\ViGEmBus")) return k!=null; } catch { return true; }
    }
    void SetBusy(bool busy,List<Control> saved) {
        if (busy) { foreach(Control c in Controls) if ((c is StyledButton || c is SurfaceLinkLabel || c is TextBox || c is RedCheckBox) && c.Enabled) { saved.Add(c); c.Enabled=false; } }
        else foreach(Control c in saved) if (!c.IsDisposed) c.Enabled=true;
    }
    async Task<bool> RunScript(string arguments, bool showOutput) {
        string output=""; int code=1; bool play=arguments.Length==0; var busyControls=new List<Control>();
        if (play && Value("--test-result")==null && !ViGEmInstalled() && MessageBox.Show(this,"The ViGEmBus driver is not installed. Without it the stick and buttons will not work in the game.\n\nGet it from:\n"+VigemLink+"\n\nStart the game anyway? (No opens the download page.)","Mirror's Edge VR",MessageBoxButtons.YesNo,MessageBoxIcon.Warning)!=DialogResult.Yes) { Open(VigemLink); return false; }
        if (play) ApplyLanguage();
        SetBusy(true,busyControls);
        try { await Task.Run(delegate { var p=new Process(); p.StartInfo=new ProcessStartInfo("powershell.exe", "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+Quote(Path.Combine(root,"installed_vr.ps1"))+" "+arguments) { UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true,WorkingDirectory=root }; p.Start(); var err=p.StandardError.ReadToEndAsync(); output=p.StandardOutput.ReadToEnd(); p.WaitForExit(); output += err.Result; code=p.ExitCode; }); }
        catch (Exception ex) { output=ex.Message; }
        Log("Installer exit="+code+" "+output);
        if (IsDisposed) return code==0;
        SetBusy(false,busyControls);
        if (Value("--test-result")==null && (code!=0 || (showOutput && output.IndexOf("BEFORE PLAYING, INSTALL",StringComparison.OrdinalIgnoreCase)>=0))) {
            string link=null, message=code!=0 ? Explain(code,output,play,out link) : null;
            if (message==null) {
                message=output;
                if (code!=0) { var lines=output.Replace("\r","").Split('\n'); for(int i=lines.Length-1;i>=0;i--) if(!String.IsNullOrWhiteSpace(lines[i])) { message=lines[i].Trim(); break; } }
                if (String.IsNullOrWhiteSpace(message)) message="The operation failed.";
                if (code!=0) message += "\n\nIf this keeps happening, send the file "+Path.Combine(Program.LocalData(),"MeVR","launcher.log")+" to the author.";
            }
            if (code!=0 && Has(output,"Another d3d9.dll") && arguments.StartsWith("-Install") && arguments.IndexOf("-ReplaceExistingDll")<0 && Value("--test-install")==null) {
                if (MessageBox.Show(this,message+"\n\nReplace it now?","Mirror's Edge VR",MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes) return await RunScript(arguments+" -ReplaceExistingDll",showOutput);
                return false;
            }
            if (link!=null && MessageBox.Show(this,message+"\n\nOpen the download page now?","Mirror's Edge VR",MessageBoxButtons.YesNo,MessageBoxIcon.Error)==DialogResult.Yes) Open(link);
            else if (link==null) MessageBox.Show(this, message, code==0 ? "Installation information" : "Mirror's Edge VR", MessageBoxButtons.OK, code==0 ? MessageBoxIcon.Information : MessageBoxIcon.Error);
        }
        return code==0;
    }
    async Task CheckUpdates() {
        if (noNetwork && Value("--feed")==null) return;
        var script=Path.Combine(root,@"tools\Update-MirrorEdgeVR.ps1"); if (!File.Exists(script) || !File.Exists(Path.Combine(root,"VERSION"))) { Log("Update checker unavailable"); return; }
        update.Enabled=false; update.Text="Checking…";
        try { string result=await Task.Run(delegate { using(var p=Process.Start(new ProcessStartInfo("powershell.exe","-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+Quote(script)+" -Check"+(Value("--feed")!=null ? " -FeedOverride "+Quote(Value("--feed")) : "")) { UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,WorkingDirectory=root })) { var output=p.StandardOutput.ReadToEndAsync(); if (!p.WaitForExit(3000)) { p.Kill(); throw new TimeoutException("Update check timed out."); } return output.Result; } }); var data=new JavaScriptSerializer().Deserialize<Dictionary<string,object>>(result); available=Convert.ToBoolean(data["updateAvailable"]); latest=Convert.ToString(data["latestVersion"]); }
        catch (Exception e) { available=false; Log("Update check: "+e.Message); }
        update.Text=available ? "Update to v"+latest : "Check for updates"; update.Enabled=true;
    }
    async Task ApplyUpdate() {
        update.Enabled=false; update.Text="Updating…"; await Task.Yield();
        try {
            string updater=Program.CopyUpdater(root);
            bool test=Array.IndexOf(args,"--test-update")>=0;
            string parameters="-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+Quote(updater)+" -Apply -Root "+Quote(root)+" -WaitPid "+Process.GetCurrentProcess().Id;
            if (test) {
                string temp=Path.GetFullPath(Path.GetTempPath()).TrimEnd('\\')+"\\";
                string cfg=Value("--test-config"), desk=Value("--test-desktop"), result=Value("--test-result"), feed=Value("--feed");
                if (cfg==null || desk==null || result==null || feed==null || !Path.GetFullPath(root).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !Path.GetFullPath(cfg).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !Path.GetFullPath(desk).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !Path.GetFullPath(result).StartsWith(temp,StringComparison.OrdinalIgnoreCase) || !Path.GetFullPath(feed).StartsWith(temp,StringComparison.OrdinalIgnoreCase)) throw new InvalidOperationException("Test update paths must be isolated.");
                parameters += " -TestConfigDir "+Quote(cfg)+" -TestDesktopDirectory "+Quote(desk)+" -TestResult "+Quote(result);
            } else parameters += " -RestartLauncher";
            if (Value("--feed")!=null) parameters += " -FeedOverride "+Quote(Value("--feed"));
            Process.Start(new ProcessStartInfo("powershell.exe",parameters){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=root}); Close();
        } catch(Exception ex) { Log("Update start: "+ex.Message); MessageBox.Show(this,ex.Message,"Mirror's Edge VR",MessageBoxButtons.OK,MessageBoxIcon.Error); update.Enabled=true; update.Text="Update to v"+latest; }
    }
}
