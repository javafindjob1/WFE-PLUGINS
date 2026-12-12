using War3DeathSettlement.Core;

namespace War3DeathSettlement.Desktop;

internal static class Program
{
    private static Mutex? _singleInstance;

    [STAThread]
    private static void Main(string[] args)
    {
        Environment.SetEnvironmentVariable(
            "WEBVIEW2_DEFAULT_BACKGROUND_COLOR",
            "FF11120F");
        AssemblyProbe.Ensure();
        Log.Init();
        ApplicationConfiguration.Initialize();

        _singleInstance = new Mutex(
            true,
            @"Local\War3DeathSettlement.VueDesktop.SingleInstance",
            out bool createdNew);
        if (!createdNew)
        {
            MessageBox.Show(
                "魔兽死亡结算已经在运行。\n\n请切换到已打开的窗口。",
                "War3DeathSettlement",
                MessageBoxButtons.OK,
                MessageBoxIcon.Information);
            return;
        }

        Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
        Application.ThreadException += (_, e) =>
        {
            Log.Error("Vue 桌面壳界面异常：" + e.Exception);
            MessageBox.Show(
                "界面发生错误。\n\n" + e.Exception.Message,
                "War3DeathSettlement",
                MessageBoxButtons.OK,
                MessageBoxIcon.Warning);
        };

        try
        {
            bool preferNative =
                string.Equals(Environment.GetEnvironmentVariable("DSS_DESKTOP_NATIVE"), "1",
                    StringComparison.Ordinal) ||
                Array.Exists(args, a => string.Equals(a, "--native", StringComparison.OrdinalIgnoreCase));
            Application.Run(new StartupContext(preferNative));
        }
        catch (Exception ex)
        {
            Log.Error("桌面程序启动失败：" + ex);
            MessageBox.Show(ex.ToString(), "War3DeathSettlement 启动失败",
                MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
        finally
        {
            try { _singleInstance.ReleaseMutex(); } catch { }
            _singleInstance.Dispose();
        }
    }
}

internal sealed class StartupContext : ApplicationContext
{
    private readonly StartupSplashForm _splash = new();
    private readonly DesktopWindow _main = new()
    {
        StartPosition = FormStartPosition.Manual,
        ShowInTaskbar = false,
    };
    private NativeDesktopForm? _native;
    private bool _shown;

    public StartupContext(bool preferNative = false)
    {
        if (preferNative)
        {
            _native = new NativeDesktopForm("已按 --native 使用原生界面。");
            MainForm = _native;
            _native.Show();
            return;
        }

        MainForm = _main;
        _main.Ready += ShowMainWindow;
        _main.WebViewUnavailable += OnWebViewUnavailable;
        _main.FormClosed += (_, _) =>
        {
            if (!_splash.IsDisposed) _splash.Close();
        };
        _splash.Show();
        _ = _main.Handle;
    }

    private void OnWebViewUnavailable(Exception ex)
    {
        if (_native is not null) return;
        _native = new NativeDesktopForm("WebView2 不可用，已切换到原生界面。\n" + ex.Message);
        MainForm = _native;
        _native.Show();
        _native.BringToFront();
        _native.Activate();
        if (!_splash.IsDisposed) _splash.Close();
    }

    private void ShowMainWindow()
    {
        if (_shown || _native is not null) return;
        _shown = true;

        _main.MinimumSize = new Size(980, 620);
        _main.Size = new Size(1360, 860);
        Rectangle area = Screen.PrimaryScreen?.WorkingArea ?? Screen.GetWorkingArea(_main);
        _main.Location = new Point(
            area.Left + Math.Max(0, (area.Width - _main.Width) / 2),
            area.Top + Math.Max(0, (area.Height - _main.Height) / 2));
        _main.ShowInTaskbar = true;
        _main.ShowAfterReady();
        _main.BringToFront();
        _main.Activate();
        _splash.Close();
    }
}

internal sealed class StartupSplashForm : Form
{
    public StartupSplashForm()
    {
        Width = 420;
        Height = 176;
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.CenterScreen;
        TopMost = true;
        ShowInTaskbar = false;
        BackColor = Color.FromArgb(17, 18, 15);

        Controls.Add(new Panel
        {
            Dock = DockStyle.Top,
            Height = 3,
            BackColor = Color.FromArgb(201, 160, 74),
        });

        Icon? appIcon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        if (appIcon is not null)
        {
            Icon = appIcon;
            Controls.Add(new PictureBox
            {
                Location = new Point(30, 44),
                Size = new Size(72, 72),
                SizeMode = PictureBoxSizeMode.Zoom,
                Image = appIcon.ToBitmap(),
                BackColor = Color.Transparent,
            });
        }

        Controls.Add(new Label
        {
            AutoSize = true,
            Location = new Point(124, 48),
            Text = "魔兽死亡结算",
            ForeColor = Color.FromArgb(238, 226, 195),
            Font = new Font("Microsoft YaHei UI", 18.0f, FontStyle.Bold),
        });
        Controls.Add(new Label
        {
            AutoSize = true,
            Location = new Point(126, 102),
            Text = "正在加载伤害数据…",
            ForeColor = Color.FromArgb(164, 158, 142),
            Font = new Font("Microsoft YaHei UI", 10.0f),
        });
    }
}
