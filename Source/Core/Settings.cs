using System.Linq;
using System.Globalization;
using System.Text;

namespace War3DeathSettlement.Core;

/// <summary>
/// 旧版 ini 设置与 SQLite 用户界面的功能设置。
/// ini 继续保存轮询间隔、自动连接和进程参数；阵亡总结开关与界面语言
/// 写入 ddh-events.db 的 app_settings 表，供桌面端和 WFE 模块共同读取。
/// </summary>
public sealed class Settings
{
    public int IntervalMs = 50;
    public bool AutoAttach = true;
    public string LastProcessName = "";  // 上次成功连接/手动选中的进程名（用于放宽匹配）
    public string ForceVersion = "";     // 非空则强制用这个版本的地址表
    public bool ReadPluginLog = true;    // 读游戏内插件日志补上“伤害来源”

    /// <summary>攻击类型编号→名字（`1=普通,2=近战,3=穿刺`）；空 = 用内置表。</summary>
    public string AttackTypeLabels = "";

    /// <summary>伤害类型编号→名字（`4=普通,8=火焰,13=神圣`）；空 = 用内置表。</summary>
    public string DamageTypeLabels = "";
    public string PluginLogPath = @"C:\3rd\wc3gamesearcher\WFE\Application\Libraries\UDamageWatcher.log";

    /// <summary>
    /// 手动按名字忽略单位的默认关键字：**空**。
    /// 马甲单位不再按名字写死，而是由 ddh 对每个伤害目标实测
    /// `GetUnitAbilityLevel(handle, 'Aloc') > 0`（与 YDWE 同口径：&lt;= 0 = 普通单位，&gt; 0 = 马甲）。
    /// </summary>
    public const string DefaultIgnoreUnitNames = "";

    /// <summary>
    /// 手动按名字忽略的单位（可选，默认空 = 不按名字过滤）：名字包含任一关键字就不进死亡结算；
    /// 逗号/分号分隔。注意：这是**用户自定义**的忽略名单，不参与“马甲”判定；
    /// 马甲判定只看 Aloc（ddh flags bit0）。
    /// ini: ignore_unit_names；环境变量 DSS_IGNORE_UNIT_NAMES 可覆盖。
    /// </summary>
    public string IgnoreUnitNames = DefaultIgnoreUnitNames;

    /// <summary>
    /// 盟友玩家号（0 基，逗号/分号分隔，例如 "1,2"）。本地玩家自己的单位恒为盟友。
    /// 只影响【战场单位】的排序/颜色；中立玩家（12~15）不显示。
    /// </summary>
    public string AllySlots = "";

    /// <summary>解析 ally_slots；忽略越界/非法项。</summary>
    public HashSet<int> AllySlotSet()
    {
        var set = new HashSet<int>();
        foreach (var part in AllySlots.Split(new[] { ',', ';', ' ', '，', '；' }, StringSplitOptions.RemoveEmptyEntries))
            if (int.TryParse(part.Trim(), out int n) && n >= 0 && n < 24) set.Add(n);
        return set;
    }

    public static string DefaultPath => Path.Combine(AppContext.BaseDirectory, "War3DeathSettlement.ini");

    private const string SettingsTableSql =
        "CREATE TABLE IF NOT EXISTS app_settings(" +
        "key TEXT PRIMARY KEY," +
        "value TEXT NOT NULL" +
        ");";
    private const string ShowInGameDeathSummaryKey = "ingame_death_summary";
    private const string UiLanguageKey = "ui_language";
    private const string UiLanguageEnglishKey = "ui_language_en";
    private const string UiLanguageIdKey = "ui_language_id";
    private const string UiSkinKey = "ui_skin";
    public const string DefaultUiLanguage = "CN";
    public const string DefaultUiSkin = "ember";

    public static bool LoadShowInGameDeathSummary()
    {
        try
        {
            string path = DdhEventDb.FixedPath;
            if (!File.Exists(path) || !Sqlite.Available) return true;
            using SqliteConnection? conn = SqliteConnection.Open(path, out string openError);
            if (conn == null)
            {
                Log.Warn("读功能开关失败：" + openError);
                return true;
            }
            if (!conn.Exec(SettingsTableSql, out string schemaError))
            {
                Log.Warn("初始化功能开关表失败：" + schemaError);
                return true;
            }

            bool enabled = true;
            if (!conn.Query(
                    "SELECT value FROM app_settings WHERE key=?1;",
                    new object[] { ShowInGameDeathSummaryKey },
                    row => enabled = row.GetString(0) is "1" or "true" or "yes" or "on",
                    out string queryError) &&
                queryError.Length > 0)
            {
                Log.Warn("读功能开关失败：" + queryError);
            }
            return enabled;
        }
        catch (Exception ex)
        {
            Log.Warn("读功能开关失败：" + ex.Message);
        }
        return true;
    }

