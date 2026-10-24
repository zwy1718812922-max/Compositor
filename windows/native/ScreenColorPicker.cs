using System;
using System.Collections.Generic;
using System.Drawing;
using System.Diagnostics;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Threading.Tasks;
using System.Windows.Forms;

internal sealed class ScreenColorPicker : IDisposable {
    readonly List<ScreenColorWindow> windows=new List<ScreenColorWindow>();
    readonly TaskCompletionSource<string> completion=new TaskCompletionSource<string>();
    Form owner;bool finished,showing;
    public Task<string> Open(Form parent) {
        owner=parent;
        try {
            // Capture every display before showing any overlay, including displays at negative coordinates.
            foreach(var screen in Screen.AllScreens) {
                var bounds=screen.Bounds;var image=new Bitmap(bounds.Width,bounds.Height,PixelFormat.Format32bppRgb);
                try { using(var graphics=Graphics.FromImage(image))graphics.CopyFromScreen(bounds.Location,Point.Empty,bounds.Size,CopyPixelOperation.SourceCopy);windows.Add(new ScreenColorWindow(this,bounds,image)); }
                catch {image.Dispose();throw;}
            }
            showing=true;foreach(var window in windows)window.Show(owner);showing=false;
            var active=windows.Find(window=>window.Bounds.Contains(Cursor.Position));if(active!=null)active.Activate();
            return completion.Task;
        } catch {Dispose();throw;}
    }
    public void Finish(string color) {
        if(finished)return;finished=true;
        foreach(var window in windows)window.Dispose();windows.Clear();
        if(owner!=null&&!owner.IsDisposed)owner.Activate();completion.TrySetResult(color);
    }
    public void CheckFocus() { if(!finished&&!showing&&!windows.Exists(window=>window.ContainsFocus))Finish(null); }
    public void Dispose() {Finish(null);}
}

internal sealed class ScreenColorWindow : Form {
    readonly ScreenColorPicker picker;readonly Bitmap image;Point point;Rectangle loupe;MouseButtons pressedButton;readonly Stopwatch opened=new Stopwatch();Point initialCursor;bool moved;
    readonly Font labelFont=new Font("Microsoft YaHei",9),valueFont=new Font("Consolas",10);
    public ScreenColorWindow(ScreenColorPicker picker,Rectangle bounds,Bitmap image) {
        this.picker=picker;this.image=image;
        AutoScaleMode=AutoScaleMode.None;FormBorderStyle=FormBorderStyle.None;StartPosition=FormStartPosition.Manual;Bounds=bounds;
        TopMost=true;ShowInTaskbar=false;DoubleBuffered=true;KeyPreview=true;Cursor=Cursors.Cross;Text="全屏取色 · Esc 取消";
        point=new Point(Math.Max(0,Math.Min(image.Width-1,Cursor.Position.X-bounds.X)),Math.Max(0,Math.Min(image.Height-1,Cursor.Position.Y-bounds.Y)));loupe=LoupeBounds();
    }
    protected override void OnShown(EventArgs e) {base.OnShown(e);initialCursor=Cursor.Position;opened.Restart();}
    Rectangle LoupeBounds() {return new Rectangle(Math.Max(0,Math.Min(ClientSize.Width-184,point.X+24)),Math.Max(0,Math.Min(ClientSize.Height-176,point.Y+24)),184,176);}
    string Hex() {var color=image.GetPixel(point.X,point.Y);return "#"+color.R.ToString("X2")+color.G.ToString("X2")+color.B.ToString("X2");}
    protected override void OnPaint(PaintEventArgs e) {
        var graphics=e.Graphics;graphics.DrawImageUnscaled(image,0,0);
        using(var background=new SolidBrush(Color.FromArgb(45,45,45)))using(var border=new Pen(Color.FromArgb(170,170,170))) {
            graphics.FillRectangle(background,loupe);graphics.DrawRectangle(border,loupe.X,loupe.Y,loupe.Width-1,loupe.Height-1);
            int x=loupe.X+42,y=loupe.Y+9;var source=Rectangle.Intersect(new Rectangle(point.X-5,point.Y-5,11,11),new Rectangle(0,0,image.Width,image.Height));
            graphics.InterpolationMode=InterpolationMode.NearestNeighbor;graphics.PixelOffsetMode=PixelOffsetMode.Half;
            graphics.DrawImage(image,new Rectangle(x+(source.X-point.X+5)*9,y+(source.Y-point.Y+5)*9,source.Width*9,source.Height*9),source,GraphicsUnit.Pixel);
            graphics.PixelOffsetMode=PixelOffsetMode.Default;
            using(var black=new Pen(Color.Black,3))using(var white=new Pen(Color.White,1)){graphics.DrawRectangle(black,x+45,y+45,9,9);graphics.DrawRectangle(white,x+45,y+45,9,9);}
            var color=image.GetPixel(point.X,point.Y);using(var swatch=new SolidBrush(color))graphics.FillRectangle(swatch,loupe.X+10,loupe.Y+116,24,20);
            graphics.DrawString(Hex(),valueFont,Brushes.White,loupe.X+42,loupe.Y+116);
            graphics.DrawString("RGB "+color.R+", "+color.G+", "+color.B,valueFont,Brushes.White,loupe.X+10,loupe.Y+140);
            var banner=new Rectangle(Math.Max(0,(ClientSize.Width-320)/2),16,320,34);graphics.FillRectangle(background,banner);graphics.DrawString("全屏取色 · 点击确定 · Esc / 右键取消",labelFont,Brushes.White,banner.X+12,banner.Y+8);
        }
    }
    protected override void OnMouseMove(MouseEventArgs e) {base.OnMouseMove(e);if(Cursor.Position!=initialCursor)moved=true;var old=loupe;point=new Point(Math.Max(0,Math.Min(image.Width-1,e.X)),Math.Max(0,Math.Min(image.Height-1,e.Y)));loupe=LoupeBounds();Invalidate(Rectangle.Union(old,loupe));}
    protected override void OnMouseDown(MouseEventArgs e) {base.OnMouseDown(e);if(moved&&opened.ElapsedMilliseconds>=250)pressedButton=e.Button;}
    protected override void OnMouseUp(MouseEventArgs e) {base.OnMouseUp(e);if(pressedButton!=e.Button)return;pressedButton=MouseButtons.None;point=new Point(Math.Max(0,Math.Min(image.Width-1,e.X)),Math.Max(0,Math.Min(image.Height-1,e.Y)));if(e.Button==MouseButtons.Left)picker.Finish(Hex());else if(e.Button==MouseButtons.Right)picker.Finish(null);}
    protected override bool ProcessCmdKey(ref Message message,Keys keys) {if(keys==Keys.Escape)return true;return base.ProcessCmdKey(ref message,keys);}
    protected override void OnKeyUp(KeyEventArgs e) {if(e.KeyCode==Keys.Escape){e.Handled=true;e.SuppressKeyPress=true;picker.Finish(null);return;}base.OnKeyUp(e);}
    protected override void OnDeactivate(EventArgs e) {base.OnDeactivate(e);if(!IsDisposed&&IsHandleCreated)BeginInvoke(new Action(()=>picker.CheckFocus()));}
    protected override void OnFormClosing(FormClosingEventArgs e) {base.OnFormClosing(e);picker.Finish(null);}
    protected override void Dispose(bool disposing) {if(disposing){image.Dispose();labelFont.Dispose();valueFont.Dispose();}base.Dispose(disposing);}
}
