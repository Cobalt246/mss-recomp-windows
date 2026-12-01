// Launcher for the Mario Super Sluggers recompilation: control bindings and game options, then Play.
// Windows Forms, C# 5 (built with the C# compiler that ships with Windows: see build-windows.ps1).
//
// Controls are kept in %APPDATA%\mss-recomp\controls.ini (the game reads it), options in
// %APPDATA%\mss-recomp\launcher.ini (passed to the game as RT_* environment variables). The list of
// actions and their defaults comes from the game itself (mss.exe --list-actions); controller inputs are
// captured by the game too (mss.exe --capture-pad), so the launcher sees exactly the devices it sees.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using System.Xml;

class ActionInfo {
    public string Id, Group, Label;
    public List<string> Defaults = new List<string>();
}

// one player's controls: mode, device, and their bindings (by action id)
class PlayerCfg {
    public string Mode = "off", Device = "none";
    public bool Nunchuk = false;
    public Dictionary<string, List<string>> Binds = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
}

static class Names {
    static readonly Dictionary<string, string> Pad = new Dictionary<string, string> {
        {"a", "A / Cross"}, {"b", "B / Circle"}, {"x", "X / Square"}, {"y", "Y / Triangle"},
        {"back", "Back / Share"}, {"guide", "Guide / PS"}, {"start", "Start / Options"},
        {"ls", "Left stick click"}, {"rs", "Right stick click"}, {"lb", "LB / L1"}, {"rb", "RB / R1"},
        {"up", "D-pad up"}, {"down", "D-pad down"}, {"left", "D-pad left"}, {"right", "D-pad right"},
        {"lx-", "Left stick left"}, {"lx+", "Left stick right"}, {"ly-", "Left stick up"}, {"ly+", "Left stick down"},
        {"rx-", "Right stick left"}, {"rx+", "Right stick right"}, {"ry-", "Right stick up"}, {"ry+", "Right stick down"},
        {"lt", "LT / L2"}, {"rt", "RT / R2"}};

    // a binding as people read it
    public static string Pretty(string b) {
        if (b.StartsWith("pad:")) { string n; return "Controller " + (Pad.TryGetValue(b.Substring(4), out n) ? n : b.Substring(4)); }
        if (b.StartsWith("key:")) return b.Substring(4) + " key";
        if (b.StartsWith("mouse:")) return "Mouse " + b.Substring(6);
        if (b.StartsWith("joy:b")) return "Controller button " + b.Substring(5);
        if (b.StartsWith("joy:a")) return "Controller axis " + b.Substring(5);
        if (b.StartsWith("joy:h")) return "Controller hat " + b.Substring(5);
        return b;
    }

    // Windows Forms key -> SDL key name (what the game's bindings use); null if not bindable
    public static string SdlKey(Keys k) {
        if (k >= Keys.A && k <= Keys.Z) return k.ToString();
        if (k >= Keys.D0 && k <= Keys.D9) return ((int)(k - Keys.D0)).ToString();
        if (k >= Keys.F1 && k <= Keys.F12) return k.ToString();
        if (k >= Keys.NumPad0 && k <= Keys.NumPad9) return "Keypad " + (int)(k - Keys.NumPad0);
        switch (k) {
        case Keys.Space: return "Space";
        case Keys.Return: return "Return";
        case Keys.Back: return "Backspace";
        case Keys.Tab: return "Tab";
        case Keys.Up: return "Up";
        case Keys.Down: return "Down";
        case Keys.Left: return "Left";
        case Keys.Right: return "Right";
        case Keys.ShiftKey: case Keys.LShiftKey: return "Left Shift";
        case Keys.RShiftKey: return "Right Shift";
        case Keys.ControlKey: case Keys.LControlKey: return "Left Ctrl";
        case Keys.RControlKey: return "Right Ctrl";
        case Keys.Menu: case Keys.LMenu: return "Left Alt";
        case Keys.RMenu: return "Right Alt";
        case Keys.Insert: return "Insert";
        case Keys.Delete: return "Delete";
        case Keys.Home: return "Home";
        case Keys.End: return "End";
        case Keys.PageUp: return "PageUp";
        case Keys.PageDown: return "PageDown";
        case Keys.CapsLock: return "CapsLock";
        case Keys.OemMinus: return "-";
        case Keys.Oemplus: return "=";
        case Keys.OemOpenBrackets: return "[";
        case Keys.OemCloseBrackets: return "]";
        case Keys.OemSemicolon: return ";";
        case Keys.OemQuotes: return "'";
        case Keys.Oemcomma: return ",";
        case Keys.OemPeriod: return ".";
        case Keys.OemQuestion: return "/";
        case Keys.OemPipe: return "\\";
        case Keys.Oemtilde: return "`";
        case Keys.Add: return "Keypad +";
        case Keys.Subtract: return "Keypad -";
        case Keys.Multiply: return "Keypad *";
        case Keys.Divide: return "Keypad /";
        case Keys.Decimal: return "Keypad .";
        }
        return null;
    }
}

// "Press a key, mouse button or controller input": keys and mouse here, controllers via mss.exe --capture-pad
class CaptureDialog : Form {
    public string Result;
    Process pad;

    public CaptureDialog(string label, string game) {
        Text = "Add binding";
        FormBorderStyle = FormBorderStyle.FixedDialog;
        StartPosition = FormStartPosition.CenterParent;
        MaximizeBox = MinimizeBox = false;
        ClientSize = new Size(440, 150);
        KeyPreview = true;
        var l = new Label {
            Text = "Binding \"" + label + "\"\r\n\r\nPress a key, click a mouse button here, or press a controller button / move a stick.\r\n\r\nEsc cancels.",
            Dock = DockStyle.Fill, TextAlign = ContentAlignment.MiddleCenter, Font = new Font("Segoe UI", 10)
        };
        l.MouseDown += OnMouse;
        Controls.Add(l);
        MouseDown += OnMouse;
        try {
            var psi = new ProcessStartInfo(game, "--capture-pad") {
                UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true
            };
            pad = Process.Start(psi);
            var t = new Thread(() => {
                string s = pad.StandardOutput.ReadLine();
                if (!string.IsNullOrEmpty(s)) BeginInvoke(new Action(() => Done(s.Trim())));
            }) { IsBackground = true };
            t.Start();
        } catch (Exception) { pad = null; }
    }

    void Done(string b) { if (Result == null) { Result = b; DialogResult = DialogResult.OK; Close(); } }

    void OnMouse(object s, MouseEventArgs e) {
        switch (e.Button) {
        case MouseButtons.Left: Done("mouse:left"); break;
        case MouseButtons.Right: Done("mouse:right"); break;
        case MouseButtons.Middle: Done("mouse:middle"); break;
        case MouseButtons.XButton1: Done("mouse:x1"); break;
        case MouseButtons.XButton2: Done("mouse:x2"); break;
        }
    }

    protected override bool ProcessCmdKey(ref Message msg, Keys keyData) {
        Keys k = keyData & Keys.KeyCode;
        if (k == Keys.Escape) { DialogResult = DialogResult.Cancel; Close(); return true; }
        string n = Names.SdlKey(k);
        if (n != null) { Done("key:" + n); return true; }
        return base.ProcessCmdKey(ref msg, keyData);
    }

    protected override void OnFormClosed(FormClosedEventArgs e) {
        try { if (pad != null && !pad.HasExited) pad.Kill(); } catch (Exception) { }
        base.OnFormClosed(e);
    }
}

// A save file's picture (the drawing shown next to it on the file select screen): oekaki_0-2 in the
// save's data folder, one per file. 0x60-byte header, the drawing palette (16 x RGB565) at 0x40, a 256 x 256
// 4-bit image in the GameCube / Wii C4 layout (8 x 8 tiles, two pixels a byte) at 0x60, then the sum of
// every big-endian 32-bit word before it, then zeros to 0x8080.
static class Picture {
    public const int W = 256, H = 256, SIZE = 0x8080;
    static readonly ushort[] PAL = { 0x0020, 0x8C71, 0xEDF1, 0x6960, 0xB020, 0xDB21, 0xE700, 0x1CA0,
                                     0x12E0, 0x35B1, 0x051B, 0x0234, 0x286E, 0x894F, 0xE435, 0xEF7E };
    public static Color Pal(int i) {
        int v = PAL[i];
        return Color.FromArgb((v >> 11 & 31) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31);
    }