    public static string LoadUiLanguage()
    {
        try
        {
            string path = DdhEventDb.FixedPath;
            if (!File.Exists(path) || !Sqlite.Available) return DefaultUiLanguage;
            using SqliteConnection? conn = SqliteConnection.Open(path, out string openError);
            if (conn == null)
            {
                Log.Warn("读取界面语言失败：" + openError);
                return DefaultUiLanguage;
            }
            if (!conn.Exec(SettingsTableSql, out string schemaError))
            {
                Log.Warn("初始化界面语言表失败：" + schemaError);
                return DefaultUiLanguage;
            }

            string language = DefaultUiLanguage;
            if (!conn.Query(
                    "SELECT value FROM app_settings WHERE key=?1;",
                    new object[] { UiLanguageKey },
                    row => language = NormalizeLanguage(row.GetString(0)),
                    out string queryError) &&
                queryError.Length > 0)
            {
                Log.Warn("读取界面语言失败：" + queryError);
            }
            return NormalizeLanguage(language);
        }
        catch (Exception ex)
        {
            Log.Warn("读取界面语言失败：" + ex.Message);
            return DefaultUiLanguage;
        }
    }

    public static string LoadUiSkin()
    {
        try
        {
            string path = DdhEventDb.FixedPath;
            if (!File.Exists(path) || !Sqlite.Available) return DefaultUiSkin;
            using SqliteConnection? conn = SqliteConnection.Open(path, out string openError);
            if (conn == null)
            {
                Log.Warn("读取界面皮肤失败：" + openError);
                return DefaultUiSkin;
            }
            if (!conn.Exec(SettingsTableSql, out string schemaError))
            {
                Log.Warn("初始化界面皮肤表失败：" + schemaError);
                return DefaultUiSkin;
            }

            string skin = DefaultUiSkin;
            if (!conn.Query(
                    "SELECT value FROM app_settings WHERE key=?1;",
                    new object[] { UiSkinKey },
                    row => skin = NormalizeSkin(row.GetString(0)),
                    out string queryError) &&
                queryError.Length > 0)
            {
                Log.Warn("读取界面皮肤失败：" + queryError);
            }
            return NormalizeSkin(skin);
        }
        catch (Exception ex)
        {
            Log.Warn("读取界面皮肤失败：" + ex.Message);
            return DefaultUiSkin;
        }
    }

    public static void SaveUiSettings(
        bool showInGameDeathSummary,
        string language,
        string skin)
    {
        string path = DdhEventDb.FixedPath;
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        using SqliteConnection? conn = SqliteConnection.Open(path, out string openError)
            ?? throw new InvalidOperationException(openError);
        if (!conn.Exec(SettingsTableSql, out string schemaError))
            throw new InvalidOperationException(schemaError);
        if (!conn.Begin(out string beginError))
            throw new InvalidOperationException(beginError);

        try
        {
            if (!conn.Execute(
                    "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                    "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                    new object[]
                    {
                        ShowInGameDeathSummaryKey,
                        showInGameDeathSummary ? "1" : "0",
                    },
                    out string summaryError))
                throw new InvalidOperationException(summaryError);
            if (!conn.Execute(
                    "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                    "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                    new object[] { UiLanguageKey, NormalizeLanguage(language) },
                    out string languageError))
                throw new InvalidOperationException(languageError);
            if (!conn.Execute(
                    "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                    "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                    new object[]
                    {
                        UiLanguageEnglishKey,
                        NormalizeLanguage(language) == "EN" ? "1" : "0",
                    },
                    out string languageEnglishError))
                throw new InvalidOperationException(languageEnglishError);
            if (!conn.Execute(
                    "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                    "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                    new object[]
                    {
                        UiLanguageIdKey,
                        LanguageId(NormalizeLanguage(language)).ToString(),
                    },
                    out string languageIdError))
                throw new InvalidOperationException(languageIdError);
            if (!conn.Execute(
                    "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                    "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                    new object[] { UiSkinKey, NormalizeSkin(skin) },
                    out string skinError))
                throw new InvalidOperationException(skinError);
            if (!conn.Commit(out string commitError))
                throw new InvalidOperationException(commitError);
        }
        catch
        {
            conn.Rollback();
            throw;
        }
    }

