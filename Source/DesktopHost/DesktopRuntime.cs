using System.Diagnostics;
using System.Reflection;
using DdhWebHost;
using War3DeathSettlement.Core;

namespace War3DeathSettlement.Desktop;

/// <summary>
/// Desktop data source is SQLite only. It never opens the game process,
/// requests CUnit attributes, injects code, or creates shared memory.
/// </summary>
internal sealed class DesktopRuntime : IDisposable
{
    private readonly Settings _settings = Settings.Load();
    private bool _showInGameDeathSummary = Settings.LoadShowInGameDeathSummary();
    private string _uiLanguage = Settings.LoadUiLanguage();
    private string _uiSkin = Settings.LoadUiSkin();

    public DesktopRuntime()
    {
        DamageTypeNames.Override(_settings.AttackTypeLabels, _settings.DamageTypeLabels);
    }

    public bool ShowInGameDeathSummary => _showInGameDeathSummary;
    public string UiLanguage => _uiLanguage;
    public string UiSkin => _uiSkin;

    // ---- 阵亡总结模型帧（与 ddh 原生模块共用 app_settings） ----
    private int _debugLog = Settings.LoadAppSettingInt(Settings.DebugLogKey, 0);
    private bool _debugEnabled = Settings.LoadAppSettingInt(Settings.DebugEnabledKey, 0) != 0;
    private string _modelCam = Settings.LoadAppSettingText(Settings.ModelCamKey, "");
    private string _hotkeyTilde = Settings.LoadAppSettingText(Settings.HotkeyTildeKey, Settings.DefaultHotkeyTilde);
    private string _hotkeyRecord = Settings.LoadAppSettingText(Settings.HotkeyRecordKey, Settings.DefaultHotkeyRecord);
    private string _hotkeyCancel = Settings.LoadAppSettingText(Settings.HotkeyCancelKey, Settings.DefaultHotkeyCancel);
    private string _hotkeyQuery = Settings.LoadAppSettingText(Settings.HotkeyQueryKey, Settings.DefaultHotkeyQuery);
    private string _hotkeySelftest = Settings.LoadAppSettingText(Settings.HotkeySelftestKey, Settings.DefaultHotkeySelftest);
    private string _summaryNameMode = Settings.NormalizeSummaryNameMode(
        Settings.LoadAppSettingText(Settings.SummaryNameModeKey, Settings.DefaultSummaryNameMode));

    public bool DebugLog => _debugLog != 0;
    public bool DebugEnabled => _debugEnabled;

    private static bool FlagOf(string key, int fallback) => Settings.LoadAppSettingInt(key, fallback) != 0;
    public bool ModelEnabled => FlagOf("model_enabled", 1);
    public bool ModelSelftest => FlagOf("model_selftest", 0);
    public bool ModelPanelTest => FlagOf("model2_panel_test", 0);
    public bool MapScan => FlagOf("map_scan", 0);
    public bool HookModel => FlagOf("hook_model", 0);
    public bool EngineProbe => FlagOf("engine_probe", 0);
    public string ModelCam => _modelCam;
    public string HotkeyTilde => _hotkeyTilde;
    public string HotkeyRecord => _hotkeyRecord;
    public string HotkeyCancel => _hotkeyCancel;
    public string HotkeyQuery => _hotkeyQuery;
    public string HotkeySelftest => _hotkeySelftest;
    public string SummaryNameMode => _summaryNameMode;

    public void SaveAdvancedSettings(
        bool debugEnabled, bool debugLog, bool modelEnabled, bool modelSelftest,
        bool panelTest, bool mapScan, bool hookModel, bool engineProbe)
    {
        Settings.SaveAdvancedSettings(debugEnabled, debugLog, modelEnabled, modelSelftest,
            panelTest, mapScan, hookModel, engineProbe);
        _debugEnabled = debugEnabled;
        _debugLog = debugLog ? 1 : 0;
    }

    public void SaveHotkeySettings(string tilde, string record, string cancel, string query, string selftest)
    {
        Settings.SaveHotkeySettings(tilde, record, cancel, query, selftest);
        _hotkeyTilde = Settings.NormalizeHotkey(tilde, Settings.DefaultHotkeyTilde);
        _hotkeyRecord = Settings.NormalizeHotkey(record, Settings.DefaultHotkeyRecord);
        _hotkeyCancel = Settings.NormalizeHotkey(cancel, Settings.DefaultHotkeyCancel);
        _hotkeyQuery = Settings.NormalizeHotkey(query, Settings.DefaultHotkeyQuery);
        _hotkeySelftest = Settings.NormalizeHotkey(selftest, Settings.DefaultHotkeySelftest);
    }