    // the image scaled to fill 256 x 256 (centred, the overflow cropped), in the 16 drawing colours;
    // idx: palette index per pixel
    public static Bitmap Convert(Image src, bool dither, out byte[] idx) {
        var bmp = new Bitmap(W, H);
        using (var g = Graphics.FromImage(bmp)) {
            g.Clear(Color.White);   // transparent parts: white (the blank drawing)
            g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
            float s = Math.Max((float)W / src.Width, (float)H / src.Height);
            float w = src.Width * s, h = src.Height * s;
            g.DrawImage(src, (W - w) / 2, (H - h) / 2, w, h);
        }
        var err = new float[W * H * 3];
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                Color c = bmp.GetPixel(x, y);
                err[(y * W + x) * 3] = c.R; err[(y * W + x) * 3 + 1] = c.G; err[(y * W + x) * 3 + 2] = c.B;
            }
        idx = new byte[W * H];
        var outb = new Bitmap(W, H);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                int o = (y * W + x) * 3;
                float r = err[o], gg = err[o + 1], b = err[o + 2];
                int best = 0;
                float bd = float.MaxValue;
                for (int i = 0; i < 16; i++) {
                    Color p = Pal(i);
                    float dr = r - p.R, dg = gg - p.G, db = b - p.B;
                    float d = dr * dr * 0.3f + dg * dg * 0.59f + db * db * 0.11f;
                    if (d < bd) { bd = d; best = i; }
                }
                idx[y * W + x] = (byte)best;
                Color q = Pal(best);
                outb.SetPixel(x, y, q);
                if (!dither) continue;
                float[] e = { r - q.R, gg - q.G, b - q.B };   // Floyd-Steinberg
                for (int k = 0; k < 3; k++) {
                    if (x + 1 < W) err[o + 3 + k] += e[k] * 7 / 16;
                    if (y + 1 < H) {
                        int dn = o + W * 3;
                        if (x > 0) err[dn - 3 + k] += e[k] * 3 / 16;
                        err[dn + k] += e[k] * 5 / 16;
                        if (x + 1 < W) err[dn + 3 + k] += e[k] * 1 / 16;
                    }
                }
            }
        bmp.Dispose();
        return outb;
    }

    public static byte[] Encode(byte[] idx) {
        var d = new byte[SIZE];
        byte[] head = { 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x40, 0x01, 0x00, 0x01, 0x00,
                        0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x10, 0x01, 0x00 };
        Array.Copy(head, d, head.Length);
        for (int i = 0; i < 16; i++) { d[0x40 + 2 * i] = (byte)(PAL[i] >> 8); d[0x41 + 2 * i] = (byte)PAL[i]; }
        int p = 0x60;
        for (int by = 0; by < H; by += 8)
            for (int bx = 0; bx < W; bx += 8)
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x += 2)
                        d[p++] = (byte)(idx[(by + y) * W + bx + x] << 4 | idx[(by + y) * W + bx + x + 1]);
        uint sum = 0;
        for (int i = 0; i < 0x8060; i += 4) sum += (uint)(d[i] << 24 | d[i + 1] << 16 | d[i + 2] << 8 | d[i + 3]);
        d[0x8060] = (byte)(sum >> 24); d[0x8061] = (byte)(sum >> 16); d[0x8062] = (byte)(sum >> 8); d[0x8063] = (byte)sum;
        return d;
    }

    // what a picture file holds now (null if it isn't one)
    public static Bitmap Decode(byte[] d) {
        if (d.Length < 0x8060 || d[7] != 0x60) return null;
        var pal = new Color[16];
        for (int i = 0; i < 16; i++) {
            int v = d[0x40 + 2 * i] << 8 | d[0x41 + 2 * i];
            pal[i] = Color.FromArgb((v >> 11 & 31) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31);
        }
        var bmp = new Bitmap(W, H);
        int p = 0x60;
        for (int by = 0; by < H; by += 8)
            for (int bx = 0; bx < W; bx += 8)
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x += 2) {
                        byte b = d[p++];
                        bmp.SetPixel(bx + x, by + y, pal[b >> 4]);
                        bmp.SetPixel(bx + x + 1, by + y, pal[b & 15]);
                    }
        return bmp;
    }
}

// "Save file picture...": pick one of your save's files, choose an image (the "Unlock everything" save has
// its own built-in picture: runtime/unlock_picture.h)
class PictureDialog : Form {
    readonly string data;
    ComboBox slotBox;
    CheckBox dither;
    PictureBox now, next;
    Label status;
    Image source;
    byte[] idx;

    public PictureDialog(string data) {
        this.data = data;
        Text = "Save file picture";
        FormBorderStyle = FormBorderStyle.FixedDialog;
        StartPosition = FormStartPosition.CenterParent;
        MaximizeBox = MinimizeBox = false;
        AutoSize = true;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        var t = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, Padding = new Padding(10) };
        slotBox = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 256 };
        slotBox.Items.AddRange(new object[] { "File 1", "File 2", "File 3" });
        dither = new CheckBox { Text = "Dither (smoother for photos)", AutoSize = true };
        now = new PictureBox { Width = 256, Height = 256, BorderStyle = BorderStyle.FixedSingle };
        next = new PictureBox { Width = 256, Height = 256, BorderStyle = BorderStyle.FixedSingle };
        var choose = new Button { Text = "Choose image...", AutoSize = true };
        var apply = new Button { Text = "Use this picture", AutoSize = true };
        var close = new Button { Text = "Close", AutoSize = true, DialogResult = DialogResult.Cancel };
        status = new Label { AutoSize = true, MaximumSize = new Size(530, 0) };
        t.Controls.Add(slotBox, 0, 0);
        t.Controls.Add(new Label { Text = "Now", AutoSize = true }, 0, 1);
        t.Controls.Add(new Label { Text = "New (the game's 16 drawing colours)", AutoSize = true }, 1, 1);
        t.Controls.Add(now, 0, 2);
        t.Controls.Add(next, 1, 2);
        var row = new FlowLayoutPanel { AutoSize = true };
        row.Controls.AddRange(new Control[] { choose, dither, apply, close });
        t.Controls.Add(row, 0, 3);
        t.SetColumnSpan(row, 2);
        t.Controls.Add(status, 0, 4);
        t.SetColumnSpan(status, 2);
        Controls.Add(t);
        CancelButton = close;
        slotBox.SelectedIndex = 0;
        slotBox.SelectedIndexChanged += (s, e) => ShowNow();
        dither.CheckedChanged += (s, e) => Preview();
        choose.Click += (s, e) => {
            using (var o = new OpenFileDialog { Filter = "Images (*.png;*.jpg;*.jpeg;*.bmp;*.gif)|*.png;*.jpg;*.jpeg;*.bmp;*.gif|All files (*.*)|*.*" }) {
                if (o.ShowDialog(this) != DialogResult.OK) return;
                try { source = Image.FromFile(o.FileName); } catch (Exception ex) { status.Text = "Couldn't open that image: " + ex.Message; return; }
                Preview();
            }
        };
        apply.Click += (s, e) => Apply();
        ShowNow();
    }

    string FilePath() {
        return Path.Combine(data, "nand", "title", "00010000", "524d4245", "data",
                            "oekaki_" + slotBox.SelectedIndex);
    }

    void ShowNow() {
        string f = FilePath();
        now.Image = null;
        if (!File.Exists(f)) { status.Text = "This file has no picture yet (make the save file in the game first)."; return; }
        try { now.Image = Picture.Decode(File.ReadAllBytes(f)); status.Text = ""; } catch (Exception ex) { status.Text = ex.Message; }
    }

    void Preview() {
        if (source == null) return;
        next.Image = Picture.Convert(source, dither.Checked, out idx);
    }

    void Apply() {
        if (idx == null) { status.Text = "Choose an image first."; return; }
        string f = FilePath();
        if (!File.Exists(f)) { ShowNow(); return; }
        try {
            // the picture before, outside the save folder (the game and netplay see everything in there)
            string bak = Path.Combine(data, "picture-backups");
            Directory.CreateDirectory(bak);
            bak = Path.Combine(bak, "file" + (slotBox.SelectedIndex + 1) + "-" +
                                    DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".oekaki");
            File.Copy(f, bak, true);
            File.WriteAllBytes(f, Picture.Encode(idx));
            ShowNow();
            status.Text = "Done. The old picture is saved in " + bak + " (copy it back over " + Path.GetFileName(f) + " to undo).";
        } catch (Exception ex) { status.Text = "Couldn't write the picture: " + ex.Message; }
    }
}

