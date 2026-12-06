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
    private bool _autoAttach = true;
    private bool _showInGameDeathSummary = Settings.LoadShowInGameDeathSummary();
    private string _uiLanguage = Settings.LoadUiLanguage();
    private string _uiSkin = Settings.LoadUiSkin();

    public DesktopRuntime()
    {
        DamageTypeNames.Override(_settings.AttackTypeLabels, _settings.DamageTypeLabels);
    }

    public bool AutoAttach
    {
        get => _autoAttach;
        set => _autoAttach = value;
    }

    public bool ShowInGameDeathSummary => _showInGameDeathSummary;
    public string UiLanguage => _uiLanguage;
    public string UiSkin => _uiSkin;

    // ---- 阵亡总结模型帧（与 ddh 原生模块共用 app_settings） ----
    private int _debugLog = Settings.LoadAppSettingInt(Settings.DebugLogKey, 0);
    private string _modelCam = Settings.LoadAppSettingText(Settings.ModelCamKey, "");
    private int _modelGlowSlot = Settings.LoadAppSettingInt(Settings.ModelGlowSlotKey, -1);

    public bool DebugLog => _debugLog != 0;
    public int IntervalMs => _settings.IntervalMs;
    public string ForceVersion => _settings.ForceVersion;
    public bool ReadPluginLog => _settings.ReadPluginLog;
    public string PluginLogPath => _settings.PluginLogPath;
    public string IgnoreUnitNames => _settings.IgnoreUnitNames;
    public string AllySlots => _settings.AllySlots;

    private static bool FlagOf(string key, int fallback) => Settings.LoadAppSettingInt(key, fallback) != 0;
    public bool ModelEnabled => FlagOf("model_enabled", 1);
    public bool ModelSelftest => FlagOf("model_selftest", 0);
    public bool ModelPanelTest => FlagOf("model2_panel_test", 0);
    public bool MapScan => FlagOf("map_scan", 0);
    public bool HookModel => FlagOf("hook_model", 0);
    public bool EngineProbe => FlagOf("engine_probe", 0);
    public string ModelCam => _modelCam;
    public int ModelGlowSlot => _modelGlowSlot;

    public void SaveAdvancedSettings(
        int intervalMs, bool autoAttach, string forceVersion, bool readPluginLog, string pluginLogPath,
        string ignoreUnitNames, string allySlots, bool debugLog, bool modelEnabled, bool modelSelftest,
        bool panelTest, bool mapScan, bool hookModel, bool engineProbe)
    {
        Settings.SaveAdvancedSettings(intervalMs, autoAttach, forceVersion, readPluginLog, pluginLogPath,
            ignoreUnitNames, allySlots, debugLog, modelEnabled, modelSelftest, panelTest, mapScan, hookModel, engineProbe);
        _settings.IntervalMs = Math.Clamp(intervalMs, 10, 5000);
        _settings.AutoAttach = autoAttach;
        _settings.ForceVersion = forceVersion ?? "";
        _settings.ReadPluginLog = readPluginLog;
        _settings.PluginLogPath = pluginLogPath ?? "";
        _settings.IgnoreUnitNames = ignoreUnitNames ?? "";
        _settings.AllySlots = allySlots ?? "";
        _debugLog = debugLog ? 1 : 0;
    }

    public void SaveDebugLog(bool on)
    {
        Settings.SaveAppSetting(Settings.DebugLogKey, on ? "1" : "0");
        _debugLog = on ? 1 : 0;
    }

    public void SaveModelSettings(string cam, int glowSlot)
    {
        Settings.SaveModelSettings(cam, glowSlot);
        _modelCam = Settings.NormalizeModelCam(cam);
        _modelGlowSlot = glowSlot is >= -1 and < 24 ? glowSlot : -1;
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
            AutoAttach = true,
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