    // ===== 阵亡总结模型帧（与 ddh 原生模块共用 app_settings） =====
    public const string ModelCamKey = "model_cam";
    public const string ModelApiModeKey = "model_api_mode";
    public const string ModelApiA3Key = "model_api_a3";
    public const string ModelApiA4Key = "model_api_a4";
    public const string ModelTexIndexKey = "model_tex_index";
    public const string DebugLogKey = "debug_log";
    public const string DebugEnabledKey = "debug_enabled";
    public const string HotkeyTildeKey = "hotkey_tilde";
    public const string HotkeyRecordKey = "hotkey_record";
    public const string HotkeyCancelKey = "hotkey_cancel";
    public const string HotkeyQueryKey = "hotkey_query";
    public const string HotkeySelftestKey = "hotkey_selftest";
    public const string SummaryNameModeKey = "summary_name_mode";

    public const string DefaultSummaryNameMode = "player";
    public const string DefaultHotkeyTilde = "~";
    public const string DefaultHotkeyRecord = "ctrl+alt+r";
    public const string DefaultHotkeyCancel = "ctrl+alt+s";
    public const string DefaultHotkeyQuery = "ctrl+alt+q";
    public const string DefaultHotkeySelftest = "ctrl+alt+m";


    /* 不再内置相机数值：空串表示“不覆盖”，由 ddh 用模型自带相机（model_cam_auto=1）。 */
    public const string DefaultModelCam = "";

    public static string LoadAppSettingText(string key, string fallback)
    {
        try
        {
            string path = DdhEventDb.FixedPath;
            if (!File.Exists(path) || !Sqlite.Available) return fallback;
            using SqliteConnection? conn = SqliteConnection.Open(path, out _);
            if (conn == null) return fallback;
            string value = fallback;
            conn.Query("SELECT value FROM app_settings WHERE key=?1;",
                new object[] { key },
                row => value = row.GetString(0),
                out _);
            return string.IsNullOrWhiteSpace(value) ? fallback : value;
        }
        catch (Exception ex)
        {
            Log.Warn("读取 app_settings 失败：" + ex.Message);
            return fallback;
        }
    }

    public static int LoadAppSettingInt(string key, int fallback)
    {
        string text = LoadAppSettingText(key, fallback.ToString(CultureInfo.InvariantCulture));
        return int.TryParse(text, NumberStyles.Integer, CultureInfo.InvariantCulture, out int v) ? v : fallback;
    }

    /// <summary>写单个 app_settings 键（配置统一存 SQLite）。</summary>
    public static void SaveAppSetting(string key, string value)
    {
        try
        {
            string path = DdhEventDb.FixedPath;
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            using SqliteConnection? conn = SqliteConnection.Open(path, out string openError)
                ?? throw new InvalidOperationException(openError);
            if (!conn.Exec(SettingsTableSql, out string schemaError))
                throw new InvalidOperationException(schemaError);
            if (!conn.Execute(
                    "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                    "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                    new object[] { key, value },
                    out string err))
                throw new InvalidOperationException(err);
        }
        catch (Exception ex)
        {
            Log.Warn("写配置失败：" + key + " " + ex.Message);
        }
    }

    /// <summary>保存高级/调试配置（全部写 app_settings）。</summary>
    public static void SaveAdvancedSettings(
        bool debugEnabled, bool debugLog, bool modelEnabled, bool modelSelftest,
        bool panelTest, bool mapScan, bool hookModel, bool engineProbe)
    {
        SaveAppSetting(DebugEnabledKey, debugEnabled ? "1" : "0");
        SaveAppSetting(DebugLogKey, debugLog ? "1" : "0");
        SaveAppSetting("model_enabled", modelEnabled ? "1" : "0");
        SaveAppSetting("model_selftest", modelSelftest ? "1" : "0");
        SaveAppSetting("model2_panel_test", panelTest ? "1" : "0");
        SaveAppSetting("map_scan", mapScan ? "1" : "0");
        SaveAppSetting("hook_model", hookModel ? "1" : "0");
        SaveAppSetting("engine_probe", engineProbe ? "1" : "0");
    }

    public static string NormalizeHotkey(string value, string fallback)
    {
        string text = (value ?? "").Trim().ToLowerInvariant().Replace(" ", "");
        return text.Length == 0 ? fallback : text;
    }