class Launcher : Form {
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    readonly string dir = AppDomain.CurrentDomain.BaseDirectory;
    // the settings folder; MSS_DATA points the launcher at another one (for testing)
    readonly string data = Environment.GetEnvironmentVariable("MSS_DATA") ??
                           Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "mss-recomp");
    string Game { get { return Path.Combine(dir, "mss.exe"); } }
    // the codes build: the game with the instructions of Gecko codes compiled in (made by the build when a
    // code needs it); the normal game (mss.exe) stays as it is
    string GeckoGame { get { return Path.Combine(dir, "mss-gecko.exe"); } }
    string ControlsFile { get { return Path.Combine(data, "controls.ini"); } }
    string OptionsFile { get { return Path.Combine(data, "launcher.ini"); } }

    readonly List<ActionInfo> actions = new List<ActionInfo>();
    readonly Dictionary<string, string> options = new Dictionary<string, string>();
    readonly PlayerCfg[] players = new PlayerCfg[4];
    int cur;   // the player shown in the Controls tab
    TabControl tabs;
    ListView list;
    ComboBox playerBox, modeBox, deviceBox;
    CheckBox nunchukBox;
    Label modeHelp;
    bool filling;
    List<string> padNames = new List<string>();
    static readonly string[] MODES = { "off", "wiimote", "real" };
    static readonly string[] MODE_LABELS = { "Not playing", "Emulated Wii Remote", "Real Wii Remote" };
    CheckBox fullscreen, aspect43, showLog, rumble, texPacks, texDump, unlockAll;
    ComboBox scale;

    Launcher() {
        Text = "Mario Super Sluggers";
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }   // the baseball (launcher.ico, built into the .exe)
        Font = new Font("Segoe UI", 9.5f);
        ClientSize = new Size(760, 620);
        MinimumSize = new Size(560, 420);
        StartPosition = FormStartPosition.CenterScreen;
        Directory.CreateDirectory(data);
        LoadActions();
        LoadPads();
        LoadControls();
        LoadOptions();

        tabs = new TabControl { Dock = DockStyle.Fill };
        tabs.TabPages.Add(ControlsPage());
        tabs.TabPages.Add(GamePage());
        tabs.TabPages.Add(CheatsPage());
        tabs.TabPages.Add(RiivolutionPage());
        tabs.TabPages.Add(NetplayPage());

        var play = new Button { Text = "Play", Font = new Font("Segoe UI", 12, FontStyle.Bold), Width = 160, Height = 44, Anchor = AnchorStyles.Right | AnchorStyles.Bottom };
        play.Click += (s, e) => Play(null);
        var bottom = new Panel { Dock = DockStyle.Bottom, Height = 60 };
        play.Location = new Point(bottom.Width - play.Width - 12, 8);
        bottom.Controls.Add(play);
        bottom.Resize += (s, e) => play.Location = new Point(bottom.Width - play.Width - 12, 8);
        Controls.Add(tabs);
        Controls.Add(bottom);
        AcceptButton = play;
    }

    // ---------------------------------------------------------------- actions and bindings

    void LoadActions() {
        string output = "";
        try {
            var psi = new ProcessStartInfo(Game, "--list-actions") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = false };
            using (var p = Process.Start(psi)) { output = p.StandardOutput.ReadToEnd(); p.WaitForExit(); }
        } catch (Exception ex) {
            MessageBox.Show("Couldn't run mss.exe next to the launcher:\r\n" + ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
        foreach (string line in output.Split('\n')) {
            string[] f = line.TrimEnd('\r').Split('\t');
            if (f.Length < 4) continue;
            var a = new ActionInfo { Id = f[0], Group = f[1], Label = f[2] };
            a.Defaults = SplitBindings(f[3]);
            actions.Add(a);
        }
    }

    static List<string> SplitBindings(string s) {
        var r = new List<string>();
        foreach (string b in s.Split(',')) if (b.Trim().Length > 0) r.Add(b.Trim());
        return r;
    }

    // the controllers the game sees, in the order "Controller 1-4" mean (mss.exe --list-pads)
    void LoadPads() {
        try {
            var psi = new ProcessStartInfo(Game, "--list-pads") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = false };
            using (var pr = Process.Start(psi)) {
                foreach (string line in pr.StandardOutput.ReadToEnd().Split('\n')) {
                    string[] f = line.TrimEnd('\r').Split('\t');
                    if (f.Length >= 2) padNames.Add(f[1]);
                }
                pr.WaitForExit();
            }
        } catch (Exception) { }
    }

    PlayerCfg NewPlayer(int i) {
        var pc = new PlayerCfg { Mode = i == 0 ? "wiimote" : "off", Device = i == 0 ? "any" : "controller" + (i + 1) };
        foreach (var a in actions) pc.Binds[a.Id] = new List<string>(a.Defaults);
        return pc;
    }

    List<string> Binds(ActionInfo a) {
        List<string> l;
        if (!players[cur].Binds.TryGetValue(a.Id, out l)) { l = new List<string>(a.Defaults); players[cur].Binds[a.Id] = l; }
        return l;
    }

    void LoadControls() {
        for (int i = 0; i < 4; i++) players[i] = NewPlayer(i);
        if (!File.Exists(ControlsFile)) return;
        int pl = 0;   // lines before any [Player n] section (older files) are player 1's
        foreach (string raw in File.ReadAllLines(ControlsFile)) {
            string line = raw.Trim();
            if (line.StartsWith("#") || line.Length == 0) continue;
            if (line.StartsWith("[")) {
                int n;
                if (line.StartsWith("[Player ") && int.TryParse(line.Substring(8).TrimEnd(']'), out n) && n >= 1 && n <= 4) pl = n - 1;
                continue;
            }
            int eq = line.IndexOf('=');
            if (eq < 0) continue;
            string id = line.Substring(0, eq).Trim(), v = line.Substring(eq + 1).Trim();
            if (id == "mode") { players[pl].Mode = v == "off" || v == "real" ? v : "wiimote"; continue; }   // (the removed "context" / "gamepad": an emulated remote)
            if (id == "device") { players[pl].Device = v; continue; }
            if (id == "nunchuk") { players[pl].Nunchuk = v != "0"; continue; }
            foreach (var a in actions) if (string.Equals(a.Id, id, StringComparison.OrdinalIgnoreCase)) players[pl].Binds[a.Id] = SplitBindings(v);
        }
    }

    void SaveControls() {
        var sb = new StringBuilder();
        sb.AppendLine("# Mario Super Sluggers controls (written by the launcher): action = bindings, separated by commas.");
        sb.AppendLine("# key:<SDL key name>, mouse:left/right/middle/x1/x2, pad:<a b x y back guide start ls rs lb rb up down left right");
        sb.AppendLine("#   lx+ lx- ly+ ly- rx+ rx- ry+ ry- lt rt>, joy:b<n> joy:a<n>+/- joy:h<n>up/down/left/right. Delete the file to start over.");
        sb.AppendLine("# Each player: mode = off / wiimote (emulated) / real, device = any / keyboard / controller1-4 / wiimote1-4.");
        for (int i = 0; i < 4; i++) {
            var pc = players[i];
            sb.AppendLine();
            sb.AppendLine("[Player " + (i + 1) + "]");
            sb.AppendLine("mode = " + pc.Mode);
            sb.AppendLine("device = " + pc.Device);
            sb.AppendLine("nunchuk = " + (pc.Nunchuk ? "1" : "0"));
            string group = null;
            foreach (var a in actions) {
                if (a.Group != group) { group = a.Group; sb.AppendLine(); sb.AppendLine("# " + group); }
                List<string> l;
                if (!pc.Binds.TryGetValue(a.Id, out l)) l = a.Defaults;
                sb.AppendLine(a.Id + " = " + string.Join(", ", l));
            }
        }
        File.WriteAllText(ControlsFile, sb.ToString());
    }

    // the device choices for a mode: (value in controls.ini, label)
    List<KeyValuePair<string, string>> Devices(string mode) {
        var l = new List<KeyValuePair<string, string>>();
        if (mode == "real") {
            for (int i = 1; i <= 4; i++) l.Add(new KeyValuePair<string, string>("wiimote" + i, "Wii Remote " + i + " (paired in Windows)"));
            return l;
        }
        l.Add(new KeyValuePair<string, string>("any", "Any device (keyboard, mouse and every controller)"));
        l.Add(new KeyValuePair<string, string>("keyboard", "Keyboard and mouse"));
        for (int i = 1; i <= 4; i++)
            l.Add(new KeyValuePair<string, string>("controller" + i, "Controller " + i + (i <= padNames.Count ? ": " + padNames[i - 1] : " (not connected)")));
        return l;
    }

    void ShowPlayer() {
        filling = true;
        var pc = players[cur];
        int m = Array.IndexOf(MODES, pc.Mode);
        modeBox.SelectedIndex = m < 0 ? 1 : m;
        var devs = Devices(pc.Mode);
        deviceBox.Items.Clear();
        int sel = -1;
        for (int i = 0; i < devs.Count; i++) { deviceBox.Items.Add(devs[i].Value); if (devs[i].Key == pc.Device) sel = i; }
        if (sel < 0) { sel = pc.Mode == "real" ? Math.Min(cur, 3) : (cur == 0 ? 0 : Math.Min(cur + 2, devs.Count - 1)); pc.Device = devs[sel].Key; }
        deviceBox.SelectedIndex = sel;
        deviceBox.Enabled = pc.Mode != "off";
        nunchukBox.Checked = pc.Nunchuk;
        nunchukBox.Visible = pc.Mode == "wiimote";
        modeHelp.Text =
            pc.Mode == "wiimote" ? "Bind the Wii Remote and Nunchuk buttons to your own gamepad, just as you would in an emulator. " +
                                   "In netplay, everybody plays with their settings for Player 1." :
            pc.Mode == "real" ? "Pair the Wii Remote in Windows first: Settings > Bluetooth & devices > Add device > Bluetooth, then press the red sync button " +
                                "under the battery cover (or 1 and 2) and pick Nintendo RVL-CNT-01. A sensor bar is needed for pointing." :
            "This player isn't playing.";
        if (cur == 0 && pc.Mode != "wiimote") modeHelp.Text += " In netplay, everybody plays with their settings for Player 1.";
        filling = false;
        FillList();
    }

    TabPage ControlsPage() {
        var page = new TabPage("Controls");
        var top = new TableLayoutPanel { Dock = DockStyle.Top, AutoSize = true, ColumnCount = 4, Padding = new Padding(4, 6, 4, 0) };
        playerBox = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100 };
        for (int i = 1; i <= 4; i++) playerBox.Items.Add("Player " + i);
        modeBox = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 330 };
        modeBox.Items.AddRange(MODE_LABELS);
        deviceBox = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 330 };
        nunchukBox = new CheckBox { Text = "Nunchuk plugged in", AutoSize = true, Margin = new Padding(3, 6, 3, 3) };
        modeHelp = new Label { AutoSize = true, MaximumSize = new Size(720, 0), Margin = new Padding(3, 6, 3, 6) };
        top.Controls.Add(playerBox, 0, 0);
        top.Controls.Add(modeBox, 1, 0);
        top.Controls.Add(new Label { Text = "Device", AutoSize = true, Margin = new Padding(3, 7, 3, 3) }, 0, 1);
        top.Controls.Add(deviceBox, 1, 1);
        top.Controls.Add(nunchukBox, 2, 0);
        top.Controls.Add(modeHelp, 0, 2);
        top.SetColumnSpan(modeHelp, 4);
        playerBox.SelectedIndexChanged += (s, e) => { cur = playerBox.SelectedIndex; ShowPlayer(); };
        modeBox.SelectedIndexChanged += (s, e) => { if (filling) return; players[cur].Mode = MODES[modeBox.SelectedIndex]; ShowPlayer(); SaveControls(); };
        deviceBox.SelectedIndexChanged += (s, e) => { if (filling || deviceBox.SelectedIndex < 0) return; players[cur].Device = Devices(players[cur].Mode)[deviceBox.SelectedIndex].Key; SaveControls(); };
        nunchukBox.CheckedChanged += (s, e) => { if (filling) return; players[cur].Nunchuk = nunchukBox.Checked; SaveControls(); };
        list = new ListView { Dock = DockStyle.Fill, View = View.Details, FullRowSelect = true, MultiSelect = false, HideSelection = false };
        list.Columns.Add("Action", 300);
        list.Columns.Add("Bound to", 420);
        list.DoubleClick += (s, e) => AddBinding();
        list.MouseUp += (s, e) => { if (e.Button == MouseButtons.Right && list.SelectedItems.Count > 0) ActionMenu().Show(list, e.Location); };
        list.KeyDown += (s, e) => { if (e.KeyCode == Keys.Delete) ClearSelected(); };

        var help = new Label {
            Dock = DockStyle.Top, Height = 44, Padding = new Padding(4),
            Text = "Double-click an action to add a key, mouse button or controller input. Right-click to remove one."
        };
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 40, FlowDirection = FlowDirection.LeftToRight, Padding = new Padding(2) };
        var add = new Button { Text = "Add binding...", AutoSize = true };
        add.Click += (s, e) => AddBinding();
        var clear = new Button { Text = "Clear", AutoSize = true };
        clear.Click += (s, e) => ClearSelected();
        var reset = new Button { Text = "Clear all", AutoSize = true };
        reset.Click += (s, e) => {
            if (MessageBox.Show("Remove all of Player " + (cur + 1) + "'s bindings?", Text, MessageBoxButtons.YesNo) != DialogResult.Yes) return;
            foreach (var a in actions) players[cur].Binds[a.Id] = new List<string>(a.Defaults);
            FillList();
            SaveControls();
        };
        buttons.Controls.AddRange(new Control[] { add, clear, reset });
        page.Controls.Add(list);
        page.Controls.Add(help);
        page.Controls.Add(top);
        page.Controls.Add(buttons);
        playerBox.SelectedIndex = 0;
        return page;
    }

    void FillList() {
        int sel = list.SelectedIndices.Count > 0 ? list.SelectedIndices[0] : -1;
        list.BeginUpdate();
        list.Items.Clear();
        list.Groups.Clear();
        var groups = new Dictionary<string, ListViewGroup>();
        string mode = players[cur].Mode;
        foreach (var a in actions) {
            if (mode == "off" || mode == "real") break;   /* nothing to bind */
            ListViewGroup g;
            if (!groups.TryGetValue(a.Group, out g)) { g = new ListViewGroup(a.Group); groups[a.Group] = g; list.Groups.Add(g); }
            var pretty = new List<string>();
            foreach (string b in Binds(a)) pretty.Add(Names.Pretty(b));
            var item = new ListViewItem(new[] { a.Label, pretty.Count > 0 ? string.Join(", ", pretty) : "(not bound)" }, g) { Tag = a };
            list.Items.Add(item);
        }
        list.EndUpdate();
        if (sel >= 0 && sel < list.Items.Count) { list.Items[sel].Selected = true; list.Items[sel].EnsureVisible(); }
    }

    ActionInfo Selected { get { return list.SelectedItems.Count > 0 ? (ActionInfo)list.SelectedItems[0].Tag : null; } }

    void AddBinding() {
        var a = Selected;
        if (a == null) return;
        using (var d = new CaptureDialog(a.Group + ": " + a.Label, Game)) {
            if (d.ShowDialog(this) != DialogResult.OK || d.Result == null) return;
            if (!Binds(a).Contains(d.Result)) Binds(a).Add(d.Result);
        }
        FillList();
        SaveControls();
    }

    void ClearSelected() {
        var a = Selected;
        if (a == null) return;
        Binds(a).Clear();
        FillList();
        SaveControls();
    }

    ContextMenuStrip ActionMenu() {
        var a = Selected;
        var m = new ContextMenuStrip();
        m.Items.Add("Add binding...", null, (s, e) => AddBinding());
        if (Binds(a).Count > 0) m.Items.Add(new ToolStripSeparator());
        foreach (string b in Binds(a).ToArray()) {
            string bb = b;
            m.Items.Add("Remove " + Names.Pretty(b), null, (s, e) => { Binds(a).Remove(bb); FillList(); SaveControls(); });
        }
        m.Items.Add(new ToolStripSeparator());
        m.Items.Add("Clear", null, (s, e) => ClearSelected());
        return m;
    }

    // ---------------------------------------------------------------- game options

    void LoadOptions() {
        if (!File.Exists(OptionsFile)) return;
        foreach (string line in File.ReadAllLines(OptionsFile)) {
            int eq = line.IndexOf('=');
            if (eq > 0) options[line.Substring(0, eq).Trim()] = line.Substring(eq + 1).Trim();
        }
    }
    string Opt(string k, string def) { string v; return options.TryGetValue(k, out v) ? v : def; }

    void SaveOptions() {
        options["fullscreen"] = fullscreen.Checked ? "1" : "0";
        options["aspect43"] = aspect43.Checked ? "1" : "0";
        options["scale"] = scale.SelectedIndex <= 0 ? "auto" : scale.SelectedIndex.ToString();
        options["showlog"] = showLog.Checked ? "1" : "0";
        options["rumble"] = rumble.Checked ? "1" : "0";
        options["unlockall"] = unlockAll.Checked ? "1" : "0";
        options["texpacks"] = texPacks.Checked ? "1" : "0";
        options["texdump"] = texDump.Checked ? "1" : "0";
        var sb = new StringBuilder();
        foreach (var kv in options) sb.AppendLine(kv.Key + " = " + kv.Value);
        File.WriteAllText(OptionsFile, sb.ToString());
    }

    TabPage GamePage() {
        var page = new TabPage("Game");
        var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, Padding = new Padding(12), WrapContents = false, AutoScroll = true };
        fullscreen = new CheckBox { Text = "Fullscreen (the whole monitor, at its own resolution)", AutoSize = true, Checked = Opt("fullscreen", "0") == "1" };
        aspect43 = new CheckBox { Text = "4:3 instead of widescreen", AutoSize = true, Checked = Opt("aspect43", "0") == "1" };
        var sl = new Label { Text = "Internal resolution", AutoSize = true, Margin = new Padding(3, 12, 3, 0) };
        scale = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 260 };
        scale.Items.Add("Automatic (matches the window)");
        for (int i = 1; i <= 6; i++) scale.Items.Add(i + "x (" + (528 * i) + " lines)");
        string sc = Opt("scale", "auto");
        int si;
        scale.SelectedIndex = int.TryParse(sc, out si) && si >= 1 && si <= 6 ? si : 0;
        texPacks = new CheckBox { Text = "Use texture packs (from the textures folder)", AutoSize = true, Checked = Opt("texpacks", "1") == "1", Margin = new Padding(3, 12, 3, 3) };
        texDump = new CheckBox { Text = "Dump the game's textures (for making packs)", AutoSize = true, Checked = Opt("texdump", "0") == "1" };
        rumble = new CheckBox { Text = "Controller rumble", AutoSize = true, Checked = Opt("rumble", "1") == "1", Margin = new Padding(3, 12, 3, 3) };
        unlockAll = new CheckBox { Text = "Unlock everything (all characters, star players, stadiums, night games; all three files): uses its own save, yours stays as it is",
                                   AutoSize = true, Checked = Opt("unlockall", "0") == "1", Margin = new Padding(3, 12, 3, 3) };
        showLog = new CheckBox { Text = "Show the log window (for troubleshooting)", AutoSize = true, Checked = Opt("showlog", "0") == "1", Margin = new Padding(3, 12, 3, 3) };
        var folders = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0, 16, 0, 0) };
        var saves = new Button { Text = "Open saves folder", AutoSize = true };
        saves.Click += (s, e) => OpenFolder(Path.Combine(data, "nand"));
        var mods = new Button { Text = "Open mods folder", AutoSize = true };
        mods.Click += (s, e) => OpenFolder(Path.Combine(data, "mods"));
        var log = new Button { Text = "Open last log", AutoSize = true };
        log.Click += (s, e) => { string f = Path.Combine(data, "mss.log"); if (File.Exists(f)) Process.Start("notepad.exe", "\"" + f + "\""); };
        var textures = new Button { Text = "Open textures folder", AutoSize = true };
        textures.Click += (s, e) => OpenFolder(Path.Combine(data, "textures"));
        var picture = new Button { Text = "Save file picture...", AutoSize = true };
        picture.Click += (s, e) => { using (var d = new PictureDialog(data)) d.ShowDialog(this); };
        folders.Controls.AddRange(new Control[] { saves, picture, mods, textures, log });
        p.Controls.AddRange(new Control[] { fullscreen, aspect43, sl, scale, texPacks, texDump, rumble, unlockAll, showLog, folders });
        page.Controls.Add(p);
        return page;
    }

    // ---------------------------------------------------------------- netplay

    TextBox hostPort, joinAddr;
    ComboBox netPlayers, netDelay;
    Label netStatus;
    Button netCancel;
    Process waiting;   // a netplay session still being set up
    bool closeHooked;

    TabPage NetplayPage() {
        var page = new TabPage("Netplay");
        var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, Padding = new Padding(12), WrapContents = false, AutoScroll = true };
        var intro = new Label { AutoSize = true, MaximumSize = new Size(700, 0), Text =
            "Play with friends over the internet or a local network (experimental). Everybody needs this same version of " +
            "the port and the USA disc. The host's save data is used for the session (unlocked characters and stadiums); " +
            "nobody's own save changes." };
        var hostBox = new GroupBox { Text = "Host a game", AutoSize = true, Padding = new Padding(10), Margin = new Padding(3, 12, 3, 3) };
        var hf = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.TopDown, Dock = DockStyle.Fill, WrapContents = false };
        var hr = new FlowLayoutPanel { AutoSize = true };
        hostPort = new TextBox { Text = Opt("netport", "7700"), Width = 70 };
        netPlayers = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 110 };
        netPlayers.Items.AddRange(new object[] { "2 players", "3 players", "4 players" });
        int np;
        netPlayers.SelectedIndex = int.TryParse(Opt("netplayers", "2"), out np) && np >= 2 && np <= 4 ? np - 2 : 0;
        var host = new Button { Text = "Host", AutoSize = true };
        host.Click += (s, e) => StartNet(true);
        hr.Controls.AddRange(new Control[] { new Label { Text = "UDP port", AutoSize = true, Margin = new Padding(3, 7, 3, 3) }, hostPort, netPlayers, host });
        var addrs = new Label { AutoSize = true, MaximumSize = new Size(680, 0), Text =
            "Tell the others your address and the port: " + LocalAddresses() + " on your network. Over the internet they need " +
            "your public address (search \"what is my IP\") and your router must forward the UDP port to this PC; or use a " +
            "virtual LAN such as Tailscale or ZeroTier." };
        hf.Controls.AddRange(new Control[] { hr, addrs });
        hostBox.Controls.Add(hf);
        var joinBox = new GroupBox { Text = "Join a game", AutoSize = true, Padding = new Padding(10), Margin = new Padding(3, 12, 3, 3) };
        var jr = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill };
        joinAddr = new TextBox { Text = Opt("netjoin", ""), Width = 240 };
        var join = new Button { Text = "Join", AutoSize = true };
        join.Click += (s, e) => StartNet(false);
        jr.Controls.AddRange(new Control[] { new Label { Text = "Host address:port", AutoSize = true, Margin = new Padding(3, 7, 3, 3) }, joinAddr, join });
        joinBox.Controls.Add(jr);
        var dr = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0, 12, 0, 0) };
        netDelay = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 260 };
        netDelay.Items.Add("Automatic (from the connection)");
        for (int i = 1; i <= 8; i++) netDelay.Items.Add(i + " frame" + (i > 1 ? "s" : "") + " (" + Math.Round(i * 16.683) + " ms)");
        int nd;
        netDelay.SelectedIndex = int.TryParse(Opt("netdelay", "0"), out nd) && nd >= 0 && nd <= 8 ? nd : 0;
        dr.Controls.AddRange(new Control[] { new Label { Text = "Input delay (the host's setting is used)", AutoSize = true, Margin = new Padding(3, 7, 3, 3) }, netDelay });
        netStatus = new Label { AutoSize = true, MaximumSize = new Size(700, 0), Margin = new Padding(3, 16, 3, 3), Font = new Font("Segoe UI", 9.5f, FontStyle.Bold) };
        netCancel = new Button { Text = "Cancel", AutoSize = true, Visible = false };
        netCancel.Click += (s, e) => { try { if (waiting != null && !waiting.HasExited) waiting.Kill(); } catch (Exception) { } };
        p.Controls.AddRange(new Control[] { intro, hostBox, joinBox, dr, netStatus, netCancel });
        page.Controls.Add(p);
        return page;
    }

    static string LocalAddresses() {
        var l = new List<string>();
        try {
            foreach (var a in System.Net.Dns.GetHostAddresses(System.Net.Dns.GetHostName()))
                if (a.AddressFamily == System.Net.Sockets.AddressFamily.InterNetwork && !System.Net.IPAddress.IsLoopback(a)) l.Add(a.ToString());
        } catch (Exception) { }
        return l.Count > 0 ? string.Join(" or ", l.ToArray()) : "(unknown)";
    }

    // games from this folder still running without a window: netplay sessions waiting in the background
    // (e.g. the launcher that started one was closed)
    List<Process> BackgroundSessions() {
        var l = new List<Process>();
        foreach (var pr in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(Game))) {
            try {
                if (pr.MainWindowHandle == IntPtr.Zero && string.Equals(Path.GetFullPath(pr.MainModule.FileName), Path.GetFullPath(Game), StringComparison.OrdinalIgnoreCase))
                    l.Add(pr);
            } catch (Exception) { }
        }
        return l;
    }

    void StartNet(bool hosting) {
        if (waiting != null && !waiting.HasExited) { netStatus.Text = "A session is already being set up: Cancel it first."; return; }
        if (!CheckBinds(0)) return;   /* in netplay only Player 1 plays on this PC */
        var old = BackgroundSessions();
        if (old.Count > 0) {
            if (MessageBox.Show(this, "A netplay session from before is still waiting in the background (it keeps the port in use). End it and start a new one?",
                                Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
            foreach (var pr in old) { try { pr.Kill(); pr.WaitForExit(3000); } catch (Exception) { } }
        }
        var env = new Dictionary<string, string>();
        if (hosting) {
            int port;
            if (!int.TryParse(hostPort.Text.Trim(), out port) || port < 1 || port > 65535) { netStatus.Text = "The port must be a number from 1 to 65535."; return; }
            env["RT_NET_HOST"] = port.ToString();
            env["RT_NET_PLAYERS"] = (netPlayers.SelectedIndex + 2).ToString();
            if (netDelay.SelectedIndex > 0) env["RT_NET_DELAY"] = netDelay.SelectedIndex.ToString();
        } else {
            string a = joinAddr.Text.Trim();
            if (a.IndexOf(':') < 0) { netStatus.Text = "Enter the host's address and port, like 203.0.113.5:7700."; return; }
            env["RT_NET_JOIN"] = a;
        }
        options["netport"] = hostPort.Text.Trim();
        options["netplayers"] = (netPlayers.SelectedIndex + 2).ToString();
        options["netjoin"] = joinAddr.Text.Trim();
        options["netdelay"] = netDelay.SelectedIndex.ToString();
        netStatus.Text = hosting ? "Waiting for players to join..." : "Connecting...";
        Play(env);
    }

    static void OpenFolder(string f) { Directory.CreateDirectory(f); Process.Start("explorer.exe", "\"" + f + "\""); }

    // ---------------------------------------------------------------- cheats (Gecko codes)

    class Cheat { public string Name; public List<string> Lines = new List<string>(); public bool On; public override string ToString() { return Name; } }
    readonly List<Cheat> cheats = new List<Cheat>();
    CheckedListBox cheatList;
    string GeckoFile { get { return Path.Combine(data, "gecko.ini"); } }

    void LoadCheats() {
        cheats.Clear();
        if (!File.Exists(GeckoFile)) return;
        var enabled = new HashSet<string>();
        string section = "";
        Cheat cur = null;
        foreach (string raw in File.ReadAllLines(GeckoFile)) {
            string line = raw.TrimEnd();
            if (line.StartsWith("[")) { section = line; cur = null; continue; }
            if (section == "[Gecko_Enabled]" && line.StartsWith("$")) enabled.Add(line.Substring(1));
            if (section != "[Gecko]") continue;
            if (line.StartsWith("$")) { cur = new Cheat { Name = line.Substring(1) }; cheats.Add(cur); }
            else if (cur != null && line.Length > 0) cur.Lines.Add(line);
        }
        foreach (var c in cheats) c.On = enabled.Contains(c.Name);
    }

    void SaveCheats() {
        if (cheatList == null) return;
        for (int i = 0; i < cheats.Count; i++) cheats[i].On = cheatList.GetItemChecked(i);
        var sb = new StringBuilder("[Gecko]\r\n");
        foreach (var c in cheats) { sb.Append("$" + c.Name + "\r\n"); foreach (var l in c.Lines) sb.Append(l + "\r\n"); }
        sb.Append("[Gecko_Enabled]\r\n");
        foreach (var c in cheats) if (c.On) sb.Append("$" + c.Name + "\r\n");
        File.WriteAllText(GeckoFile, sb.ToString());
    }

    // what each code in gecko.ini needs, from the game itself (mss.exe --check-codes): "data" (works),
    // "patch" (changes instructions, compiled into this build: works), "rebuild" (changes instructions this
    // build doesn't have yet), "asm" (runs its own PowerPC code: can't work)
    Dictionary<string, string> CheckCodes() {
        var r = new Dictionary<string, string>();
        try {
            var psi = new ProcessStartInfo(File.Exists(GeckoGame) ? GeckoGame : Game, "--check-codes") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = false };
            using (var pr = Process.Start(psi)) {
                foreach (string line in pr.StandardOutput.ReadToEnd().Split('\n')) {
                    string[] f = line.TrimEnd('\r').Split('\t');
                    if (f.Length == 2) r[f[0]] = f[1];
                }
                pr.WaitForExit();
            }
        } catch (Exception) { }
        return r;
    }

    // the folder build-windows.bat is in (the build folder's parent), null if the build folder was moved
    string Builder { get { string b = Path.Combine(Path.GetDirectoryName(dir.TrimEnd('\\')), "build-windows.bat"); return File.Exists(b) ? b : null; } }

    const string WHY_REBUILD =
        "changes the game's instructions, not only its data (or inserts instructions of its own, C2 lines). This port runs " +
        "the game recompiled ahead of time, so new instructions in memory don't change what runs by themselves: the build " +
        "compiles them into a separate copy of the game, which \"Play with codes\" on this tab starts. Your normal game " +
        "(the Play button) stays as it is. It does that for every code in your list (only the parts that change are " +
        "recompiled, a few minutes), and after that the code switches on and off here like any other.";

    // after adding a code: say what it needs. false: don't go on (a rebuild was started)
    bool ExplainCode(string name) {
        SaveCheats();
        string kind;
        if (!CheckCodes().TryGetValue(name, out kind)) return true;
        if (kind == "asm") {
            MessageBox.Show(this, "\"" + name + "\" runs its own PowerPC code in a way that can't be compiled in (C0 / C4 / F2 / F4 lines). This port runs the game " +
                            "recompiled to native code, so there's no PowerPC to run it: this code can't work here.", Text,
                            MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return true;
        }
        if (kind != "rebuild") return true;
        return OfferRebuild("\"" + name + "\" " + WHY_REBUILD);
    }

    bool OfferRebuild(string why) {
        if (Builder == null) {
            MessageBox.Show(this, why + "\r\n\r\nRun build-windows.bat in the folder you built the game from, then start the launcher again.",
                            Text, MessageBoxButtons.OK, MessageBoxIcon.Information);
            return true;
        }
        if (!AskRebuild(why + "\r\n\r\nRebuild now? The launcher closes while it builds; start it again when the build is done. " +
                        "Later: \"Rebuild with codes\" on this tab does it whenever you like.")) return true;
        return Rebuild();
    }

    // "Rebuild now" / "Later" (a message box can't name its buttons)
    bool AskRebuild(string text) {
        using (var f = new Form { Text = Text, FormBorderStyle = FormBorderStyle.FixedDialog, StartPosition = FormStartPosition.CenterParent,
                                  MaximizeBox = false, MinimizeBox = false, ShowInTaskbar = false, Font = Font, AutoSize = true,
                                  AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(12) }) {
            var t = new TableLayoutPanel { AutoSize = true, ColumnCount = 1, Dock = DockStyle.Fill };
            t.Controls.Add(new Label { Text = text, AutoSize = true, MaximumSize = new Size(460, 0), Margin = new Padding(3, 3, 3, 12) });
            var row = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.RightToLeft, Dock = DockStyle.Fill };
            var later = new Button { Text = "Later", AutoSize = true, DialogResult = DialogResult.Cancel };
            var now = new Button { Text = "Rebuild now", AutoSize = true, DialogResult = DialogResult.OK };
            row.Controls.AddRange(new Control[] { later, now });
            t.Controls.Add(row);
            f.Controls.Add(t);
            f.AcceptButton = now;
            f.CancelButton = later;
            return f.ShowDialog(this) == DialogResult.OK;
        }
    }

    // runs build-windows.bat (the codes build too) and closes the launcher, which the build may replace
    bool Rebuild() {
        SaveCheats();   // the build reads gecko.ini
        string b = Builder;
        if (b == null) {
            MessageBox.Show(this, "Run build-windows.bat in the folder you built the game from, then start the launcher again.", Text);
            return true;
        }
        try {
            Process.Start(new ProcessStartInfo(b) { UseShellExecute = true, WorkingDirectory = Path.GetDirectoryName(b) });
        } catch (Exception ex) { MessageBox.Show(this, "Couldn't start the build:\r\n" + ex.Message, Text); return true; }
        Close();
        return false;
    }

    void RefreshCheats() {
        cheatList.Items.Clear();
        foreach (var c in cheats) cheatList.Items.Add(c, c.On);
    }

    TabPage CheatsPage() {
        LoadCheats();
        var page = new TabPage("Cheats");
        var intro = new Label { Dock = DockStyle.Top, Height = 64, Padding = new Padding(8, 8, 8, 0), Text =
            "Gecko codes, as for Dolphin or a Wii: tick the ones to use. Codes that change the game's instructions or insert their " +
            "own (C2 lines) work after \"Rebuild with codes\" (you're asked when you add one); C0 / C4 / F2 codes can't work. Saved in " +
            "gecko.ini (Dolphin's format: you can paste a [Gecko] section from Dolphin's game settings into it)." };
        cheatList = new CheckedListBox { Dock = DockStyle.Fill, CheckOnClick = true, IntegralHeight = false };
        RefreshCheats();
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 40, Padding = new Padding(4) };
        var add = new Button { Text = "Add code...", AutoSize = true };
        add.Click += (s, e) => {
            var c = CheatDialog(null);
            if (c != null) { SaveCheats(); cheats.Add(c); c.On = true; RefreshCheats(); SaveCheats(); ExplainCode(c.Name); }
        };
        var edit = new Button { Text = "Edit...", AutoSize = true };
        edit.Click += (s, e) => {
            int i = cheatList.SelectedIndex;
            if (i < 0) return;
            SaveCheats();
            var c = CheatDialog(cheats[i]);
            if (c != null) { c.On = cheats[i].On; cheats[i] = c; RefreshCheats(); SaveCheats(); }
        };
        var remove = new Button { Text = "Remove", AutoSize = true };
        remove.Click += (s, e) => {
            int i = cheatList.SelectedIndex;
            if (i < 0) return;
            SaveCheats();
            cheats.RemoveAt(i);
            RefreshCheats();
            SaveCheats();
        };
        cheatList.DoubleClick += (s, e) => edit.PerformClick();
        var playCodes = new Button { Text = "Play with codes", AutoSize = true, Font = new Font(Font, FontStyle.Bold), Margin = new Padding(24, 3, 3, 3) };
        playCodes.Click += (s, e) => PlayWithCodes();
        new ToolTip().SetToolTip(playCodes, "Starts the game with your codes, including the ones that change its instructions " +
                                            "(the separate codes build). The Play button below starts your normal game.");
        var rebuild = new Button { Text = "Rebuild with codes", AutoSize = true };
        rebuild.Click += (s, e) => Rebuild();
        new ToolTip().SetToolTip(rebuild, "Compiles the codes in your list that change the game's instructions (or insert their own) " +
                                          "into the codes build. The launcher closes while it builds; start it again when it's done.");
        buttons.Controls.AddRange(new Control[] { add, edit, remove, playCodes, rebuild });
        page.Controls.Add(cheatList);
        page.Controls.Add(buttons);
        page.Controls.Add(intro);
        return page;
    }

    // a code's name and lines; null if cancelled or not a code
    Cheat CheatDialog(Cheat old) {
        var f = new Form { Text = old == null ? "Add Gecko code" : "Edit Gecko code", ClientSize = new Size(460, 380), StartPosition = FormStartPosition.CenterParent,
                           FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, MinimizeBox = false, Font = Font };
        var nl = new Label { Text = "Name", Location = new Point(10, 12), AutoSize = true };
        var name = new TextBox { Location = new Point(10, 32), Width = 440, Text = old != null ? old.Name : "" };
        var cl = new Label { Text = "Code (lines of two 8-digit hex numbers, like 04123456 00000001)", Location = new Point(10, 64), AutoSize = true };
        var code = new TextBox { Location = new Point(10, 84), Width = 440, Height = 240, Multiline = true, ScrollBars = ScrollBars.Vertical,
                                 Font = new Font("Consolas", 10), Text = old != null ? string.Join("\r\n", old.Lines.ToArray()) : "" };
        var ok = new Button { Text = "OK", Location = new Point(290, 340), Width = 75, DialogResult = DialogResult.OK };
        var cancel = new Button { Text = "Cancel", Location = new Point(375, 340), Width = 75, DialogResult = DialogResult.Cancel };
        f.Controls.AddRange(new Control[] { nl, name, cl, code, ok, cancel });
        f.AcceptButton = ok;
        f.CancelButton = cancel;
        while (f.ShowDialog(this) == DialogResult.OK) {
            var c = new Cheat { Name = name.Text.Trim() };
            // accept the words however they were pasted: pairs of 8-digit hex numbers, one pair per line
            var words = new List<string>();
            foreach (string tok in code.Text.Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)) {
                if (tok.StartsWith("*") || tok.StartsWith("#")) continue;
                uint dummy;
                if (tok.Length == 8 && uint.TryParse(tok, System.Globalization.NumberStyles.HexNumber, null, out dummy)) words.Add(tok.ToUpperInvariant());
            }
            for (int i = 0; i + 1 < words.Count; i += 2) c.Lines.Add(words[i] + " " + words[i + 1]);
            if (c.Name.Length == 0) { MessageBox.Show(f, "Give the code a name.", Text); continue; }
            if (c.Lines.Count == 0 || words.Count % 2 != 0) { MessageBox.Show(f, "That doesn't look like a Gecko code (pairs of 8-digit hex numbers).", Text); continue; }
            return c;
        }
        return null;
    }

    // ---------------------------------------------------------------- Riivolution patches

    // the SD card, as Riivolution sees it (riivolution\*.xml and the patches' folders): build\sd, next to the
    // game, so a build folder keeps everything with it
    string SdRoot {
        get {
            if (Environment.GetEnvironmentVariable("MSS_DATA") != null) return Path.Combine(data, "sd");   // testing: all in MSS_DATA
            string sd = Path.Combine(dir, "sd"), old = Path.Combine(data, "sd");
            if (!Directory.Exists(sd) && Directory.Exists(old)) {   // where it used to be: move it here
                try { Directory.Move(old, sd); } catch (Exception) { }
            }
            return sd;
        }
    }
    string RiivoList { get { return Path.Combine(data, "riivolution.txt"); } }   // the resolved patches (riivo.c; the build reads it too)

    class RiivoOption { public string Xml, Section, Name, Key; public List<KeyValuePair<string, XmlElement>> Choices = new List<KeyValuePair<string, XmlElement>>(); public int Default; public ComboBox Box; }
    readonly List<RiivoOption> riivoOptions = new List<RiivoOption>();
    readonly Dictionary<string, XmlDocument> riivoDocs = new Dictionary<string, XmlDocument>();
    Panel riivoPanel;
    Label riivoStatus;

    // a Riivolution XML for this game? (no <id> at all, or one that matches RMBE01)
    static bool RiivoForThisGame(XmlDocument d) {
        var id = d.SelectSingleNode("/wiidisc/id") as XmlElement;
        if (id == null) return true;
        string g = id.GetAttribute("game");
        if (g.Length > 0 && !"RMBE01".StartsWith(g, StringComparison.OrdinalIgnoreCase) && !g.StartsWith("RMB", StringComparison.OrdinalIgnoreCase)) return false;
        var regions = id.SelectNodes("region");
        if (regions.Count == 0) return true;
        foreach (XmlElement r in regions) if (r.GetAttribute("type").Equals("E", StringComparison.OrdinalIgnoreCase)) return true;
        return false;
    }

    void LoadRiivo() {
        riivoOptions.Clear();
        riivoDocs.Clear();
        string dir = Path.Combine(SdRoot, "riivolution");
        if (!Directory.Exists(dir)) return;
        foreach (string f in Directory.GetFiles(dir, "*.xml")) {
            var d = new XmlDocument();
            try { d.Load(f); } catch (Exception) { continue; }
            if (d.DocumentElement == null || d.DocumentElement.Name != "wiidisc" || !RiivoForThisGame(d)) continue;
            string xn = Path.GetFileName(f);
            riivoDocs[xn] = d;
            foreach (XmlElement sec in d.SelectNodes("/wiidisc/options/section"))
                foreach (XmlElement opt in sec.SelectNodes("option")) {
                    var o = new RiivoOption { Xml = xn, Section = sec.GetAttribute("name"), Name = opt.GetAttribute("name") };
                    o.Key = "riivo:" + xn + ":" + o.Section + ":" + (opt.GetAttribute("id").Length > 0 ? opt.GetAttribute("id") : o.Name);
                    foreach (XmlElement ch in opt.SelectNodes("choice")) o.Choices.Add(new KeyValuePair<string, XmlElement>(ch.GetAttribute("name"), ch));
                    int def;
                    o.Default = int.TryParse(opt.GetAttribute("default"), out def) && def >= 0 && def <= o.Choices.Count ? def : 0;
                    riivoOptions.Add(o);
                }
        }
    }

    void FillRiivo() {
        riivoPanel.SuspendLayout();
        riivoPanel.Controls.Clear();
        var t = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, Dock = DockStyle.Top };
        string last = null;
        foreach (var o in riivoOptions) {
            string head = o.Xml + ": " + o.Section;
            if (head != last) {
                last = head;
                var l = new Label { Text = o.Section + "  (" + o.Xml + ")", AutoSize = true, Font = new Font(Font, FontStyle.Bold), Margin = new Padding(3, 10, 3, 3) };
                t.Controls.Add(l);
                t.SetColumnSpan(l, 2);
            }
            t.Controls.Add(new Label { Text = o.Name, AutoSize = true, Margin = new Padding(12, 7, 3, 3) });
            o.Box = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 280 };
            o.Box.Items.Add("Disabled");
            foreach (var ch in o.Choices) o.Box.Items.Add(ch.Key);
            int sel;
            o.Box.SelectedIndex = int.TryParse(Opt(o.Key, o.Default.ToString()), out sel) && sel >= 0 && sel <= o.Choices.Count ? sel : o.Default;
            var oo = o;
            o.Box.SelectedIndexChanged += (s, e) => { options[oo.Key] = oo.Box.SelectedIndex.ToString(); SaveOptions(); };
            t.Controls.Add(o.Box);
        }
        if (riivoOptions.Count == 0)
            t.Controls.Add(new Label { AutoSize = true, MaximumSize = new Size(700, 0), Margin = new Padding(3, 10, 3, 3), Text =
                "No Riivolution patches for this game yet. Open the Riivolution folder and copy a patch into it the way it goes " +
                "on an SD card: the patch's XML into the riivolution folder, and its other folders next to that." });
        riivoPanel.Controls.Add(t);
        riivoPanel.ResumeLayout();
    }

    // the chosen options as the plain list the game reads (riivo.c); returns how many lines, -1 on a problem
    int WriteRiivoList(out string problem) {
        problem = null;
        var lines = new List<string>();
        foreach (var o in riivoOptions) {
            int sel;   /* the box on the tab, or the saved choice */
            if (o.Box != null) sel = o.Box.SelectedIndex;
            else if (!int.TryParse(Opt(o.Key, o.Default.ToString()), out sel) || sel < 0 || sel > o.Choices.Count) sel = o.Default;
            if (sel <= 0) continue;
            var doc = riivoDocs[o.Xml];
            var choice = o.Choices[sel - 1].Value;
            var prm = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) { { "__gameid", "RMB" }, { "__region", "E" }, { "__maker", "01" } };
            foreach (XmlElement p in choice.SelectNodes("param")) prm[p.GetAttribute("name")] = p.GetAttribute("value");
            foreach (XmlElement pref in choice.SelectNodes("patch")) {
                var mine = new Dictionary<string, string>(prm, StringComparer.OrdinalIgnoreCase);
                foreach (XmlElement p in pref.SelectNodes("param")) mine[p.GetAttribute("name")] = p.GetAttribute("value");
                var patch = doc.SelectSingleNode("/wiidisc/patch[@id='" + pref.GetAttribute("id") + "']") as XmlElement;
                if (patch == null) { problem = o.Xml + ": no patch called \"" + pref.GetAttribute("id") + "\""; continue; }
                RiivoPatch(doc, patch, mine, lines, ref problem);
            }
        }
        File.WriteAllLines(RiivoList, lines.ToArray());
        return lines.Count;
    }

    static string Sub(string s, Dictionary<string, string> prm) {
        foreach (var kv in prm) s = s.Replace("{$" + kv.Key + "}", kv.Value);
        return s;
    }

    // a path on the SD card: absolute ("/...") or relative to the patch's root
    string SdPath(string root, string p) {
        string rel = p.StartsWith("/") ? p : (root.TrimEnd('/') + "/" + p);
        return Path.GetFullPath(Path.Combine(SdRoot, rel.TrimStart('/').Replace('/', '\\')));
    }

    void RiivoPatch(XmlDocument doc, XmlElement patch, Dictionary<string, string> prm, List<string> lines, ref string problem) {
        string root = patch.GetAttribute("root");
        if (root.Length == 0) root = doc.DocumentElement.GetAttribute("root");
        if (root.Length == 0) root = "/";
        root = Sub(root, prm);
        foreach (XmlNode n in patch.ChildNodes) {
            var e = n as XmlElement;
            if (e == null) continue;
            Func<string, string> A = a => Sub(e.GetAttribute(a), prm);
            bool create = A("create").Equals("true", StringComparison.OrdinalIgnoreCase);
            switch (e.Name) {
            case "file":
                // offset=: the file's bytes (length= of them) go into the disc file there; the rest of it stays
                lines.Add("file|" + A("disc") + "|" + SdPath(root, A("external")) + "|" + (create ? "1" : "0") +
                          (A("offset").Length > 0 ? "|" + A("offset") + "|" + A("length") : ""));
                break;
            case "folder": {
                string ext = SdPath(root, A("external")), disc = A("disc");
                if (!Directory.Exists(ext)) { problem = "folder not found: " + ext; break; }
                bool rec = !A("recursive").Equals("false", StringComparison.OrdinalIgnoreCase);
                foreach (string f in Directory.GetFiles(ext, "*", rec ? SearchOption.AllDirectories : SearchOption.TopDirectoryOnly)) {
                    string rel = f.Substring(ext.Length).TrimStart('\\').Replace('\\', '/');
                    string d = disc.Length == 0 ? Path.GetFileName(f) : disc.TrimEnd('/') + "/" + rel;   // no disc folder: by file name
                    lines.Add("file|" + d + "|" + f + "|" + (create ? "1" : "0"));
                }
                break;
            }
            case "savegame":
                lines.Add("save|" + SdPath(root, A("external")) + "|" + (A("clone").Equals("true", StringComparison.OrdinalIgnoreCase) ? "1" : "0"));
                break;
            case "memory": {
                string value = A("value").Replace("0x", "");
                if (A("valuefile").Length > 0) {
                    try { value = BitConverter.ToString(File.ReadAllBytes(SdPath(root, A("valuefile")))).Replace("-", ""); }
                    catch (Exception) { problem = "file not found: " + A("valuefile"); break; }
                }
                string orig = A("original").Replace("0x", "");
                if (A("search").Equals("true", StringComparison.OrdinalIgnoreCase))
                    lines.Add("search|" + value + "|" + orig + "|" + (A("align").Length > 0 ? A("align") : "1"));
                else
                    lines.Add("memory|" + A("offset").Replace("0x", "") + "|" + value + "|" + (orig.Length > 0 ? orig : "-"));
                break;
            }
            }
        }
    }

    TabPage RiivolutionPage() {
        LoadRiivo();
        var page = new TabPage("Riivolution");
        var intro = new Label { Dock = DockStyle.Top, Height = 64, Padding = new Padding(8, 8, 8, 0), Text =
            "Riivolution patches, as on a Wii: the Riivolution folder (build\\sd) stands in for the SD card (riivolution\\*.xml and the " +
            "patches' own folders). Pick options, then Play with patches; Play starts the game without them. Patches that change " +
            "the game's instructions need \"Rebuild with codes\" once, like Gecko codes." };
        riivoPanel = new Panel { Dock = DockStyle.Fill, AutoScroll = true, Padding = new Padding(8, 0, 8, 0) };
        FillRiivo();
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 40, Padding = new Padding(4) };
        var folder = new Button { Text = "Open Riivolution folder", AutoSize = true };
        folder.Click += (s, e) => { Directory.CreateDirectory(Path.Combine(SdRoot, "riivolution")); OpenFolder(SdRoot); };
        var reload = new Button { Text = "Reload", AutoSize = true };
        reload.Click += (s, e) => { LoadRiivo(); FillRiivo(); riivoStatus.Text = riivoDocs.Count + " patch file" + (riivoDocs.Count == 1 ? "" : "s") + " for this game."; };
        var play = new Button { Text = "Play with patches", AutoSize = true, Font = new Font(Font, FontStyle.Bold), Margin = new Padding(24, 3, 3, 3) };
        play.Click += (s, e) => PlayWithPatches();
        riivoStatus = new Label { AutoSize = true, Margin = new Padding(12, 9, 3, 3) };
        buttons.Controls.AddRange(new Control[] { folder, reload, play, riivoStatus });
        page.Controls.Add(riivoPanel);
        page.Controls.Add(buttons);
        page.Controls.Add(intro);
        return page;
    }

    void PlayWithPatches() {
        string problem;
        int n = WriteRiivoList(out problem);
        if (problem != null && MessageBox.Show(this, "Some of the patch couldn't be read: " + problem + "\r\n\r\nPlay with the rest anyway?", Text,
                                               MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
        if (n == 0) { riivoStatus.Text = "No options are on: pick some first."; return; }
        // patches into the game's instructions: built into the codes build, like Gecko codes
        string exe = File.Exists(GeckoGame) ? GeckoGame : Game;
        string kind = "";
        try {
            var psi = new ProcessStartInfo(exe, "--check-patches \"" + RiivoList + "\"") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = false };
            using (var pr = Process.Start(psi)) { kind = pr.StandardOutput.ReadToEnd().Trim(); pr.WaitForExit(); }
        } catch (Exception) { }
        if (kind == "rebuild" && !OfferRebuild("These patches change the game's instructions, so they need to be built into the codes build " +
                                               "(a separate copy of the game; your normal game stays as it is)." +
                                               "\r\n\r\n(Later: play now, without those parts working.)")) return;
        Play(null, exe, new Dictionary<string, string> { { "RT_RIIVOLUTION", RiivoList } });
    }

    // ---------------------------------------------------------------- play

    // players on an emulated Wii Remote without a single binding can't do anything in the game: say so
    // before starting it. false: the player chose to bind them first (the Controls tab is shown).
    bool CheckBinds(int only = -1) {
        var unbound = new List<int>();
        for (int i = 0; i < 4; i++) {
            if (only >= 0 && i != only) continue;
            if (players[i].Mode != "wiimote") continue;
            bool any = false;
            foreach (var a in actions) { List<string> l; if (players[i].Binds.TryGetValue(a.Id, out l) && l.Count > 0) any = true; }
            if (!any) unbound.Add(i);
        }
        if (unbound.Count == 0) return true;
        var who = new List<string>();
        foreach (int i in unbound) who.Add("Player " + (i + 1));
        string msg = string.Join(" and ", who) + (unbound.Count > 1 ? " are" : " is") + " set to Emulated Wii Remote but " +
                     (unbound.Count > 1 ? "have" : "has") + " no inputs bound, so " + (unbound.Count > 1 ? "they" : "that player") +
                     " won't be able to do anything in the game.\r\n\r\nPlay anyway?";
        if (MessageBox.Show(msg, Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) == DialogResult.Yes) return true;
        tabs.SelectedIndex = 0;
        playerBox.SelectedIndex = unbound[0];
        return false;
    }

    // an enabled Gecko code that needs a rebuild: say so before playing. false: a rebuild was started
    bool CheckEnabledCodes() {
        SaveCheats();
        var need = new List<string>();
        var kinds = CheckCodes();
        foreach (var c in cheats) { string k; if (c.On && kinds.TryGetValue(c.Name, out k) && k == "rebuild") need.Add("\"" + c.Name + "\""); }
        if (need.Count == 0) return true;
        return OfferRebuild(string.Join(", ", need.ToArray()) + (need.Count > 1 ? " change" : " changes") + WHY_REBUILD.Substring("changes".Length) +
                            "\r\n\r\n(Later: play now, without " + (need.Count > 1 ? "them" : "it") + " working.)");
    }

    void PlayWithCodes() {
        if (!CheckEnabledCodes()) return;
        Play(null, File.Exists(GeckoGame) ? GeckoGame : Game);
    }

    void Play(Dictionary<string, string> net, string exe = null, Dictionary<string, string> extra = null) {
        if (!File.Exists(Path.Combine(dir, "disc", "sys", "main.dol"))) {
            MessageBox.Show("The game files aren't there yet (build\\disc). Run build-windows.bat with your disc image first.", Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return;
        }
        if (net == null && !CheckBinds()) return;   /* (netplay checks in StartNet) */
        SaveControls();
        SaveOptions();
        SaveCheats();
        var psi = new ProcessStartInfo(exe ?? Game) { UseShellExecute = false, WorkingDirectory = dir };
        if (fullscreen.Checked) psi.EnvironmentVariables["RT_FULLSCREEN"] = "1";
        if (aspect43.Checked) psi.EnvironmentVariables["RT_43"] = "1";
        if (scale.SelectedIndex > 0) psi.EnvironmentVariables["RT_SCALE"] = scale.SelectedIndex.ToString();
        if (!rumble.Checked) psi.EnvironmentVariables["RT_RUMBLE"] = "0";
        if (unlockAll.Checked) psi.EnvironmentVariables["RT_UNLOCK_ALL"] = "1";
        if (!texPacks.Checked) psi.EnvironmentVariables["RT_TEXPACKS"] = "0";
        if (texDump.Checked) psi.EnvironmentVariables["RT_TEXDUMP"] = "1";
        if (net != null) foreach (var kv in net) psi.EnvironmentVariables[kv.Key] = kv.Value;
        if (extra != null) foreach (var kv in extra) psi.EnvironmentVariables[kv.Key] = kv.Value;
        bool capture = !showLog.Checked || net != null;   // netplay: the launcher shows the session's progress
        if (capture) {
            psi.CreateNoWindow = true;
            psi.RedirectStandardError = true;
        }
        Process game;
        try { game = Process.Start(psi); } catch (Exception ex) { MessageBox.Show("Couldn't start the game:\r\n" + ex.Message, Text); return; }
        if (net != null) { waiting = game; netCancel.Visible = true; }
        if (net != null && !closeHooked) {
            closeHooked = true;
            FormClosing += (s, e) => { try { if (waiting != null && !waiting.HasExited) waiting.Kill(); } catch (Exception) { } };
        }
        bool started = net == null;
        if (capture) {
            // the log goes to %APPDATA%\mss-recomp\mss.log
            StreamWriter w = null;
            for (int i = 0; w == null && i < 5; i++) {
                try {
                    var fs = new FileStream(Path.Combine(data, i == 0 ? "mss.log" : "mss-" + (i + 1) + ".log"), FileMode.Create, FileAccess.Write, FileShare.ReadWrite);
                    w = new StreamWriter(fs) { AutoFlush = true };
                } catch (IOException) { }
            }
            if (w == null) w = new StreamWriter(Stream.Null);
            game.ErrorDataReceived += (s, e) => {
                if (e.Data == null) return;
                lock (w) w.WriteLine(e.Data);
                if (net != null && e.Data.StartsWith("netplay: ")) {
                    string m = e.Data.Substring(9);
                    BeginInvoke(new Action(() => {
                        netStatus.Text = char.ToUpper(m[0]) + m.Substring(1);
                        if (!started && m.StartsWith("starting")) { started = true; netCancel.Visible = false; Hide(); }
                    }));
                }
            };
            game.BeginErrorReadLine();
            game.EnableRaisingEvents = true;
            game.Exited += (s, e) => { lock (w) w.Close(); };
        }
        if (started) Hide();
        game.EnableRaisingEvents = true;
        game.Exited += (s, e) => BeginInvoke(new Action(() => {
            if (net != null && !started) netStatus.Text = "The session didn't start (cancelled, or see the game's message / Game tab, Open last log).";
            if (net != null) { netCancel.Visible = false; waiting = null; }
            Show(); Activate();
        }));
    }

    [STAThread]
    static void Main(string[] args) {
        try { SetProcessDPIAware(); } catch (Exception) { }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        if (args.Length == 1 && args[0] == "--riivo-list") {   // for testing: the Riivolution list from the saved choices
            var l = new Launcher();
            l.LoadRiivo();
            string problem;
            int n = l.WriteRiivoList(out problem);
            Console.WriteLine(n + " lines -> " + l.RiivoList + (problem != null ? " (problem: " + problem + ")" : ""));
            return;
        }
        if (args.Length >= 3 && args[0] == "--picture") {   // for testing: --picture image.png oekaki_out [dither]
            byte[] idx;
            using (var img = Image.FromFile(args[1])) Picture.Convert(img, args.Length > 3, out idx).Save(args[2] + ".png");
            File.WriteAllBytes(args[2], Picture.Encode(idx));
            return;
        }
        var f = new Launcher();
        if (args.Length == 2 && args[0] == "--screenshot") {   // for checking the layout: render each tab to a PNG
            f.Show();
            var tabs = (TabControl)f.Controls[0];
            for (int i = 0; i < tabs.TabPages.Count; i++) {
                tabs.SelectedIndex = i;
                Application.DoEvents();
                using (var bmp = new Bitmap(f.Width, f.Height)) {
                    f.DrawToBitmap(bmp, new Rectangle(0, 0, f.Width, f.Height));
                    bmp.Save(args[1] + i + ".png");
                }
            }
            return;
        }
        Application.Run(f);
    }
}