    public void SaveSummaryNameMode(string mode)
    {
        Settings.SaveSummaryNameMode(mode);
        _summaryNameMode = Settings.NormalizeSummaryNameMode(mode);
    }

    public void SaveDebugLog(bool on)
    {
        Settings.SaveAppSetting(Settings.DebugLogKey, on ? "1" : "0");
        _debugLog = on ? 1 : 0;
    }

    public void SaveModelSettings(string cam)
    {
        Settings.SaveModelSettings(cam);
        _modelCam = Settings.NormalizeModelCam(cam);
    }

    public void SaveUiSettings(bool showInGameDeathSummary, string language, string skin)
    {
        Settings.SaveUiSettings(showInGameDeathSummary, language, skin);
        _showInGameDeathSummary = showInGameDeathSummary;
        _uiLanguage = (language ?? "").Trim().ToUpperInvariant() switch
        {
            "ZH-CN" or "ZH" => "CN",
            "EN-US" => "EN",
            "SV" => "SE",
            "VI" => "VN",
            "KO" => "KR",
            var value when value is "EN" or "RU" or "SE" or "DE" or "VN" or "CN" or "KR" or "ES" or "PT"
                => value,
            _ => Settings.DefaultUiLanguage,
        };
        _uiSkin = (skin ?? "").Trim().ToLowerInvariant() switch
        {
            "frost" => "frost",
            "crimson" => "crimson",
            "jade" => "jade",
            _ => Settings.DefaultUiSkin,
        };
    }

    public SettlementSnapshot BuildLiveSnapshot()
    {
        int pid = FindGamePid();
        SettlementSnapshot snapshot = SnapshotReader.Read(DdhEventDb.FixedPath, pid, "");
        snapshot.Pid = pid;
        snapshot.Desktop = BuildDesktopState(snapshot, pid, "live");
        return snapshot;
    }

    public SettlementSnapshot BuildHistorySnapshot(string sessionId)
    {
        SettlementSnapshot snapshot = SnapshotReader.Read(
            DdhEventDb.FixedPath,
            0,
            sessionId);
        snapshot.Desktop = BuildDesktopState(snapshot, 0, "history");
        snapshot.Desktop.SourceLabel = "历史会话 · " + sessionId;
        snapshot.Desktop.Status = snapshot.MapName.Length > 0
            ? "正在查看历史：" + snapshot.MapName
            : "正在查看历史会话";
        return snapshot;
    }

    public List<HistoryFileInfo> ListHistory() =>
        DdhHistoryReader.List(DdhEventDb.FixedPath);

    private static DesktopState BuildDesktopState(
        SettlementSnapshot snapshot,
        int pid,
        string mode)
    {
        bool hasSession = snapshot.SessionId.Length > 0;
        return new DesktopState
        {
            Mode = mode,
            AppVersion = Assembly.GetExecutingAssembly().GetName().Version?.ToString(3) ?? "2.0.1",
            BuildTime = BuildTime(),
            Connected = hasSession,
            Ready = hasSession,
            Pid = pid,
            SessionId = snapshot.SessionId,
            Status = hasSession
                ? "WFE SQLite 已连接"
                : File.Exists(DdhEventDb.FixedPath)
                    ? "等待 WFE 写入当前对局"
                    : "等待 WFE 生成 SQLite",
            HookStatus = hasSession ? "WFE 采集数据" : "等待 WFE",
            HookAttached = hasSession,
            SelfIntegrity = "",
            GameIntegrity = "",
            ScanCount = 0,
            DatabasePath = DdhEventDb.FixedPath,
            SourceLabel = "WFE SQLite 数据",
        };
    }

    private static int FindGamePid()
    {
        try
        {
            return Process.GetProcessesByName("War3")
                .Select(x => x.Id)
                .FirstOrDefault();
        }
        catch
        {
            return 0;
        }
    }

    private static string BuildTime()
    {
        try
        {
            string path = Environment.ProcessPath ?? "";
            return path.Length > 0
                ? File.GetLastWriteTime(path).ToString("yyyy-MM-dd HH:mm:ss")
                : "";
        }
        catch
        {
            return "";
        }
    }

    public void Dispose()
    {
    }
}