    /// <summary>保存改键配置（字符串格式如 "~" / "ctrl+alt+r"）。</summary>
    public static void SaveHotkeySettings(
        string tilde, string record, string cancel, string query, string selftest)
    {
        SaveAppSetting(HotkeyTildeKey, NormalizeHotkey(tilde, DefaultHotkeyTilde));
        SaveAppSetting(HotkeyRecordKey, NormalizeHotkey(record, DefaultHotkeyRecord));
        SaveAppSetting(HotkeyCancelKey, NormalizeHotkey(cancel, DefaultHotkeyCancel));
        SaveAppSetting(HotkeyQueryKey, NormalizeHotkey(query, DefaultHotkeyQuery));
        SaveAppSetting(HotkeySelftestKey, NormalizeHotkey(selftest, DefaultHotkeySelftest));
    }

    /// <summary>伤害总结名称来源：player=玩家昵称（默认），hero=玩家第一个英雄。</summary>
    public static string NormalizeSummaryNameMode(string? value)
    {
        return string.Equals((value ?? "").Trim(), "hero", StringComparison.OrdinalIgnoreCase)
            ? "hero" : DefaultSummaryNameMode;
    }

    public static void SaveSummaryNameMode(string mode)
    {
        SaveAppSetting(SummaryNameModeKey, NormalizeSummaryNameMode(mode));
    }


    /// <summary>保存模型帧配置：相机串。</summary>
    public static void SaveModelSettings(string cam)
    {
        string path = DdhEventDb.FixedPath;
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        using SqliteConnection? conn = SqliteConnection.Open(path, out string openError)
            ?? throw new InvalidOperationException(openError);
        if (!conn.Exec(SettingsTableSql, out string schemaError))
            throw new InvalidOperationException(schemaError);
        if (!conn.Begin(out string beginError))
            throw new InvalidOperationException(beginError);
        try
        {
            void Put(string key, string value)
            {
                if (!conn.Execute(
                        "INSERT INTO app_settings(key,value) VALUES(?1,?2) " +
                        "ON CONFLICT(key) DO UPDATE SET value=excluded.value;",
                        new object[] { key, value },
                        out string err))
                    throw new InvalidOperationException(err);
            }
            Put(ModelCamKey, NormalizeModelCam(cam));
            if (!conn.Commit(out string commitError))
                throw new InvalidOperationException(commitError);
        }
        catch
        {
            conn.Rollback();
            throw;
        }
    }

    /// <summary>校验相机串：必须是 7 个能解析的数，否则回落默认值。</summary>
    public static string NormalizeModelCam(string? cam)
    {
        var parts = (cam ?? "").Split(new[] { ' ', '\t', ',' }, StringSplitOptions.RemoveEmptyEntries);
        if (parts.Length == 0) return DefaultModelCam;        /* 留空 = 用默认相机 */
        if (parts.Length == 7 && parts.All(p => double.TryParse(p, NumberStyles.Float, CultureInfo.InvariantCulture, out _)))
            return string.Join(" ", parts);
        return DefaultModelCam;                               /* 非法输入按默认处理 */
    }


    public static void SaveShowInGameDeathSummary(bool enabled)
    {
        SaveUiSettings(enabled, LoadUiLanguage(), LoadUiSkin());
    }

    private static string NormalizeLanguage(string? language)
    {
        string value = (language ?? "").Trim().ToUpperInvariant();
        return value switch
        {
            "EN" or "EN-US" => "EN",
            "RU" => "RU",
            "SE" or "SV" => "SE",
            "DE" => "DE",
            "VN" or "VI" => "VN",
            "CN" or "ZH-CN" or "ZH" => "CN",
            "KR" or "KO" => "KR",
            "ES" => "ES",
            "PT" => "PT",
            _ => DefaultUiLanguage,
        };
    }

    private static int LanguageId(string language)
    {
        return language switch
        {
            "EN" => 1,
            "RU" => 2,
            "SE" => 3,
            "DE" => 4,
            "VN" => 5,
            "CN" => 0,
            "KR" => 6,
            "ES" => 7,
            "PT" => 8,
            _ => 0,
        };
    }

    private static string NormalizeSkin(string? skin)
    {
        return (skin ?? "").Trim().ToLowerInvariant() switch
        {
            "frost" => "frost",
            "crimson" => "crimson",
            "jade" => "jade",
            _ => DefaultUiSkin,
        };
    }

