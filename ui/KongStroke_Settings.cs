using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace KongStrokeStandaloneSettings
{
    // =========================================================================
    // Native Win32 DPI, DWM (Windows 11 Dark/Light Chrome), & Messaging Interop
    // =========================================================================
    internal static class NativeWin11
    {
        public const int WM_SETTINGCHANGE = 0x001A;
        public const int WM_DPICHANGED = 0x02E0;
        public const int WM_HOTKEY = 0x0312;
        public const int WM_THEMECHANGED = 0x031A;
        public const int WM_DWMCOLORIZATIONCOLORCHANGED = 0x0320;

        public const int DWMWA_USE_IMMERSIVE_DARK_MODE_OLD = 19;
        public const int DWMWA_USE_IMMERSIVE_DARK_MODE = 20;
        public const int DWMWA_WINDOW_CORNER_PREFERENCE = 33;
        public const int DWMWA_CAPTION_COLOR = 35;
        public const int DWMWCP_ROUND = 2;

        public static readonly IntPtr DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = new IntPtr(-4);
        public static readonly IntPtr HWND_BROADCAST = new IntPtr(0xFFFF);

        [StructLayout(LayoutKind.Sequential)]
        public struct RECT
        {
            public int Left;
            public int Top;
            public int Right;
            public int Bottom;
        }

        [DllImport("user32.dll")]
        public static extern bool SetForegroundWindow(IntPtr hWnd);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        public static extern uint RegisterWindowMessageW(string lpString);

        [DllImport("user32.dll")]
        public static extern bool PostMessageW(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

        [DllImport("user32.dll")]
        public static extern bool RegisterHotKey(IntPtr hWnd, int id, int fsModifiers, int vk);

        [DllImport("user32.dll")]
        public static extern bool UnregisterHotKey(IntPtr hWnd, int id);

        [DllImport("user32.dll", CharSet = CharSet.Auto)]
        public static extern bool DestroyIcon(IntPtr handle);

        [DllImport("user32.dll")]
        private static extern bool SetProcessDpiAwarenessContext(IntPtr dpiContext);

        [DllImport("user32.dll")]
        private static extern bool SetProcessDPIAware();

        [DllImport("shcore.dll")]
        private static extern int SetProcessDpiAwareness(int awareness);

        [DllImport("user32.dll")]
        private static extern uint GetDpiForWindow(IntPtr hwnd);

        [DllImport("user32.dll")]
        private static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint dwFlags);

        [DllImport("shcore.dll")]
        private static extern int GetDpiForMonitor(IntPtr hmonitor, int dpiType, out uint dpiX, out uint dpiY);

        [DllImport("dwmapi.dll")]
        private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

        public static void EnablePerMonitorV2Dpi()
        {
            try
            {
                if (SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
                    return;
            }
            catch { }
            try
            {
                if (SetProcessDpiAwareness(2) == 0) // PROCESS_PER_MONITOR_DPI_AWARE
                    return;
            }
            catch { }
            try { SetProcessDPIAware(); } catch { }
        }

        public static uint QueryWindowDpi(IntPtr hwnd)
        {
            if (hwnd != IntPtr.Zero)
            {
                try
                {
                    uint d = GetDpiForWindow(hwnd);
                    if (d >= 72 && d <= 480) return d;
                }
                catch { }
                try
                {
                    IntPtr mon = MonitorFromWindow(hwnd, 2); // MONITOR_DEFAULTTONEAREST
                    if (mon != IntPtr.Zero)
                    {
                        uint dx, dy;
                        if (GetDpiForMonitor(mon, 0, out dx, out dy) == 0 && dx >= 72 && dx <= 480)
                            return dx;
                    }
                }
                catch { }
            }
            try
            {
                using (Graphics g = Graphics.FromHwnd(IntPtr.Zero))
                {
                    if (g.DpiX >= 72f && g.DpiX <= 480f) return (uint)Math.Round(g.DpiX);
                }
            }
            catch { }
            return 96;
        }

        [DllImport("uxtheme.dll", CharSet = CharSet.Unicode)]
        private static extern int SetWindowTheme(IntPtr hwnd, string subAppName, string subIdList);

        public static void ApplyDarkScrollbar(IntPtr hwnd, bool isDark)
        {
            if (hwnd == IntPtr.Zero) return;
            try
            {
                SetWindowTheme(hwnd, isDark ? "DarkMode_Explorer" : "Explorer", null);
            }
            catch { }
        }

        public static void ApplyWin11Chrome(IntPtr hwnd, bool isDark, Color captionColor)
        {
            if (hwnd == IntPtr.Zero) return;
            try
            {
                int dark = isDark ? 1 : 0;
                if (DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, ref dark, sizeof(int)) != 0)
                {
                    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_OLD, ref dark, sizeof(int));
                }
            }
            catch { }
            try
            {
                int corner = DWMWCP_ROUND;
                DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, ref corner, sizeof(int));
            }
            catch { }
            try
            {
                int colorRef = captionColor.R | (captionColor.G << 8) | (captionColor.B << 16);
                DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, ref colorRef, sizeof(int));
            }
            catch { }
        }
    }

    // =========================================================================
    // Windows 11 Fluent Light & Dark Theme Tokens (Live-Synced to Windows)
    // =========================================================================
    public class Win11Theme
    {
        public bool IsDark;
        public Color WindowBg;
        public Color HeaderBg;
        public Color FooterBg;
        public Color CardBg;
        public Color CardHoverBg;
        public Color CardBorder;
        public Color Divider;
        public Color TextPrimary;
        public Color TextSecondary;
        public Color TextSuccess;
        public Color Accent;
        public Color AccentHover;
        public Color AccentPressed;
        public Color AccentText;
        public Color SecondaryBtnBg;
        public Color SecondaryBtnHover;
        public Color SecondaryBtnPressed;
        public Color SecondaryBtnBorder;
        public Color RowHoverBg;
        public Color RowSelectedBg;
        public Color BadgeBg;
        public Color BadgeBorder;
        public Color RadioStroke;
        public Color ToggleOffBg;
        public Color ToggleOffBorder;
        public Color ToggleOffKnob;

        public static bool IsAppsDarkMode()
        {
            try
            {
                using (RegistryKey rk = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize"))
                {
                    if (rk != null)
                    {
                        object v = rk.GetValue("AppsUseLightTheme");
                        if (v is int) return ((int)v) == 0;
                    }
                }
            }
            catch { }
            return false;
        }

        public static bool IsSystemDarkMode()
        {
            try
            {
                using (RegistryKey rk = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize"))
                {
                    if (rk != null)
                    {
                        object v = rk.GetValue("SystemUsesLightTheme");
                        if (v is int) return ((int)v) == 0;
                    }
                }
            }
            catch { }
            return IsAppsDarkMode();
        }

        private static Color Blend(Color a, Color b, double t)
        {
            int r = (int)Math.Round(a.R + (b.R - a.R) * t);
            int g = (int)Math.Round(a.G + (b.G - a.G) * t);
            int bl = (int)Math.Round(a.B + (b.B - a.B) * t);
            return Color.FromArgb(255, Math.Max(0, Math.Min(255, r)), Math.Max(0, Math.Min(255, g)), Math.Max(0, Math.Min(255, bl)));
        }

        private static double RelativeLuma(Color c)
        {
            return (0.299 * c.R + 0.587 * c.G + 0.114 * c.B) / 255.0;
        }

        private static Color ReadWindowsAccent(bool isDark)
        {
            Color fallback = isDark ? Color.FromArgb(96, 205, 255) : Color.FromArgb(0, 103, 192);
            try
            {
                using (RegistryKey rk = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\DWM"))
                {
                    if (rk != null)
                    {
                        object v = rk.GetValue("AccentColor");
                        if (v is int)
                        {
                            uint abgr = unchecked((uint)(int)v);
                            int r = (int)(abgr & 0xFF);
                            int g = (int)((abgr >> 8) & 0xFF);
                            int b = (int)((abgr >> 16) & 0xFF);
                            Color c = Color.FromArgb(255, r, g, b);
                            double luma = RelativeLuma(c);
                            if (isDark)
                            {
                                // Ensure accent pops cleanly on #202020 / #2B2B2B dark surfaces
                                if (luma < 0.55) c = Blend(c, Color.White, 0.42);
                            }
                            else
                            {
                                // Ensure accent has strong contrast on #FFFFFF / #F3F3F3 light surfaces
                                if (luma > 0.52) c = Blend(c, Color.Black, 0.30);
                            }
                            return c;
                        }
                    }
                }
            }
            catch { }
            return fallback;
        }

        public static Win11Theme Create(bool isDark)
        {
            Win11Theme t = new Win11Theme();
            t.IsDark = isDark;
            t.Accent = ReadWindowsAccent(isDark);

            if (isDark)
            {
                t.WindowBg = Color.FromArgb(32, 32, 32);           // #202020 Win11 Dark Settings canvas
                t.HeaderBg = Color.FromArgb(32, 32, 32);
                t.FooterBg = Color.FromArgb(39, 39, 39);           // #272727 subtle elevated footer
                t.CardBg = Color.FromArgb(43, 43, 43);             // #2B2B2B Win11 Dark SettingsCard
                t.CardHoverBg = Color.FromArgb(50, 50, 50);
                t.CardBorder = Color.FromArgb(58, 58, 58);         // #3A3A3A hairline card stroke
                t.Divider = Color.FromArgb(54, 54, 54);
                t.TextPrimary = Color.FromArgb(255, 255, 255);
                t.TextSecondary = Color.FromArgb(197, 197, 197);
                t.TextSuccess = Color.FromArgb(108, 203, 95);      // Win11 Dark system green
                t.AccentHover = Blend(t.Accent, Color.White, 0.12);
                t.AccentPressed = Blend(t.Accent, Color.Black, 0.12);
                t.AccentText = RelativeLuma(t.Accent) > 0.55 ? Color.FromArgb(16, 16, 16) : Color.White;
                t.SecondaryBtnBg = Color.FromArgb(51, 51, 51);
                t.SecondaryBtnHover = Color.FromArgb(62, 62, 62);
                t.SecondaryBtnPressed = Color.FromArgb(44, 44, 44);
                t.SecondaryBtnBorder = Color.FromArgb(72, 72, 72);
                t.RowHoverBg = Color.FromArgb(54, 54, 54);
                t.RowSelectedBg = Color.FromArgb(48, 52, 58);
                t.BadgeBg = Color.FromArgb(48, 48, 48);
                t.BadgeBorder = Color.FromArgb(68, 68, 68);
                t.RadioStroke = Color.FromArgb(160, 160, 160);
                t.ToggleOffBg = Color.FromArgb(38, 38, 38);
                t.ToggleOffBorder = Color.FromArgb(158, 158, 158);
                t.ToggleOffKnob = Color.FromArgb(208, 208, 208);
            }
            else
            {
                t.WindowBg = Color.FromArgb(243, 243, 243);        // #F3F3F3 Win11 Light Settings canvas
                t.HeaderBg = Color.FromArgb(243, 243, 243);
                t.FooterBg = Color.FromArgb(249, 249, 249);        // #F9F9F9 subtle footer
                t.CardBg = Color.FromArgb(255, 255, 255);          // #FFFFFF Win11 Light SettingsCard
                t.CardHoverBg = Color.FromArgb(251, 251, 251);
                t.CardBorder = Color.FromArgb(229, 229, 229);      // #E5E5E5 hairline card stroke
                t.Divider = Color.FromArgb(226, 226, 226);
                t.TextPrimary = Color.FromArgb(26, 26, 26);        // #1A1A1A
                t.TextSecondary = Color.FromArgb(95, 95, 95);      // #5F5F5F
                t.TextSuccess = Color.FromArgb(15, 123, 15);       // Win11 Light system green
                t.AccentHover = Blend(t.Accent, Color.White, 0.10);
                t.AccentPressed = Blend(t.Accent, Color.Black, 0.12);
                t.AccentText = RelativeLuma(t.Accent) > 0.62 ? Color.FromArgb(16, 16, 16) : Color.White;
                t.SecondaryBtnBg = Color.FromArgb(251, 251, 251);
                t.SecondaryBtnHover = Color.FromArgb(243, 243, 243);
                t.SecondaryBtnPressed = Color.FromArgb(234, 234, 234);
                t.SecondaryBtnBorder = Color.FromArgb(212, 212, 212);
                t.RowHoverBg = Color.FromArgb(246, 246, 246);
                t.RowSelectedBg = Color.FromArgb(240, 246, 252);
                t.BadgeBg = Color.FromArgb(255, 255, 255);
                t.BadgeBorder = Color.FromArgb(222, 222, 222);
                t.RadioStroke = Color.FromArgb(132, 132, 132);
                t.ToggleOffBg = Color.FromArgb(245, 245, 245);
                t.ToggleOffBorder = Color.FromArgb(130, 130, 130);
                t.ToggleOffKnob = Color.FromArgb(92, 92, 92);
            }
            return t;
        }
    }

    // =========================================================================
    // Graphics Helper: Crisp Anti-Aliased Rounded Rectangles
    // =========================================================================
    internal static class FluentDraw
    {
        public static GraphicsPath RoundedRect(RectangleF r, float radius)
        {
            GraphicsPath path = new GraphicsPath();
            if (r.Width <= 0.5f || r.Height <= 0.5f)
            {
                return path;
            }
            float d = Math.Min(radius * 2f, Math.Min(r.Width, r.Height));
            if (d <= 0.5f)
            {
                path.AddRectangle(r);
                return path;
            }
            path.AddArc(r.X, r.Y, d, d, 180, 90);
            path.AddArc(r.Right - d, r.Y, d, d, 270, 90);
            path.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
            path.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
            path.CloseFigure();
            return path;
        }
    }

    // =========================================================================
    // Double-Buffered Container Panel
    // =========================================================================
    internal class FluentPanel : Panel
    {
        public FluentPanel()
        {
            this.SetStyle(ControlStyles.AllPaintingInWmPaint |
                          ControlStyles.UserPaint |
                          ControlStyles.OptimizedDoubleBuffer |
                          ControlStyles.ResizeRedraw, true);
            this.UpdateStyles();
        }
    }

    // =========================================================================
    // Windows 11 Fluent Rounded Button (Primary Accent or Secondary)
    // =========================================================================
    internal class FluentButton : Control
    {
        public bool IsPrimary;
        public bool IsCoffee;
        public Win11Theme Theme;
        public Font TextFont;
        public float DpiScale = 1.0f;

        private bool hovered;
        private bool pressed;

        public FluentButton()
        {
            this.SetStyle(ControlStyles.AllPaintingInWmPaint |
                          ControlStyles.UserPaint |
                          ControlStyles.OptimizedDoubleBuffer |
                          ControlStyles.ResizeRedraw |
                          ControlStyles.Selectable, true);
            this.Cursor = Cursors.Hand;
            this.TabStop = true;
        }

        protected override void OnMouseEnter(EventArgs e) { hovered = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hovered = false; pressed = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { if (e.Button == MouseButtons.Left) { pressed = true; Invalidate(); } base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { if (pressed) { pressed = false; Invalidate(); } base.OnMouseUp(e); }
        protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter)
            {
                OnClick(EventArgs.Empty);
                e.Handled = true;
            }
            base.OnKeyDown(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            if (this.Width <= 2 || this.Height <= 2) return;
            Win11Theme t = Theme ?? Win11Theme.Create(false);
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush parentBr = new SolidBrush(this.Parent != null ? this.Parent.BackColor : t.FooterBg))
            {
                g.FillRectangle(parentBr, this.ClientRectangle);
            }

            float radius = 5f * DpiScale;
            RectangleF rf = new RectangleF(0.5f, 0.5f, this.Width - 1.5f, this.Height - 1.5f);

            Color fill, border, fg;
            if (!this.Enabled)
            {
                fill = t.SecondaryBtnBg;
                border = t.SecondaryBtnBorder;
                fg = t.TextSecondary;
            }
            else if (IsPrimary)
            {
                fill = pressed ? t.AccentPressed : (hovered ? t.AccentHover : t.Accent);
                border = fill;
                fg = t.AccentText;
            }
            else if (IsCoffee)
            {
                fill = pressed ? Color.FromArgb(230, 194, 0) : (hovered ? Color.FromArgb(255, 229, 56) : Color.FromArgb(255, 221, 0));
                border = Color.FromArgb(218, 184, 0);
                fg = Color.FromArgb(24, 24, 24);
            }
            else
            {
                fill = pressed ? t.SecondaryBtnPressed : (hovered ? t.SecondaryBtnHover : t.SecondaryBtnBg);
                border = t.SecondaryBtnBorder;
                fg = t.TextPrimary;
            }

            using (GraphicsPath gp = FluentDraw.RoundedRect(rf, radius))
            using (SolidBrush br = new SolidBrush(fill))
            using (Pen pen = new Pen(border, Math.Max(1f, DpiScale)))
            {
                g.FillPath(br, gp);
                g.DrawPath(pen, gp);
            }

            if (this.Focused && rf.Width > 6f && rf.Height > 6f)
            {
                RectangleF fr = new RectangleF(rf.X + 2f, rf.Y + 2f, rf.Width - 4f, rf.Height - 4f);
                using (GraphicsPath fgp = FluentDraw.RoundedRect(fr, Math.Max(2f, radius - 1f)))
                using (Pen fpen = new Pen(IsPrimary ? t.AccentText : t.Accent, Math.Max(1f, DpiScale)))
                {
                    fpen.DashStyle = DashStyle.Dot;
                    g.DrawPath(fpen, fgp);
                }
            }

            Font drawFont = TextFont ?? this.Font;
            TextFormatFlags flags = TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix;
            TextRenderer.DrawText(g, this.Text ?? "", drawFont, this.ClientRectangle, fg, flags);
        }
    }

    // =========================================================================
    // Windows 11 Fluent Radio Option Row (Smooth Radio Ring + Wrapping Text)
    // =========================================================================
    internal class FluentRadioRow : Control
    {
        public string Value;
        public string OptionTitle;
        public string OptionDesc;
        public Win11Theme Theme;
        public Font TitleFont;
        public Font DescFont;
        public float DpiScale = 1.0f;

        private bool isChecked;
        private bool hovered;

        public event EventHandler Selected;

        public bool Checked
        {
            get { return isChecked; }
            set
            {
                if (isChecked != value)
                {
                    isChecked = value;
                    Invalidate();
                }
            }
        }

        public FluentRadioRow(string val, string title, string desc)
        {
            Value = val;
            OptionTitle = title;
            OptionDesc = desc;
            this.SetStyle(ControlStyles.AllPaintingInWmPaint |
                          ControlStyles.UserPaint |
                          ControlStyles.OptimizedDoubleBuffer |
                          ControlStyles.ResizeRedraw |
                          ControlStyles.Selectable, true);
            this.Cursor = Cursors.Hand;
            this.TabStop = true;
        }

        private int S(int dip) { return Math.Max(1, (int)Math.Round(dip * DpiScale)); }

        public int ComputeHeight(int width)
        {
            int padX = S(10);
            int padY = S(7);
            int ringSize = S(18);
            int gap = S(10);
            int textW = Math.Max(S(120), width - padX * 2 - ringSize - gap);

            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Size sTitle = TextRenderer.MeasureText(OptionTitle ?? "", TitleFont ?? this.Font, new Size(textW, 2000), tf);
            int total = padY * 2 + sTitle.Height;
            if (!string.IsNullOrEmpty(OptionDesc))
            {
                Size sDesc = TextRenderer.MeasureText(OptionDesc, DescFont ?? this.Font, new Size(textW, 2000), tf);
                total += S(2) + sDesc.Height;
            }
            return Math.Max(S(36), total);
        }

        protected override void OnMouseEnter(EventArgs e) { hovered = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hovered = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseUp(MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left && this.ClientRectangle.Contains(e.Location))
            {
                if (Selected != null) Selected(this, EventArgs.Empty);
            }
            base.OnMouseUp(e);
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter)
            {
                if (Selected != null) Selected(this, EventArgs.Empty);
                e.Handled = true;
            }
            base.OnKeyDown(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Win11Theme t = Theme ?? Win11Theme.Create(false);
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush bg = new SolidBrush(t.CardBg))
            {
                g.FillRectangle(bg, this.ClientRectangle);
            }

            if (hovered || isChecked)
            {
                Color rowBg = hovered ? t.RowHoverBg : t.RowSelectedBg;
                RectangleF rf = new RectangleF(0.5f, 0.5f, this.Width - 1.5f, this.Height - 1.5f);
                using (GraphicsPath gp = FluentDraw.RoundedRect(rf, 5f * DpiScale))
                using (SolidBrush br = new SolidBrush(rowBg))
                {
                    g.FillPath(br, gp);
                }
            }

            int padX = S(10);
            int padY = S(7);
            int ringSize = S(18);
            int gap = S(10);

            // Draw native Windows 11 circular radio ring vertically centered with first line
            float rx = padX;
            float ry = padY + Math.Max(0, (S(19) - ringSize) / 2);
            if (string.IsNullOrEmpty(OptionDesc))
            {
                ry = (this.Height - ringSize) / 2f;
            }

            if (isChecked)
            {
                using (SolidBrush acc = new SolidBrush(t.Accent))
                {
                    g.FillEllipse(acc, rx, ry, ringSize, ringSize);
                }
                float inner = ringSize * 0.44f;
                float ix = rx + (ringSize - inner) / 2f;
                float iy = ry + (ringSize - inner) / 2f;
                using (SolidBrush dot = new SolidBrush(t.AccentText))
                {
                    g.FillEllipse(dot, ix, iy, inner, inner);
                }
            }
            else
            {
                using (Pen pen = new Pen(hovered ? t.TextPrimary : t.RadioStroke, Math.Max(1.3f, 1.4f * DpiScale)))
                {
                    g.DrawEllipse(pen, rx + 0.5f, ry + 0.5f, ringSize - 1f, ringSize - 1f);
                }
            }

            int textX = padX + ringSize + gap;
            int textW = Math.Max(S(100), this.Width - textX - padX);
            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;

            Font tfTitle = TitleFont ?? this.Font;
            Size sTitle = TextRenderer.MeasureText(OptionTitle ?? "", tfTitle, new Size(textW, 2000), tf);
            int titleY = string.IsNullOrEmpty(OptionDesc) ? Math.Max(padY, (this.Height - sTitle.Height) / 2) : padY;
            Rectangle titleRect = new Rectangle(textX, titleY, textW, sTitle.Height + S(2));
            TextRenderer.DrawText(g, OptionTitle ?? "", tfTitle, titleRect, t.TextPrimary, tf);

            if (!string.IsNullOrEmpty(OptionDesc))
            {
                Font tfDesc = DescFont ?? this.Font;
                int descY = titleY + sTitle.Height + S(2);
                Rectangle descRect = new Rectangle(textX, descY, textW, Math.Max(1, this.Height - descY - padY + S(2)));
                TextRenderer.DrawText(g, OptionDesc, tfDesc, descRect, t.TextSecondary, tf);
            }
        }
    }

    // =========================================================================
    // Windows 11 Fluent Radio SettingsCard (Header + Multiple Radio Rows)
    // =========================================================================
    internal class FluentRadioCard : Panel
    {
        public string CardTitle;
        public string CardSubtitle;
        public Win11Theme Theme;
        public Font HeaderFont;
        public Font SubFont;
        public Font OptionTitleFont;
        public Font OptionDescFont;
        public float DpiScale = 1.0f;

        private List<FluentRadioRow> rows = new List<FluentRadioRow>();
        public event EventHandler SelectionChanged;

        public FluentRadioCard(string title, string subtitle)
        {
            CardTitle = title;
            CardSubtitle = subtitle;
            this.SetStyle(ControlStyles.AllPaintingInWmPaint |
                          ControlStyles.UserPaint |
                          ControlStyles.OptimizedDoubleBuffer |
                          ControlStyles.ResizeRedraw, true);
            this.UpdateStyles();
        }

        private int S(int dip) { return Math.Max(1, (int)Math.Round(dip * DpiScale)); }

        public void AddOption(string value, string title, string desc)
        {
            FluentRadioRow row = new FluentRadioRow(value, title, desc);
            row.Selected += new EventHandler(delegate(object s, EventArgs e) {
                SetSelectedValue(row.Value);
                if (SelectionChanged != null) SelectionChanged(this, EventArgs.Empty);
            });
            rows.Add(row);
            this.Controls.Add(row);
        }

        public string SelectedValue
        {
            get
            {
                for (int i = 0; i < rows.Count; i++)
                {
                    if (rows[i].Checked) return rows[i].Value;
                }
                return rows.Count > 0 ? rows[0].Value : "";
            }
        }

        public void SetSelectedValue(string value)
        {
            bool matched = false;
            for (int i = 0; i < rows.Count; i++)
            {
                bool c = string.Equals(rows[i].Value, value, StringComparison.OrdinalIgnoreCase);
                rows[i].Checked = c;
                if (c) matched = true;
            }
            if (!matched && rows.Count > 0)
            {
                rows[0].Checked = true;
            }
        }

        public void ApplyThemeAndLayout(Win11Theme theme, float dpiScale, int width,
                                        Font headerFont, Font subFont, Font optTitleFont, Font optDescFont)
        {
            Theme = theme;
            DpiScale = dpiScale;
            HeaderFont = headerFont;
            SubFont = subFont;
            OptionTitleFont = optTitleFont;
            OptionDescFont = optDescFont;
            this.BackColor = theme.WindowBg;

            int padX = S(16);
            int padTop = S(13);
            int padBottom = S(12);
            int innerW = Math.Max(S(160), width - padX * 2);

            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Size sHdr = TextRenderer.MeasureText(CardTitle ?? "", headerFont, new Size(innerW, 2000), tf);
            int y = padTop + sHdr.Height;
            if (!string.IsNullOrEmpty(CardSubtitle))
            {
                Size sSub = TextRenderer.MeasureText(CardSubtitle, subFont, new Size(innerW, 2000), tf);
                y += S(2) + sSub.Height;
            }
            y += S(8);

            for (int i = 0; i < rows.Count; i++)
            {
                FluentRadioRow r = rows[i];
                r.Theme = theme;
                r.DpiScale = dpiScale;
                r.TitleFont = optTitleFont;
                r.DescFont = optDescFont;
                int rh = r.ComputeHeight(innerW);
                r.Bounds = new Rectangle(padX, y, innerW, rh);
                r.Invalidate();
                y += rh + S(3);
            }

            this.Size = new Size(width, y - S(3) + padBottom);
            this.Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Win11Theme t = Theme ?? Win11Theme.Create(false);
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush canvas = new SolidBrush(t.WindowBg))
            {
                g.FillRectangle(canvas, this.ClientRectangle);
            }

            RectangleF rf = new RectangleF(0.5f, 0.5f, this.Width - 1.5f, this.Height - 1.5f);
            float radius = 8f * DpiScale;
            using (GraphicsPath gp = FluentDraw.RoundedRect(rf, radius))
            using (SolidBrush bg = new SolidBrush(t.CardBg))
            using (Pen pen = new Pen(t.CardBorder, Math.Max(1f, DpiScale)))
            {
                g.FillPath(bg, gp);
                g.DrawPath(pen, gp);
            }

            int padX = S(16);
            int padTop = S(13);
            int innerW = Math.Max(S(160), this.Width - padX * 2);
            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;

            Font hf = HeaderFont ?? this.Font;
            Size sHdr = TextRenderer.MeasureText(CardTitle ?? "", hf, new Size(innerW, 2000), tf);
            TextRenderer.DrawText(g, CardTitle ?? "", hf, new Rectangle(padX, padTop, innerW, sHdr.Height + S(2)), t.TextPrimary, tf);

            if (!string.IsNullOrEmpty(CardSubtitle))
            {
                Font sf = SubFont ?? this.Font;
                int subY = padTop + sHdr.Height + S(2);
                Size sSub = TextRenderer.MeasureText(CardSubtitle, sf, new Size(innerW, 2000), tf);
                TextRenderer.DrawText(g, CardSubtitle, sf, new Rectangle(padX, subY, innerW, sSub.Height + S(2)), t.TextSecondary, tf);
            }
        }
    }

    // =========================================================================
    // Windows 11 Fluent Toggle SettingsCard (Title + Desc + Authentic Pill Toggle)
    // =========================================================================
    internal class FluentToggleCard : Control
    {
        public string CardTitle;
        public string OnDescription;
        public string OffDescription;
        public Win11Theme Theme;
        public Font HeaderFont;
        public Font SubFont;
        public Font StateFont;
        public float DpiScale = 1.0f;

        private bool isOn;
        private bool hovered;

        public event EventHandler Toggled;

        public bool IsOn
        {
            get { return isOn; }
            set
            {
                if (isOn != value)
                {
                    isOn = value;
                    Invalidate();
                }
            }
        }

        public FluentToggleCard(string title, string onDesc, string offDesc)
        {
            CardTitle = title;
            OnDescription = onDesc;
            OffDescription = offDesc;
            this.SetStyle(ControlStyles.AllPaintingInWmPaint |
                          ControlStyles.UserPaint |
                          ControlStyles.OptimizedDoubleBuffer |
                          ControlStyles.ResizeRedraw |
                          ControlStyles.Selectable, true);
            this.Cursor = Cursors.Hand;
            this.TabStop = true;
        }

        private int S(int dip) { return Math.Max(1, (int)Math.Round(dip * DpiScale)); }

        public void ApplyThemeAndLayout(Win11Theme theme, float dpiScale, int width,
                                        Font headerFont, Font subFont, Font stateFont)
        {
            Theme = theme;
            DpiScale = dpiScale;
            HeaderFont = headerFont;
            SubFont = subFont;
            StateFont = stateFont;

            int padX = S(16);
            int padY = S(13);
            int rightReserve = S(96);
            int textW = Math.Max(S(140), width - padX * 2 - rightReserve);

            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Size sHdr = TextRenderer.MeasureText(CardTitle ?? "", headerFont, new Size(textW, 2000), tf);
            Size sOn = TextRenderer.MeasureText(OnDescription ?? "", subFont, new Size(textW, 2000), tf);
            Size sOff = TextRenderer.MeasureText(OffDescription ?? "", subFont, new Size(textW, 2000), tf);
            int descH = Math.Max(sOn.Height, sOff.Height);

            int h = Math.Max(S(64), padY * 2 + sHdr.Height + S(3) + descH);
            this.Size = new Size(width, h);
            this.Invalidate();
        }

        protected override void OnMouseEnter(EventArgs e) { hovered = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hovered = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseUp(MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left && this.ClientRectangle.Contains(e.Location))
            {
                isOn = !isOn;
                Invalidate();
                if (Toggled != null) Toggled(this, EventArgs.Empty);
            }
            base.OnMouseUp(e);
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter)
            {
                isOn = !isOn;
                Invalidate();
                if (Toggled != null) Toggled(this, EventArgs.Empty);
                e.Handled = true;
            }
            base.OnKeyDown(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Win11Theme t = Theme ?? Win11Theme.Create(false);
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush canvas = new SolidBrush(t.WindowBg))
            {
                g.FillRectangle(canvas, this.ClientRectangle);
            }

            RectangleF rf = new RectangleF(0.5f, 0.5f, this.Width - 1.5f, this.Height - 1.5f);
            float radius = 8f * DpiScale;
            using (GraphicsPath gp = FluentDraw.RoundedRect(rf, radius))
            using (SolidBrush bg = new SolidBrush(hovered ? t.CardHoverBg : t.CardBg))
            using (Pen pen = new Pen(t.CardBorder, Math.Max(1f, DpiScale)))
            {
                g.FillPath(bg, gp);
                g.DrawPath(pen, gp);
            }

            int padX = S(16);
            int padY = S(13);
            int pillW = S(42);
            int pillH = S(22);
            int stateW = S(36);
            int rightReserve = pillW + stateW + S(18);
            int textW = Math.Max(S(120), this.Width - padX * 2 - rightReserve);

            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Font hf = HeaderFont ?? this.Font;
            Font sf = SubFont ?? this.Font;
            Font stf = StateFont ?? this.Font;

            string activeDesc = isOn ? OnDescription : OffDescription;
            Size sHdr = TextRenderer.MeasureText(CardTitle ?? "", hf, new Size(textW, 2000), tf);
            Size sDesc = TextRenderer.MeasureText(activeDesc ?? "", sf, new Size(textW, 2000), tf);
            int blockH = sHdr.Height + S(3) + sDesc.Height;
            int topY = Math.Max(padY, (this.Height - blockH) / 2);

            TextRenderer.DrawText(g, CardTitle ?? "", hf, new Rectangle(padX, topY, textW, sHdr.Height + S(2)), t.TextPrimary, tf);
            TextRenderer.DrawText(g, activeDesc ?? "", sf, new Rectangle(padX, topY + sHdr.Height + S(3), textW, sDesc.Height + S(2)), t.TextSecondary, tf);

            // Authentic Windows 11 Toggle Switch on right side
            int pillX = this.Width - padX - pillW;
            int pillY = (this.Height - pillH) / 2;

            string stateText = isOn ? "開啟" : "關閉";
            Rectangle stateRect = new Rectangle(pillX - stateW - S(8), (this.Height - S(22)) / 2, stateW, S(22));
            TextRenderer.DrawText(g, stateText, stf, stateRect, isOn ? t.TextPrimary : t.TextSecondary,
                                  TextFormatFlags.Right | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix);

            RectangleF pillRect = new RectangleF(pillX, pillY, pillW, pillH);
            float pillRad = pillH / 2f;
            using (GraphicsPath pgp = FluentDraw.RoundedRect(pillRect, pillRad))
            {
                if (isOn)
                {
                    Color track = hovered ? t.AccentHover : t.Accent;
                    using (SolidBrush br = new SolidBrush(track))
                    {
                        g.FillPath(br, pgp);
                    }
                    float knob = pillH - 6f * DpiScale;
                    if (knob < 8f) knob = 8f;
                    float kx = pillRect.Right - knob - 3f * DpiScale;
                    float ky = pillRect.Y + (pillH - knob) / 2f;
                    using (SolidBrush kbr = new SolidBrush(t.AccentText))
                    {
                        g.FillEllipse(kbr, kx, ky, knob, knob);
                    }
                }
                else
                {
                    using (SolidBrush br = new SolidBrush(t.ToggleOffBg))
                    using (Pen pen = new Pen(hovered ? t.TextPrimary : t.ToggleOffBorder, Math.Max(1.2f, 1.3f * DpiScale)))
                    {
                        g.FillPath(br, pgp);
                        g.DrawPath(pen, pgp);
                    }
                    float knob = pillH - 8f * DpiScale;
                    if (knob < 8f) knob = 8f;
                    float kx = pillRect.X + 4f * DpiScale;
                    float ky = pillRect.Y + (pillH - knob) / 2f;
                    using (SolidBrush kbr = new SolidBrush(hovered ? t.TextPrimary : t.ToggleOffKnob))
                    {
                        g.FillEllipse(kbr, kx, ky, knob, knob);
                    }
                }
            }
        }
    }

    // =========================================================================
    // Windows 11 Fluent Multi-Toggle Card (for enabling/disabling 混 / 中 / 英)
    // =========================================================================
    internal class FluentToggleRow : Control
    {
        public string Key { get; private set; }
        public string Title { get; private set; }
        public string Description { get; private set; }
        public Win11Theme Theme { get; set; }
        public float DpiScale { get; set; }
        public Font TitleFont { get; set; }
        public Font DescFont { get; set; }

        private bool isOn = true;
        private bool hovered;

        public Func<FluentToggleRow, bool> CanTurnOff { get; set; }
        public event EventHandler Toggled;
        public event EventHandler BlockedTurnOff;

        public bool IsOn
        {
            get { return isOn; }
            set { if (isOn != value) { isOn = value; Invalidate(); } }
        }

        public FluentToggleRow(string key, string title, string desc, bool defaultOn)
        {
            Key = key;
            Title = title;
            Description = desc;
            isOn = defaultOn;
            DpiScale = 1.0f;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint |
                     ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            Cursor = Cursors.Hand;
            TabStop = true;
        }

        private int S(float px) { return Math.Max(1, (int)Math.Round(px * DpiScale)); }

        private void TryToggle()
        {
            if (isOn && CanTurnOff != null && !CanTurnOff(this))
            {
                if (BlockedTurnOff != null) BlockedTurnOff(this, EventArgs.Empty);
                return;
            }
            isOn = !isOn;
            Invalidate();
            if (Toggled != null) Toggled(this, EventArgs.Empty);
        }

        public int ComputeHeight(int width)
        {
            int padX = S(10);
            int padY = S(7);
            int pillW = S(42);
            int stateW = S(34);
            int rightReserve = pillW + stateW + S(16);
            int textW = Math.Max(S(110), width - padX * 2 - rightReserve);
            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Size s1 = TextRenderer.MeasureText(Title ?? "", TitleFont ?? this.Font, new Size(textW, 2000), tf);
            int h = padY * 2 + s1.Height;
            if (!string.IsNullOrEmpty(Description))
            {
                Size s2 = TextRenderer.MeasureText(Description, DescFont ?? this.Font, new Size(textW, 2000), tf);
                h += S(2) + s2.Height;
            }
            return Math.Max(h, S(42));
        }

        protected override void OnMouseEnter(EventArgs e) { hovered = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hovered = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseUp(MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left && ClientRectangle.Contains(e.Location))
            {
                TryToggle();
            }
            base.OnMouseUp(e);
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter)
            {
                TryToggle();
                e.Handled = true;
            }
            base.OnKeyDown(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Win11Theme t = Theme ?? Win11Theme.Create(false);
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush bg = new SolidBrush(t.CardBg))
            {
                g.FillRectangle(bg, this.ClientRectangle);
            }

            if (hovered)
            {
                RectangleF rf = new RectangleF(0.5f, 0.5f, this.Width - 1.5f, this.Height - 1.5f);
                using (GraphicsPath gp = FluentDraw.RoundedRect(rf, 5f * DpiScale))
                using (SolidBrush hbr = new SolidBrush(t.CardHoverBg))
                {
                    g.FillPath(hbr, gp);
                }
            }

            int padX = S(10);
            int padY = S(7);
            int pillW = S(42);
            int pillH = S(22);
            int stateW = S(34);
            int rightReserve = pillW + stateW + S(16);
            int textW = Math.Max(S(110), this.Width - padX * 2 - rightReserve);

            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Font f1 = TitleFont ?? this.Font;
            Font f2 = DescFont ?? this.Font;
            Size s1 = TextRenderer.MeasureText(Title ?? "", f1, new Size(textW, 2000), tf);
            int blockH = s1.Height;
            Size s2 = Size.Empty;
            if (!string.IsNullOrEmpty(Description))
            {
                s2 = TextRenderer.MeasureText(Description, f2, new Size(textW, 2000), tf);
                blockH += S(2) + s2.Height;
            }
            int topY = Math.Max(padY, (this.Height - blockH) / 2);

            TextRenderer.DrawText(g, Title ?? "", f1, new Rectangle(padX, topY, textW, s1.Height + S(2)),
                                  isOn ? t.TextPrimary : t.TextSecondary, tf);
            if (!string.IsNullOrEmpty(Description))
            {
                TextRenderer.DrawText(g, Description, f2, new Rectangle(padX, topY + s1.Height + S(2), textW, s2.Height + S(2)),
                                      t.TextSecondary, tf);
            }

            int pillX = this.Width - padX - pillW;
            int pillY = (this.Height - pillH) / 2;
            string stateText = isOn ? "開啟" : "關閉";
            Rectangle stateRect = new Rectangle(pillX - stateW - S(8), (this.Height - S(22)) / 2, stateW, S(22));
            TextRenderer.DrawText(g, stateText, f1, stateRect, isOn ? t.TextPrimary : t.TextSecondary,
                                  TextFormatFlags.Right | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix);

            RectangleF pillRect = new RectangleF(pillX, pillY, pillW, pillH);
            float pillRad = pillH / 2f;
            using (GraphicsPath pgp = FluentDraw.RoundedRect(pillRect, pillRad))
            {
                if (isOn)
                {
                    Color track = hovered ? t.AccentHover : t.Accent;
                    using (SolidBrush br = new SolidBrush(track))
                    {
                        g.FillPath(br, pgp);
                    }
                    float knob = pillH - 6f * DpiScale;
                    if (knob < 8f) knob = 8f;
                    float kx = pillRect.Right - knob - 3f * DpiScale;
                    float ky = pillRect.Y + (pillH - knob) / 2f;
                    using (SolidBrush kbr = new SolidBrush(t.AccentText))
                    {
                        g.FillEllipse(kbr, kx, ky, knob, knob);
                    }
                }
                else
                {
                    using (SolidBrush br = new SolidBrush(t.ToggleOffBg))
                    using (Pen pen = new Pen(hovered ? t.TextPrimary : t.ToggleOffBorder, Math.Max(1.2f, 1.3f * DpiScale)))
                    {
                        g.FillPath(br, pgp);
                        g.DrawPath(pen, pgp);
                    }
                    float knob = pillH - 8f * DpiScale;
                    if (knob < 8f) knob = 8f;
                    float kx = pillRect.X + 4f * DpiScale;
                    float ky = pillRect.Y + (pillH - knob) / 2f;
                    using (SolidBrush kbr = new SolidBrush(hovered ? t.TextPrimary : t.ToggleOffKnob))
                    {
                        g.FillEllipse(kbr, kx, ky, knob, knob);
                    }
                }
            }
        }
    }

    internal class FluentMultiToggleCard : Panel
    {
        public string CardTitle { get; set; }
        public string CardSubtitle { get; set; }
        public Win11Theme Theme { get; set; }
        public float DpiScale { get; set; }
        public Font HeaderFont { get; set; }
        public Font SubFont { get; set; }
        public bool RequireAtLeastOneOn { get; set; }

        private readonly List<FluentToggleRow> rows = new List<FluentToggleRow>();
        public event EventHandler AnyToggled;
        public event EventHandler LastItemBlocked;

        public FluentMultiToggleCard(string title, string subtitle, bool requireAtLeastOne)
        {
            CardTitle = title;
            CardSubtitle = subtitle;
            RequireAtLeastOneOn = requireAtLeastOne;
            DpiScale = 1.0f;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint |
                     ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        }

        private int S(float px) { return Math.Max(1, (int)Math.Round(px * DpiScale)); }

        public void AddToggle(string key, string title, string desc, bool defaultOn)
        {
            FluentToggleRow row = new FluentToggleRow(key, title, desc, defaultOn);
            row.CanTurnOff = delegate(FluentToggleRow target) {
                if (!RequireAtLeastOneOn) return true;
                int onCount = 0;
                for (int i = 0; i < rows.Count; i++)
                {
                    if (rows[i].IsOn) onCount++;
                }
                return onCount > 1;
            };
            row.Toggled += new EventHandler(delegate(object s, EventArgs e) {
                if (AnyToggled != null) AnyToggled(this, EventArgs.Empty);
            });
            row.BlockedTurnOff += new EventHandler(delegate(object s, EventArgs e) {
                if (LastItemBlocked != null) LastItemBlocked(this, EventArgs.Empty);
            });
            rows.Add(row);
            this.Controls.Add(row);
        }

        public bool GetState(string key)
        {
            for (int i = 0; i < rows.Count; i++)
            {
                if (string.Equals(rows[i].Key, key, StringComparison.OrdinalIgnoreCase))
                    return rows[i].IsOn;
            }
            return true;
        }

        public void SetState(string key, bool on)
        {
            for (int i = 0; i < rows.Count; i++)
            {
                if (string.Equals(rows[i].Key, key, StringComparison.OrdinalIgnoreCase))
                {
                    rows[i].IsOn = on;
                    break;
                }
            }
        }

        public void ApplyThemeAndLayout(Win11Theme theme, float dpiScale, int width,
                                        Font headerFont, Font subFont, Font optTitleFont, Font optDescFont)
        {
            Theme = theme;
            DpiScale = dpiScale;
            HeaderFont = headerFont;
            SubFont = subFont;
            this.BackColor = theme.WindowBg;

            int padX = S(16);
            int padTop = S(13);
            int padBottom = S(12);
            int innerW = Math.Max(S(160), width - padX * 2);

            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
            Size sHdr = TextRenderer.MeasureText(CardTitle ?? "", headerFont, new Size(innerW, 2000), tf);
            int y = padTop + sHdr.Height;
            if (!string.IsNullOrEmpty(CardSubtitle))
            {
                Size sSub = TextRenderer.MeasureText(CardSubtitle, subFont, new Size(innerW, 2000), tf);
                y += S(2) + sSub.Height;
            }
            y += S(8);

            for (int i = 0; i < rows.Count; i++)
            {
                FluentToggleRow r = rows[i];
                r.Theme = theme;
                r.DpiScale = dpiScale;
                r.TitleFont = optTitleFont;
                r.DescFont = optDescFont;
                int rh = r.ComputeHeight(innerW);
                r.Bounds = new Rectangle(padX, y, innerW, rh);
                r.Invalidate();
                y += rh + S(3);
            }

            this.Size = new Size(width, y - S(3) + padBottom);
            this.Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Win11Theme t = Theme ?? Win11Theme.Create(false);
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush canvas = new SolidBrush(t.WindowBg))
            {
                g.FillRectangle(canvas, this.ClientRectangle);
            }

            RectangleF rf = new RectangleF(0.5f, 0.5f, this.Width - 1.5f, this.Height - 1.5f);
            float radius = 8f * DpiScale;
            using (GraphicsPath gp = FluentDraw.RoundedRect(rf, radius))
            using (SolidBrush bg = new SolidBrush(t.CardBg))
            using (Pen pen = new Pen(t.CardBorder, Math.Max(1f, DpiScale)))
            {
                g.FillPath(bg, gp);
                g.DrawPath(pen, gp);
            }

            int padX = S(16);
            int padTop = S(13);
            int innerW = Math.Max(S(160), this.Width - padX * 2);
            TextFormatFlags tf = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;

            Font hf = HeaderFont ?? this.Font;
            Size sHdr = TextRenderer.MeasureText(CardTitle ?? "", hf, new Size(innerW, 2000), tf);
            TextRenderer.DrawText(g, CardTitle ?? "", hf, new Rectangle(padX, padTop, innerW, sHdr.Height + S(2)), t.TextPrimary, tf);

            if (!string.IsNullOrEmpty(CardSubtitle))
            {
                Font sf = SubFont ?? this.Font;
                int subY = padTop + sHdr.Height + S(2);
                Size sSub = TextRenderer.MeasureText(CardSubtitle, sf, new Size(innerW, 2000), tf);
                TextRenderer.DrawText(g, CardSubtitle, sf, new Rectangle(padX, subY, innerW, sSub.Height + S(2)), t.TextSecondary, tf);
            }
        }
    }

    // =========================================================================
    // Windows 11 Dark/Light Renderer for System Tray ContextMenuStrip
    // =========================================================================
    internal class FluentMenuColorTable : ProfessionalColorTable
    {
        private readonly bool dark;
        public FluentMenuColorTable(bool isDark) { dark = isDark; }
        public override Color ToolStripDropDownBackground { get { return dark ? Color.FromArgb(44, 44, 44) : Color.FromArgb(249, 249, 249); } }
        public override Color MenuBorder { get { return dark ? Color.FromArgb(68, 68, 68) : Color.FromArgb(215, 215, 215); } }
        public override Color MenuItemSelected { get { return dark ? Color.FromArgb(62, 62, 62) : Color.FromArgb(236, 236, 236); } }
        public override Color MenuItemBorder { get { return dark ? Color.FromArgb(62, 62, 62) : Color.FromArgb(236, 236, 236); } }
        public override Color ImageMarginGradientBegin { get { return ToolStripDropDownBackground; } }
        public override Color ImageMarginGradientMiddle { get { return ToolStripDropDownBackground; } }
        public override Color ImageMarginGradientEnd { get { return ToolStripDropDownBackground; } }
        public override Color SeparatorDark { get { return dark ? Color.FromArgb(66, 66, 66) : Color.FromArgb(224, 224, 224); } }
        public override Color SeparatorLight { get { return ToolStripDropDownBackground; } }
    }

    // =========================================================================
    // Main Settings Window — Windows 11 Fluent UI + Full Per-Monitor V2 DPI
    // =========================================================================
    public class SettingsForm : Form
    {
        public const string REG_PATH = @"Software\KongStroke_Standalone";
        public const string VERSION_STR = "1.1.3";
        public const string GITHUB_REPO = "will99091/KongStroke_Input";
        public const string GITHUB_LATEST_API = "https://api.github.com/repos/will99091/KongStroke_Input/releases/latest";
        public const string GITHUB_RELEASES_URL = "https://github.com/will99091/KongStroke_Input/releases";
        public const string BUY_ME_A_COFFEE_URL = "https://buymeacoffee.com/will99091";
        public const string LATEST_DRIVE_ID = "1F7jf4dTJz4dxEYF2WysHVl3Dq0UKx7E4";
        public static readonly uint WM_MODE_CHANGED = NativeWin11.RegisterWindowMessageW("KongStrokeStandalone_ModeChanged");

        private Win11Theme theme;
        private uint currentDpi = 96;
        private uint fontBuiltForDpi = 0;
        private float dpiScale = 1.0f;
        private bool isApplyingLayout;
        private bool firstShowDone;
        private volatile bool checkingUpdate;

        // Pixel-unit DPI-exact fonts
        private Font fPageTitle;
        private Font fPageSub;
        private Font fBadge;
        private Font fCardTitle;
        private Font fCardSub;
        private Font fOptTitle;
        private Font fOptDesc;
        private Font fBtn;
        private Font fBtnBold;
        private Font fStatus;

        // Top Header + Mode Pill + Buy Me a Coffee
        private FluentPanel headerPanel;
        private FluentButton btnCoffee;
        private FluentButton btnModePill;

        // Scrollable Card Container
        private FluentPanel scrollPanel;
        private FluentMultiToggleCard cardModes;
        private FluentRadioCard cardPunct;
        private FluentRadioCard cardSel;
        private FluentRadioCard cardLayout;
        private FluentToggleCard cardRad;
        private FluentToggleCard cardMem;
        private FluentToggleCard cardAssocMem;
        private FluentToggleCard cardEngTypo;
        private FluentRadioCard cardEsc;

        // Pinned Footer
        private FluentPanel footerPanel;
        private Label lblStatus;
        private FluentButton btnMemFolder;
        private FluentButton btnUpdate;
        private FluentButton btnReset;
        private FluentButton btnClose;
        private FluentButton btnSave;

        private string appDir;
        private string memDir;
        private string iniPath;
        private bool hideOnClose;
        private int currentMode; // 0=混, 1=中, 2=英
        private bool statusIsSuccess;

        public SettingsForm(bool runInTray)
        {
            hideOnClose = runInTray;
            appDir = ResolveAppDir();
            memDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "KongStroke_UserData");
            iniPath = Path.Combine(memDir, "kongstroke_settings.ini");

            this.AutoScaleMode = AutoScaleMode.None;
            this.DoubleBuffered = true;
            this.KeyPreview = true;
            this.FormBorderStyle = FormBorderStyle.Sizable;
            this.MaximizeBox = true;
            this.MinimizeBox = true;
            this.StartPosition = FormStartPosition.Manual;
            this.Text = "港筆設定 (KongStroke_Standalone v" + VERSION_STR + ")";

            try
            {
                string icoPath = Path.Combine(appDir, "kongstroke.ico");
                if (File.Exists(icoPath))
                {
                    this.Icon = new Icon(icoPath);
                }
            }
            catch { }

            currentDpi = NativeWin11.QueryWindowDpi(IntPtr.Zero);
            dpiScale = currentDpi / 96.0f;
            theme = Win11Theme.Create(Win11Theme.IsAppsDarkMode());
            currentMode = ReadInputMode();

            BuildControls();
            LoadCurrentSettings();
            ApplyThemeAndScale(true);
        }

        private int S(int dip) { return Math.Max(1, (int)Math.Round(dip * dpiScale)); }

        private Font MakePxFont(float pt, FontStyle style)
        {
            float px = Math.Max(10f, (float)Math.Round(pt * currentDpi / 72.0, 1));
            return new Font("Microsoft JhengHei UI", px, style, GraphicsUnit.Pixel);
        }

        private Font[] EnsureFontsForCurrentDpi()
        {
            if (fPageTitle != null && fontBuiltForDpi == currentDpi)
            {
                return null;
            }
            Font[] oldFonts = new Font[]
            {
                fPageTitle, fPageSub, fBadge, fCardTitle, fCardSub,
                fOptTitle, fOptDesc, fBtn, fBtnBold, fStatus
            };
            fPageTitle = MakePxFont(16.5f, FontStyle.Bold);
            fPageSub   = MakePxFont(9.2f,  FontStyle.Regular);
            fBadge     = MakePxFont(8.8f,  FontStyle.Bold);
            fCardTitle = MakePxFont(10.5f, FontStyle.Bold);
            fCardSub   = MakePxFont(8.8f,  FontStyle.Regular);
            fOptTitle  = MakePxFont(9.6f,  FontStyle.Regular);
            fOptDesc   = MakePxFont(8.4f,  FontStyle.Regular);
            fBtn       = MakePxFont(9.4f,  FontStyle.Regular);
            fBtnBold   = MakePxFont(9.4f,  FontStyle.Bold);
            fStatus    = MakePxFont(8.8f,  FontStyle.Regular);
            fontBuiltForDpi = currentDpi;
            return oldFonts;
        }

        private static void DisposeFontArray(Font[] fonts)
        {
            if (fonts == null) return;
            for (int i = 0; i < fonts.Length; i++)
            {
                if (fonts[i] != null)
                {
                    try { fonts[i].Dispose(); } catch { }
                }
            }
        }

        private void DisposeFonts()
        {
            DisposeFontArray(new Font[]
            {
                fPageTitle, fPageSub, fBadge, fCardTitle, fCardSub,
                fOptTitle, fOptDesc, fBtn, fBtnBold, fStatus
            });
            fPageTitle = fPageSub = fBadge = fCardTitle = fCardSub = null;
            fOptTitle = fOptDesc = fBtn = fBtnBold = fStatus = null;
            fontBuiltForDpi = 0;
        }

        public static string ResolveAppDir()
        {
            try
            {
                string exe = Process.GetCurrentProcess().MainModule.FileName;
                string d = Path.GetDirectoryName(exe);
                if (!string.IsNullOrEmpty(d)) return d;
            }
            catch { }
            return AppDomain.CurrentDomain.BaseDirectory;
        }

        public static int ReadInputMode()
        {
            try
            {
                using (RegistryKey rk = Registry.CurrentUser.OpenSubKey(REG_PATH))
                {
                    if (rk != null)
                    {
                        object im = rk.GetValue("InputMode");
                        if (im is int)
                        {
                            int val = (int)im;
                            if (val >= 0 && val <= 2) return val;
                        }
                        object am = rk.GetValue("AsciiMode");
                        if (am is int) return (((int)am) != 0) ? 2 : 0;
                    }
                }
            }
            catch { }
            return 0;
        }

        public static string FormatModePillText(int mode)
        {
            if (mode == 1) return "目前：純中文全形 (中)";
            if (mode == 2) return "目前：純英文半形 (英)";
            return "目前：中英混合 (混)";
        }

        public static bool[] ReadEnabledModes()
        {
            bool[] en = new bool[] { true, true, true };
            try
            {
                using (RegistryKey rk = Registry.CurrentUser.OpenSubKey(REG_PATH))
                {
                    if (rk != null)
                    {
                        object vMix = rk.GetValue("EnableModeMixed");
                        object vZh  = rk.GetValue("EnableModeChinese");
                        object vEn  = rk.GetValue("EnableModeEnglish");
                        if (vMix != null) en[0] = !string.Equals(vMix.ToString().Trim(), "off", StringComparison.OrdinalIgnoreCase);
                        if (vZh  != null) en[1] = !string.Equals(vZh.ToString().Trim(),  "off", StringComparison.OrdinalIgnoreCase);
                        if (vEn  != null) en[2] = !string.Equals(vEn.ToString().Trim(),  "off", StringComparison.OrdinalIgnoreCase);
                    }
                }
            }
            catch { }
            if (!en[0] && !en[1] && !en[2]) en[0] = true;
            return en;
        }

        public static void PublishInputModeToRegistry(int mode)
        {
            if (mode < 0 || mode > 2) mode = 0;
            try
            {
                using (RegistryKey rk = Registry.CurrentUser.CreateSubKey(REG_PATH))
                {
                    if (rk != null)
                    {
                        int mver = 1;
                        object oldVer = rk.GetValue("ModeVersion");
                        if (oldVer is int) mver = ((int)oldVer) + 1;
                        rk.SetValue("InputMode", mode, RegistryValueKind.DWord);
                        rk.SetValue("AsciiMode", mode == 2 ? 1 : 0, RegistryValueKind.DWord);
                        rk.SetValue("ModeVersion", mver, RegistryValueKind.DWord);
                    }
                }
                if (WM_MODE_CHANGED != 0)
                {
                    try { NativeWin11.PostMessageW(NativeWin11.HWND_BROADCAST, WM_MODE_CHANGED, new IntPtr(mode), IntPtr.Zero); } catch { }
                }
                try
                {
                    using (EventWaitHandle evt = EventWaitHandle.OpenExisting(@"Local\KongStrokeStandalone_ModeChanged"))
                    {
                        evt.Set();
                    }
                }
                catch { }
            }
            catch { }
        }

        public static int CycleInputModeInRegistry()
        {
            bool[] en = ReadEnabledModes();
            int cur = ReadInputMode();
            int next = cur;
            for (int step = 1; step <= 3; step++)
            {
                int cand = (cur + step) % 3;
                if (en[cand])
                {
                    next = cand;
                    break;
                }
            }
            if (next != cur || !en[cur])
            {
                PublishInputModeToRegistry(next);
            }
            return next;
        }

        public void UpdateModeBadge(int mode)
        {
            if (mode < 0 || mode > 2) mode = 0;
            currentMode = mode;
            if (btnModePill != null)
            {
                btnModePill.Text = FormatModePillText(mode);
                btnModePill.Invalidate();
            }
        }

        public void RefreshSystemTheme()
        {
            Win11Theme next = Win11Theme.Create(Win11Theme.IsAppsDarkMode());
            theme = next;
            ApplyThemeAndScale(false);
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            uint winDpi = NativeWin11.QueryWindowDpi(this.Handle);
            if (winDpi != currentDpi)
            {
                currentDpi = winDpi;
                dpiScale = currentDpi / 96.0f;
            }
            NativeWin11.ApplyWin11Chrome(this.Handle, theme.IsDark, theme.WindowBg);
            ApplyThemeAndScale(true);
        }

        protected override void WndProc(ref Message m)
        {
            if (m.Msg == NativeWin11.WM_DPICHANGED)
            {
                uint newDpi = (uint)(m.WParam.ToInt32() & 0xFFFF);
                if (newDpi >= 72 && newDpi <= 480 && newDpi != currentDpi)
                {
                    currentDpi = newDpi;
                    dpiScale = currentDpi / 96.0f;
                    try
                    {
                        NativeWin11.RECT suggested = (NativeWin11.RECT)Marshal.PtrToStructure(m.LParam, typeof(NativeWin11.RECT));
                        int sw = suggested.Right - suggested.Left;
                        int sh = suggested.Bottom - suggested.Top;
                        Rectangle wa = Screen.FromHandle(this.Handle).WorkingArea;
                        sw = Math.Min(sw, (int)(wa.Width * 0.94));
                        sh = Math.Min(sh, (int)(wa.Height * 0.90));
                        this.Bounds = new Rectangle(suggested.Left, suggested.Top, sw, sh);
                    }
                    catch { }
                    ApplyThemeAndScale(false);
                }
                m.Result = IntPtr.Zero;
                return;
            }
            if (m.Msg == NativeWin11.WM_SETTINGCHANGE ||
                m.Msg == NativeWin11.WM_THEMECHANGED ||
                m.Msg == NativeWin11.WM_DWMCOLORIZATIONCOLORCHANGED)
            {
                RefreshSystemTheme();
            }
            if (WM_MODE_CHANGED != 0 && (uint)m.Msg == WM_MODE_CHANGED)
            {
                UpdateModeBadge(m.WParam.ToInt32());
            }
            base.WndProc(ref m);
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape)
            {
                BtnClose_Click(this, EventArgs.Empty);
                e.Handled = true;
                return;
            }
            if (e.Control && e.KeyCode == Keys.S)
            {
                BtnSave_Click(this, EventArgs.Empty);
                e.Handled = true;
                return;
            }
            base.OnKeyDown(e);
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            if (!isApplyingLayout && this.IsHandleCreated && this.WindowState != FormWindowState.Minimized)
            {
                LayoutAll();
            }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (hideOnClose && e.CloseReason == CloseReason.UserClosing)
            {
                e.Cancel = true;
                this.Hide();
                return;
            }
            base.OnFormClosing(e);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) DisposeFonts();
            base.Dispose(disposing);
        }

        public void ReloadAndShow()
        {
            RefreshSystemTheme();
            LoadCurrentSettings();
            UpdateModeBadge(ReadInputMode());

            if (!this.Visible)
            {
                if (!firstShowDone)
                {
                    firstShowDone = true;
                    FitAndCenterOnScreen();
                }
                else
                {
                    ClampToCurrentScreen();
                }
                this.Show();
            }
            if (this.WindowState == FormWindowState.Minimized)
            {
                this.WindowState = FormWindowState.Normal;
            }
            NativeWin11.ApplyWin11Chrome(this.Handle, theme.IsDark, theme.WindowBg);
            this.TopMost = true;
            try { NativeWin11.SetForegroundWindow(this.Handle); } catch { }
            this.Activate();
            this.BringToFront();
            this.TopMost = false;
        }

        private void BuildControls()
        {
            // 1. Pinned Top Header
            headerPanel = new FluentPanel();
            headerPanel.Dock = DockStyle.Top;
            headerPanel.Paint += new PaintEventHandler(HeaderPanel_Paint);

            btnCoffee = new FluentButton();
            btnCoffee.IsCoffee = true;
            btnCoffee.Text = "\u2615 \u8ACB\u6211\u98F2\u5496\u5561"; // ☕ 請我飲咖啡
            btnCoffee.Click += new EventHandler(BtnCoffee_Click);
            headerPanel.Controls.Add(btnCoffee);

            btnModePill = new FluentButton();
            btnModePill.IsPrimary = false;
            btnModePill.Text = FormatModePillText(currentMode);
            btnModePill.Click += new EventHandler(delegate(object s, EventArgs e) {
                int next = CycleInputModeInRegistry();
                UpdateModeBadge(next);
            });
            headerPanel.Controls.Add(btnModePill);

            // 2. Pinned Bottom Footer
            footerPanel = new FluentPanel();
            footerPanel.Dock = DockStyle.Bottom;
            footerPanel.Paint += new PaintEventHandler(FooterPanel_Paint);

            lblStatus = new Label();
            lblStatus.AutoSize = false;
            lblStatus.BackColor = Color.Transparent;
            lblStatus.TextAlign = ContentAlignment.MiddleLeft;
            lblStatus.Text = "提示：輕按 Shift 輪流切換 混／中／英 · Esc 清空／保留輸入 · Ctrl+Alt+K 開啟設定";
            footerPanel.Controls.Add(lblStatus);

            btnMemFolder = new FluentButton();
            btnMemFolder.Text = "記憶檔資料夾";
            btnMemFolder.Click += new EventHandler(BtnMemFolder_Click);
            footerPanel.Controls.Add(btnMemFolder);

            btnUpdate = new FluentButton();
            btnUpdate.Text = "檢查更新";
            btnUpdate.Click += new EventHandler(BtnUpdate_Click);
            footerPanel.Controls.Add(btnUpdate);

            btnReset = new FluentButton();
            btnReset.Text = "恢復預設";
            btnReset.Click += new EventHandler(BtnReset_Click);
            footerPanel.Controls.Add(btnReset);

            btnClose = new FluentButton();
            btnClose.Text = "關閉";
            btnClose.Click += new EventHandler(BtnClose_Click);
            footerPanel.Controls.Add(btnClose);

            btnSave = new FluentButton();
            btnSave.Text = "儲存並即時套用";
            btnSave.IsPrimary = true;
            btnSave.Click += new EventHandler(BtnSave_Click);
            footerPanel.Controls.Add(btnSave);

            // 3. Smoothly Scrollable Middle Settings Card Container
            scrollPanel = new FluentPanel();
            scrollPanel.Dock = DockStyle.Fill;
            scrollPanel.AutoScroll = true;
            scrollPanel.HandleCreated += new EventHandler(delegate(object s, EventArgs e) {
                NativeWin11.ApplyDarkScrollbar(scrollPanel.Handle, theme != null && theme.IsDark);
            });

            cardModes = new FluentMultiToggleCard(
                "1. 啟用輸入模式（混／中／英）",
                "自由開關各模式；關閉的模式會自動從 Shift 切換循環與工具列選單隱藏（至少需保留一個模式開啟）",
                true
            );
            cardModes.AddToggle("mixed",   "混（中英混合模式）",   "預設開啟：直接混打筆畫中文與英文，標點符號按下方設定自動處理", true);
            cardModes.AddToggle("chinese", "中（純中文＋全形符號）", "預設開啟：只輸出中文與全形標點，不會誤出英文字母", true);
            cardModes.AddToggle("english", "英（純英文＋半形符號）", "預設開啟：純英文與半形標點，支援雙語英文拼字建議與拼錯底線", true);
            cardModes.LastItemBlocked += new EventHandler(delegate(object s, EventArgs e) {
                statusIsSuccess = false;
                lblStatus.ForeColor = theme.Accent;
                lblStatus.Text = "提示：至少需要保留一個輸入模式（混／中／英）開啟！";
            });
            scrollPanel.Controls.Add(cardModes);

            cardPunct = new FluentRadioCard("2. 標點符號模式", "設定「混（中英混合）」模式下的標點符號行為（純「中」一律全形；純「英」一律半形）");
            cardPunct.AddOption("auto", "根據中英文固定（預設）", "「混」與「中」模式出全形 ，。？！；切換「英」模式後出半形 , . ? !");
            cardPunct.AddOption("smart", "根據符號前一個字自動切換", "「混」模式下前一個字係中文或全形符號出全形 ，。？！；數字、英文、空白或其他預設半形");
            cardPunct.AddOption("always_full", "總是全形符號", "「混」與「中」模式一律輸出全形 ， 。 ？ ！ ： ；");
            cardPunct.AddOption("always_half", "總是半形符號", "「混」模式一律輸出半形 , . ? ! : ;（純「中」維持全形）");
            scrollPanel.Controls.Add(cardPunct);

            cardSel = new FluentRadioCard("3. 選字鍵順序", "選擇候選字窗由上至下的數字選字鍵排列");
            cardSel.AddOption("12345", "12345 順序（預設）", "由上至下依序為 1, 2, 3, 4, 5, 6, 7, 8, 9");
            cardSel.AddOption("09876", "09876 右手單手順序", "由上至下依序為 0, 9, 8, 7, 6, 5, 4, 3, 2");
            scrollPanel.Controls.Add(cardSel);

            cardLayout = new FluentRadioCard("4. 筆畫輸入鍵位", "選擇字母鍵區或右邊數字小鍵盤輸入五筆畫");
            cardLayout.AddOption("uiojkl", "UIOJKL 字母鍵（預設）", "U=一  I=丨  O=丿  J=丶  K=フ  L=＊萬用鍵");
            cardLayout.AddOption("numpad", "數字鍵盤 Numpad", "1/7=一  2/8=丨  3/9=丿  4=丶  5=フ  6=＊萬用鍵");
            scrollPanel.Controls.Add(cardLayout);

            cardRad = new FluentToggleCard(
                "5. 部首功能（字首／部首拆字）",
                "已開啟：輸入部首筆畫後按第 1 項可鎖定部首再續打餘下筆畫",
                "已關閉（預設）：純筆畫直出，不顯示部首鎖定項目"
            );
            scrollPanel.Controls.Add(cardRad);

            cardMem = new FluentToggleCard(
                "6. 選字記憶功能",
                "已開啟（預設）：常用選字自動排前，重裝及升級亦完整保留記憶",
                "已關閉：固定使用預設香港常用字排序"
            );
            scrollPanel.Controls.Add(cardMem);

            cardAssocMem = new FluentToggleCard(
                "7. 聯想字詞記憶功能",
                "已開啟（預設）：常用聯想字詞自動排前，並自動記住自訂詞組",
                "已關閉：固定使用預設香港常用度聯想排序"
            );
            scrollPanel.Controls.Add(cardAssocMem);

            cardEngTypo = new FluentToggleCard(
                "8. 英文拼字建議列（附中文翻譯與拼錯底線，僅限英模式）",
                "已開啟（預設）：僅在「英」模式顯示橫向建議列（附香港繁體中文翻譯）、拼錯紅波浪底線，並支援跳回前字修改；按 Tab／數字／滑鼠點選套用",
                "已關閉：不顯示英文拼字建議列及拼錯底線"
            );
            scrollPanel.Controls.Add(cardEngTypo);

            cardEsc = new FluentRadioCard("9. 未完成輸入時按 ESC 鍵行為（通用設定）", "設定在筆畫／輸入列尚未上屏時，按 Esc 鍵要清除還是保留未完成的字");
            cardEsc.AddOption("clear", "清空並刪除未完成的字（預設）", "按 Esc 立即清除輸入列中尚未上屏的筆畫／字母並收起候選列");
            cardEsc.AddOption("keep", "不刪除未完成的字（保留並上屏）", "按 Esc 直接保留目前輸入列中的字母並上屏，同時收起候選列");
            scrollPanel.Controls.Add(cardEsc);

            // Add in correct WinForms Dock order (Fill first, then Top & Bottom)
            this.Controls.Add(scrollPanel);
            this.Controls.Add(headerPanel);
            this.Controls.Add(footerPanel);
        }

        private void HeaderPanel_Paint(object sender, PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            using (SolidBrush bg = new SolidBrush(theme.HeaderBg))
            {
                g.FillRectangle(bg, headerPanel.ClientRectangle);
            }

            int padX = S(22);
            int topY = S(14);
            int rightReserve = (btnModePill != null ? btnModePill.Width : S(140)) +
                               (btnCoffee != null && btnCoffee.Visible ? (btnCoffee.Width + S(8)) : 0) + S(16);
            int availW = Math.Max(S(140), headerPanel.Width - padX * 2 - rightReserve);

            TextFormatFlags tf = TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix;
            string title = "港筆設定";
            Size sTitle = TextRenderer.MeasureText(title, fPageTitle, new Size(availW, S(40)), tf);
            TextRenderer.DrawText(g, title, fPageTitle, new Rectangle(padX, topY, availW, sTitle.Height + S(2)), theme.TextPrimary, tf);

            // Version pill right beside title
            string verStr = "v" + VERSION_STR;
            Size sVer = TextRenderer.MeasureText(verStr, fBadge, new Size(S(100), S(24)), tf);
            int bx = padX + sTitle.Width + S(8);
            int bw = sVer.Width + S(12);
            int bh = sVer.Height + S(4);
            int by = topY + Math.Max(0, (sTitle.Height - bh) / 2);
            if (bx + bw < headerPanel.Width - padX - rightReserve)
            {
                RectangleF brf = new RectangleF(bx, by, bw, bh);
                using (GraphicsPath gp = FluentDraw.RoundedRect(brf, 4f * dpiScale))
                using (SolidBrush br = new SolidBrush(theme.BadgeBg))
                using (Pen pen = new Pen(theme.BadgeBorder, Math.Max(1f, dpiScale)))
                {
                    g.FillPath(br, gp);
                    g.DrawPath(pen, gp);
                }
                TextRenderer.DrawText(g, verStr, fBadge, new Rectangle(bx, by, bw, bh), theme.Accent,
                                      TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix);
            }

            string sub = "KongStroke_Standalone 原生 Windows 11 輸入法 · 自動跟隨系統深淺色與縮放";
            int subY = topY + sTitle.Height + S(4);
            int subW = Math.Max(S(160), headerPanel.Width - padX * 2);
            TextRenderer.DrawText(g, sub, fPageSub, new Rectangle(padX, subY, subW, S(24)), theme.TextSecondary, tf);

            using (Pen div = new Pen(theme.Divider, Math.Max(1f, dpiScale)))
            {
                g.DrawLine(div, 0, headerPanel.Height - 1, headerPanel.Width, headerPanel.Height - 1);
            }
        }

        private void FooterPanel_Paint(object sender, PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            using (SolidBrush bg = new SolidBrush(theme.FooterBg))
            {
                g.FillRectangle(bg, footerPanel.ClientRectangle);
            }
            using (Pen div = new Pen(theme.Divider, Math.Max(1f, dpiScale)))
            {
                g.DrawLine(div, 0, 0, footerPanel.Width, 0);
            }
        }

        private void ApplyThemeAndScale(bool resizeToIdeal)
        {
            isApplyingLayout = true;
            Font[] oldFonts = null;
            try
            {
                oldFonts = EnsureFontsForCurrentDpi();
                this.BackColor = theme.WindowBg;
                headerPanel.BackColor = theme.HeaderBg;
                scrollPanel.BackColor = theme.WindowBg;
                footerPanel.BackColor = theme.FooterBg;

                btnCoffee.Theme = theme;
                btnCoffee.DpiScale = dpiScale;
                btnCoffee.TextFont = fBadge;

                btnModePill.Theme = theme;
                btnModePill.DpiScale = dpiScale;
                btnModePill.TextFont = fBadge;

                lblStatus.Font = fStatus;
                lblStatus.ForeColor = statusIsSuccess ? theme.TextSuccess : theme.TextSecondary;

                FluentButton[] btns = new FluentButton[] { btnMemFolder, btnUpdate, btnReset, btnClose, btnSave };
                for (int i = 0; i < btns.Length; i++)
                {
                    btns[i].Theme = theme;
                    btns[i].DpiScale = dpiScale;
                    btns[i].TextFont = btns[i].IsPrimary ? fBtnBold : fBtn;
                }

                if (this.IsHandleCreated)
                {
                    NativeWin11.ApplyWin11Chrome(this.Handle, theme.IsDark, theme.WindowBg);
                }
                if (scrollPanel.IsHandleCreated)
                {
                    NativeWin11.ApplyDarkScrollbar(scrollPanel.Handle, theme.IsDark);
                }

                if (resizeToIdeal)
                {
                    FitAndCenterOnScreen();
                }
                LayoutAll();
                headerPanel.Invalidate();
                footerPanel.Invalidate();
                this.Invalidate(true);
            }
            finally
            {
                DisposeFontArray(oldFonts);
                isApplyingLayout = false;
            }
        }

        private int LayoutCardsAndMeasureContentHeight(int containerWidth)
        {
            int padX = S(20);
            int padTop = S(14);
            int gap = S(10);
            int cardW = Math.Max(S(260), containerWidth - padX * 2);

            int y = padTop;

            cardModes.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle, fOptDesc);
            cardModes.Location = new Point(padX, y);
            y += cardModes.Height + gap;

            cardPunct.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle, fOptDesc);
            cardPunct.Location = new Point(padX, y);
            y += cardPunct.Height + gap;

            cardSel.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle, fOptDesc);
            cardSel.Location = new Point(padX, y);
            y += cardSel.Height + gap;

            cardLayout.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle, fOptDesc);
            cardLayout.Location = new Point(padX, y);
            y += cardLayout.Height + gap;

            cardRad.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle);
            cardRad.Location = new Point(padX, y);
            y += cardRad.Height + gap;

            cardMem.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle);
            cardMem.Location = new Point(padX, y);
            y += cardMem.Height + gap;

            cardAssocMem.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle);
            cardAssocMem.Location = new Point(padX, y);
            y += cardAssocMem.Height + gap;

            cardEngTypo.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle);
            cardEngTypo.Location = new Point(padX, y);
            y += cardEngTypo.Height + gap;

            cardEsc.ApplyThemeAndLayout(theme, dpiScale, cardW, fCardTitle, fCardSub, fOptTitle, fOptDesc);
            cardEsc.Location = new Point(padX, y);
            y += cardEsc.Height + S(16);

            return y;
        }

        private void LayoutAll()
        {
            bool prev = isApplyingLayout;
            isApplyingLayout = true;
            try
            {
                int padX = S(20);

                // Header (Title + Version on left; Buy Me a Coffee + Mode Pill on right)
                headerPanel.Height = S(74);
                Size pillSz = TextRenderer.MeasureText(btnModePill.Text, fBadge);
                int pillW = Math.Max(S(126), pillSz.Width + S(22));
                int pillH = S(30);
                int modeX = Math.Max(padX, headerPanel.ClientSize.Width - padX - pillW);
                btnModePill.Bounds = new Rectangle(modeX, S(14), pillW, pillH);

                Size cofSz = TextRenderer.MeasureText(btnCoffee.Text, fBadge);
                int cofW = Math.Max(S(102), cofSz.Width + S(20));
                int cofX = modeX - S(8) - cofW;
                if (cofX >= padX + S(170))
                {
                    btnCoffee.Visible = true;
                    btnCoffee.Bounds = new Rectangle(cofX, S(14), cofW, pillH);
                }
                else
                {
                    btnCoffee.Visible = false;
                }

                // Footer (responsive single-row or compact button sizing)
                int btnH = S(34);
                int gap = S(8);
                int statusH = S(22);
                footerPanel.Height = S(10) + statusH + S(8) + btnH + S(14);
                int fw = footerPanel.ClientSize.Width;
                lblStatus.Bounds = new Rectangle(padX, S(9), Math.Max(S(120), fw - padX * 2), statusH);

                int wMem = Math.Max(S(100), TextRenderer.MeasureText(btnMemFolder.Text, fBtn).Width + S(20));
                int wUpd = Math.Max(S(82), TextRenderer.MeasureText(btnUpdate.Text, fBtn).Width + S(20));
                int wReset = Math.Max(S(80), TextRenderer.MeasureText(btnReset.Text, fBtn).Width + S(20));
                int wClose = Math.Max(S(68), TextRenderer.MeasureText(btnClose.Text, fBtn).Width + S(20));
                int wSave = Math.Max(S(122), TextRenderer.MeasureText(btnSave.Text, fBtnBold).Width + S(24));

                int availBtnW = Math.Max(S(240), fw - padX * 2);
                int totalNeeded = wMem + wUpd + wReset + wClose + wSave + gap * 4;
                if (totalNeeded > availBtnW)
                {
                    double shrink = (double)(availBtnW - gap * 4) / Math.Max(1, wMem + wUpd + wReset + wClose + wSave);
                    wMem = Math.Max(S(58), (int)(wMem * shrink));
                    wUpd = Math.Max(S(52), (int)(wUpd * shrink));
                    wReset = Math.Max(S(52), (int)(wReset * shrink));
                    wClose = Math.Max(S(46), (int)(wClose * shrink));
                    wSave = Math.Max(S(78), availBtnW - gap * 4 - wMem - wUpd - wReset - wClose);
                }

                int btnY = S(10) + statusH + S(8);
                btnMemFolder.Bounds = new Rectangle(padX, btnY, wMem, btnH);
                btnUpdate.Bounds = new Rectangle(btnMemFolder.Right + gap, btnY, wUpd, btnH);
                btnReset.Bounds = new Rectangle(btnUpdate.Right + gap, btnY, wReset, btnH);
                btnSave.Bounds = new Rectangle(Math.Max(padX, fw - padX - wSave), btnY, wSave, btnH);
                btnClose.Bounds = new Rectangle(Math.Max(btnReset.Right + gap, btnSave.Left - gap - wClose), btnY, wClose, btnH);

                // Cards inside scrollable area — account for vertical scrollbar width cleanly!
                scrollPanel.SuspendLayout();
                Point oldScroll = scrollPanel.AutoScrollPosition;
                scrollPanel.AutoScrollPosition = new Point(0, 0);

                int scrollW = scrollPanel.ClientSize.Width;
                int contentH = LayoutCardsAndMeasureContentHeight(scrollW);
                bool needVScroll = contentH > scrollPanel.ClientSize.Height;
                if (needVScroll)
                {
                    int sbW = SystemInformation.VerticalScrollBarWidth;
                    if (scrollPanel.VerticalScroll.Visible) sbW = 0; // already subtracted from ClientSize.Width
                    if (sbW > 0)
                    {
                        contentH = LayoutCardsAndMeasureContentHeight(Math.Max(S(280), scrollW - sbW));
                    }
                }
                scrollPanel.AutoScrollMinSize = new Size(0, contentH);
                scrollPanel.AutoScrollPosition = new Point(0, Math.Max(0, -oldScroll.Y));
                scrollPanel.ResumeLayout(true);

                headerPanel.Invalidate();
                footerPanel.Invalidate();
            }
            finally
            {
                isApplyingLayout = prev;
            }
        }

        private void FitAndCenterOnScreen()
        {
            Screen scr = this.IsHandleCreated ? Screen.FromHandle(this.Handle) : Screen.FromPoint(Cursor.Position);
            Rectangle wa = scr.WorkingArea;

            int frameW = this.Width - this.ClientSize.Width;
            int frameH = this.Height - this.ClientSize.Height;
            if (frameW <= 0) frameW = S(16);
            if (frameH <= 0) frameH = S(39);

            int idealClientW = S(660);
            int maxW = Math.Max(S(420), (int)(wa.Width * 0.92));
            int maxH = Math.Max(S(380), (int)(wa.Height * 0.88));
            int targetW = Math.Min(idealClientW + frameW, maxW);

            // Measure exact content height at target width so window fits snugly without unnecessary scrolling
            int estContentH = LayoutCardsAndMeasureContentHeight(targetW - frameW);
            int idealH = S(74) + S(88) + estContentH + frameH + S(8);
            int targetH = Math.Min(idealH, maxH);

            int minW = Math.Min(S(460), maxW);
            int minH = Math.Min(S(420), maxH);
            this.MinimumSize = new Size(minW, minH);

            int x = wa.Left + Math.Max(0, (wa.Width - targetW) / 2);
            int y = wa.Top + Math.Max(0, (wa.Height - targetH) / 2);
            this.Bounds = new Rectangle(x, y, targetW, targetH);
        }

        private void ClampToCurrentScreen()
        {
            Screen scr = this.IsHandleCreated ? Screen.FromHandle(this.Handle) : Screen.FromPoint(Cursor.Position);
            Rectangle wa = scr.WorkingArea;
            int w = Math.Min(this.Width, (int)(wa.Width * 0.94));
            int h = Math.Min(this.Height, (int)(wa.Height * 0.90));
            int x = Math.Max(wa.Left, Math.Min(this.Left, wa.Right - w));
            int y = Math.Max(wa.Top, Math.Min(this.Top, wa.Bottom - h));
            this.Bounds = new Rectangle(x, y, w, h);
        }

        private string ReadRegStr(RegistryKey rk, string name, string fallback)
        {
            if (rk == null) return fallback;
            object v = rk.GetValue(name);
            if (v == null) return fallback;
            string s = v.ToString().Trim();
            return string.IsNullOrEmpty(s) ? fallback : s;
        }

        private Dictionary<string, string> ReadIniMap(string path)
        {
            Dictionary<string, string> map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                if (!File.Exists(path)) return map;
                string[] lines = File.ReadAllLines(path, Encoding.UTF8);
                for (int i = 0; i < lines.Length; i++)
                {
                    string line = lines[i].Trim();
                    if (string.IsNullOrEmpty(line) || line.StartsWith("#") || line.StartsWith(";") || line.StartsWith("["))
                        continue;
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string k = line.Substring(0, eq).Trim();
                    string v = line.Substring(eq + 1).Trim();
                    if (!string.IsNullOrEmpty(k) && !string.IsNullOrEmpty(v))
                    {
                        map[k] = v;
                    }
                }
            }
            catch { }
            return map;
        }

        private string ReadSettingWithFallback(RegistryKey rk, Dictionary<string, string> iniMap, string name, string defaultVal, out bool restoredFromIni)
        {
            restoredFromIni = false;
            if (rk != null)
            {
                object v = rk.GetValue(name);
                if (v != null)
                {
                    string s = v.ToString().Trim();
                    if (!string.IsNullOrEmpty(s)) return s;
                }
            }
            string iniVal;
            if (iniMap != null && iniMap.TryGetValue(name, out iniVal) && !string.IsNullOrEmpty(iniVal))
            {
                restoredFromIni = true;
                return iniVal;
            }
            return defaultVal;
        }

        public void LoadCurrentSettings()
        {
            Dictionary<string, string> iniMap = ReadIniMap(iniPath);
            bool anyRestored = false;
            bool r;

            string punct = "auto";
            string sel = "12345";
            string layout = "uiojkl";
            string rad = "off";
            string mem = "on";
            string assocMem = "on";
            string engTypo = "on";
            string enMix = "on";
            string enZh = "on";
            string enEn = "on";
            string escMode = "clear";

            try
            {
                using (RegistryKey rk = Registry.CurrentUser.OpenSubKey(REG_PATH))
                {
                    punct    = ReadSettingWithFallback(rk, iniMap, "PunctMode",         punct,    out r); anyRestored |= r;
                    sel      = ReadSettingWithFallback(rk, iniMap, "SelKeys",           sel,      out r); anyRestored |= r;
                    layout   = ReadSettingWithFallback(rk, iniMap, "StrokeLayout",      layout,   out r); anyRestored |= r;
                    rad      = ReadSettingWithFallback(rk, iniMap, "RadicalMode",       rad,      out r); anyRestored |= r;
                    mem      = ReadSettingWithFallback(rk, iniMap, "MemoryMode",        mem,      out r); anyRestored |= r;
                    assocMem = ReadSettingWithFallback(rk, iniMap, "AssocMemoryMode",   assocMem, out r); anyRestored |= r;
                    engTypo  = ReadSettingWithFallback(rk, iniMap, "EngTypoSuggest",    engTypo,  out r); anyRestored |= r;
                    enMix    = ReadSettingWithFallback(rk, iniMap, "EnableModeMixed",   enMix,    out r); anyRestored |= r;
                    enZh     = ReadSettingWithFallback(rk, iniMap, "EnableModeChinese", enZh,     out r); anyRestored |= r;
                    enEn     = ReadSettingWithFallback(rk, iniMap, "EnableModeEnglish", enEn,     out r); anyRestored |= r;
                    escMode  = ReadSettingWithFallback(rk, iniMap, "EscMode",           escMode,  out r); anyRestored |= r;
                }

                // If Registry keys were missing and recovered from INI backup, sync them back to Registry
                if (anyRestored)
                {
                    using (RegistryKey rk = Registry.CurrentUser.CreateSubKey(REG_PATH))
                    {
                        if (rk != null)
                        {
                            rk.SetValue("PunctMode", punct, RegistryValueKind.String);
                            rk.SetValue("SelKeys", sel, RegistryValueKind.String);
                            rk.SetValue("StrokeLayout", layout, RegistryValueKind.String);
                            rk.SetValue("RadicalMode", rad, RegistryValueKind.String);
                            rk.SetValue("MemoryMode", mem, RegistryValueKind.String);
                            rk.SetValue("AssocMemoryMode", assocMem, RegistryValueKind.String);
                            rk.SetValue("EngTypoSuggest", engTypo, RegistryValueKind.String);
                            rk.SetValue("EngAutoCorrect", "off", RegistryValueKind.String);
                            rk.SetValue("EnableModeMixed", enMix, RegistryValueKind.String);
                            rk.SetValue("EnableModeChinese", enZh, RegistryValueKind.String);
                            rk.SetValue("EnableModeEnglish", enEn, RegistryValueKind.String);
                            rk.SetValue("EscMode", escMode, RegistryValueKind.String);
                        }
                    }
                }

                // Ensure an INI backup always exists so future updates / reinstalls preserve settings
                if (!File.Exists(iniPath))
                {
                    if (!Directory.Exists(memDir)) Directory.CreateDirectory(memDir);
                    string iniBackup =
                        "[KongStroke_Standalone]\r\n" +
                        "Version=" + VERSION_STR + "\r\n" +
                        "EnableModeMixed=" + enMix + "\r\n" +
                        "EnableModeChinese=" + enZh + "\r\n" +
                        "EnableModeEnglish=" + enEn + "\r\n" +
                        "PunctMode=" + punct + "\r\n" +
                        "SelKeys=" + sel + "\r\n" +
                        "StrokeLayout=" + layout + "\r\n" +
                        "RadicalMode=" + rad + "\r\n" +
                        "MemoryMode=" + mem + "\r\n" +
                        "AssocMemoryMode=" + assocMem + "\r\n" +
                        "EngTypoSuggest=" + engTypo + "\r\n" +
                        "EngAutoCorrect=off\r\n" +
                        "EscMode=" + escMode + "\r\n";
                    File.WriteAllText(iniPath, iniBackup, new UTF8Encoding(false));
                }
            }
            catch { }

            bool mMix = (enMix != "off");
            bool mZh  = (enZh  != "off");
            bool mEn  = (enEn  != "off");
            if (!mMix && !mZh && !mEn) mMix = true;

            cardModes.SetState("mixed", mMix);
            cardModes.SetState("chinese", mZh);
            cardModes.SetState("english", mEn);
            cardPunct.SetSelectedValue(punct);
            cardSel.SetSelectedValue(sel);
            cardLayout.SetSelectedValue(layout);
            cardRad.IsOn = (rad == "on");
            cardMem.IsOn = (mem != "off");
            cardAssocMem.IsOn = (assocMem != "off");
            cardEngTypo.IsOn = (engTypo != "off");
            cardEsc.SetSelectedValue((escMode == "keep") ? "keep" : "clear");
        }

        private void BtnMemFolder_Click(object sender, EventArgs e)
        {
            try
            {
                if (!Directory.Exists(memDir)) Directory.CreateDirectory(memDir);
                Process.Start("explorer.exe", memDir);
            }
            catch (Exception ex)
            {
                MessageBox.Show("無法開啟資料夾：\n" + ex.Message, "港筆設定", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        private void BtnCoffee_Click(object sender, EventArgs e)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(BUY_ME_A_COFFEE_URL);
                psi.UseShellExecute = true;
                Process.Start(psi);
                statusIsSuccess = true;
                lblStatus.ForeColor = theme.TextSuccess;
                lblStatus.Text = "\u2615 多謝支持港筆輸入法！已在瀏覽器開啟 Buy Me a Coffee 頁面。";
            }
            catch (Exception ex)
            {
                MessageBox.Show("無法開啟瀏覽器：\n" + ex.Message + "\n\n網址：" + BUY_ME_A_COFFEE_URL, "請我飲咖啡", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        private static Version ParseVersionSafe(string tag)
        {
            if (string.IsNullOrEmpty(tag)) return new Version(0, 0, 0);
            string s = tag.Trim();
            if (s.StartsWith("v", StringComparison.OrdinalIgnoreCase)) s = s.Substring(1);
            Match m = Regex.Match(s, @"(\d+)\.(\d+)(?:\.(\d+))?(?:\.(\d+))?");
            if (!m.Success) return new Version(0, 0, 0);
            int maj = int.Parse(m.Groups[1].Value);
            int min = int.Parse(m.Groups[2].Value);
            int bld = m.Groups[3].Success ? int.Parse(m.Groups[3].Value) : 0;
            int rev = m.Groups[4].Success ? int.Parse(m.Groups[4].Value) : 0;
            return new Version(maj, min, bld, rev);
        }

        private static string UnescapeJsonString(string s)
        {
            if (string.IsNullOrEmpty(s)) return s;
            return s.Replace("\\/", "/").Replace("\\u0026", "&");
        }

        private void OpenBrowserUrl(string url)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(url);
                psi.UseShellExecute = true;
                Process.Start(psi);
            }
            catch { }
        }

        private void BtnUpdate_Click(object sender, EventArgs e)
        {
            if (checkingUpdate) return;
            checkingUpdate = true;
            btnUpdate.Enabled = false;
            btnUpdate.Text = "檢查中...";
            statusIsSuccess = false;
            lblStatus.ForeColor = theme.TextSecondary;
            lblStatus.Text = "正在從 GitHub Releases 檢查最新版本...";

            Thread t = new Thread(delegate()
            {
                string latestTag = null;
                string zipUrl = null;
                string errMsg = null;

                try
                {
                    ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072; // TLS 1.2
                    HttpWebRequest req = (HttpWebRequest)WebRequest.Create(GITHUB_LATEST_API);
                    req.Method = "GET";
                    req.UserAgent = "KongStroke_Standalone/" + VERSION_STR;
                    req.Accept = "application/vnd.github+json";
                    req.Timeout = 15000;
                    req.ReadWriteTimeout = 15000;

                    using (HttpWebResponse resp = (HttpWebResponse)req.GetResponse())
                    using (Stream stream = resp.GetResponseStream())
                    using (StreamReader reader = new StreamReader(stream, Encoding.UTF8))
                    {
                        string json = reader.ReadToEnd();
                        Match mTag = Regex.Match(json, "\"tag_name\"\\s*:\\s*\"([^\"]+)\"");
                        if (mTag.Success)
                        {
                            latestTag = UnescapeJsonString(mTag.Groups[1].Value.Trim());
                        }

                        MatchCollection urlMatches = Regex.Matches(json, "\"browser_download_url\"\\s*:\\s*\"([^\"]+)\"");
                        string fallbackZip = null;
                        for (int i = 0; i < urlMatches.Count; i++)
                        {
                            string u = UnescapeJsonString(urlMatches[i].Groups[1].Value.Trim());
                            if (!u.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) continue;
                            if (fallbackZip == null) fallbackZip = u;
                            bool isSourcePack = (u.IndexOf("GitHub_Ready", StringComparison.OrdinalIgnoreCase) >= 0) ||
                                                (u.IndexOf("source", StringComparison.OrdinalIgnoreCase) >= 0);
                            if (!isSourcePack)
                            {
                                zipUrl = u;
                                break;
                            }
                        }
                        if (zipUrl == null) zipUrl = fallbackZip;
                    }
                }
                catch (Exception ex)
                {
                    errMsg = ex.Message;
                }

                try
                {
                    if (!this.IsDisposed && this.IsHandleCreated)
                    {
                        this.BeginInvoke((MethodInvoker)delegate()
                        {
                            OnUpdateCheckCompleted(latestTag, zipUrl, errMsg);
                        });
                    }
                }
                catch { }
            });
            t.IsBackground = true;
            t.Start();
        }

        private void OnUpdateCheckCompleted(string latestTag, string zipUrl, string errMsg)
        {
            checkingUpdate = false;
            btnUpdate.Enabled = true;
            btnUpdate.Text = "檢查更新";

            if (!string.IsNullOrEmpty(errMsg) || string.IsNullOrEmpty(latestTag))
            {
                statusIsSuccess = false;
                lblStatus.ForeColor = theme.TextSecondary;
                lblStatus.Text = "未能連線至 GitHub 檢查更新，請稍後再試。";
                DialogResult dr = MessageBox.Show(
                    "未能從 GitHub Releases 取得最新版本資訊。\n\n" +
                    (string.IsNullOrEmpty(errMsg) ? "" : ("原因：" + errMsg + "\n\n")) +
                    "要開啟 GitHub Releases 網頁手動查看嗎？",
                    "港筆檢查更新",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Warning
                );
                if (dr == DialogResult.Yes) OpenBrowserUrl(GITHUB_RELEASES_URL);
                return;
            }

            Version localVer = ParseVersionSafe(VERSION_STR);
            Version remoteVer = ParseVersionSafe(latestTag);
            string displayTag = latestTag.StartsWith("v", StringComparison.OrdinalIgnoreCase) ? latestTag : ("v" + latestTag);

            if (remoteVer > localVer)
            {
                statusIsSuccess = false;
                lblStatus.ForeColor = theme.Accent;
                lblStatus.Text = "發現新版本 " + displayTag + "（目前：v" + VERSION_STR + "）！";

                if (!string.IsNullOrEmpty(zipUrl))
                {
                    DialogResult dr = MessageBox.Show(
                        "發現新版本 " + displayTag + "！\n\n" +
                        "• 目前版本：v" + VERSION_STR + "\n" +
                        "• 最新版本：" + displayTag + "（GitHub Releases）\n" +
                        "• 你的所有舊設定、選字記憶同聯想記憶都會完整保留\n" +
                        "• 按「是」後會請求系統管理員權限並自動下載安裝",
                        "港筆一鍵更新",
                        MessageBoxButtons.YesNo,
                        MessageBoxIcon.Information
                    );
                    if (dr == DialogResult.Yes)
                    {
                        StartUpdateDownload(zipUrl, displayTag);
                    }
                }
                else
                {
                    DialogResult dr = MessageBox.Show(
                        "發現新版本 " + displayTag + "（目前：v" + VERSION_STR + "）！\n\n" +
                        "此版本未附帶直接下載的 ZIP 檔案，要開啟 GitHub Releases 頁面下載嗎？",
                        "港筆檢查更新",
                        MessageBoxButtons.YesNo,
                        MessageBoxIcon.Information
                    );
                    if (dr == DialogResult.Yes) OpenBrowserUrl(GITHUB_RELEASES_URL);
                }
            }
            else
            {
                statusIsSuccess = true;
                lblStatus.ForeColor = theme.TextSuccess;
                lblStatus.Text = "\u2713 目前已是最新版本（v" + VERSION_STR + "）！";

                if (!string.IsNullOrEmpty(zipUrl))
                {
                    DialogResult dr = MessageBox.Show(
                        "目前已是最新版本！\n\n" +
                        "• 目前版本：v" + VERSION_STR + "\n" +
                        "• GitHub 最新版本：" + displayTag + "\n\n" +
                        "要強制重新下載並覆蓋安裝 " + displayTag + " 嗎？\n" +
                        "（所有舊設定、選字記憶同聯想記憶會完整保留）",
                        "港筆檢查更新",
                        MessageBoxButtons.YesNo,
                        MessageBoxIcon.Information
                    );
                    if (dr == DialogResult.Yes)
                    {
                        StartUpdateDownload(zipUrl, displayTag);
                    }
                }
                else
                {
                    MessageBox.Show(
                        "目前已是最新版本（v" + VERSION_STR + "）！",
                        "港筆檢查更新",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Information
                    );
                }
            }
        }

        private void StartUpdateDownload(string downloadUrl, string targetVer)
        {
            try
            {
                string safeUrl = downloadUrl.Replace("%", "%%");
                string tempBat = Path.Combine(Path.GetTempPath(), "KongStroke_OneClickUpdate.bat");
                string bat =
                    "@echo off\r\n" +
                    "setlocal enabledelayedexpansion\r\n" +
                    "title KongStroke_Standalone - GitHub Releases Auto Updater\r\n" +
                    "echo ============================================================\r\n" +
                    "echo   KongStroke_Standalone - One-Click Auto Updater\r\n" +
                    "echo   Target version: " + targetVer + " [GitHub Releases]\r\n" +
                    "echo   Your existing settings and typing memory will be preserved\r\n" +
                    "echo ============================================================\r\n" +
                    "echo.\r\n" +
                    "set \"DOWNLOAD_URL=" + safeUrl + "\"\r\n" +
                    "set \"WORKDIR=%TEMP%\\KongStroke_AutoUpdate\"\r\n" +
                    "set \"ZIP_PATH=%WORKDIR%\\KongStroke_Standalone_Latest.zip\"\r\n" +
                    "set \"EXT_DIR=%WORKDIR%\\extracted\"\r\n" +
                    "if exist \"%WORKDIR%\" rmdir /S /Q \"%WORKDIR%\" >nul 2>&1\r\n" +
                    "mkdir \"%WORKDIR%\" >nul 2>&1\r\n" +
                    "mkdir \"%EXT_DIR%\" >nul 2>&1\r\n" +
                    "echo [1/3] Downloading " + targetVer + " from GitHub Releases...\r\n" +
                    "powershell -NoProfile -ExecutionPolicy Bypass -Command \"$ProgressPreference = 'SilentlyContinue'; [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; $ok = $false; try { Invoke-WebRequest -Uri $env:DOWNLOAD_URL -OutFile $env:ZIP_PATH -UseBasicParsing -MaximumRedirection 10 -Headers @{ 'User-Agent' = 'KongStroke_Standalone-Updater' }; if (Test-Path -LiteralPath $env:ZIP_PATH) { $fi = Get-Item -LiteralPath $env:ZIP_PATH; if ($fi.Length -gt 1000000) { $fs = [IO.File]::OpenRead($env:ZIP_PATH); $b0 = $fs.ReadByte(); $b1 = $fs.ReadByte(); $fs.Close(); if ($b0 -eq 80 -and $b1 -eq 75) { $ok = $true } } } } catch {}; if (-not $ok) { exit 1 }\"\r\n" +
                    "if errorlevel 1 (\r\n" +
                    "    echo.\r\n" +
                    "    echo   [ERROR] Download failed or received an invalid ZIP file.\r\n" +
                    "    echo   Please check your internet connection or download manually from:\r\n" +
                    "    echo   " + GITHUB_RELEASES_URL + "\r\n" +
                    "    echo.\r\n" +
                    "    pause\r\n" +
                    "    exit /b 1\r\n" +
                    ")\r\n" +
                    "echo   [OK] Downloaded package cleanly.\r\n" +
                    "echo.\r\n" +
                    "echo [2/3] Extracting package...\r\n" +
                    "powershell -NoProfile -ExecutionPolicy Bypass -Command \"try { Unblock-File -LiteralPath $env:ZIP_PATH -ErrorAction SilentlyContinue } catch {}; Expand-Archive -LiteralPath $env:ZIP_PATH -DestinationPath $env:EXT_DIR -Force; Get-ChildItem -LiteralPath $env:EXT_DIR -Recurse -File | ForEach-Object { try { Unblock-File -LiteralPath $_.FullName -ErrorAction SilentlyContinue } catch {}; try { Remove-Item -LiteralPath $_.FullName -Stream Zone.Identifier -Force -ErrorAction SilentlyContinue } catch {} }\"\r\n" +
                    "set \"INST_BAT=\"\r\n" +
                    "if exist \"%EXT_DIR%\\install.bat\" (\r\n" +
                    "    set \"INST_BAT=%EXT_DIR%\\install.bat\"\r\n" +
                    ") else (\r\n" +
                    "    for /r \"%EXT_DIR%\" %%I in (install.bat) do (\r\n" +
                    "        if not defined INST_BAT set \"INST_BAT=%%~fI\"\r\n" +
                    "    )\r\n" +
                    ")\r\n" +
                    "if not defined INST_BAT (\r\n" +
                    "    echo   [ERROR] install.bat not found inside the downloaded package.\r\n" +
                    "    pause\r\n" +
                    "    exit /b 1\r\n" +
                    ")\r\n" +
                    "echo   [OK] Extracted cleanly.\r\n" +
                    "echo.\r\n" +
                    "echo [3/3] Running installer...\r\n" +
                    "echo.\r\n" +
                    "call \"%INST_BAT%\"\r\n" +
                    "set \"INST_ERR=%errorlevel%\"\r\n" +
                    "if exist \"%WORKDIR%\" rmdir /S /Q \"%WORKDIR%\" >nul 2>&1\r\n" +
                    "exit /b %INST_ERR%\r\n";

                File.WriteAllText(tempBat, bat, Encoding.ASCII);

                ProcessStartInfo psi = new ProcessStartInfo();
                psi.FileName = tempBat;
                psi.WorkingDirectory = Path.GetTempPath();
                psi.UseShellExecute = true;
                psi.Verb = "runas";
                Process.Start(psi);

                // Exit settings so install.bat can replace KongStroke_Settings.exe cleanly without lock
                Application.Exit();
            }
            catch (Win32Exception wex)
            {
                if (wex.NativeErrorCode == 1223)
                {
                    statusIsSuccess = false;
                    lblStatus.ForeColor = theme.TextSecondary;
                    lblStatus.Text = "已取消系統管理員授權，未進行更新。";
                }
                else
                {
                    MessageBox.Show("啟動更新程式失敗：\n" + wex.Message, "港筆設定", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show("啟動更新程式失敗：\n" + ex.Message, "港筆設定", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        private void BtnReset_Click(object sender, EventArgs e)
        {
            cardModes.SetState("mixed", true);
            cardModes.SetState("chinese", true);
            cardModes.SetState("english", true);
            cardPunct.SetSelectedValue("auto");
            cardSel.SetSelectedValue("12345");
            cardLayout.SetSelectedValue("uiojkl");
            cardRad.IsOn = false;
            cardMem.IsOn = true;
            cardAssocMem.IsOn = true;
            cardEngTypo.IsOn = true;
            cardEsc.SetSelectedValue("clear");
            statusIsSuccess = false;
            lblStatus.ForeColor = theme.Accent;
            lblStatus.Text = "已恢復預設選項，請按「儲存並即時套用」生效。";
        }

        private void BtnClose_Click(object sender, EventArgs e)
        {
            if (hideOnClose) this.Hide();
            else this.Close();
        }

        private void BtnSave_Click(object sender, EventArgs e)
        {
            bool mMix = cardModes.GetState("mixed");
            bool mZh  = cardModes.GetState("chinese");
            bool mEn  = cardModes.GetState("english");
            if (!mMix && !mZh && !mEn)
            {
                mMix = true;
                cardModes.SetState("mixed", true);
            }
            string enMix = mMix ? "on" : "off";
            string enZh  = mZh  ? "on" : "off";
            string enEn  = mEn  ? "on" : "off";
            string punct = cardPunct.SelectedValue;
            string sel = cardSel.SelectedValue;
            string layout = cardLayout.SelectedValue;
            string rad = cardRad.IsOn ? "on" : "off";
            string mem = cardMem.IsOn ? "on" : "off";
            string assocMem = cardAssocMem.IsOn ? "on" : "off";
            string engTypo = cardEngTypo.IsOn ? "on" : "off";
            string engAuto = "off";
            string escMode = (cardEsc.SelectedValue == "keep") ? "keep" : "clear";

            try
            {
                using (RegistryKey rk = Registry.CurrentUser.CreateSubKey(REG_PATH))
                {
                    if (rk != null)
                    {
                        rk.SetValue("EnableModeMixed", enMix, RegistryValueKind.String);
                        rk.SetValue("EnableModeChinese", enZh, RegistryValueKind.String);
                        rk.SetValue("EnableModeEnglish", enEn, RegistryValueKind.String);
                        rk.SetValue("PunctMode", punct, RegistryValueKind.String);
                        rk.SetValue("SelKeys", sel, RegistryValueKind.String);
                        rk.SetValue("StrokeLayout", layout, RegistryValueKind.String);
                        rk.SetValue("RadicalMode", rad, RegistryValueKind.String);
                        rk.SetValue("MemoryMode", mem, RegistryValueKind.String);
                        rk.SetValue("AssocMemoryMode", assocMem, RegistryValueKind.String);
                        rk.SetValue("EngTypoSuggest", engTypo, RegistryValueKind.String);
                        rk.SetValue("EngAutoCorrect", engAuto, RegistryValueKind.String);
                        rk.SetValue("EscMode", escMode, RegistryValueKind.String);
                        int ver = 1;
                        object oldVer = rk.GetValue("SettingsVersion");
                        if (oldVer is int) ver = ((int)oldVer) + 1;
                        rk.SetValue("SettingsVersion", ver, RegistryValueKind.DWord);
                    }
                }

                // If user disabled the currently active mode, switch immediately to the first enabled mode
                bool[] en = new bool[] { mMix, mZh, mEn };
                int curMode = ReadInputMode();
                if (curMode < 0 || curMode > 2 || !en[curMode])
                {
                    int fallback = mMix ? 0 : (mZh ? 1 : 2);
                    PublishInputModeToRegistry(fallback);
                    UpdateModeBadge(fallback);
                }

                if (!Directory.Exists(memDir)) Directory.CreateDirectory(memDir);
                string ini =
                    "[KongStroke_Standalone]\r\n" +
                    "Version=" + VERSION_STR + "\r\n" +
                    "EnableModeMixed=" + enMix + "\r\n" +
                    "EnableModeChinese=" + enZh + "\r\n" +
                    "EnableModeEnglish=" + enEn + "\r\n" +
                    "PunctMode=" + punct + "\r\n" +
                    "SelKeys=" + sel + "\r\n" +
                    "StrokeLayout=" + layout + "\r\n" +
                    "RadicalMode=" + rad + "\r\n" +
                    "MemoryMode=" + mem + "\r\n" +
                    "AssocMemoryMode=" + assocMem + "\r\n" +
                    "EngTypoSuggest=" + engTypo + "\r\n" +
                    "EngAutoCorrect=" + engAuto + "\r\n" +
                    "EscMode=" + escMode + "\r\n";
                File.WriteAllText(iniPath, ini, new UTF8Encoding(false));

                statusIsSuccess = true;
                lblStatus.ForeColor = theme.TextSuccess;
                lblStatus.Text = "✓ 已儲存設定並即時套用（無需重啟或重新部署）！";
            }
            catch (Exception ex)
            {
                MessageBox.Show("儲存設定失敗：\n" + ex.Message, "港筆設定", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }

    // =========================================================================
    // On-Demand Settings Application Context (No Duplicate System Tray Icon)
    // Taskbar 中/英 indicator is handled natively by KongStrokeIME64/32.dll
    // =========================================================================
    public class SettingsAppContext : ApplicationContext
    {
        private SettingsForm settingsForm;
        private EventWaitHandle showEvent;
        private Thread waitThread;
        private volatile bool exiting;

        public SettingsAppContext(EventWaitHandle showEvt)
        {
            showEvent = showEvt;
            settingsForm = new SettingsForm(false);
            if (settingsForm.Handle == IntPtr.Zero) { }
            settingsForm.FormClosed += new FormClosedEventHandler(delegate(object s, FormClosedEventArgs e) {
                CleanupAndExit();
            });

            waitThread = new Thread(WaitForShowSignal);
            waitThread.IsBackground = true;
            waitThread.Start();

            settingsForm.ReloadAndShow();
        }

        private void WaitForShowSignal()
        {
            while (!exiting)
            {
                try
                {
                    if (showEvent.WaitOne(500))
                    {
                        if (exiting) break;
                        if (settingsForm != null && !settingsForm.IsDisposed && settingsForm.IsHandleCreated)
                        {
                            settingsForm.BeginInvoke(new Action(delegate() {
                                if (settingsForm != null && !settingsForm.IsDisposed)
                                {
                                    settingsForm.ReloadAndShow();
                                }
                            }));
                        }
                    }
                }
                catch { break; }
            }
        }

        private void CleanupAndExit()
        {
            if (exiting) return;
            exiting = true;
            try { showEvent.Set(); } catch { }
            ExitThread();
        }
    }

    public static class Program
    {
        private const string MUTEX_NAME = @"Local\KongStrokeStandaloneTray_Mutex";
        private const string EVENT_NAME = @"Local\KongStrokeStandaloneTray_ShowEvent";

        [STAThread]
        public static int Main(string[] args)
        {
            // Legacy --tray auto-start flag is retired (native TSF taskbar 中/英 handles everything)
            for (int i = 0; i < args.Length; i++)
            {
                if (string.Equals(args[i], "--tray", StringComparison.OrdinalIgnoreCase))
                {
                    return 0;
                }
            }

            // Enable Per-Monitor V2 DPI Awareness before creating any window or WinForms handle
            NativeWin11.EnablePerMonitorV2Dpi();

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            bool createdNew = false;
            using (Mutex mutex = new Mutex(true, MUTEX_NAME, out createdNew))
            {
                if (!createdNew)
                {
                    try
                    {
                        using (EventWaitHandle evt = EventWaitHandle.OpenExisting(EVENT_NAME))
                        {
                            evt.Set();
                        }
                    }
                    catch { }
                    return 0;
                }

                using (EventWaitHandle showEvt = new EventWaitHandle(false, EventResetMode.AutoReset, EVENT_NAME))
                {
                    Application.Run(new SettingsAppContext(showEvt));
                }
            }
            return 0;
        }
    }
}