    public static Settings Load(string? path = null)
    {
        var s = new Settings();
        try
        {
            path ??= DefaultPath;
            // 环境变量先读出来：即使没有 ini 也要能覆盖（自动化测试就是靠它）。
            var envIgnoreNames = Environment.GetEnvironmentVariable("DSS_IGNORE_UNIT_NAMES");
            if (envIgnoreNames != null) s.IgnoreUnitNames = envIgnoreNames;
            if (!File.Exists(path)) return s;
            foreach (var raw in File.ReadAllLines(path, Encoding.UTF8))
            {
                var line = raw.Trim();
                if (line.Length == 0 || line.StartsWith(';') || line.StartsWith('#')) continue;
                int eq = line.IndexOf('=');
                if (eq <= 0) continue;
                string k = line[..eq].Trim().ToLowerInvariant();
                string v = line[(eq + 1)..].Trim();
                switch (k)
                {
                    case "interval_ms": if (int.TryParse(v, out int iv)) s.IntervalMs = Math.Clamp(iv, 10, 5000); break;
                    // 老 ini 里已废弃的深扫配置项：落到 default 被静默忽略，不报错、也不再写回。
                    case "auto_attach": s.AutoAttach = v is "1" or "true" or "yes"; break;
                    case "last_process_name": s.LastProcessName = v; break;
                    case "force_version": s.ForceVersion = v; break;
                    case "read_plugin_log": s.ReadPluginLog = v is "1" or "true" or "yes"; break;
                    case "plugin_log_path": if (v.Length > 0) s.PluginLogPath = v; break;
                case "atype_labels": s.AttackTypeLabels = v; break;
                case "dtype_labels": s.DamageTypeLabels = v; break;
                case "ignore_unit_names": s.IgnoreUnitNames = v; break;
                case "ally_slots": s.AllySlots = v; break;
                }
            }

            // 环境变量优先于 ini（没有 ini 时前面已经生效，这里再覆盖一次，避免被 ini 里的值盖掉）
            if (envIgnoreNames != null) s.IgnoreUnitNames = envIgnoreNames;
        }
        catch (Exception ex) { Log.Warn("读设置失败：" + ex.Message); }
            // SQLite 优先：ini 只作为迁移来源，读到的值再被 app_settings 覆盖。
            s.IntervalMs = Math.Clamp(LoadAppSettingInt("interval_ms", s.IntervalMs), 10, 5000);
            s.AutoAttach = LoadAppSettingInt("auto_attach", s.AutoAttach ? 1 : 0) != 0;
            s.LastProcessName = LoadAppSettingText("last_process_name", s.LastProcessName);
            s.ForceVersion = LoadAppSettingText("force_version", s.ForceVersion);
            s.ReadPluginLog = LoadAppSettingInt("read_plugin_log", s.ReadPluginLog ? 1 : 0) != 0;
            s.PluginLogPath = LoadAppSettingText("plugin_log_path", s.PluginLogPath);
            s.AttackTypeLabels = LoadAppSettingText("atype_labels", s.AttackTypeLabels);
            s.DamageTypeLabels = LoadAppSettingText("dtype_labels", s.DamageTypeLabels);
            s.IgnoreUnitNames = LoadAppSettingText("ignore_unit_names", s.IgnoreUnitNames);
            s.AllySlots = LoadAppSettingText("ally_slots", s.AllySlots);
        return s;
    }

    public void Save(string? path = null)
    {
        // 配置统一写 SQLite（app_settings）；ini 不再回写，仅保留旧文件用于迁移。
        SaveAppSetting("interval_ms", Math.Clamp(IntervalMs, 10, 5000).ToString(CultureInfo.InvariantCulture));
        SaveAppSetting("auto_attach", AutoAttach ? "1" : "0");
        SaveAppSetting("last_process_name", LastProcessName ?? "");
        SaveAppSetting("force_version", ForceVersion ?? "");
        SaveAppSetting("read_plugin_log", ReadPluginLog ? "1" : "0");
        SaveAppSetting("plugin_log_path", PluginLogPath ?? "");
        SaveAppSetting("atype_labels", AttackTypeLabels ?? "");
        SaveAppSetting("dtype_labels", DamageTypeLabels ?? "");
        SaveAppSetting("ignore_unit_names", IgnoreUnitNames ?? "");
        SaveAppSetting("ally_slots", AllySlots ?? "");
    }

#if !DESKTOP_READONLY
    public AttachOptions ToAttach() =>
        new(null, string.IsNullOrWhiteSpace(LastProcessName) ? null : LastProcessName,
            string.IsNullOrWhiteSpace(ForceVersion) ? null : ForceVersion);
#endif
}


