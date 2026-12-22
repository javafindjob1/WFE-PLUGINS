/* In-game native damage summary chart.
   This module is called only from DDH_WM_DAMAGE_DEFERRED, after the damage hook
   has returned. It creates local CTextFrame/CBackdropFrame objects only. */

#define DDH_SUMMARY_CHART_SECONDS 10
#define DDH_SUMMARY_CHART_TYPES   4
#define DDH_SUMMARY_CHART_MAX_SRC 8
#define DDH_SUMMARY_CHART_MAX_SEG 16
#define DDH_SUMMARY_CHART_BAR_MAX 104
#define DDH_SUMMARY_CHART_TEXT_MAX 64
#define DDH_SUMMARY_CHART_TIMER 0xDDF1u
#define DDH_SUMMARY_MODEL_TIMER 0xDDF6u
#define DDH_UI_LAYOUT_SUB 0xB4u

typedef uint32_t (__fastcall *fn_ddh_summary_getgame_t)(uint32_t, uint32_t);
typedef uint32_t (__fastcall *fn_ddh_summary_create_text_t)(uint32_t, uint32_t, uint32_t);
typedef uint32_t (__fastcall *fn_ddh_summary_create_backdrop_t)(uint32_t, uint32_t, uint32_t);
typedef void (__fastcall *fn_ddh_summary_set_font_t)(void*, void*, const char*, float, uint32_t);
typedef void (__fastcall *fn_ddh_summary_set_fontflags_t)(void*, void*, uint32_t);
typedef void (__fastcall *fn_ddh_summary_set_text_t)(void*, void*, const char*);
typedef void (__fastcall *fn_ddh_summary_set_color_t)(void*, void*, const uint32_t*);
typedef void (__fastcall *fn_ddh_summary_setpoint_t)(void*, void*, uint32_t, uint32_t, uint32_t, float, float, uint32_t);
typedef void (__fastcall *fn_ddh_summary_setbackdrop_t)(void*, void*, const char*, uint32_t, uint32_t, const char*, uint32_t);

static uint32_t g_ddhSummaryGetGame = 0;
static uint32_t g_ddhSummaryCreateText = 0;
static uint32_t g_ddhSummaryCreateBackdrop = 0;
static uint32_t g_ddhSummarySetFont = 0;
static uint32_t g_ddhSummarySetFontFlags = 0;
static uint32_t g_ddhSummarySetText = 0;
static uint32_t g_ddhSummarySetColor = 0;
static uint32_t g_ddhSummarySetPoint = 0;
static uint32_t g_ddhSummarySetBackdrop = 0;
static volatile LONG g_ddhSummaryUiInit = 0;

struct DdhSummaryChartSeg
{
    uint8_t type;
    uint8_t src;
    uint16_t pad;
    float amount;
};

struct DdhSummaryChartSrc
{
    uint32_t addr;
    uint32_t code;
    float total;
    char label[64];
};

static struct
{
    int valid;
    uint32_t victim;
    uint32_t victimCode;
    uint32_t endTick;
    uint32_t endGameSec;
    int gameClockValid;
    uint32_t fatalSource;
    uint32_t fatalCode;
    uint32_t fatalOwnerPid;   /* 伤害发生瞬间抓的击杀者玩家槽位，0xFFFFFFFF 表示未知 */
    char fatalName[64];
    float total[DDH_SUMMARY_CHART_SECONDS];
    float maxTotal;
    int sourceCount;
    DdhSummaryChartSrc source[DDH_SUMMARY_CHART_MAX_SRC];
    int segCount[DDH_SUMMARY_CHART_SECONDS];
    DdhSummaryChartSeg seg[DDH_SUMMARY_CHART_SECONDS][DDH_SUMMARY_CHART_MAX_SEG];
} g_ddhSummaryChart;

static uint32_t g_ddhSummaryUi = 0;
static uint32_t g_ddhSummaryBg = 0;
static volatile LONG g_ddhSummaryCollapsed = 1;
static int g_ddhSummaryThemeIndex = -1;
static uint32_t g_ddhSummaryBars[DDH_SUMMARY_CHART_BAR_MAX];
static char g_ddhSummaryBarTex[DDH_SUMMARY_CHART_BAR_MAX][64];
static uint32_t g_ddhSummaryTexts[DDH_SUMMARY_CHART_TEXT_MAX];

/* ---- 单位图标 hover：记录本次渲染的图标矩形和单位名，鼠标移动时显示金色名称 ---- */
#define DDH_SUMMARY_HOVER_MAX 16
#define DDH_SUMMARY_HOVER_TEXT_SLOT 63
typedef struct
{
    float x0, y0, x1, y1;
    char name[64];
} DdhSummaryHoverEntry;
static DdhSummaryHoverEntry g_ddhSummaryHover[DDH_SUMMARY_HOVER_MAX];
static int g_ddhSummaryHoverCount = 0;
static int g_ddhSummaryHoverHit = -1;
/* ---- KKWE 阵亡总结 3D 击杀者模型（可选增强，默认关闭） ----
   唯一链路：DzCreateFrameByTagName("MODEL", ...) -> SetPoint/SetSize/Show -> SetModel2 */
#ifndef DDH_CHART_3D_ENABLED
#define DDH_CHART_3D_ENABLED 1   /* 启用 3D 模型帧（相机按模型 CAMS 读取） */
#endif
static uint32_t       g_ddhSummaryModel2Frame    = 0;
static uint32_t       g_ddhSummaryModel2Code     = 0;
static uint32_t       g_ddhNatDzSetModel2        = 0;
static uint32_t       g_ddhNatDzCreateFrameByTag = 0;
static uint32_t       g_ddhNatDzGetGameUI        = 0;
static uint32_t       g_ddhNatDzSetPoint         = 0;
static uint32_t       g_ddhNatDzSetSize          = 0;
static uint32_t       g_ddhNatDzFrameShow        = 0;
static uint32_t       g_ddhNatDzLoadToc          = 0;
static uint32_t       g_ddhNatDzIsVisible        = 0;
static uint32_t       g_ddhNatDzModelCamSrc      = 0;
static uint32_t       g_ddhNatDzModelCamTgt      = 0;
static uint32_t       g_ddhNatDzModelPos         = 0;
static uint32_t       g_ddhNatDzModelSize        = 0;
static uint32_t       g_ddhModelPanel           = 0;
static uint32_t       g_ddhModel2Ctrl          = 0;
static int            g_ddhModel2TexTheme    = -1;
/* 缩版放大：不改模型大小，按 4.0 倍把相机源点拉近目标点，保持取景中心不偏移。
   基础相机在应用配置时记录；camZoomState 记录当前布局（-1 未应用，0 展开，1 缩版）。 */
static float          g_ddhModel2BaseCamSrc[3] = { 0.0f, 0.0f, 0.0f };
static float          g_ddhModel2BaseCamTgt[3] = { 0.0f, 0.0f, 0.0f };
static int            g_ddhModel2CamZoomState  = -1;
#define DDH_MODEL2_COLLAPSED_ZOOM 1.0f   /* 不放大：用模型自带 CAMS 原样取景 */

/* 相机配置也放 SQLite：键 model_cam，值是一行 7 个数
   "srcx srcy srcz tgtx tgty tgtz size"（和原来的 ddh_model_cam.txt 格式一致）。 */
static int DdhModel2ReadCam(float* out7)
{
    if (!out7) return 0;
    static DWORD last = 0;
    static char text[160] = { 0 };
    static int parsed = 0;
    static float v[7] = { 0 };
    const DWORD now = GetTickCount();
    if (last == 0 || now - last > 1000)
    {
        last = now;
        char buf[160] = { 0 };
        if (DdhDbReadAppSettingText("model_cam", buf, sizeof(buf)))
        {
            strncpy_s(text, sizeof(text), buf, _TRUNCATE);
            float t[7] = { 0 };
            const int n = sscanf_s(text, "%f %f %f %f %f %f %f",
                                   &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6]);
            parsed = (n == 7);
            if (parsed) { for (int i = 0; i < 7; ++i) v[i] = t[i]; }
        }
        else
        {
            parsed = 0;
        }
    }
    if (!parsed) return 0;
    for (int i = 0; i < 7; ++i) out7[i] = v[i];
    return 1;
}
static float          g_ddhCamCfg[7]           = { 0 };



/* ---- 模型帧配置：统一放 SQLite 的 app_settings 表（DLL 已在用同一个库），
   键： model_cam (相机一行 7 个数) */
static int DdhModelCfgInt(const char* key, int def)
{
    if (!key || !key[0]) return def;
    return DdhDbReadAppSettingInt(key, def);
}




/* 是否按已加载模型对象内存里的相机取景（默认开启，不读物理文件）。 */
static int DdhModel2ReadCamAuto(void)
{
    static DWORD last = 0;
    static int v = 0;
    const DWORD now = GetTickCount();
    if (last == 0 || now - last > 1000) { last = now; v = DdhModelCfgInt("model_cam_auto", 1); }
    return v ? 1 : 0;
}
static int            g_ddhCamCfgValid         = 0;
static uint32_t       g_ddhCamCfgCode          = 0;
static uint32_t       g_ddhModel2ParamsCode  = 0;
static uint32_t       g_ddhModel2Color       = 0xFFFFFFFFu;
static int            g_ddhModel2NeedReshow   = 0;
static volatile LONG  g_ddhSummaryInRender  = 0;   /* 渲染重入保护：引擎布局回调会同步回到渲染，递归会栈溢出 */
static int            g_ddhModel2Visible      = 0;   /* 模型当前是否已显示（渲染只读它，不再碰帧） */
static char           g_ddhModel2ModelPath[160] = { 0 };
static uint32_t       g_ddhNatDzAddModel         = 0;
static uint32_t       g_ddhNatDzSetAllPoints      = 0;
static uint32_t       g_ddhNatDzSetTexture        = 0;
static uint32_t       g_ddhNatDzSetAlpha        = 0;
static uint32_t       g_ddhNatDzModelScale     = 0;
static uint32_t       g_ddhNatDzGetPortrait   = 0;
static uint32_t       g_ddhNatDzModelColor    = 0;
static uint32_t       g_ddhNatDzModelTex      = 0;
static uint32_t       g_ddhNatDzModelWideScreen = 0;
static uint32_t       g_ddhNatDzModelAnimByName = 0;
static uint32_t       g_ddhNatDzSetVertexColor = 0;
static uint32_t       g_ddhNatDzFrameGetW     = 0;
static uint32_t       g_ddhNatDzFrameGetH     = 0;
static uint32_t       g_ddhNatDzSetParent         = 0;
static uint32_t       g_ddhNatDzSetLevel          = 0;
static uint32_t       g_ddhNatDzSetViewPort       = 0;
static uint32_t       g_ddhNatDzSetModelOld       = 0;
static uint32_t       g_ddhNatDzDestroyFrame = 0;
static int            g_ddhTocTried              = 0;
static volatile LONG  g_ddhModel2Log             = 0;
static volatile LONG  g_ddhModel2Created         = 0;

static int DdhModel2FlagFile(void)
{
    return DdhFlagOn("model_enabled", "ddh_model2.on", NULL);
}

static int DdhModel2Enabled(void)
{
#if !DDH_CHART_3D_ENABLED
    return 0;
#else
    static DWORD last = 0;
    static int cached = 0;
    const DWORD now = GetTickCount();
    if (last == 0 || now - last > 1000)
    {
        last = now;
        /* 开关存 app_settings.model_enabled（默认 1 = 3D，0 = 2D 图标）；
           桌面设置保存后 1 秒内生效。环境变量 DDH_3D_MODEL2 可强制覆盖，
           旧的 %TEMP%\ddh_model2.on 文件仍兼容。 */
        int on = 1;
        __try { on = DdhDbReadAppSettingInt("model_enabled", 1) ? 1 : 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { on = 1; }
        char buf[16] = { 0 };
        const DWORD n = GetEnvironmentVariableA("DDH_3D_MODEL2", buf, (DWORD)sizeof(buf));
        if (n > 0 && n < (DWORD)sizeof(buf))
            on = !(buf[0] == '0' || buf[0] == 'n' || buf[0] == 'N' || buf[0] == 'f' || buf[0] == 'F');
        if (!on && DdhModel2FlagFile()) on = 1;   /* 旧文件开关仍然可以强制开启 */
        cached = on;
    }
    return cached;
#endif
}

static void DdhModel2Init(void)
{
    if (!g_ddhNatDzSetModel2)        g_ddhNatDzSetModel2 = FindNativeFunc("DzFrameSetModel2");
    if (!g_ddhNatDzCreateFrameByTag) g_ddhNatDzCreateFrameByTag = FindNativeFunc("DzCreateFrameByTagName");
    if (!g_ddhNatDzGetGameUI)        g_ddhNatDzGetGameUI = FindNativeFunc("DzGetGameUI");
    if (!g_ddhNatDzSetPoint)         g_ddhNatDzSetPoint = FindNativeFunc("DzFrameSetPoint");
    if (!g_ddhNatDzSetSize)          g_ddhNatDzSetSize = FindNativeFunc("DzFrameSetSize");
    if (!g_ddhNatDzFrameShow)        g_ddhNatDzFrameShow = FindNativeFunc("DzFrameShow");
    if (!g_ddhNatDzLoadToc)          g_ddhNatDzLoadToc = FindNativeFunc("DzLoadToc");
    if (!g_ddhNatDzIsVisible)        g_ddhNatDzIsVisible = FindNativeFunc("DzFrameIsVisible");
    if (!g_ddhNatDzModelCamSrc)      g_ddhNatDzModelCamSrc = FindNativeFunc("DzFrameSetModelCameraSource");
    if (!g_ddhNatDzModelCamTgt)      g_ddhNatDzModelCamTgt = FindNativeFunc("DzFrameSetModelCameraTarget");
    if (!g_ddhNatDzModelPos)         g_ddhNatDzModelPos = FindNativeFunc("DzFrameSetModelPosition");
    if (!g_ddhNatDzModelSize)        g_ddhNatDzModelSize = FindNativeFunc("DzFrameSetModelSize");
    if (!g_ddhNatDzAddModel)         g_ddhNatDzAddModel = FindNativeFunc("DzFrameAddModel");
    if (!g_ddhNatDzSetAllPoints)     g_ddhNatDzSetAllPoints = FindNativeFunc("DzFrameSetAllPoints");
    if (!g_ddhNatDzSetTexture)       g_ddhNatDzSetTexture = FindNativeFunc("DzFrameSetTexture");
    if (!g_ddhNatDzSetAlpha)       g_ddhNatDzSetAlpha = FindNativeFunc("DzFrameSetAlpha");
    if (!g_ddhNatDzModelScale)     g_ddhNatDzModelScale = FindNativeFunc("DzFrameSetModelScale");
    if (!g_ddhNatDzGetPortrait)    g_ddhNatDzGetPortrait = FindNativeFunc("DzFrameGetPortrait");
    if (!g_ddhNatDzModelColor)     g_ddhNatDzModelColor = FindNativeFunc("DzFrameSetModelColor");
    if (!g_ddhNatDzModelTex)       g_ddhNatDzModelTex = FindNativeFunc("DzFrameSetModelTexture");
    if (!g_ddhNatDzModelWideScreen) g_ddhNatDzModelWideScreen = FindNativeFunc("DzFrameSetModelEnableWideScreen");
    if (!g_ddhNatDzModelAnimByName) g_ddhNatDzModelAnimByName = FindNativeFunc("DzFrameSetModelAnimation");
    if (!g_ddhNatDzSetVertexColor) g_ddhNatDzSetVertexColor = FindNativeFunc("DzFrameSetVertexColor");
    if (!g_ddhNatDzFrameGetW)      g_ddhNatDzFrameGetW = FindNativeFunc("DzFrameGetWidth");
    if (!g_ddhNatDzFrameGetH)      g_ddhNatDzFrameGetH = FindNativeFunc("DzFrameGetHeight");
    if (!g_ddhNatDzSetParent)        g_ddhNatDzSetParent = FindNativeFunc("DzFrameSetParent");
    if (!g_ddhNatDzSetLevel)         g_ddhNatDzSetLevel = FindNativeFunc("DzFrameSetLevel");
    if (!g_ddhNatDzSetViewPort)      g_ddhNatDzSetViewPort = FindNativeFunc("DzFrameSetViewPort");
    if (!g_ddhNatDzSetModelOld)      g_ddhNatDzSetModelOld = FindNativeFunc("DzFrameSetModel");
    if (!g_ddhNatDzDestroyFrame)     g_ddhNatDzDestroyFrame = FindNativeFunc("DzDestroyFrame");
    if (InterlockedIncrement(&g_ddhModel2Log) <= 8)
    {
        LogLine("Summary3D: set2=0x%08X byTag=0x%08X ui=0x%08X point=0x%08X size=0x%08X show=0x%08X",
                g_ddhNatDzSetModel2, g_ddhNatDzCreateFrameByTag, g_ddhNatDzGetGameUI,
                g_ddhNatDzSetPoint, g_ddhNatDzSetSize, g_ddhNatDzFrameShow);
        /* 队伍色相关接口的运行时地址 + 模块基址，用于反汇编确认 ABI。 */
        LogLine("Summary3D[addr]: setModelOld=0x%08X modelColor=0x%08X vertexColor=0x%08X addModel=0x%08X "
                "kkapiBase=0x%08X wzBase=0x%08X",
                g_ddhNatDzSetModelOld, g_ddhNatDzModelColor, g_ddhNatDzSetVertexColor, g_ddhNatDzAddModel,
                (unsigned)(uintptr_t)GetModuleHandleA("kkapi.dll"),
                (unsigned)(uintptr_t)GetModuleHandleA("War3Plugin.dll"));
        /* 老接口 DzFrameSetModel 的地址不在任何模块映像内，先 dump 入口字节看它跳到哪。 */
        if (g_ddhNatDzSetModelOld)
        {
            const unsigned char* p = (const unsigned char*)(uintptr_t)g_ddhNatDzSetModelOld;
            char hex[3 * 48 + 1] = { 0 };
            int n = 0;
            __try
            {
                for (int i = 0; i < 48; ++i)
                    n += sprintf_s(hex + n, sizeof(hex) - n, "%02X", p[i]);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
            MEMORY_BASIC_INFORMATION mbi;
            memset(&mbi, 0, sizeof(mbi));
            VirtualQuery(p, &mbi, sizeof(mbi));
            LogLine("Summary3D[old]: bytes=%s allocBase=0x%08X protect=0x%X type=%u",
                    hex, (unsigned)(uintptr_t)mbi.AllocationBase, mbi.Protect, mbi.Type);
            /* JAPI 通用壳：pushad/pushfd + 4 个参数 + call [kkapi+0x19E840]；
               把函数指针和入口字节打出来，定位真实实现。 */
            const uint32_t kb = (uint32_t)(uintptr_t)GetModuleHandleA("kkapi.dll");
            if (kb)
            {
                uint32_t handler = 0;
                __try { handler = *(const uint32_t*)(uintptr_t)(kb + 0x19E840u); }
                __except (EXCEPTION_EXECUTE_HANDLER) { handler = 0; }
                char hex2[3 * 32 + 1] = { 0 };
                int m = 0;
                if (handler)
                {
                    __try
                    {
                        const unsigned char* q = (const unsigned char*)(uintptr_t)handler;
                        for (int i = 0; i < 32; ++i)
                            m += sprintf_s(hex2 + m, sizeof(hex2) - m, "%02X", q[i]);
                    }
                    __except (EXCEPTION_EXECUTE_HANDLER) { }
                }
                LogLine("Summary3D[handler]: ptr=0x%08X rva=0x%X bytes=%s",
                        handler, handler ? (handler - kb) : 0, hex2);
            }
        }
    }
}

static int DdhModel2Active(void)
{
    if (!DdhModel2Enabled()) return 0;
    DdhModel2Init();
    const int active = g_ddhNatDzSetModel2 && g_ddhNatDzCreateFrameByTag && g_ddhNatDzGetGameUI &&
                       g_ddhNatDzSetPoint && g_ddhNatDzSetSize && g_ddhNatDzFrameShow;
    static int logged = 0;
    if (!active && InterlockedIncrement((volatile LONG*)&logged) <= 4)
        LogLine("Summary3D: inactive set2=0x%08X byTag=0x%08X ui=0x%08X point=0x%08X size=0x%08X show=0x%08X temp=%s",
                g_ddhNatDzSetModel2, g_ddhNatDzCreateFrameByTag, g_ddhNatDzGetGameUI,
                g_ddhNatDzSetPoint, g_ddhNatDzSetSize, g_ddhNatDzFrameShow, g_ddhDebugFile);
    return active;
}

static void DdhModel2Hide(void)
{
    /* 模型帧是 DzFrameAddModel 的返回值（ctrl）；显隐都要作用在它和父面板上。
       注意：这里不清 g_ddhSummaryModel2Code。同一模型帧重复 SetModel2 会丢模型，
       所以“同击杀者再次显示”只做显隐，换击杀者时由 DdhModel2Update 重建帧。 */
    if (!g_ddhModelPanel) return;
    __try
    {
        ((void (__cdecl*)(uint32_t, uint32_t))(uintptr_t)g_ddhNatDzFrameShow)
            (g_ddhModelPanel, 0u);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
}
/* class.panel + model2：父面板负责位置/尺寸/显隐，模型子帧只挂模型与相机。
   DzFrameAddModel 会把子帧对象 vtable 换成 JAPI 模型帧 vtable，之后不再动子帧布局，
   所有移动都通过父面板完成。 */
static void DdhModel2LoadToc(void)
{
    if (g_ddhTocTried || !g_ddhNatDzLoadToc) return;
    g_ddhTocTried = 1;
    const char* tocs[] = { "ui\\ddh_ui_model.toc", "UI\\ddh_ui_model.toc", "ddh_ui_model.toc" };
    for (int t = 0; t < 3; ++t)
    {
        __try { const uint32_t js = DdhMakeJassString(tocs[t]); ((void (__cdecl*)(uint32_t))(uintptr_t)g_ddhNatDzLoadToc)(js); }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
        LogLine("Summary3D: DzLoadToc %s", tocs[t]);
    }
}

/* 缩版模型/头像框固定用金色原生边框与深色底，不再跟随种族主题，
   避免暗夜精灵绿色枝叶在缩版小块上显得边框没有包住背景。 */
static const char* DdhSummaryAvatarBorderTexture(void)
{
    return "UI\\Widgets\\EscMenu\\Human\\human-options-menu-border.blp";
}

static int DdhModel2EnsurePanel(int jui)
{
    if (g_ddhModelPanel) return (int)g_ddhModelPanel;
    DdhModel2LoadToc();
    int p = 0;
    __try
    {
        const uint32_t sType = DdhMakeJassString("BACKDROP");
        const uint32_t sName = DdhMakeJassString("ddhModelPanel");
        const uint32_t sTpl  = DdhMakeJassString("DDHKillerModel");
        p = ((int (__cdecl*)(uint32_t, uint32_t, int, uint32_t, int))
             (uintptr_t)g_ddhNatDzCreateFrameByTag)(sType, sName, jui, sTpl, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { p = 0; }
    g_ddhModelPanel = (uint32_t)p;
    if (InterlockedIncrement(&g_ddhModel2Log) <= 16)
        LogLine("Summary3D: panel=0x%X", p);
    return p;
}

static int DdhModel2CreateChild(int panel)
{
    /* 模型帧必须是 SETSVIEWPORT 的 BACKDROP（TOC 里的 DDHKillerModel 模板），
       否则模型控制对象没有可绘制的视口。 */
    if (!g_ddhTocTried && g_ddhNatDzLoadToc)
    {
        g_ddhTocTried = 1;
        const char* tocs[] = { "ui\\ddh_ui_model.toc", "UI\\ddh_ui_model.toc", "ddh_ui_model.toc" };
        for (int t = 0; t < 3; ++t)
        {
            __try { const uint32_t js = DdhMakeJassString(tocs[t]); ((void (__cdecl*)(uint32_t))(uintptr_t)g_ddhNatDzLoadToc)(js); }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
            if (InterlockedIncrement(&g_ddhModel2Log) <= 24)
                LogLine("Summary3D: DzLoadToc %s", tocs[t]);
        }
    }
    int frame = 0;
    __try
    {
        const uint32_t sType = DdhMakeJassString("MODEL");
        const uint32_t sName = DdhMakeJassString("ddhModelChild");
        const uint32_t sTpl  = DdhMakeJassString("");
        frame = ((int (__cdecl*)(uint32_t, uint32_t, int, uint32_t, int))
                 (uintptr_t)g_ddhNatDzCreateFrameByTag)(sType, sName, panel, sTpl, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { frame = 0; }
    if (frame && g_ddhNatDzSetAllPoints)
    {
        __try { ((void (__cdecl*)(int, int))(uintptr_t)g_ddhNatDzSetAllPoints)(frame, panel); }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    if (InterlockedIncrement(&g_ddhModel2Log) <= 16)
        LogLine("Summary3D: child=0x%X panel=0x%X allPoints=%d", frame, panel,
                g_ddhNatDzSetAllPoints ? 1 : 0);
    return frame;
}

static void DdhModel2LogState(const char* tag, int frame)
{
    const uint32_t base = (uint32_t)(uintptr_t)GetModuleHandleA("kkapi.dll");
    uint32_t vt = 0, model = 0, obj260 = 0;
    if (frame)
    {
        __try
        {
            vt = *(uint32_t*)(uintptr_t)frame;
            model = *(uint32_t*)(uintptr_t)(frame + 0x140);
            obj260 = *(uint32_t*)(uintptr_t)(frame + 0x260);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    LogLine("Summary3D[%s]: frame=0x%X vt=0x%X expect=0x%X model140=0x%X obj260=0x%X",
            tag, frame, vt, base ? (base + 0x19D308u) : 0u, model, obj260);
}

/* ---- 阵亡总结 3D 肖像动画相机（与控制台原生肖像同款处理） ----
   参考开源实现：open-realm R_SelectUISequence / R_GetModelCameraMatrix，
   openwar3 portraitClips / applyCamera。
   - 模型播放 Portrait 静止序列（名字以 Portrait 开头，后缀不含字母，排除 Portrait Talk）；
   - 相机取模型自带 CAMS：眼位 = 静止位置 + KCTR 关键帧，目标 = 静止目标 + KTTR 关键帧，
     关键帧按当前 Portrait 动画帧线性插值；同时把模型 CAMS 的 fov/far/near 写入模型帧相机
     （与控制台原生肖像相同的镜头参数）；KCRL 滚转一并解析（JAPI 无滚转设置接口，常见为 0）。
   MDX 通过已挂钩的 Storm SFile 接口读取，不落盘；按模型路径缓存，换图时清空。 */
#define DDH_PORTRAIT_CAM_CACHE 8
#define DDH_PORTRAIT_CAM_MAX_KEYS 2048
typedef struct { uint32_t frame; float v[3]; } DdhPortraitVecKey;
typedef struct
{
    int used;
    uint32_t mapCtx, mapGame;
    char path[DDH_UNIT_ICON_CAP];
    int hasCam;
    float pos[3];
    float tgt[3];
    float fov;       /* MDX CAMS fieldOfView（弧度） */
    float farClip;
    float nearClip;
    int hasSeq;
    uint32_t seqStart, seqEnd;
    int kctrCount, kttrCount;
    DdhPortraitVecKey* kctr;
    DdhPortraitVecKey* kttr;
    int kcrlCount;
} DdhPortraitCamDef;
static DdhPortraitCamDef g_ddhPortraitCams[DDH_PORTRAIT_CAM_CACHE];
static int     g_ddhPortraitCamNext = 0;
static uint32_t g_ddhPortraitCamCtx = 0xFFFFFFFFu;
static uint32_t g_ddhPortraitCamGame = 0xFFFFFFFFu;
static DWORD   g_ddhModel2AnimStartTick = 0;
static int     g_ddhModel2AnimatedCam = 0;
static int     g_ddhModel2CamTimerRunning = 0;
static float   g_ddhModel2AnimFov = 0.0f, g_ddhModel2AnimFar = 0.0f, g_ddhModel2AnimNear = 0.0f;
static int     g_ddhModel2CameraFromFile = 0;
static int     g_ddhModel2CameraRetry = 0;

static uint32_t DdhCamRdU32(const unsigned char* d, size_t n, size_t off)
{
    if (!d || off + 4 > n) return 0;
    uint32_t v;
    memcpy(&v, d + off, 4);
    return v;
}

static int DdhPortraitSeqIsIdleName(const char* name)
{
    if (!name || _strnicmp(name, "Portrait", 8) != 0) return 0;
    const char* p = name + 8;
    for (; *p; ++p)
    {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) return 0;
    }
    return 1;
}

static void DdhPortraitCamResetDef(DdhPortraitCamDef* def)
{
    if (!def) return;
    if (def->kctr) free(def->kctr);
    if (def->kttr) free(def->kttr);
    memset(def, 0, sizeof(*def));
}

static int DdhPortraitCamTrackEnd(const unsigned char* data, size_t end, size_t pos,
                                  uint32_t count, uint32_t interp, int scalar, uint32_t* outKeySize)
{
    if (!outKeySize || count > DDH_PORTRAIT_CAM_MAX_KEYS) return 0;
    const uint32_t cand[2] = { scalar ? 8u : 16u, scalar ? 16u : 40u };
    for (int c = 0; c < 2; ++c)
    {
        const uint64_t next = (uint64_t)pos + (uint64_t)count * cand[c];
        if (next > (uint64_t)end) continue;
        const size_t n = (size_t)next;
        if (n == end ||
            (end - n >= 4 && (memcmp(data + n, "KCTR", 4) == 0 ||
                              memcmp(data + n, "KTTR", 4) == 0 ||
                              memcmp(data + n, "KCRL", 4) == 0)))
        {
            *outKeySize = cand[c];
            return 1;
        }
    }
    const uint32_t sz = (interp >= 2) ? cand[1] : cand[0];
    if ((uint64_t)pos + (uint64_t)count * sz > (uint64_t)end) return 0;
    *outKeySize = sz;
    return 1;
}

static int DdhPortraitCamLoad(const char* path, DdhPortraitCamDef* def)
{
    if (!path || !path[0] || !def) return 0;
    unsigned char* data = NULL;
    unsigned size = 0;
    const DWORD t0 = GetTickCount();
    if (!DdhReadGameFile(path, &data, &size) || !data || size < 4)
    {
        if (data) free(data);
        return 0;
    }
    const DWORD t1 = GetTickCount();
    if (memcmp(data, "MDLX", 4) == 0)
    {
        size_t off = 4;
        while (off + 8 <= (size_t)size)
        {
            const unsigned char* tag = data + off;
            const uint32_t csize = DdhCamRdU32(data, size, off + 4);
            const size_t body = off + 8;
            if (body > (size_t)size || (size_t)csize > (size_t)size - body) break;
            if (memcmp(tag, "SEQS", 4) == 0 && !def->hasSeq)
            {
                const uint32_t stride = 132u;
                const uint32_t nseq = csize / stride;
                for (uint32_t i = 0; i < nseq && i < 256; ++i)
                {
                    const unsigned char* s = data + body + (size_t)i * stride;
                    char name[81] = { 0 };
                    memcpy(name, s, 80);
                    if (!DdhPortraitSeqIsIdleName(name)) continue;
                    def->seqStart = DdhCamRdU32(data, size, body + (size_t)i * stride + 80);
                    def->seqEnd = DdhCamRdU32(data, size, body + (size_t)i * stride + 84);
                    def->hasSeq = 1;
                    break;
                }
            }
            else if (memcmp(tag, "CAMS", 4) == 0 && csize >= 4 + 116 && !def->hasCam)
            {
                const size_t end = body + csize;
                size_t q = body + 4;
                if (q + 116 <= end)
                {
                    memcpy(def->pos, data + q + 80, 12);
                    memcpy(def->tgt, data + q + 104, 12);
                    memcpy(&def->fov, data + q + 92, 4);
                    memcpy(&def->farClip, data + q + 96, 4);
                    memcpy(&def->nearClip, data + q + 100, 4);
                    def->hasCam = 1;
                    q += 116;
                    while (q + 16 <= end)
                    {
                        const unsigned char* tp = data + q;
                        const int isKctr = memcmp(tp, "KCTR", 4) == 0;
                        const int isKttr = memcmp(tp, "KTTR", 4) == 0;
                        const int isKcrl = memcmp(tp, "KCRL", 4) == 0;
                        if (!isKctr && !isKttr && !isKcrl) break;
                        const uint32_t count = DdhCamRdU32(data, size, q + 4);
                        const uint32_t interp = DdhCamRdU32(data, size, q + 8);
                        q += 16;
                        uint32_t keySize = 0;
                        if (!DdhPortraitCamTrackEnd(data, end, q, count, interp, isKcrl, &keySize)) break;
                        if (isKcrl)
                        {
                            if (count > 0 && !def->kcrlCount) def->kcrlCount = (int)count;
                        }
                        else if (count > 0 && count <= DDH_PORTRAIT_CAM_MAX_KEYS)
                        {
                            DdhPortraitVecKey** dst = isKctr ? &def->kctr : &def->kttr;
                            int* dstCount = isKctr ? &def->kctrCount : &def->kttrCount;
                            if (!*dst && !*dstCount)
                            {
                                DdhPortraitVecKey* keys = (DdhPortraitVecKey*)malloc(
                                    (size_t)count * sizeof(DdhPortraitVecKey));
                                if (keys)
                                {
                                    for (uint32_t i = 0; i < count; ++i)
                                    {
                                        const unsigned char* k = data + q + (size_t)i * keySize;
                                        keys[i].frame = DdhCamRdU32(data, size, q + (size_t)i * keySize);
                                        memcpy(keys[i].v, k + 4, 12);
                                    }
                                    *dst = keys;
                                    *dstCount = (int)count;
                                }
                            }
                        }
                        q += (size_t)count * keySize;
                    }
                }
            }
            off = body + csize;
        }
    }
    free(data);
    const DWORD t2 = GetTickCount();
    static volatile LONG logged = 0;
    if (InterlockedIncrement(&logged) <= 12)
        LogLine("SummaryCam: %s cam=%d seq=%d kctr=%d kttr=%d kcrl=%d read=%ums parse=%ums",
                path, def->hasCam, def->hasSeq, def->kctrCount, def->kttrCount, def->kcrlCount,
                (unsigned)(t1 - t0), (unsigned)(t2 - t1));
    return 1;
}

static void DdhPortraitCamSyncCacheMap(void)
{
    DdhUnitTypeAttrSyncMap();
    if (g_ddhUnitTypeMapCtx != g_ddhPortraitCamCtx || g_ddhUnitTypeMapGame != g_ddhPortraitCamGame)
    {
        for (int i = 0; i < DDH_PORTRAIT_CAM_CACHE; ++i) DdhPortraitCamResetDef(&g_ddhPortraitCams[i]);
        g_ddhPortraitCamNext = 0;
        g_ddhPortraitCamCtx = g_ddhUnitTypeMapCtx;
        g_ddhPortraitCamGame = g_ddhUnitTypeMapGame;
    }
}

static DdhPortraitCamDef* DdhPortraitCamFind(const char* path)
{
    if (!path || !path[0]) return NULL;
    DdhPortraitCamSyncCacheMap();
    for (int i = 0; i < DDH_PORTRAIT_CAM_CACHE; ++i)
        if (g_ddhPortraitCams[i].used && _stricmp(g_ddhPortraitCams[i].path, path) == 0)
            return &g_ddhPortraitCams[i];
    int slot = -1;
    for (int i = 0; i < DDH_PORTRAIT_CAM_CACHE; ++i)
        if (!g_ddhPortraitCams[i].used) { slot = i; break; }
    if (slot < 0) slot = g_ddhPortraitCamNext++ % DDH_PORTRAIT_CAM_CACHE;
    DdhPortraitCamDef* def = &g_ddhPortraitCams[slot];
    DdhPortraitCamResetDef(def);
    strncpy_s(def->path, sizeof(def->path), path, _TRUNCATE);
    def->used = 1;
    def->mapCtx = g_ddhPortraitCamCtx;
    def->mapGame = g_ddhPortraitCamGame;
    if (!DdhPortraitCamLoad(path, def))
    {
        /* 文件读取失败（例如 Storm 预热仍在进行被延迟）：不缓存失败，后续重试。 */
        DdhPortraitCamResetDef(def);
        return NULL;
    }
    return def;
}

static void DdhPortraitCamSampleVec(const DdhPortraitVecKey* keys, int n, float frame, float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (!keys || n <= 0) return;
    if (frame <= (float)keys[0].frame) { memcpy(out, keys[0].v, 12); return; }
    if (frame >= (float)keys[n - 1].frame) { memcpy(out, keys[n - 1].v, 12); return; }
    for (int i = 1; i < n; ++i)
    {
        if (frame > (float)keys[i].frame) continue;
        const float f0 = (float)keys[i - 1].frame;
        const float f1 = (float)keys[i].frame;
        const float t = (f1 > f0) ? (frame - f0) / (f1 - f0) : 0.0f;
        for (int k = 0; k < 3; ++k)
            out[k] = keys[i - 1].v[k] + (keys[i].v[k] - keys[i - 1].v[k]) * t;
        return;
    }
    memcpy(out, keys[n - 1].v, 12);
}

/* 按 Portrait 动画当前帧计算相机源点/目标点/镜头参数。
   模型有 CAMS 即返回 1（无相机动画轨道时返回静止相机，animated=0）。
   fov 为 MDX CAMS 的 fieldOfView（弧度），near/far 为 CAMS 裁剪面。 */
static int DdhPortraitCamQuery(const char* path, DWORD startTick,
                               float outSrc[3], float outTgt[3],
                               float* outFov, float* outFar, float* outNear, int* outAnimated)
{
    if (!outSrc || !outTgt) return 0;
    DdhPortraitCamDef* def = DdhPortraitCamFind(path);
    if (!def || !def->hasCam) return 0;
    const int animated = def->hasSeq && (def->kctr || def->kttr);
    float offS[3] = { 0, 0, 0 }, offT[3] = { 0, 0, 0 };
    if (animated)
    {
        const uint32_t span = (def->seqEnd > def->seqStart) ? (def->seqEnd - def->seqStart) : 1u;
        const uint32_t elapsed = (uint32_t)(GetTickCount() - startTick);
        const float frame = (float)def->seqStart + (float)(elapsed % span);
        DdhPortraitCamSampleVec(def->kctr, def->kctrCount, frame, offS);
        DdhPortraitCamSampleVec(def->kttr, def->kttrCount, frame, offT);
    }
    for (int k = 0; k < 3; ++k)
    {
        outSrc[k] = def->pos[k] + offS[k];
        outTgt[k] = def->tgt[k] + offT[k];
    }
    if (outFov) *outFov = def->fov;
    if (outFar) *outFar = def->farClip;
    if (outNear) *outNear = def->nearClip;
    if (outAnimated) *outAnimated = animated;
    return 1;
}

static uint32_t g_ddhModel2TeamColorSlot = 0xFFFFFFFFu;
static uint32_t g_ddhModel2TeamColorLastMap = 0xFFFFFFFFu;

/* 模型帧队伍色：与引擎给单位/控制台肖像上色走同一入口。
   0x6f324c90(slot) 取玩家的基础颜色索引（槽位%颜色数或自定义色）；
   0x6f339390(sprite, slot, baseIdx) 内部经 MapColorIndex(0x6f31f0d0) 按
   当前“联盟颜色模式”把玩家槽位映射为实际显示颜色并写入 CSprite 队伍色槽。
   每 500ms 的总结定时器再调用一次，Alt+A 切换模式后肖像颜色随之更新。 */
static void DdhModel2ApplyTeamColor(uint32_t ctrl, uint32_t slot)
{
    if (!ctrl || !g_modBase) return;
    if (slot >= 24u) slot = 0;
    uint32_t holder = 0, sprite = 0;
    __try
    {
        holder = *(const uint32_t*)(uintptr_t)(ctrl + 0x178);
        if (holder > 0x10000u && holder < 0x7FFF0000u)
            sprite = *(const uint32_t*)(uintptr_t)holder;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { sprite = 0; }
    if (!sprite) return;
    uint32_t baseIdx = slot;
    __try
    {
        baseIdx = ((uint32_t (__fastcall*)(uint32_t))(uintptr_t)(g_modBase + 0x324C90u))(slot);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { baseIdx = slot; }
    uint32_t mapped = baseIdx;
    __try
    {
        mapped = ((uint32_t (__fastcall*)(uint32_t, uint32_t))(uintptr_t)(g_modBase + 0x31F0D0u))(slot, baseIdx);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { mapped = baseIdx; }
    if (slot == g_ddhModel2TeamColorSlot && mapped == g_ddhModel2TeamColorLastMap) return;
    __try
    {
        ((void (__fastcall*)(void*, uint32_t, uint32_t))(uintptr_t)(g_modBase + 0x339390u))(
            (void*)(uintptr_t)sprite, slot, baseIdx);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    g_ddhModel2TeamColorSlot = slot;
    g_ddhModel2TeamColorLastMap = mapped;
}

static void DdhSummaryModelTimerSync(int active)
{
    active = active ? 1 : 0;
    if (active == g_ddhModel2CamTimerRunning) return;
    if (!g_gameWnd) return;
    if (active) SetTimer(g_gameWnd, DDH_SUMMARY_MODEL_TIMER, 33u, NULL);
    else KillTimer(g_gameWnd, DDH_SUMMARY_MODEL_TIMER);
    g_ddhModel2CamTimerRunning = active;
}

static void DdhSummaryModelTick(void)
{
    if (!g_ddhModel2Ctrl || !g_ddhModel2Visible || !g_ddhModel2AnimatedCam) return;
    if (!DdhModel2ReadCamAuto()) return;
    float src[3] = { 0 }, tgt[3] = { 0 };
    if (!DdhPortraitCamQuery(g_ddhModel2ModelPath, g_ddhModel2AnimStartTick, src, tgt, NULL, NULL, NULL, NULL)) return;
    __try
    {
        if (g_ddhNatDzModelCamSrc)
            ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelCamSrc)(
                (int)g_ddhModel2Ctrl, &src[0], &src[1], &src[2]);
        if (g_ddhNatDzModelCamTgt)
            ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelCamTgt)(
                (int)g_ddhModel2Ctrl, &tgt[0], &tgt[1], &tgt[2]);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
}

static int DdhModel2Update(uint32_t killerCode, float x, float y, float w, float h)
{
    if (!DdhModel2Active() || !killerCode) { DdhModel2Hide(); return 0; }

    int jui = 0;
    __try { jui = ((int (__cdecl*)(void))(uintptr_t)g_ddhNatDzGetGameUI)(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { jui = 0; }
    if (!jui) { DdhModel2Hide(); return 0; }

    /* 队伍色：击杀者所属玩家槽位即 SetModel2 的 colorId，和游戏内单位颜色一致。 */
    /* 用伤害瞬间缓存的玩家槽位，避免渲染时读已回收的 CUnit*。 */
    const int ownerPid = (int)g_ddhSummaryChart.fatalOwnerPid;
    const uint32_t ownerColor = (uint32_t)(ownerPid < 0 ? 0 : ownerPid);
    /* 关键：模型只“一次性”设置。类型变化时不再 SetModel（重复 SetModel 会写坏
       引擎内部状态：dump 显示堆被破坏、CRT 递归直到栈溢出）。
       换类型就把模型隐藏，由调用方回退到 2D 图标。 */
    if (g_ddhSummaryModel2Code != 0 && g_ddhSummaryModel2Code != killerCode)
    {
        DdhModel2Hide();
        return 0;
    }

    DdhSetPhase(7);   /* 正在创建/复用模型面板 */
    const int panel = DdhModel2EnsurePanel(jui);
    if (!panel) { DdhModel2Hide(); return 0; }

    /* 0ui 示例的链路：父 BACKDROP 只承载，DzFrameAddModel 返回的模型帧才是
       位置/尺寸/相机的作用对象。 */
    if (!g_ddhModel2Ctrl)
    {
        int addRet = 0;
        DWORD addEx = 0;
        __try { addRet = ((int (__cdecl*)(int))(uintptr_t)g_ddhNatDzAddModel)(panel); }
        __except (EXCEPTION_EXECUTE_HANDLER) { addEx = GetExceptionCode(); }
        if (addRet > 0x10000) g_ddhModel2Ctrl = (uint32_t)addRet;
        if (InterlockedIncrement(&g_ddhModel2Log) <= 16)
            LogLine("Summary3D: addModel(panel)=%d ctrl=0x%X exc=%08X", addRet, g_ddhModel2Ctrl, (unsigned)addEx);
    }
    if (!g_ddhModel2Ctrl) { DdhModel2Hide(); return 0; }

    const int ctrl = (int)g_ddhModel2Ctrl;
    DWORD geomEx = 0;
    /* 传入的是槽位左上角 + 尺寸；模型帧用 CENTER 锚点，换算成相对游戏 UI 中心(0.4,-0.3)的偏移。 */
    float pw = w, ph = h;
    /* 模型框尺寸直接取控制台肖像框：DzFrameGetPortrait + DzFrameGetWidth/Height。 */
    if (g_ddhNatDzGetPortrait && g_ddhNatDzFrameGetW && g_ddhNatDzFrameGetH)
    {
        int port = 0;
        __try { port = ((int (__cdecl*)(void))(uintptr_t)g_ddhNatDzGetPortrait)(); }
        __except (EXCEPTION_EXECUTE_HANDLER) { port = 0; }
        if (port)
        {
            float gw = 0.0f, gh = 0.0f;
            __try
            {
                gw = ((float (__cdecl*)(int))(uintptr_t)g_ddhNatDzFrameGetW)(port);
                gh = ((float (__cdecl*)(int))(uintptr_t)g_ddhNatDzFrameGetH)(port);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { gw = 0.0f; gh = 0.0f; }
            if (gw > 0.005f && gh > 0.005f)
            {
                pw = gw;
                ph = gh;
                static int portLogged = 0;
                if (InterlockedIncrement((volatile LONG*)&portLogged) <= 4)
                    LogLine("Summary3D[portrait-size]: w=%.4f h=%.4f (handled by console portrait frame)", gw, gh);
            }
        }
    }
    float cx = x + pw * 0.5f;
    float cy = y - ph * 0.5f;
    float dx = cx - 0.4f;
    float dy = cy + 0.3f;
    __try
    {
        /* 这套 DzAPI 的 real 参数按指针传递（反汇编 War3Plugin!DzFrameSetPoint/SetSize：movss xmm0,[eax]），
           直接传 float 会被当成地址解引用，0.0 就是空指针 AV。 */
        ((void (__cdecl*)(int, int, int, int, const float*, const float*))(uintptr_t)g_ddhNatDzSetPoint)(ctrl, 4, jui, 4, &dx, &dy);
        ((void (__cdecl*)(int, const float*, const float*))(uintptr_t)g_ddhNatDzSetSize)(ctrl, &pw, &ph);
        /* 宿主面板与模型同尺寸：面板背景 + 主题边框围住模型。 */
        ((void (__cdecl*)(int, int, int, int, const float*, const float*))(uintptr_t)g_ddhNatDzSetPoint)(panel, 4, jui, 4, &dx, &dy);
        ((void (__cdecl*)(int, const float*, const float*))(uintptr_t)g_ddhNatDzSetSize)(panel, &pw, &ph);
        ((void (__cdecl*)(uint32_t, uint32_t))(uintptr_t)g_ddhNatDzFrameShow)((uint32_t)ctrl, 1u);
        ((void (__cdecl*)(uint32_t, uint32_t))(uintptr_t)g_ddhNatDzFrameShow)((uint32_t)panel, 1u);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { geomEx = GetExceptionCode(); }
    if (geomEx)
    {
        static int geomLogged = 0;
        if (InterlockedIncrement((volatile LONG*)&geomLogged) <= 6)
            LogLine("Summary3D: 几何失败 exc=%08X ctrl=0x%X panel=0x%X，回退图标", (unsigned)geomEx, ctrl, panel);
        DdhModel2Hide();
        return 0;
    }

    /* 模型框背景透明：用 ui\ddh_blank.blp 替换 JAPI 缺贴图绿底；
       缩版只叠加金色边框，展开版不加边框。 */
    const char* bgTex = "ui\\ddh_blank.blp";
    if (g_ddhSummarySetBackdrop)
    {
        const char* border = g_ddhSummaryCollapsed ? DdhSummaryAvatarBorderTexture() : NULL;
        __try
        {
            ((fn_ddh_summary_setbackdrop_t)(uintptr_t)g_ddhSummarySetBackdrop)
                ((void*)(uintptr_t)panel, 0, bgTex, 0xFFu, 1u,
                 border, border ? 1u : 0u);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }

    /* JAPI 模型帧的绿底是缺贴图占位；用 DzFrameSetTexture 给宿主面板设背景。
       不能只用 game.dll 的 SetBackdrop：JAPI 帧和 CBackdropFrame 不是同一类对象。 */
    if (g_ddhNatDzSetTexture)
    {
        __try
        {
            ((void (__cdecl*)(int, uint32_t, int))(uintptr_t)g_ddhNatDzSetTexture)(
                panel, DdhMakeJassString(bgTex), 0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
        static int bgLogged = 0;
        if (InterlockedIncrement((volatile LONG*)&bgLogged) <= 4)
            LogLine("Summary3D[bg]: %s", bgTex);
    }

    if (g_ddhSummaryModel2Code == 0)
    {
        char model[DDH_UNIT_ICON_CAP] = { 0 };
        if (!DdhUnitTypeModelPathCached(killerCode, model, sizeof(model)))
        {
            if (InterlockedIncrement(&g_ddhModel2Log) <= 8)
                LogLine("Summary3D: no cached model code=0x%08X", killerCode);
            return 0;
        }
        int ok = 0;
        int animOk = 0;
        strncpy_s(g_ddhModel2ModelPath, sizeof(g_ddhModel2ModelPath), model, _TRUNCATE);
        DWORD exception = 0;
        g_ddhModel2TeamColorSlot = 0xFFFFFFFFu;
        g_ddhModel2TeamColorLastMap = 0xFFFFFFFFu;
        __try
        {
            const uint32_t sModel = DdhMakeJassString(model);
            /* 优先 SetModel2(ctrl, path, colorId)：colorId 传击杀者所属玩家槽位，引擎内部
               SetPortraitModel -> MapColorIndex 会按当前“联盟颜色模式”映射成实际显示颜色
               （与控制台原生肖像同一套上色逻辑），不再固定为 0 号色。 */
            if (g_ddhNatDzSetModel2)
            {
                ((void (__cdecl*)(uint32_t, uint32_t, uint32_t))(uintptr_t)g_ddhNatDzSetModel2)(
                    (uint32_t)ctrl, sModel, ownerColor);
                ok = 1;
            }
            else if (g_ddhNatDzSetModelOld)
            {
                ((void (__cdecl*)(int, uint32_t, int, int))(uintptr_t)g_ddhNatDzSetModelOld)(ctrl, sModel, 0, 0);
                ok = 1;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { exception = GetExceptionCode(); }
        if (!ok)
        {
            if (InterlockedIncrement(&g_ddhModel2Created) <= 8)
                LogLine("Summary3D: ctrl=0x%X code=0x%08X model=%s ok=0 exc=%08X", ctrl, killerCode, model, (unsigned)exception);
            return 0;
        }
        /* 与控制台原生肖像一致：模型加载后播放 Portrait 静止动画。
           引擎按前缀匹配 Portrait / Portrait - 1 / Portrait 1 等（不含 Portrait Talk）；
           部分肖像模型（HeroPaladin_portrait.mdx）第 0 个序列是占位 Base，不切动画会空白/姿态错误。 */
        if (g_ddhNatDzModelAnimByName)
        {
            __try
            {
                ((void (__cdecl*)(int, uint32_t))(uintptr_t)g_ddhNatDzModelAnimByName)(
                    ctrl, DdhMakeJassString("Portrait"));
                animOk = 1;
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { animOk = 0; }
        }
        g_ddhModel2AnimStartTick = GetTickCount();
        if (InterlockedIncrement(&g_ddhModel2Created) <= 8)
            LogLine("Summary3D: ctrl=0x%X code=0x%08X model=%s color=%u ok=1 anim=%d exc=%08X",
                    ctrl, killerCode, model, ownerColor, animOk, (unsigned)exception);
        g_ddhSummaryModel2Code = killerCode;
        g_ddhModel2NeedReshow = 1;   /* 相机应用后做一次隐/显，避免首帧空白 */
        g_ddhModel2Color = ownerColor;
    }

    /* UI 宽屏补丁：模型帧按当前宽高比修正视口，和示例地图
       “界面_ui模型设置宽屏补丁.w3x” 的 DzFrameSetModelEnableWideScreen 一致。 */
    if (g_ddhNatDzModelWideScreen)
    {
        DWORD wideEx = 0;
        __try
        {
            ((void (__cdecl*)(int, int))(uintptr_t)g_ddhNatDzModelWideScreen)(ctrl, 1);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { wideEx = GetExceptionCode(); }
        static int wideLogged = 0;
        if (InterlockedIncrement((volatile LONG*)&wideLogged) <= 4)
            LogLine("Summary3D[wide]: enable ctrl=0x%X exc=%08X",
                    ctrl, (unsigned)wideEx);
    }

    /* 模型参数只在新模型上设置一次：这套 DzAPI 的 Scale/Position 是累加的，
       重复调用会让模型越来越大直到跑出视口。 */
    /* 相机来自 SQLite 的 model_cam 键；值变化时立即重新应用（按 ~ 两次即可看到）。 */
    float camCfg[7] = { 0 };
    int hasCamCfg = DdhModel2ReadCam(camCfg);
    /* 防御：库里若出现全 0 / 非法值，按“没有配置”处理，避免相机被设成 0,0,0 导致画面空白。 */
    if (hasCamCfg)
    {
        const int zeroPos = (camCfg[0] == 0.0f && camCfg[1] == 0.0f && camCfg[2] == 0.0f);
        const int zeroTgt = (camCfg[3] == 0.0f && camCfg[4] == 0.0f && camCfg[5] == 0.0f);
        if (zeroPos || zeroTgt || camCfg[6] <= 0.0f)
        {
            LogLine("Summary3D[cam]: 配置非法(%.2f %.2f %.2f / %.2f %.2f %.2f / %.2f)，忽略",
                    camCfg[0], camCfg[1], camCfg[2], camCfg[3], camCfg[4], camCfg[5], camCfg[6]);
            hasCamCfg = 0;
        }
    }
    uint32_t camHash = 0;
    if (hasCamCfg)
    {
        for (int i = 0; i < 7; ++i)
            camHash = camHash * 131u + (uint32_t)(int32_t)(camCfg[i] * 1000.0f);
    }
    /* 相机/尺寸只在（重建帧或击杀者变化）时应用一次——03:14 版行为。 */
    if (g_ddhModel2ParamsCode != killerCode || (hasCamCfg && camHash != g_ddhCamCfgCode))
    {
        float mpx = 0.0f, mpy = 0.0f, mpz = 0.0f;
        float csx = 52.78f, csy = 0.0f, csz = 85.04f;
        float ctx2 = 0.0f, cty2 = 0.0f, ctz2 = 90.87f;
        float msz = 1.0f;
        float sx3 = 1.0f, sy3 = 1.0f, sz3 = 1.0f;
        if (hasCamCfg)
        {
            csx = camCfg[0]; csy = camCfg[1]; csz = camCfg[2];
            ctx2 = camCfg[3]; cty2 = camCfg[4]; ctz2 = camCfg[5];
            msz = camCfg[6];
        }
        {
            static int cfgLogged = 0;
            if (InterlockedIncrement((volatile LONG*)&cfgLogged) <= 10)
                LogLine("CamCfg[dump]: has=%d val=%.2f,%.2f,%.2f / %.2f,%.2f,%.2f / %.2f auto=%d path=%s",
                        hasCamCfg, camCfg[0], camCfg[1], camCfg[2], camCfg[3], camCfg[4], camCfg[5], camCfg[6],
                        DdhModel2ReadCamAuto(), g_ddhModel2ModelPath);
        }
        g_ddhModel2AnimatedCam = 0;
        g_ddhModel2CameraFromFile = 0;
        g_ddhModel2CameraRetry = 0;
        if (DdhModel2ReadCamAuto())
        {
            /* 优先用模型 MDX 的 CAMS 相机动画（Portrait 序列当前帧）：与开源实现/控制台
               原生肖像相同的取景处理；无轨道时退回内存静态相机。 */
            float animSrc[3] = { 0 }, animTgt[3] = { 0 };
            float animFov = 0.0f, animFar = 0.0f, animNear = 0.0f;
            int animAnimated = 0;
            if (g_ddhModel2ModelPath[0] &&
                DdhPortraitCamQuery(g_ddhModel2ModelPath, g_ddhModel2AnimStartTick, animSrc, animTgt,
                                    &animFov, &animFar, &animNear, &animAnimated))
            {
                csx = animSrc[0]; csy = animSrc[1]; csz = animSrc[2];
                ctx2 = animTgt[0]; cty2 = animTgt[1]; ctz2 = animTgt[2];
                msz = 1.0f;
                g_ddhModel2AnimatedCam = animAnimated;
                g_ddhModel2CameraFromFile = 1;
                g_ddhModel2AnimFov = animFov;
                g_ddhModel2AnimFar = animFar;
                g_ddhModel2AnimNear = animNear;
                static int animCamLogged = 0;
                if (InterlockedIncrement((volatile LONG*)&animCamLogged) <= 10)
                    LogLine("CamAnim[dump]: gsrc=%.2f,%.2f,%.2f gtgt=%.2f,%.2f,%.2f fov=%.4f far=%.0f near=%.1f anim=%d",
                            csx, csy, csz, ctx2, cty2, ctz2,
                            (double)animFov, (double)animFar, (double)animNear, animAnimated);
            }
            else
            {
                const int gotCam = (g_ddhModel2ModelPath[0] &&
                                    DdhReadModelCameraFromMemory(ctrl, g_ddhModel2ModelPath));
                {
                    static int camLogged = 0;
                    if (InterlockedIncrement((volatile LONG*)&camLogged) <= 10)
                        LogLine("CamAuto[dump]: got=%d gsrc=%.2f,%.2f,%.2f gtgt=%.2f,%.2f,%.2f", gotCam,
                                g_ddhModelCamSrc[0], g_ddhModelCamSrc[1], g_ddhModelCamSrc[2],
                                g_ddhModelCamTgt[0], g_ddhModelCamTgt[1], g_ddhModelCamTgt[2]);
                }
                if (gotCam)
                {
                    csx = g_ddhModelCamSrc[0]; csy = g_ddhModelCamSrc[1]; csz = g_ddhModelCamSrc[2];
                    ctx2 = g_ddhModelCamTgt[0]; cty2 = g_ddhModelCamTgt[1]; ctz2 = g_ddhModelCamTgt[2];
                    msz = 1.0f;
                }
                /* 若 Storm 预热仍在进行（首次 SFile::Open 慢），本次先用内存相机回退，
                   等预热完成后由 500ms 定时器补读模型文件并重新应用 CAMS 相机。 */
                g_ddhModel2CameraRetry =
                    (InterlockedCompareExchange(&g_ddhStormWarmStarted, 0, 0) != 0 &&
                     InterlockedCompareExchange(&g_ddhStormWarmDone, 0, 0) == 0) ? 1 : 0;
            }
        }
        __try
        {
            if (g_ddhNatDzModelScale)
                ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelScale)(ctrl, &sx3, &sy3, &sz3);
            if (g_ddhNatDzModelPos)
                ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelPos)(ctrl, &mpx, &mpy, &mpz);
            /* 记录基础相机：缩版只把源点沿视线拉近，目标点保持不变，模型仍居中。 */
            g_ddhModel2BaseCamSrc[0] = csx; g_ddhModel2BaseCamSrc[1] = csy; g_ddhModel2BaseCamSrc[2] = csz;
            g_ddhModel2BaseCamTgt[0] = ctx2; g_ddhModel2BaseCamTgt[1] = cty2; g_ddhModel2BaseCamTgt[2] = ctz2;
            if (g_ddhNatDzModelCamSrc)
            {
                const float zf = g_ddhSummaryCollapsed ? (1.0f / DDH_MODEL2_COLLAPSED_ZOOM) : 1.0f;
                float zsx = ctx2 + (csx - ctx2) * zf;
                float zsy = cty2 + (csy - cty2) * zf;
                float zsz = ctz2 + (csz - ctz2) * zf;
                ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelCamSrc)(ctrl, &zsx, &zsy, &zsz);
                g_ddhModel2CamZoomState = g_ddhSummaryCollapsed ? 1 : 0;
            }
            if (g_ddhNatDzModelCamTgt)
                ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelCamTgt)(ctrl, &ctx2, &cty2, &ctz2);
            if (g_ddhNatDzModelSize)
                ((void (__cdecl*)(int, const float*))(uintptr_t)g_ddhNatDzModelSize)(ctrl, &msz);
            /* 模型 CAMS 的 fov/near/far 写入模型帧相机对象（CCamera）：
               +0x114 = fieldOfView（弧度，默认 1.5708=90° 会让肖像偏小）、
               +0xAC = farClip、+0xCC = nearClip。控制台肖像正是用模型这套镜头参数取景。 */
            if (g_ddhModel2CameraFromFile && g_ddhModel2AnimFov > 0.01f && g_ddhModel2AnimFov < 3.2f)
            {
                const uint32_t camObj = *(const uint32_t*)(uintptr_t)(ctrl + 0x140);
                if (camObj > 0x10000u && camObj < 0x7FFF0000u)
                {
                    memcpy((void*)(uintptr_t)(camObj + 0x114), &g_ddhModel2AnimFov, 4);
                    if (g_ddhModel2AnimFar > g_ddhModel2AnimNear + 1.0f)
                        memcpy((void*)(uintptr_t)(camObj + 0xAC), &g_ddhModel2AnimFar, 4);
                    const float nearClip = g_ddhModel2AnimNear > 0.01f ? g_ddhModel2AnimNear : 1.0f;
                    memcpy((void*)(uintptr_t)(camObj + 0xCC), &nearClip, 4);
                    static volatile LONG lensLogged = 0;
                    if (InterlockedIncrement(&lensLogged) <= 6)
                        LogLine("CamLens: obj=0x%X fov=%.4frad far=%.1f near=%.1f",
                                camObj, (double)g_ddhModel2AnimFov, (double)g_ddhModel2AnimFar, (double)nearClip);
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
        g_ddhModel2ParamsCode = killerCode;
        if (hasCamCfg) g_ddhCamCfgCode = camHash;
        LogLine("Summary3D[cam]: src=%.2f,%.2f,%.2f tgt=%.2f,%.2f,%.2f size=%.2f cfg=%d",
                csx, csy, csz, ctx2, cty2, ctz2, msz, hasCamCfg);
    }

    /* 展开/缩版切换：只重设相机源点（缩版拉近 1/4.0），目标点不动。
       不改模型大小/位置/缩放，避免缩放绕模型原点导致画面偏移，也避免累加。 */
    if (g_ddhNatDzModelCamSrc && g_ddhModel2CamZoomState >= 0)
    {
        const int collapsedNow = g_ddhSummaryCollapsed ? 1 : 0;
        if (g_ddhModel2CamZoomState != collapsedNow)
        {
            const float zf = collapsedNow ? (1.0f / DDH_MODEL2_COLLAPSED_ZOOM) : 1.0f;
            const float zsx = g_ddhModel2BaseCamTgt[0] + (g_ddhModel2BaseCamSrc[0] - g_ddhModel2BaseCamTgt[0]) * zf;
            const float zsy = g_ddhModel2BaseCamTgt[1] + (g_ddhModel2BaseCamSrc[1] - g_ddhModel2BaseCamTgt[1]) * zf;
            const float zsz = g_ddhModel2BaseCamTgt[2] + (g_ddhModel2BaseCamSrc[2] - g_ddhModel2BaseCamTgt[2]) * zf;
            __try
            {
                ((void (__cdecl*)(int, const float*, const float*, const float*))(uintptr_t)g_ddhNatDzModelCamSrc)(ctrl, &zsx, &zsy, &zsz);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
            g_ddhModel2CamZoomState = collapsedNow;
            LogLine("Summary3D[zoom]: collapsed=%d src=%.2f,%.2f,%.2f",
                    collapsedNow, zsx, zsy, zsz);
        }
    }
        if (g_ddhModel2NeedReshow && g_ddhNatDzFrameShow)
        {
            __try
            {
                ((void (__cdecl*)(uint32_t, uint32_t))(uintptr_t)g_ddhNatDzFrameShow)(g_ddhModel2Ctrl, 0u);
                ((void (__cdecl*)(uint32_t, uint32_t))(uintptr_t)g_ddhNatDzFrameShow)(g_ddhModel2Ctrl, 1u);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
            g_ddhModel2NeedReshow = 0;
        }

    /* 队伍色按当前联盟颜色模式应用/刷新（新模型或模式切换后生效）。 */
    DdhModel2ApplyTeamColor(g_ddhModel2Ctrl, ownerColor);

    DdhSetPhase(6);   /* 阵亡总结渲染完成 */
    return 1;
}

/* ---- panel + model2 自检（独立于阵亡总结，临时目录放 ddh_model2_panel_test.on 触发） ----
   逆向结论（kkapi.dll / kkapi_local_plugin.dll，详见 TempAnalysis/model2-panel-reverse/分析报告.md）：
     KK 运行时：创建任意 FRAME 面板 -> DzFrameAddModel(panel) 把面板对象 vtable 换成
     JAPI 模型帧 vtable(&DAT_1019d308) -> DzFrameSetModel2(panel, path, colorId) 设模型
     （自动补 .mdx）-> DzFrameSetModelCameraSource/Target 设独立相机 -> Show。
     YDWE 运行时只有 DzFrameSetModel(frame, path, modelType, flag)，无 AddModel/SetModel2。 */
#define DDH_MODEL2_TEST_TIMER 0xDDF2u
static volatile LONG g_ddhM2TestDone = 0;

static int DdhModel2TestWanted(void)
{
    return DdhFlagOn("model2_panel_test", "ddh_model2_panel_test.on", NULL);
}

static int DdhM2TryCreate(const char* tag, const char* name, int ui)
{
    int f = 0;
    __try
    {
        const uint32_t sType = DdhMakeJassString(tag);
        const uint32_t sName = DdhMakeJassString(name);
        const uint32_t sTpl  = DdhMakeJassString("");
        f = ((int (__cdecl*)(uint32_t, uint32_t, int, uint32_t, int))
             (uintptr_t)g_ddhNatDzCreateFrameByTag)(sType, sName, ui, sTpl, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        LogLine("M2TEST[%s]: create exc=%08X", tag, (unsigned)GetExceptionCode());
        f = 0;
    }
    return f;
}

/* 一个变体：建帧 -> 先布局 -> AddModel（vtable 换成模型帧）-> SetModel2 -> 相机 -> Show。
   每一步单独捕获异常并写日志，避免整段一个 0xC0000005 分不清是哪一步。 */
static void DdhM2PanelVariant(const char* tag, const char* name, const char* model, int showFirst)
{
    int ui = 0;
    __try { ui = ((int (__cdecl*)(void))(uintptr_t)g_ddhNatDzGetGameUI)(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { ui = 0; }
    if (!ui) { LogLine("M2TEST[%s]: no game ui", tag); return; }

    const int panel = DdhM2TryCreate(tag, name, ui);
    LogLine("M2TEST[%s]: panel=0x%X", tag, panel);
    if (!panel) return;

    /* 触发一次 JAPI 贴图加载，验证虚拟 BLP 在引擎贴图链路上是否可读。 */
    if (g_ddhNatDzSetTexture)
    {
        DWORD texEx = 0;
        __try
        {
            ((void (__cdecl*)(int, uint32_t, int))(uintptr_t)g_ddhNatDzSetTexture)(
                panel, DdhMakeJassString("ui\\ddh_blank.blp"), 0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { texEx = GetExceptionCode(); }
        LogLine("M2TEST[%s]: setTex exc=%08X", tag, (unsigned)texEx);
    }

    DWORD e = 0;
    const float zero = 0.0f;
    const float size = 0.28f;
    __try
    {
        ((void (__cdecl*)(int, int, int, int, const float*, const float*))
         (uintptr_t)g_ddhNatDzSetPoint)(panel, 0, ui, 0, &zero, &zero);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
    LogLine("M2TEST[%s]: setPoint exc=%08X", tag, (unsigned)e);
    if (e) return;

    e = 0;
    __try
    {
        ((void (__cdecl*)(int, const float*, const float*))(uintptr_t)g_ddhNatDzSetSize)
            (panel, &size, &size);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
    LogLine("M2TEST[%s]: setSize exc=%08X", tag, (unsigned)e);
    if (e) return;

    if (showFirst)
    {
        e = 0;
        __try { ((void (__cdecl*)(int, int))(uintptr_t)g_ddhNatDzFrameShow)(panel, 1); }
        __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
        LogLine("M2TEST[%s]: showFirst exc=%08X", tag, (unsigned)e);
        if (e) return;
    }

    int modelCtrl = 0;
    if (g_ddhNatDzAddModel)
    {
        int h = 0;
        __try { h = ((int (__cdecl*)(int))(uintptr_t)g_ddhNatDzAddModel)(panel); }
        __except (EXCEPTION_EXECUTE_HANDLER) { h = -1; e = GetExceptionCode(); }
        if (h > 0x10000) modelCtrl = h;
        LogLine("M2TEST[%s]: addModel=%d exc=%08X", tag, h, (unsigned)e);
        if (h == -1) return;
    }
    else
    {
        LogLine("M2TEST[%s]: no DzFrameAddModel", tag);
    }

    if (g_ddhNatDzSetModel2)
    {
        e = 0;
        __try
        {
            const uint32_t sModel = DdhMakeJassString(model);
            ((void (__cdecl*)(int, uint32_t, int))(uintptr_t)g_ddhNatDzSetModel2)(modelCtrl ? modelCtrl : panel, sModel, 0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
        LogLine("M2TEST[%s]: setModel2 exc=%08X model=%s", tag, (unsigned)e, model);
        if (e) return;
    }
    else if (g_ddhNatDzSetModelOld)
    {
        static const int types[] = { 0x19, 0, 1, 2 };
        int got = 0;
        for (int t = 0; t < 4 && !got; ++t)
        {
            e = 0;
            __try
            {
                const uint32_t sModel = DdhMakeJassString(model);
                ((void (__cdecl*)(int, uint32_t, int, int))(uintptr_t)g_ddhNatDzSetModelOld)
                    (modelCtrl ? modelCtrl : panel, sModel, types[t], 0);
                got = 1;
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
            LogLine("M2TEST[%s]: setModel old type=%d exc=%08X", tag, types[t], (unsigned)e);
        }
    }

    e = 0;
    __try
    {
        if (g_ddhNatDzModelCamSrc)
            ((void (__cdecl*)(int, float, float, float))(uintptr_t)g_ddhNatDzModelCamSrc)(modelCtrl ? modelCtrl : panel, 220.0f, 0.0f, 120.0f);
        if (g_ddhNatDzModelCamTgt)
            ((void (__cdecl*)(int, float, float, float))(uintptr_t)g_ddhNatDzModelCamTgt)(modelCtrl ? modelCtrl : panel, 0.0f, 0.0f, 60.0f);
        if (g_ddhNatDzModelPos)
            ((void (__cdecl*)(int, float, float, float))(uintptr_t)g_ddhNatDzModelPos)(modelCtrl ? modelCtrl : panel, 0.0f, 0.0f, 0.0f);
        if (g_ddhNatDzModelSize)
            ((void (__cdecl*)(int, float))(uintptr_t)g_ddhNatDzModelSize)(modelCtrl ? modelCtrl : panel, 1.0f);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
    LogLine("M2TEST[%s]: camera exc=%08X", tag, (unsigned)e);

    if (!showFirst)
    {
        e = 0;
        __try { ((void (__cdecl*)(int, int))(uintptr_t)g_ddhNatDzFrameShow)(panel, 1); }
        __except (EXCEPTION_EXECUTE_HANDLER) { e = GetExceptionCode(); }
        LogLine("M2TEST[%s]: show exc=%08X", tag, (unsigned)e);
    }

    if (g_ddhNatDzIsVisible)
    {
        int v = -1;
        __try { v = ((int (__cdecl*)(int))(uintptr_t)g_ddhNatDzIsVisible)(panel); }
        __except (EXCEPTION_EXECUTE_HANDLER) { v = -2; }
        LogLine("M2TEST[%s]: visible=%d", tag, v);
    }
}

static void DdhModel2PanelSelfTest(void)
{
    if (!DdhModel2TestWanted()) return;
    if (InterlockedCompareExchange(&g_ddhM2TestDone, 1, 0) != 0) return;

    DdhModel2Init();

    /* 定时器可能在读图阶段就触发，此时还没有游戏 UI；保留待测状态并稍后重试。 */
    if (!g_ddhNatDzGetGameUI) return;
    int testUi = 0;
    __try { testUi = ((int (__cdecl*)(void))(uintptr_t)g_ddhNatDzGetGameUI)(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { testUi = 0; }
    if (!testUi)
    {
        InterlockedExchange(&g_ddhM2TestDone, 0);
        if (g_gameWnd) SetTimer(g_gameWnd, DDH_MODEL2_TEST_TIMER, 2000u, NULL);
        return;
    }
    /* 自检在游戏线程、地图已进入时运行，这里挂 Win32 文件钩子用于验证贴图链路。 */
    DdhInstallVirtualWin32Hooks();
    g_ddhNatDzAddModel    = FindNativeFunc("DzFrameAddModel");
    g_ddhNatDzModelCamSrc = FindNativeFunc("DzFrameSetModelCameraSource");
    g_ddhNatDzModelCamTgt = FindNativeFunc("DzFrameSetModelCameraTarget");
    g_ddhNatDzModelPos    = FindNativeFunc("DzFrameSetModelPosition");
    g_ddhNatDzModelSize   = FindNativeFunc("DzFrameSetModelSize");
    g_ddhNatDzSetModelOld = FindNativeFunc("DzFrameSetModel");

    LogLine("M2TEST: byTag=0x%X ui=0x%X addModel=0x%X setModel2=0x%X camSrc=0x%X camTgt=0x%X pos=0x%X size=0x%X setModel=0x%X",
            g_ddhNatDzCreateFrameByTag, g_ddhNatDzGetGameUI, g_ddhNatDzAddModel,
            g_ddhNatDzSetModel2, g_ddhNatDzModelCamSrc, g_ddhNatDzModelCamTgt,
            g_ddhNatDzModelPos, g_ddhNatDzModelSize, g_ddhNatDzSetModelOld);

    if (!g_ddhNatDzCreateFrameByTag || !g_ddhNatDzGetGameUI) return;

    /* 用真实阵亡总结模板建 BACKDROP 并设置透明贴图，验证 FDF+BLP 虚拟文件链路。 */
    DdhModel2LoadToc();
    {
        int p = 0;
        DWORD ex = 0;
        __try
        {
            const uint32_t sType = DdhMakeJassString("BACKDROP");
            const uint32_t sName = DdhMakeJassString("ddhM2Backdrop");
            const uint32_t sTpl  = DdhMakeJassString("DDHKillerModel");
            p = ((int (__cdecl*)(uint32_t, uint32_t, int, uint32_t, int))
                 (uintptr_t)g_ddhNatDzCreateFrameByTag)(sType, sName, testUi, sTpl, 0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { ex = GetExceptionCode(); }
        LogLine("M2TEST[BACKDROP]: panel=0x%X exc=%08X", p, (unsigned)ex);
        if (p)
        {
            const float zero = 0.0f;
            const float sz = 0.12f;
            __try
            {
                ((void (__cdecl*)(int, int, int, int, const float*, const float*))
                 (uintptr_t)g_ddhNatDzSetPoint)(p, 4, testUi, 4, &zero, &zero);
                ((void (__cdecl*)(int, const float*, const float*))
                 (uintptr_t)g_ddhNatDzSetSize)(p, &sz, &sz);
                if (g_ddhNatDzSetTexture)
                    ((void (__cdecl*)(int, uint32_t, int))(uintptr_t)g_ddhNatDzSetTexture)(
                        p, DdhMakeJassString("ui\\ddh_blank.blp"), 0);
                ((void (__cdecl*)(uint32_t, uint32_t))(uintptr_t)g_ddhNatDzFrameShow)((uint32_t)p, 1u);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { ex = GetExceptionCode(); }
            LogLine("M2TEST[BACKDROP]: tex/show exc=%08X", (unsigned)ex);
        }
    }

    DdhM2PanelVariant("FRAME", "ddhM2PanelA", "units\\human\\HeroPaladin\\HeroPaladin.mdx", 0);
    DdhM2PanelVariant("MODEL", "ddhM2PanelB", "units\\human\\HeroPaladin\\HeroPaladin.mdx", 0);
    DdhM2PanelVariant("FRAME", "ddhM2PanelC", "units\\human\\HeroPaladin\\HeroPaladin.mdx", 1);
    DdhM2PanelVariant("MODEL", "ddhM2PanelD", "units\\human\\HeroPaladin\\HeroPaladin.mdx", 1);
}
static uint32_t g_ddhSummaryIcons[12];
static char g_ddhSummaryIconTex[12][DDH_UNIT_ICON_CAP];
static float g_ddhSummaryWantX = 0.60f;
static float g_ddhSummaryWantY = -0.10f;
static float g_ddhSummaryX = 0.455f;
static float g_ddhSummaryY = -0.10f;
static float g_ddhSummaryW = 0.34f;
static float g_ddhSummaryH = 0.32f;
static float g_ddhSummaryFont = 0.0135f;
static volatile LONG g_ddhSummaryShown = 0;
static volatile LONG g_ddhSummaryPrewarmed = 0;
static volatile LONG g_ddhSummaryHideAt = 0;
static volatile LONG g_ddhSummaryLogCount = 0;

static int DdhSummaryEntryOk(uint32_t fn)
{
    if (fn < 0x10000u) return 0;
    uint8_t b[4] = { 0 };
    __try { for (int i = 0; i < 4; ++i) b[i] = *(const uint8_t*)(uintptr_t)(fn + (uint32_t)i); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return (b[0] == 0x55 && b[1] == 0x8B && b[2] == 0xEC) ||
           (b[0] == 0x83 && b[1] == 0xE9) ||
           (b[0] == 0x6A && b[1] == 0xFF) ||
           b[0] == 0xE9;
}

static bool DdhSummaryInitUi(void)
{
    if (InterlockedCompareExchange(&g_ddhSummaryUiInit, 1, 0) != 0)
        return g_ddhSummaryGetGame != 0;
    if (!g_modBase) return false;

    g_ddhSummaryGetGame = g_modBase + 0x34F3A0u;
    g_ddhSummaryCreateText = g_modBase + 0x0A9560u;
    g_ddhSummaryCreateBackdrop = g_modBase + 0x08E700u;
    g_ddhSummarySetFont = g_modBase + 0x09CE60u;
    g_ddhSummarySetFontFlags = g_modBase + 0x0A93E0u;
    g_ddhSummarySetText = g_modBase + 0x0AA130u;
    g_ddhSummarySetColor = g_modBase + 0x0AA210u;
    g_ddhSummarySetPoint = g_modBase + 0x0BD8A0u;
    g_ddhSummarySetBackdrop = g_modBase + 0x0A62A0u;

    if (!DdhSummaryEntryOk(g_ddhSummaryGetGame) ||
        !DdhSummaryEntryOk(g_ddhSummaryCreateText) ||
        !DdhSummaryEntryOk(g_ddhSummaryCreateBackdrop) ||
        !DdhSummaryEntryOk(g_ddhSummarySetFont) ||
        !DdhSummaryEntryOk(g_ddhSummarySetFontFlags) ||
        !DdhSummaryEntryOk(g_ddhSummarySetText) ||
        !DdhSummaryEntryOk(g_ddhSummarySetColor) ||
        !DdhSummaryEntryOk(g_ddhSummarySetPoint) ||
        !DdhSummaryEntryOk(g_ddhSummarySetBackdrop))
    {
        LogLine("阵亡总结：game.dll UI 入口不匹配，改用文本兜底");
        return false;
    }
    return true;
}

static uint32_t DdhSummaryGetUi(void)
{
    if (!g_ddhSummaryGetGame) return 0;
    uint32_t ui = 0;
    __try { ui = ((fn_ddh_summary_getgame_t)(uintptr_t)g_ddhSummaryGetGame)(0, 0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { ui = 0; }
    return (ui >= 0x10000u && ui <= 0x7FFFFFFFu) ? ui : 0;
}

static void DdhSummaryFrameShow(uint32_t frame, int show)
{
    if (!frame) return;
    void** vt = NULL;
    __try { vt = *(void***)(uintptr_t)frame; } __except (EXCEPTION_EXECUTE_HANDLER) { vt = NULL; }
    if (!vt) return;
    void* fn = NULL;
    __try { fn = vt[(show ? 0xD4 : 0xD0) / 4]; }
    __except (EXCEPTION_EXECUTE_HANDLER) { fn = NULL; }
    if (fn)
    {
        __try { ((void (__fastcall*)(void*, void*))fn)((void*)(uintptr_t)frame, 0); }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
}

static void DdhSummaryHideFrames(void)
{
    if (g_ddhSummaryBg) DdhSummaryFrameShow(g_ddhSummaryBg, 0);
    for (int i = 0; i < DDH_SUMMARY_CHART_BAR_MAX; ++i)
        if (g_ddhSummaryBars[i]) DdhSummaryFrameShow(g_ddhSummaryBars[i], 0);
    for (int i = 0; i < DDH_SUMMARY_CHART_TEXT_MAX; ++i)
        if (g_ddhSummaryTexts[i]) DdhSummaryFrameShow(g_ddhSummaryTexts[i], 0);
    for (int i = 0; i < 12; ++i)
        if (g_ddhSummaryIcons[i]) DdhSummaryFrameShow(g_ddhSummaryIcons[i], 0);
    DdhModel2Hide();
}

static void DdhSummaryResetFrames(uint32_t ui)
{
    if (g_ddhSummaryUi == ui && g_ddhSummaryUi) return;
    g_ddhSummaryUi = ui;
    g_ddhSummaryBg = 0;
    g_ddhSummaryThemeIndex = -1;
    g_ddhSummaryModel2Frame = 0;
    g_ddhSummaryModel2Code = 0;
    memset(g_ddhSummaryBars, 0, sizeof(g_ddhSummaryBars));
    memset(g_ddhSummaryBarTex, 0, sizeof(g_ddhSummaryBarTex));
    memset(g_ddhSummaryTexts, 0, sizeof(g_ddhSummaryTexts));
    memset(g_ddhSummaryIcons, 0, sizeof(g_ddhSummaryIcons));
    memset(g_ddhSummaryIconTex, 0, sizeof(g_ddhSummaryIconTex));
}

static uint32_t DdhSummaryBarFrame(int slot)
{
    if (slot < 0 || slot >= DDH_SUMMARY_CHART_BAR_MAX) return 0;
    if (g_ddhSummaryBars[slot]) return g_ddhSummaryBars[slot];
    uint32_t frame = 0;
    __try
    {
        frame = ((fn_ddh_summary_create_backdrop_t)(uintptr_t)g_ddhSummaryCreateBackdrop)
            (g_ddhSummaryUi, 0, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { frame = 0; }
    if (!frame) return 0;
    g_ddhSummaryBars[slot] = frame;
    g_ddhSummaryBarTex[slot][0] = 0;
    DdhSummaryFrameShow(frame, 0);
    return frame;
}

static void DdhSummarySetRect(uint32_t frame, float x0, float y0, float x1, float y1)
{
    if (!frame) return;
    const uint32_t layout = frame + DDH_UI_LAYOUT_SUB;
    const uint32_t relative = g_ddhSummaryUi + DDH_UI_LAYOUT_SUB;
    __try
    {
        ((fn_ddh_summary_setpoint_t)(uintptr_t)g_ddhSummarySetPoint)
            ((void*)(uintptr_t)layout, 0, 0u, relative, 0u, x0, y0, 1u);
        ((fn_ddh_summary_setpoint_t)(uintptr_t)g_ddhSummarySetPoint)
            ((void*)(uintptr_t)layout, 0, 8u, relative, 0u, x1, y1, 1u);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
}

static void DdhSummarySetBar(int slot, const char* texture,
                             float x0, float y0, float x1, float y1)
{
    uint32_t frame = DdhSummaryBarFrame(slot);
    if (!frame) return;
    if (_stricmp(g_ddhSummaryBarTex[slot], texture) != 0)
    {
        __try
        {
            ((fn_ddh_summary_setbackdrop_t)(uintptr_t)g_ddhSummarySetBackdrop)
                ((void*)(uintptr_t)frame, 0, texture, 0u, 0u, NULL, 1u);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
        strncpy_s(g_ddhSummaryBarTex[slot], sizeof(g_ddhSummaryBarTex[slot]), texture, _TRUNCATE);
    }
    DdhSummarySetRect(frame, x0, y0, x1, y1);
    DdhSummaryFrameShow(frame, 1);
}

static uint32_t DdhSummaryTextFrame(int slot)
{
    if (slot < 0 || slot >= DDH_SUMMARY_CHART_TEXT_MAX) return 0;
    if (g_ddhSummaryTexts[slot]) return g_ddhSummaryTexts[slot];
    uint32_t frame = 0;
    __try
    {
        frame = ((fn_ddh_summary_create_text_t)(uintptr_t)g_ddhSummaryCreateText)
            (g_ddhSummaryUi, 0, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { frame = 0; }
    if (!frame) return 0;
    g_ddhSummaryTexts[slot] = frame;
    __try
    {
        uint32_t* q = (uint32_t*)(uintptr_t)frame;
        q[0x0C / 4] |= q[0x10 / 4] | 2u;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    DdhSummaryFrameShow(frame, 0);
    return frame;
}

static void DdhSummaryText(int slot, const char* text, float x, float y,
                           float height, uint32_t color)
{
    uint32_t frame = DdhSummaryTextFrame(slot);
    if (!frame) return;
    uint32_t argb = color;
    __try { ((fn_ddh_summary_set_font_t)(uintptr_t)g_ddhSummarySetFont)
        ((void*)(uintptr_t)frame, 0, "MasterFont", height, 0u); }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { ((fn_ddh_summary_set_fontflags_t)(uintptr_t)g_ddhSummarySetFontFlags)
        ((void*)(uintptr_t)frame, 0, 0x3008u); }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { ((fn_ddh_summary_set_color_t)(uintptr_t)g_ddhSummarySetColor)
        ((void*)(uintptr_t)frame, 0, &argb); }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { ((fn_ddh_summary_set_text_t)(uintptr_t)g_ddhSummarySetText)
        ((void*)(uintptr_t)frame, 0, text); }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    const uint32_t layout = frame + DDH_UI_LAYOUT_SUB;
    const uint32_t relative = g_ddhSummaryUi + DDH_UI_LAYOUT_SUB;
    __try
    {
        ((fn_ddh_summary_setpoint_t)(uintptr_t)g_ddhSummarySetPoint)
            ((void*)(uintptr_t)layout, 0, 0u, relative, 0u, x, y, 1u);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    DdhSummaryFrameShow(frame, 1);
}

static float DdhSummaryTextWidth(const char* text, float height)
{
    if (!text || !text[0] || !(height > 0.0f)) return 0.0f;
    float units = 0.0f;
    const size_t length = strlen(text);
    for (size_t i = 0; i < length; ++i)
    {
        const unsigned char c = (unsigned char)text[i];
        if (c < 0x80)
        {
            units += (c == ' ') ? 0.30f : 0.58f;
        }
        else if ((c & 0xE0u) == 0xC0u)
        {
            units += 0.85f;
            if (i + 1 < length) ++i;
        }
        else if ((c & 0xF0u) == 0xE0u)
        {
            units += 1.0f;
            if (i + 1 < length) ++i;
            if (i + 1 < length) ++i;
        }
        else if ((c & 0xF8u) == 0xF0u)
        {
            units += 1.0f;
            if (i + 1 < length) ++i;
            if (i + 1 < length) ++i;
            if (i + 1 < length) ++i;
        }
        else
        {
            units += 0.70f;
        }
    }
    return units * height;
}

static void DdhSummaryHoverHide(void)
{
    g_ddhSummaryHoverHit = -1;
    if (g_ddhSummaryTexts[DDH_SUMMARY_HOVER_TEXT_SLOT])
        DdhSummaryFrameShow(g_ddhSummaryTexts[DDH_SUMMARY_HOVER_TEXT_SLOT], 0);
}

static void DdhSummaryHoverReset(void)
{
    g_ddhSummaryHoverCount = 0;
    DdhSummaryHoverHide();
}

static void DdhSummaryHoverAdd(const char* name, float x, float yTop, float w, float h)
{
    if (!name || !name[0] || g_ddhSummaryHoverCount >= DDH_SUMMARY_HOVER_MAX) return;
    DdhSummaryHoverEntry* e = &g_ddhSummaryHover[g_ddhSummaryHoverCount++];
    e->x0 = x;
    e->x1 = x + w;
    e->y0 = yTop;
    e->y1 = yTop - h;
    strncpy_s(e->name, sizeof(e->name), name, _TRUNCATE);
}

static void DdhSummaryHoverUpdate(int px, int py)
{
    if (!InterlockedCompareExchange(&g_ddhSummaryShown, 0, 0))
    {
        DdhSummaryHoverHide();
        return;
    }
    RECT rc = { 0, 0, 0, 0 };
    if (!g_gameWnd || !GetClientRect(g_gameWnd, &rc))
    {
        DdhSummaryHoverHide();
        return;
    }
    const int cw = rc.right - rc.left;
    const int ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0)
    {
        DdhSummaryHoverHide();
        return;
    }

    const float u = (float)px / ((float)cw * 1.25f);
    const float v = -(float)py * 0.6f / (float)ch;
    int hit = -1;
    for (int i = 0; i < g_ddhSummaryHoverCount; ++i)
    {
        const DdhSummaryHoverEntry* e = &g_ddhSummaryHover[i];
        if (u >= e->x0 && u <= e->x1 && v <= e->y0 && v >= e->y1)
            hit = i;
    }
    if (hit < 0)
    {
        DdhSummaryHoverHide();
        return;
    }
    if (hit == g_ddhSummaryHoverHit) return;

    g_ddhSummaryHoverHit = hit;
    const float height = g_ddhSummaryFont * 0.72f;
    const float width = DdhSummaryTextWidth(g_ddhSummaryHover[hit].name, height);
    float tx = u + 0.006f;
    float ty = v + 0.006f;
    if (tx + width > 0.793f) tx = u - width - 0.006f;
    if (tx < 0.004f) tx = 0.004f;
    if (ty > -0.004f) ty = -0.004f;
    if (ty - height < -0.596f) ty = -0.596f + height;
    DdhSummaryText(DDH_SUMMARY_HOVER_TEXT_SLOT, g_ddhSummaryHover[hit].name,
                   tx, ty, height, 0xFFFFD080u);
}

static void DdhSummaryTextRightTo(int slot, const char* text, float rightX, float y,
                                  float height, uint32_t color)
{
    const float width = DdhSummaryTextWidth(text, height);
    DdhSummaryText(slot, text, rightX - width - 0.003f, y, height, color);
}

static uint32_t DdhSummaryIconFrame(int slot)
{
    if (slot < 0 || slot >= 12) return 0;
    if (g_ddhSummaryIcons[slot]) return g_ddhSummaryIcons[slot];
    uint32_t frame = 0;
    __try
    {
        frame = ((fn_ddh_summary_create_backdrop_t)(uintptr_t)g_ddhSummaryCreateBackdrop)
            (g_ddhSummaryUi, 0, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { frame = 0; }
    if (!frame) return 0;
    g_ddhSummaryIcons[slot] = frame;
    g_ddhSummaryIconTex[slot][0] = 0;
    DdhSummaryFrameShow(frame, 0);
    return frame;
}

static void DdhSummaryIcon(int slot, uint32_t code,
                           float x, float yTop, float width, float height)
{
    char path[DDH_UNIT_ICON_CAP] = { 0 };
    if (!DdhUnitTypeIconPath(code, path, sizeof(path))) return;
    uint32_t frame = DdhSummaryIconFrame(slot);
    if (!frame) return;
    if (_stricmp(g_ddhSummaryIconTex[slot], path) != 0)
    {
        __try
        {
            ((fn_ddh_summary_setbackdrop_t)(uintptr_t)g_ddhSummarySetBackdrop)
                ((void*)(uintptr_t)frame, 0, path, 0u, 0u, NULL, 1u);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
        strncpy_s(g_ddhSummaryIconTex[slot], sizeof(g_ddhSummaryIconTex[slot]),
                  path, _TRUNCATE);
    }
    DdhSummarySetRect(frame, x, yTop, x + width, yTop - height);
    DdhSummaryFrameShow(frame, 1);
}

/* 缩版 2D 头像：图标作为背景，叠加种族主题边框。 */
static void DdhSummaryIconBordered(int slot, uint32_t code,
                                   float x, float yTop, float width, float height)
{
    char path[DDH_UNIT_ICON_CAP] = { 0 };
    if (!DdhUnitTypeIconPath(code, path, sizeof(path))) return;
    uint32_t frame = DdhSummaryIconFrame(slot);
    if (!frame) return;
    __try
    {
        ((fn_ddh_summary_setbackdrop_t)(uintptr_t)g_ddhSummarySetBackdrop)
            ((void*)(uintptr_t)frame, 0, path, 0u, 0u,
             DdhSummaryAvatarBorderTexture(), 1u);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    DdhSummarySetRect(frame, x, yTop, x + width, yTop - height);
    DdhSummaryFrameShow(frame, 1);
}

static int DdhSummaryChartKind(const DdhEvent* e)
{
    uint32_t mask = e->damageMask;
    int damageType = -1;
    if (mask)
    {
        int bit = 0;
        while (bit < 31 && (mask & (1u << bit)) == 0) ++bit;
        damageType = bit;
    }
    /* 物理 = 普通伤害类型（bit 4）；纯粹 = 非物理且攻击类型既非 0（普通/默认）
       也非 4（魔法）；其余（攻击类型 0 或 4）为法术。 */
    if (damageType == 4) return 0;
    if (e->attackType != 0 && e->attackType != 4) return 2;
    return 1;
}

/* 来源标签先清掉魔兽样式码，阵亡总结里只显示纯文本的名字。 */
static void DdhSummaryCopyLabel(char* dst, size_t cap, const char* label)
{
    if (!dst || cap < 2 || !label || !label[0]) return;
    char clean[64] = { 0 };
    DdhCleanName(label, clean, sizeof(clean));
    if (clean[0])
        DdhUtf8SafeCopy(dst, cap, clean, cap - 1);
}

static int DdhSummaryChartSource(uint32_t addr, uint32_t code, const char* label)
{
    for (int i = 0; i < g_ddhSummaryChart.sourceCount; ++i)
        if (code ? g_ddhSummaryChart.source[i].code == code
                 : g_ddhSummaryChart.source[i].addr == addr)
        {
            if (!g_ddhSummaryChart.source[i].label[0])
                DdhSummaryCopyLabel(g_ddhSummaryChart.source[i].label,
                                    sizeof(g_ddhSummaryChart.source[i].label),
                                    label);
            return i;
        }
    if (g_ddhSummaryChart.sourceCount >= DDH_SUMMARY_CHART_MAX_SRC) return -1;
    int i = g_ddhSummaryChart.sourceCount++;
    g_ddhSummaryChart.source[i].addr = addr;
    g_ddhSummaryChart.source[i].code = code;
    g_ddhSummaryChart.source[i].total = 0.0f;
    DdhSummaryCopyLabel(g_ddhSummaryChart.source[i].label,
                        sizeof(g_ddhSummaryChart.source[i].label),
                        label);
    return i;
}

static void DdhSummaryChartAdd(int bucket, int type, uint32_t addr, uint32_t code,
                               float amount, const char* label)
{
    if (bucket < 0 || bucket >= DDH_SUMMARY_CHART_SECONDS) return;
    int source = DdhSummaryChartSource(addr, code, label);
    if (source < 0) return;
    g_ddhSummaryChart.source[source].total += amount;
    g_ddhSummaryChart.total[bucket] += amount;

    int count = g_ddhSummaryChart.segCount[bucket];
    for (int i = 0; i < count; ++i)
    {
        DdhSummaryChartSeg* segment = &g_ddhSummaryChart.seg[bucket][i];
        if (segment->type == (uint8_t)type && segment->src == (uint8_t)source)
        {
            segment->amount += amount;
            return;
        }
    }
    if (count >= DDH_SUMMARY_CHART_MAX_SEG) return;
    DdhSummaryChartSeg* segment = &g_ddhSummaryChart.seg[bucket][count];
    segment->type = (uint8_t)type;
    segment->src = (uint8_t)source;
    segment->pad = 0;
    segment->amount = amount;
    g_ddhSummaryChart.segCount[bucket] = count + 1;
}

static int DdhSummaryChartBuild(uint32_t victim)
{
    const DWORD timingStart = GetTickCount();
    memset(&g_ddhSummaryChart, 0, sizeof(g_ddhSummaryChart));
    g_ddhSummaryChart.fatalOwnerPid = 0xFFFFFFFFu;
    if (!g_shm || !victim) return 0;

    uint32_t endTick = 0;
    uint32_t victimOwner = 0xFFFFFFFFu;
    const uint32_t count = g_shm->hdr.count;
    const uint32_t cap = g_shm->hdr.capacity ? g_shm->hdr.capacity : DDH_MAX_EVENTS;
    const uint32_t scan = count < cap ? count : cap;
    for (uint32_t k = 0; k < scan; ++k)
    {
        const uint32_t seq = count - k;
        const DdhEvent* e = &g_shm->ev[(seq - 1u) % cap];
        if (e->seq == seq && e->victim == victim)
        {
            endTick = e->tickMs;
            victimOwner = (uint32_t)e->victimOwner;
            g_ddhSummaryChart.victimCode = e->victimCode;
            break;
        }
    }
    const DWORD timingFind = GetTickCount();
    if (!endTick) return 0;
    g_ddhSummaryChart.victim = victim;
    g_ddhSummaryChart.endTick = endTick;
    /* 同一玩家的多个英雄共用同一份阵亡结算：本地玩家拥有的其他英雄在同一窗口内
       受到的伤害也计入本面板；击杀者仍只取本次阵亡英雄自己的致命事件。 */
    const int localPlayer = DdhLocalPlayerSlot();
    const int shareHeroes =
        localPlayer >= 0 && (int32_t)victimOwner == localPlayer;
    {
        const uint32_t startTick =
            (uint32_t)InterlockedCompareExchange(&g_ddhGameClockStart, 0, 0);
        const int32_t elapsedMs = startTick
            ? (int32_t)(endTick - startTick) : -1;
        g_ddhSummaryChart.gameClockValid =
            elapsedMs >= 0 && elapsedMs < 7 * 24 * 60 * 60 * 1000;
        g_ddhSummaryChart.endGameSec = g_ddhSummaryChart.gameClockValid
            ? (uint32_t)elapsedMs / 1000u : 0u;
    }

    for (uint32_t k = 0; k < scan; ++k)
    {
        const uint32_t seq = count - k;
        const DdhEvent* e = &g_shm->ev[(seq - 1u) % cap];
        /* 事件环按时间递增；走到 10 秒窗口外就不必再扫更老的记录。 */
        if (e->seq == seq && e->tickMs <= endTick && endTick - e->tickMs >=
            DDH_SUMMARY_CHART_SECONDS * 1000u)
            break;
        if (e->seq != seq) continue;
        const int isVictim = e->victim == victim;
        if (!isVictim)
        {
            if (!shareHeroes || (uint32_t)e->victimOwner != victimOwner ||
                !DdhIsHeroCode(e->victimCode))
                continue;
        }
        if (isVictim && e->hpValid && e->hpBefore > 0.0f && e->hpAfter <= 0.0f &&
            !g_ddhSummaryChart.fatalCode)
        {
            g_ddhSummaryChart.fatalSource = e->source;
            g_ddhSummaryChart.fatalOwnerPid = (uint32_t)ResolveOwnerPid(e->source);
            g_ddhSummaryChart.fatalCode = e->sourceCode;
            DdhSummaryCopyLabel(g_ddhSummaryChart.fatalName,
                                sizeof(g_ddhSummaryChart.fatalName),
                                e->sourceName);
        }
        const uint32_t age = endTick - e->tickMs;
        if (age >= DDH_SUMMARY_CHART_SECONDS * 1000u) continue;
        const int bucket = DDH_SUMMARY_CHART_SECONDS - 1 - (int)(age / 1000u);
        if (!(e->finalFlags & 1u) || e->finalDamage <= 0.01f) continue;

        const float effective = e->finalDamage;
        DdhSummaryChartAdd(bucket, DdhSummaryChartKind(e),
                           e->source, e->sourceCode, effective, e->sourceName);
        if (e->hpValid && e->actual > effective + 0.01f)
            DdhSummaryChartAdd(bucket, 3, e->source, e->sourceCode,
                               e->actual - effective, e->sourceName);
    }

    const DWORD timingScan = GetTickCount();
    for (int i = 0; i < DDH_SUMMARY_CHART_SECONDS; ++i)
        if (g_ddhSummaryChart.total[i] > g_ddhSummaryChart.maxTotal)
            g_ddhSummaryChart.maxTotal = g_ddhSummaryChart.total[i];
    for (int b = 0; b < DDH_SUMMARY_CHART_SECONDS; ++b)
    {
        for (int i = 1; i < g_ddhSummaryChart.segCount[b]; ++i)
        {
            DdhSummaryChartSeg value = g_ddhSummaryChart.seg[b][i];
            int j = i - 1;
            while (j >= 0 && g_ddhSummaryChart.seg[b][j].amount < value.amount)
            {
                g_ddhSummaryChart.seg[b][j + 1] = g_ddhSummaryChart.seg[b][j];
                --j;
            }
            g_ddhSummaryChart.seg[b][j + 1] = value;
        }
    }
    g_ddhSummaryChart.valid = g_ddhSummaryChart.maxTotal > 0.01f ? 1 : 0;
    const DWORD timingEnd = GetTickCount();
    if (timingEnd - timingStart >= 2)
        LogLine("SummaryBuildTiming: find=%u scan=%u sort=%u total=%u ms events=%u",
                timingFind - timingStart, timingScan - timingFind,
                timingEnd - timingScan, timingEnd - timingStart, scan);
    return 1;
}

static void DdhSummaryFormatAmount(char* out, size_t cap, float value)
{
    const int language = DdhSummaryLanguageId();
    if (language != 0 && value >= 1000000000.0f)
        DdhSprintf(out, cap, "%.2fB", (double)(value / 1000000000.0f));
    else if (language != 0 && value >= 1000000.0f)
        DdhSprintf(out, cap, "%.1fM", (double)(value / 1000000.0f));
    else if (language == 0 && value >= 100000000.0f)
        DdhSprintf(out, cap, "%.2f亿", (double)(value / 100000000.0f));
    else if (language == 0 && value >= 10000.0f)
        DdhSprintf(out, cap, "%.1f万", (double)(value / 10000.0f));
    else
        DdhSprintf(out, cap, "%.0f", (double)value);
}

static void DdhSummaryKillerText(char* out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = 0;
    char name[64] = { 0 };
    const char* source = g_ddhSummaryChart.fatalName;
    if (!source[0] && g_ddhSummaryChart.fatalCode)
        source = DdhCodeText(g_ddhSummaryChart.fatalCode);
    static const char* unknownSources[9] = {
        "未知来源", "Unknown Source", "Неизвестный источник", "Okänd källa",
        "Unbekannte Quelle", "Nguồn không rõ", "알 수 없는 출처",
        "Fuente desconocida", "Fonte desconhecida"
    };
    static const char* killerLabels[9] = {
        "击杀者", "Killer", "Убийца", "Baneman", "Killer",
        "Sát nhân", "처치자", "Asesino", "Abatedor"
    };
    const int language = DdhSummaryLanguageId();
    if (!source || !source[0]) source = unknownSources[language];
    DdhCleanName(source, name, sizeof(name));
    if (!name[0])
        DdhUtf8SafeCopy(name, sizeof(name), unknownSources[language],
                        sizeof(name) - 1);
    else
        DdhTruncateUtf8(name, sizeof(name), 30);
    DdhSprintf(out, cap, "%s · %s", killerLabels[language], name);
}

static void DdhSummaryGameClockText(uint32_t gameSec, char* out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!g_ddhSummaryChart.gameClockValid)
    {
        strncpy_s(out, cap, "--:--", _TRUNCATE);
        return;
    }
    DdhSprintf(out, cap, "%02u:%02u",
               gameSec / 60u, gameSec % 60u);
}

static void DdhSummaryWindowText(char* out, size_t cap)
{
    if (!out || cap == 0) return;
    char start[24] = { 0 };
    char end[24] = { 0 };
    const uint32_t startSec = g_ddhSummaryChart.endGameSec > 9u
        ? g_ddhSummaryChart.endGameSec - 9u : 0u;
    DdhSummaryGameClockText(
        startSec, start, sizeof(start));
    DdhSummaryGameClockText(
        g_ddhSummaryChart.endGameSec, end, sizeof(end));
    DdhSprintf(out, cap, "%s–%s", start, end);
}

static void DdhSummaryApplyLayout(void)
{
    /* 展开版已不再显示 3D 模型，宽度不再需要为 3D 额外加宽；
       2D/3D 模式统一 0.34，右边缘仍固定，缩版位置不变。 */
    const float fullW = 0.34f;
    const float fullH = 0.32f;
    g_ddhSummaryCollapsed = g_ddhSummaryCollapsed ? 1 : 0;
    g_ddhSummaryW = g_ddhSummaryCollapsed ? 0.082f : fullW;
    g_ddhSummaryH = g_ddhSummaryCollapsed ? 0.160f : fullH;
    float x = g_ddhSummaryCollapsed
        ? g_ddhSummaryWantX + fullW - g_ddhSummaryW
        : g_ddhSummaryWantX;
    float y = g_ddhSummaryWantY;
    if (x < 0.005f) x = 0.005f;
    if (x + g_ddhSummaryW > 0.795f) x = 0.795f - g_ddhSummaryW;
    if (y > -0.005f) y = -0.005f;
    if (y - g_ddhSummaryH < -0.595f) y = -0.595f + g_ddhSummaryH;
    g_ddhSummaryX = x;
    g_ddhSummaryY = y;
}

/* 临时探针：对比普通背景帧与原生 AllianceBackdrop 帧的内存，定位 BackdropBackgroundInsets 字段。 */
static void DdhSummaryBgProbeDump(const char* tag, uint32_t frame)
{
    if (!frame) return;
    char line[512];
    for (int chunk = 0; chunk < 2; ++chunk)
    {
        const int lo = 0x160 + chunk * 0x70;
        const int hi = lo + 0x70;
        int n = 0;
        n += sprintf_s(line + n, sizeof(line) - n, "BgProbe[%s] %03X:", tag, lo);
        for (int off = lo; off < hi; off += 4)
        {
            uint32_t v = 0;
            PeekU32(frame + (uint32_t)off, &v);
            n += sprintf_s(line + n, sizeof(line) - n, " %03X=%08X", off, v);
            if (n > (int)sizeof(line) - 16) break;
        }
        LogLine("%s", line);
    }
    int m = 0;
    m += sprintf_s(line + m, sizeof(line) - m, "BgProbeF[%s]:", tag);
    for (int off = 0x1A0; off <= 0x210; off += 4)
    {
        uint32_t v = 0;
        float f = 0.0f;
        if (PeekU32(frame + (uint32_t)off, &v)) memcpy(&f, &v, sizeof(f));
        m += sprintf_s(line + m, sizeof(line) - m, " %03X=%.4f", off, f);
        if (m > (int)sizeof(line) - 24) break;
    }
    LogLine("%s", line);
}

static void DdhSummaryBgProbe(uint32_t ui, uint32_t plainFrame)
{
    static int done = 0;
    if (done) return;
    done = 1;
    DdhModel2Init();
    DdhModel2LoadToc();
    DdhSummaryBgProbeDump("plain", plainFrame);

    /* 引擎 GetFrameByName：native 表格按字符串哈希查找；尝试拿原生联盟面板背景帧。 */
    if (g_modBase)
    {
        typedef uint32_t (__fastcall* fn_getframe_t)(const char*, uint32_t, uint32_t, uint32_t*);
        const fn_getframe_t fn = (fn_getframe_t)(uintptr_t)(g_modBase + 0x9F000u);
        const char* names[] = { "AllianceBackdrop", "AllianceDialog", "EscMenuBackdrop" };
        for (int i = 0; i < 3; ++i)
        {
            uint32_t entry = 0, out = 0, frame = 0;
            const uint32_t hash = Wc3StringHash(names[i]);
            __try { entry = fn(names[i], hash, 0u, &out); }
            __except (EXCEPTION_EXECUTE_HANDLER) { entry = 0; }
            if (entry >= 0x10000u && entry < 0x7FFFFFFFu)
            {
                __try { frame = *(uint32_t*)(uintptr_t)(entry + 0x18u); }
                __except (EXCEPTION_EXECUTE_HANDLER) { frame = 0; }
            }
            LogLine("BgProbe[find]: name=%s hash=%08X entry=0x%X frame=0x%X",
                    names[i], hash, entry, frame);
            if (frame >= 0x10000u && frame < 0x7FFFFFFFu)
                DdhSummaryBgProbeDump(names[i], frame);
        }
    }
}

static void DdhSummaryChartRenderCollapsed(void)
{
    static const char* typeBars[DDH_SUMMARY_CHART_TYPES] = {
        "ReplaceableTextures\\TeamColor\\TeamColor00.blp",
        "ReplaceableTextures\\TeamColor\\TeamColor01.blp",
        "ReplaceableTextures\\TeamColor\\TeamColor08.blp",
        "ReplaceableTextures\\TeamColor\\TeamColor03.blp"
    };
    float totals[DDH_SUMMARY_CHART_TYPES] = { 0, 0, 0, 0 };
    float grand = 0.0f;
    for (int b = 0; b < DDH_SUMMARY_CHART_SECONDS; ++b)
    {
        for (int i = 0; i < g_ddhSummaryChart.segCount[b]; ++i)
        {
            const int type = g_ddhSummaryChart.seg[b][i].type;
            totals[type] += g_ddhSummaryChart.seg[b][i].amount;
            grand += g_ddhSummaryChart.seg[b][i].amount;
        }
    }

    if (g_ddhModel2Visible)
    {
        /* 缩版：模型已由“显示/切换”流程建好，这里只负责把类型图标藏起来。 */
        const uint32_t iconFrame = DdhSummaryIconFrame(11);
        if (iconFrame) DdhSummaryFrameShow(iconFrame, 0);
    }
    else
    {
        DdhModel2Hide();
        /* 2D 图标按“像素正方形”显示：UI 的 x/y 按窗口宽高独立缩放，
           同样 UI 尺寸在宽屏上会被横向拉宽。这里沿用原槽位宽度 0.046，
           按窗口比例换算高度，保持命令按钮图标的原始正方形比例。 */
        float iconW = 0.046f;
        float aspect = 4.0f / 3.0f;
        RECT rc = { 0, 0, 0, 0 };
        if (g_gameWnd && GetClientRect(g_gameWnd, &rc) && rc.right > 0 && rc.bottom > 0)
            aspect = (float)rc.right / (float)rc.bottom;
        const float iconH = iconW * 0.75f * aspect;
        const float slotH = 0.098f;
        const float iconY = g_ddhSummaryY - 0.008f - (slotH - iconH) * 0.5f;
        DdhSummaryIconBordered(11, g_ddhSummaryChart.fatalCode,
            g_ddhSummaryX + 0.018f, iconY, iconW, iconH);
        /* 缩版不显示单位名称：这里不再登记悬停名称，悬停提示只保留在展开版。 */
    }

    const float left = g_ddhSummaryX + 0.014f;
    const float right = g_ddhSummaryX + g_ddhSummaryW - 0.014f;
    const float width = right > left ? right - left : 0.0f;
    const float y0 = g_ddhSummaryY - 0.100f;
    const float y1 = g_ddhSummaryY - 0.107f;
    float cursor = left;
    const float denominator = grand > 0.01f ? grand : 1.0f;
    for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
    {
        if (totals[t] <= 0.01f) continue;
        float segment = totals[t] / denominator * width;
        if (segment < 0.002f) segment = 0.002f;
        DdhSummarySetBar(40 + t, typeBars[t], cursor, y0, cursor + segment, y1);
        cursor += segment;
    }
}

static void DdhSummaryChartRenderInner(void);
/* 渲染重入保护：引擎在设置帧几何/显隐时会同步触发布局回调，回调又调回渲染，
   递归下去会把栈耗尽（dump 里 ESP 已经到栈底）。已在内层时直接返回。 */
static void DdhSummaryChartRender(void)
{
    if (InterlockedCompareExchange(&g_ddhSummaryInRender, 1, 0) != 0) return;
    __try { DdhSummaryChartRenderInner(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { }
    InterlockedExchange(&g_ddhSummaryInRender, 0);
}

static void DdhSummaryChartRenderInner(void)
{
    {
        static int rlog = 0;
        if (InterlockedIncrement((volatile LONG*)&rlog) <= 300)
            LogLine("SummaryRender: victim=0x%08X modelPanel=0x%X modelCtrl=0x%X",
                    g_ddhSummaryChart.victim, g_ddhModelPanel, g_ddhModel2Ctrl);
    }
    static const char* themeBackgrounds[4] = {
        "UI\\Widgets\\EscMenu\\Human\\human-options-menu-background.blp",
        "UI\\Widgets\\EscMenu\\Orc\\orc-options-menu-background.blp",
        "UI\\Widgets\\EscMenu\\Undead\\undead-options-menu-background.blp",
        "UI\\Widgets\\EscMenu\\NightElf\\nightelf-options-menu-background.blp"
    };
    static const char* themeBorders[4] = {
        "UI\\Widgets\\EscMenu\\Human\\human-options-menu-border.blp",
        "UI\\Widgets\\EscMenu\\Orc\\orc-options-menu-border.blp",
        "UI\\Widgets\\EscMenu\\Undead\\undead-options-menu-border.blp",
        "UI\\Widgets\\EscMenu\\NightElf\\nightelf-options-menu-border.blp"
    };
    static const char* typeNames[9][DDH_SUMMARY_CHART_TYPES] = {
        { "物理", "法术", "纯粹", "移除" },
        { "Physical", "Magic", "Pure", "Removal" },
        { "Физический", "Магия", "Чистый", "Удаление" },
        { "Fysisk", "Magi", "Ren", "Borttagning" },
        { "Physisch", "Magie", "Rein", "Entfernung" },
        { "Vật lý", "Phép", "Thuần", "Loại bỏ" },
        { "물리", "마법", "순수", "제거" },
        { "Físico", "Magia", "Puro", "Eliminación" },
        { "Físico", "Magia", "Puro", "Remoção" },
    };
    static const char* titles[9] = {
        "阵亡总结", "Death Summary", "Сводка смерти",
        "Dödssammanfattning", "Todesübersicht", "Tổng kết tử vong",
        "사망 요약", "Resumen de muerte", "Resumo de morte"
    };
    static const char* damageTypeLabels[9] = {
        "伤害类型", "Damage Type", "Тип урона", "Skadetyp",
        "Schadensart", "Loại sát thương", "피해 유형",
        "Tipo de daño", "Tipo de dano"
    };
    static const char* heroDamageLabels[9] = {
        "英雄伤害", "Hero Damage", "Урон герою", "Hjälteskada",
        "Heldenschaden", "Sát thương anh hùng", "영웅 피해",
        "Daño al héroe", "Dano ao herói"
    };
    static const char* totalDamageLabels[9] = {
        "总伤害", "Total Damage", "Общий урон", "Total skada",
        "Gesamtschaden", "Tổng sát thương", "총 피해",
        "Daño total", "Dano total"
    };
    static const char* otherLabels[9] = {
        "其他", "Other", "Другое", "Övriga", "Sonstige",
        "Khác", "기타", "Otros", "Outros"
    };
    static const uint32_t typeColors[DDH_SUMMARY_CHART_TYPES] = {
        0xFFFF7070u, 0xFF70B0FFu, 0xFFFFFFFFu, 0xFFC080FFu
    };
    static const char* typeBars[DDH_SUMMARY_CHART_TYPES] = {
        "ReplaceableTextures\\TeamColor\\TeamColor00.blp",
        "ReplaceableTextures\\TeamColor\\TeamColor01.blp",
        "ReplaceableTextures\\TeamColor\\TeamColor08.blp",
        "ReplaceableTextures\\TeamColor\\TeamColor03.blp"
    };
    char buffer[96];
    char killer[96] = { 0 };
    char window[96] = { 0 };
    float typeTotal[DDH_SUMMARY_CHART_TYPES] = { 0, 0, 0, 0 };
    float bucketType[DDH_SUMMARY_CHART_SECONDS][DDH_SUMMARY_CHART_TYPES];
    float sourceType[DDH_SUMMARY_CHART_MAX_SRC][DDH_SUMMARY_CHART_TYPES];
    float sourceTotal[DDH_SUMMARY_CHART_MAX_SRC] = { 0 };
    memset(bucketType, 0, sizeof(bucketType));
    memset(sourceType, 0, sizeof(sourceType));
    DdhSummaryApplyLayout();
    DdhSummaryHoverReset();

    uint32_t ui = DdhSummaryGetUi();
    if (!ui) return;
    if (g_ddhSummaryUi == ui)
        DdhSummaryHideFrames();
    else
        DdhSummaryResetFrames(ui);

    /* 缩版不显示背景和边框，只保留头像/模型与四类伤害彩条；展开版才有原生金框。 */
    if (g_ddhSummaryCollapsed)
    {
        if (g_ddhSummaryBg) DdhSummaryFrameShow(g_ddhSummaryBg, 0);
    }
    else
    {
        const int theme = DdhSummaryThemeIndex();
        if (!g_ddhSummaryBg)
        {
            __try { g_ddhSummaryBg = ((fn_ddh_summary_create_backdrop_t)(uintptr_t)g_ddhSummaryCreateBackdrop)(ui, 0, 0); }
            __except (EXCEPTION_EXECUTE_HANDLER) { g_ddhSummaryBg = 0; }
        }
        if (g_ddhSummaryBg && g_ddhSummaryThemeIndex != theme)
        {
            __try
            {
                ((fn_ddh_summary_setbackdrop_t)(uintptr_t)g_ddhSummarySetBackdrop)
                    ((void*)(uintptr_t)g_ddhSummaryBg, 0,
                     themeBackgrounds[theme], 0xFFu, 1u,
                     themeBorders[theme], 1u);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
            g_ddhSummaryThemeIndex = theme;
        }
        /* 字段实验：CBackdropFrame 的 backdrop 参数默认值：
           +0x1B8 角大小默认 0.025，+0x1C0..+0x1CC 为 0（疑似背景内缩 4 个 float）。
           按原生 AllianceBackdrop 的设置写入 CornerSize 0.048 / Insets 0.01，
           让背景缩进边框。 */
        if (g_ddhSummaryBg)
        {
            __try
            {
                float* q = (float*)(uintptr_t)g_ddhSummaryBg;
                q[0x1B8 / 4] = 0.048f;
                q[0x1BC / 4] = 0.008f;
                q[0x1C0 / 4] = 0.008f;
                q[0x1C4 / 4] = 0.008f;
                q[0x1C8 / 4] = 0.008f;
                q[0x1CC / 4] = 0.008f;
                q[0x1D0 / 4] = 0.008f;
                q[0x1D4 / 4] = 0.008f;
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
        }
        /* 边框/背景向外扩大：左、上、下各 +0.012，右边贴屏幕边缘不动。 */
        DdhSummarySetRect(g_ddhSummaryBg,
                          g_ddhSummaryX - 0.024f, g_ddhSummaryY + 0.024f,
                          g_ddhSummaryX + g_ddhSummaryW, g_ddhSummaryY - g_ddhSummaryH - 0.012f);
        DdhSummaryFrameShow(g_ddhSummaryBg, 1);
        {
            static int probeDone = 0;
            if (!probeDone) { probeDone = 1; DdhSummaryBgProbe(ui, g_ddhSummaryBg); }
        }
    }
    /* Keep a stable stack: black tracks, colored fills, then text. If a
       zero-damage type first acquires a colored bar in a later render, the new
       backdrop must not be appended above an existing text frame. */
    for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
        DdhSummaryBarFrame(60 + t);
    for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
        DdhSummaryBarFrame(20 + t);
    if (g_ddhSummaryCollapsed)
    {
        DdhSummaryChartRenderCollapsed();
        return;
    }

    for (int b = 0; b < DDH_SUMMARY_CHART_SECONDS; ++b)
    {
        for (int i = 0; i < g_ddhSummaryChart.segCount[b]; ++i)
        {
            const int type = g_ddhSummaryChart.seg[b][i].type;
            const int source = g_ddhSummaryChart.seg[b][i].src;
            const float amount = g_ddhSummaryChart.seg[b][i].amount;
            bucketType[b][type] += amount;
            typeTotal[type] += amount;
            sourceType[source][type] += amount;
            sourceTotal[source] += amount;
        }
    }

    float grand = 0.0f, typeMax = 0.0f, sourceMax = 0.0f;
    for (int b = 0; b < DDH_SUMMARY_CHART_SECONDS; ++b) grand += g_ddhSummaryChart.total[b];
    for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
        if (typeTotal[t] > typeMax) typeMax = typeTotal[t];
    for (int s = 0; s < g_ddhSummaryChart.sourceCount; ++s)
        if (sourceTotal[s] > sourceMax) sourceMax = sourceTotal[s];
    DdhSummaryKillerText(killer, sizeof(killer));
    DdhSummaryWindowText(window, sizeof(window));

    DdhSummaryIcon(10, g_ddhSummaryChart.fatalCode,
        g_ddhSummaryX + 0.005f, g_ddhSummaryY + 0.001f, 0.026f, 0.032f);
    DdhSummaryHoverAdd(g_ddhSummaryChart.fatalName,
                       g_ddhSummaryX + 0.005f, g_ddhSummaryY + 0.001f, 0.026f, 0.032f);
    const int language = DdhSummaryLanguageId();
    DdhSummaryText(0, titles[language],
                   g_ddhSummaryX + 0.035f, g_ddhSummaryY,
                   g_ddhSummaryFont * 1.02f, 0xFFF0E0C0u);
    DdhSummaryText(1, killer, g_ddhSummaryX + 0.035f,
                   g_ddhSummaryY - 0.017f, g_ddhSummaryFont * 0.52f,
                   0xFFD0D0D0u);
    DdhSummaryText(3, window, g_ddhSummaryX + 0.248f,
                   g_ddhSummaryY - 0.002f, g_ddhSummaryFont * 0.46f,
                   0xFFA8A8A8u);
    DdhSummaryText(4, ">>>",
                   g_ddhSummaryX + g_ddhSummaryW - 0.030f,
                   g_ddhSummaryY - 0.003f,
                   g_ddhSummaryFont * 0.85f, 0xFFFFD080u);

    DdhSummaryText(5, damageTypeLabels[language],
                   g_ddhSummaryX + 0.008f,
                   g_ddhSummaryY - 0.037f, g_ddhSummaryFont * 0.78f,
                   0xFFE8E8E8u);
    DdhSummaryText(6, heroDamageLabels[language],
                   g_ddhSummaryX + 0.196f,
                   g_ddhSummaryY - 0.037f, g_ddhSummaryFont * 0.78f,
                   0xFFE8E8E8u);

    for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
    {
        const float rowY = g_ddhSummaryY - 0.055f - (float)t * 0.0168f;
        DdhSummaryFormatAmount(buffer, sizeof(buffer), typeTotal[t]);
        DdhSummaryTextRightTo(10 + t, buffer, g_ddhSummaryX + 0.060f,
                              rowY + 0.0008f, g_ddhSummaryFont * 0.62f,
                              0xFFD8D8D8u);
        DdhSummarySetBar(60 + t, "Textures\\Black32.blp",
                         g_ddhSummaryX + 0.060f, rowY + 0.001f,
                         g_ddhSummaryX + 0.125f, rowY - 0.010f);
        if (typeTotal[t] > 0.01f)
        {
            float width = typeTotal[t] / (typeMax > 0.01f ? typeMax : 1.0f) * 0.065f;
            if (width < 0.003f) width = 0.003f;
            DdhSummarySetBar(20 + t, typeBars[t],
                             g_ddhSummaryX + 0.060f, rowY + 0.001f,
                             g_ddhSummaryX + 0.060f + width, rowY - 0.010f);
        }
        DdhSummaryText(14 + t,
                       typeNames[language][t],
                       g_ddhSummaryX + 0.064f, rowY + 0.0008f,
                       g_ddhSummaryFont * 0.66f, typeColors[t]);
    }

    {
        const float totalY = g_ddhSummaryY - 0.125f;
        DdhSummaryFormatAmount(buffer, sizeof(buffer), grand);
        DdhSummaryTextRightTo(2, buffer, g_ddhSummaryX + 0.060f, totalY,
                              g_ddhSummaryFont * 0.66f, 0xFFF0D080u);
        DdhSummaryText(7, totalDamageLabels[language],
                       g_ddhSummaryX + 0.064f, totalY,
                       g_ddhSummaryFont * 0.66f, 0xFFF0E0C0u);
    }

    int order[DDH_SUMMARY_CHART_MAX_SRC];
    int sourceCount = 0;
    for (int s = 0; s < g_ddhSummaryChart.sourceCount; ++s) order[sourceCount++] = s;
    for (int i = 1; i < sourceCount; ++i)
    {
        int value = order[i], j = i - 1;
        while (j >= 0 && sourceTotal[order[j]] < sourceTotal[value])
        {
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = value;
    }
    const int mainSourceCount = sourceCount > 7 ? 6 : sourceCount;
    for (int k = 0; k < mainSourceCount; ++k)
    {
        const int source = order[k];
        const float rowY = g_ddhSummaryY - 0.055f - (float)k * 0.0148f;
        DdhSummaryIcon(k, g_ddhSummaryChart.source[source].code,
                       g_ddhSummaryX + 0.193f, rowY + 0.001f,
                       0.011f, 0.013f);
        DdhSummaryHoverAdd(g_ddhSummaryChart.source[source].label,
                           g_ddhSummaryX + 0.193f, rowY + 0.001f,
                           0.011f, 0.013f);
        DdhSummaryFormatAmount(buffer, sizeof(buffer), sourceTotal[source]);
        DdhSummaryTextRightTo(20 + k, buffer, g_ddhSummaryX + 0.242f,
                              rowY + 0.0008f, g_ddhSummaryFont * 0.62f,
                              0xFFD8D8D8u);
        float cursor = g_ddhSummaryX + 0.242f;
        const float totalWidth = sourceTotal[source] / (sourceMax > 0.01f ? sourceMax : 1.0f) * 0.073f;
        const float sourceDenominator = sourceTotal[source] > 0.01f
            ? sourceTotal[source] : 1.0f;
        for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
        {
            if (sourceType[source][t] <= 0.01f) continue;
            float width = sourceType[source][t] / sourceDenominator * totalWidth;
            if (width < 0.002f) width = 0.002f;
            DdhSummarySetBar(30 + k * DDH_SUMMARY_CHART_TYPES + t, typeBars[t],
                             cursor, rowY + 0.001f, cursor + width, rowY - 0.009f);
            cursor += width;
        }
    }

    if (sourceCount > mainSourceCount)
    {
        const float rowY = g_ddhSummaryY - 0.055f - (float)mainSourceCount * 0.0148f;
        float otherTotal = 0.0f;
        float otherType[DDH_SUMMARY_CHART_TYPES] = { 0, 0, 0, 0 };
        for (int i = mainSourceCount; i < sourceCount; ++i)
        {
            const int source = order[i];
            otherTotal += sourceTotal[source];
            for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
                otherType[t] += sourceType[source][t];
        }
        DdhSummaryText(26, otherLabels[language],
                       g_ddhSummaryX + 0.193f, rowY + 0.0008f,
                       g_ddhSummaryFont * 0.58f, 0xFFB8B8B8u);
        DdhSummaryFormatAmount(buffer, sizeof(buffer), otherTotal);
        DdhSummaryTextRightTo(27, buffer, g_ddhSummaryX + 0.242f,
                              rowY + 0.0008f, g_ddhSummaryFont * 0.62f,
                              0xFFD8D8D8u);
        float cursor = g_ddhSummaryX + 0.242f;
        const float totalWidth = otherTotal / (sourceMax > 0.01f ? sourceMax : 1.0f) * 0.073f;
        const float denominator = otherTotal > 0.01f ? otherTotal : 1.0f;
        for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
        {
            if (otherType[t] <= 0.01f) continue;
            float width = otherType[t] / denominator * totalWidth;
            if (width < 0.002f) width = 0.002f;
            DdhSummarySetBar(54 + t, typeBars[t],
                             cursor, rowY + 0.001f, cursor + width, rowY - 0.009f);
            cursor += width;
        }
    }

    const float base = g_ddhSummaryY - 0.262f;
    const float top = g_ddhSummaryY - 0.196f;
    const float maxHeight = top - base;
    /* 柱状图整体右移到内容左边距，并略缩柱宽/间距，让最右 00:45 也收进边框内。 */
    const float barWidth = 0.023f;
    const float gap = 0.0084f;
    const float startX = g_ddhSummaryX + 0.014f;
    const float maximum = g_ddhSummaryChart.maxTotal > 0.01f ? g_ddhSummaryChart.maxTotal : 1.0f;
    for (int i = 0; i < DDH_SUMMARY_CHART_SECONDS; ++i)
    {
        const float amount = g_ddhSummaryChart.total[i];
        const float height = amount / maximum * maxHeight;
        const float x0 = startX + (float)i * (barWidth + gap);
        if (amount > 0.01f)
        {
            const float denominator = amount > 0.01f ? amount : 1.0f;
            float cursorY = base;
            for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
            {
                if (bucketType[i][t] <= 0.01f) continue;
                const float segmentHeight = bucketType[i][t] / denominator * height;
                if (segmentHeight <= 0.0f) continue;
                DdhSummarySetBar(
                    64 + i * DDH_SUMMARY_CHART_TYPES + t, typeBars[t],
                    x0, cursorY + segmentHeight, x0 + barWidth, cursorY);
                cursorY += segmentHeight;
            }
        }
        DdhSummaryFormatAmount(buffer, sizeof(buffer), amount);
        if (amount > 0.01f)
        {
            const float labelHeight = g_ddhSummaryFont * 0.52f;
            DdhSummaryText(40 + i, buffer, x0 - 0.002f,
                           base + height + labelHeight + 0.004f,
                           labelHeight, 0xFFFFD080u);
        }
        const uint32_t secondsAgo =
            (uint32_t)(DDH_SUMMARY_CHART_SECONDS - 1 - i);
        const uint32_t labelSec = g_ddhSummaryChart.endGameSec > secondsAgo
            ? g_ddhSummaryChart.endGameSec - secondsAgo : 0u;
        DdhSummaryGameClockText(labelSec, buffer, sizeof(buffer));
        DdhSummaryText(50 + i, buffer, x0 + 0.003f, base - g_ddhSummaryFont * 1.05f,
                       g_ddhSummaryFont * 0.62f, 0xFFB0B0B0u);
    }
    /* 模型不在这里更新：渲染只画数值。模型只在“显示/展开切换”时更新一次，
       避免每次重绘都去写引擎的模型帧对象（那是崩溃高危点）。 */
}

static void DdhSummaryChartHide(void);

/* 模型同步：只在“显示 / 展开-缩版切换”时调用一次，渲染流程不再碰模型帧。 */
static void DdhSummaryModelSync(void)
{
    if (!DdhModel2Active() || !g_ddhSummaryChart.fatalCode)
    {
        g_ddhModel2Visible = 0;
        DdhModel2Hide();
        DdhSummaryModelTimerSync(0);
        return;
    }
    const int collapsed = g_ddhSummaryCollapsed != 0;
    const DWORD timingStart = GetTickCount();
    if (collapsed)
        g_ddhModel2Visible = DdhModel2Update(g_ddhSummaryChart.fatalCode,
            g_ddhSummaryX - 0.004f, g_ddhSummaryY - 0.006f, 0.090f, 0.0857f);
    else
    {
        /* 展开面板不再显示 3D 模型，只保留标题区的 2D 类型图标。 */
        g_ddhModel2Visible = 0;
        DdhModel2Hide();
    }
    const DWORD timingUpdate = GetTickCount();
    if (!g_ddhModel2Visible) DdhModel2Hide();
    DdhSummaryModelTimerSync(g_ddhModel2Visible && g_ddhModel2AnimatedCam);
    const DWORD timingHide = GetTickCount();
    if (timingHide - timingStart >= 3)
        LogLine("SummaryModelTiming: update=%u hide=%u total=%u ms collapsed=%d visible=%d",
                timingUpdate - timingStart, timingHide - timingUpdate,
                timingHide - timingStart, collapsed, g_ddhModel2Visible);
    /* 缩版模型占用头像区时隐藏 2D 图标；展开版的 2D 图标位于红框标题区，
       与右侧 3D 模型同时显示。 */
    {
        const uint32_t iconFrame = DdhSummaryIconFrame(11);
        if (iconFrame && collapsed)
            DdhSummaryFrameShow(iconFrame, g_ddhModel2Visible ? 0u : 1u);
    }
}

/* 第一次伤害后预创建阵亡总结的全部帧，避免第一次死亡弹出时现建帧卡顿。
   只创建并隐藏，不显示数据；真实阵亡时直接复用。 */
static void DdhSummaryPrewarm(void)
{
    if (InterlockedCompareExchange(&g_ddhSummaryPrewarmed, 1, 0) != 0) return;
    if (!DdhSummaryDisplayEnabled()) return;
    /* 游戏线程、非读图高峰：此时再挂 Win32 散文件钩子，保证贴图虚拟文件生效。 */
    DdhInstallVirtualWin32Hooks();
    __try
    {
        if (!DdhSummaryInitUi()) return;
        if (!DdhSummaryGetUi()) return;
        memset(&g_ddhSummaryChart, 0, sizeof(g_ddhSummaryChart));
        g_ddhSummaryChart.valid = 1;
        g_ddhSummaryChart.fatalOwnerPid = 0xFFFFFFFFu;
        InterlockedExchange(&g_ddhSummaryCollapsed, 0);
        DdhSummaryChartRender();
        InterlockedExchange(&g_ddhSummaryCollapsed, 1);
        DdhSummaryChartRender();
        for (int i = 0; i < DDH_SUMMARY_CHART_SECONDS; ++i)
            for (int t = 0; t < DDH_SUMMARY_CHART_TYPES; ++t)
                DdhSummaryBarFrame(64 + i * DDH_SUMMARY_CHART_TYPES + t);
        DdhSummaryHideFrames();
        g_ddhSummaryChart.valid = 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        LogLine("阵亡总结：预创建帧异常 code=%08X（已吞掉）",
                (unsigned)GetExceptionCode());
    }
}

/* 销毁模型帧并清零句柄。只允许在帧仍属于当前 UI 时调用（引擎换图/重建 UI
   会自己释放帧，此时只能丢句柄，不能对旧地址调 DestroyFrame）。 */
static void DdhSummaryDestroyModelFrames(void)
{
    g_ddhModel2Visible = 0;
    DdhSummaryModelTimerSync(0);
    g_ddhModel2AnimatedCam = 0;
    g_ddhModel2TeamColorSlot = 0xFFFFFFFFu;
    g_ddhModel2TeamColorLastMap = 0xFFFFFFFFu;
    if (g_ddhNatDzDestroyFrame)
    {
        __try
        {
            if (g_ddhModel2Ctrl)  ((void (__cdecl*)(uint32_t))(uintptr_t)g_ddhNatDzDestroyFrame)(g_ddhModel2Ctrl);
            if (g_ddhModelPanel)  ((void (__cdecl*)(uint32_t))(uintptr_t)g_ddhNatDzDestroyFrame)(g_ddhModelPanel);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    else
    {
        DdhModel2Hide();   /* 无法销毁时至少先隐藏，避免残留旧面板 */
    }
    g_ddhModel2Ctrl = 0;
    g_ddhModelPanel = 0;
    g_ddhSummaryModel2Code = 0;
    g_ddhModel2ParamsCode = 0;
    g_ddhModel2TexTheme = -1;
}

static bool DdhSummaryChartShow(uint32_t victim)
{
    /* 每次新的英雄阵亡都重新显示：同一玩家的多个英雄共用同一个面板，
       已有面板时在原面板内刷新数据并重新从缩版开始。重复伤害/嵌套伤害在
       DDH_WM_DAMAGE_DEFERRED 里由 pending 合并为一次显示，不会重复触发。 */

    /* 保障：首次显示前一定已挂好散文件钩子（正常路径在首次伤害预创建时已挂）。 */
    DdhInstallVirtualWin32Hooks();

    const DWORD timingStart = GetTickCount();

    if (!DdhSummaryInitUi()) return false;
    const DWORD timingInit = GetTickCount();
    if (!DdhSummaryChartBuild(victim)) return false;
    const DWORD timingBuild = GetTickCount();

    /* 同一玩家的多个英雄共用同一个面板：面板还在显示且仍是同一 UI 时，
       先销毁旧的模型帧再按新阵亡重建，避免残留旧模型面板形成多个面板。 */
    if (InterlockedCompareExchange(&g_ddhSummaryShown, 0, 0) &&
        g_ddhSummaryUi && g_ddhSummaryUi == DdhSummaryGetUi())
    {
        DdhModel2Init();
        DdhSummaryDestroyModelFrames();
    }

    /* 复活/重开时引擎会重建 UI 并销毁挂在它下面的帧，而我们的句柄还留着。
       这里“只丢句柄、不碰旧帧”：直接从 0 开始重新创建，避免往已释放对象上写。 */
    g_ddhModelPanel = 0;
    g_ddhModel2Ctrl = 0;
    g_ddhModel2Visible = 0;
    g_ddhSummaryModel2Code = 0;
    g_ddhModel2ParamsCode = 0;
    g_ddhModel2TexTheme = -1;

    InterlockedExchange(&g_ddhSummaryCollapsed, 1);
    DdhSummaryChartRender();
    const DWORD timingRender = GetTickCount();
    InterlockedExchange(&g_ddhSummaryShown, 1);
    /* 3D 模式在本次显示里直接建模型；2D 模式不建。不再先画 2D 图标再换模型。 */
    DdhSummaryModelSync();
    const DWORD timingModel = GetTickCount();
    InterlockedExchange(&g_ddhSummaryHideAt, (LONG)(GetTickCount() + 20000u));
    if (g_gameWnd) SetTimer(g_gameWnd, DDH_SUMMARY_CHART_TIMER, 500u, NULL);
    if (timingModel - timingStart >= 5)
        LogLine("SummaryTiming: init=%u build=%u render=%u model=%u total=%u ms",
                timingInit - timingStart, timingBuild - timingInit,
                timingRender - timingBuild, timingModel - timingRender,
                timingModel - timingStart);
    if (InterlockedIncrement(&g_ddhSummaryLogCount) <= 10)
        LogLine("阵亡总结：原生面板已显示（victim=0x%08X，10 秒总伤 %.0f，来源 %d）",
                victim, (double)g_ddhSummaryChart.maxTotal,
                g_ddhSummaryChart.sourceCount);
    return true;
}

static bool DdhSummaryChartClick(int px, int py)
{
    if (!DdhSummaryDisplayEnabled())
    {
        DdhSummaryChartHide();
        return false;
    }
    if (!InterlockedCompareExchange(&g_ddhSummaryShown, 0, 0)) return false;
    RECT rc = { 0 };
    if (!g_gameWnd || !GetClientRect(g_gameWnd, &rc)) return false;
    const int cw = rc.right - rc.left;
    const int ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return false;

    /* Warcraft UI coordinates span 0..0.8 horizontally and 0..-0.6 vertically,
       while the client area has arbitrary pixel dimensions. */
    const float u = (float)px / ((float)cw * 1.25f);
    const float v = -(float)py * 0.6f / (float)ch;
    const bool collapsed = g_ddhSummaryCollapsed != 0;
    const float l = collapsed ? g_ddhSummaryX - 0.012f
                              : g_ddhSummaryX + g_ddhSummaryW - 0.042f;
    const float r = g_ddhSummaryX + g_ddhSummaryW + 0.002f;
    const float t = g_ddhSummaryY + 0.014f;
    const float b = g_ddhSummaryY - g_ddhSummaryH - (collapsed ? 0.002f : 0.014f);
    if (u < l || u > r || v > t || v < b) return false;

    InterlockedExchange(&g_ddhSummaryCollapsed,
                        g_ddhSummaryCollapsed ? 0 : 1);
    const DWORD timingStart = GetTickCount();
    DdhSummaryChartRender();
    const DWORD timingRender = GetTickCount();
    DdhSummaryModelSync();   /* 切换布局后同步模型 */
    const DWORD timingModel = GetTickCount();
    if (timingModel - timingStart >= 3)
        LogLine("SummaryToggleTiming: render=%u model=%u total=%u ms collapsed=%d",
                timingRender - timingStart, timingModel - timingRender,
                timingModel - timingStart, g_ddhSummaryCollapsed);
    InterlockedExchange(&g_ddhSummaryHideAt, (LONG)(GetTickCount() + 20000u));
    LogLine("阵亡总结：已切换为%s", g_ddhSummaryCollapsed ? "缩版" : "展开");
    return true;
}

static bool DdhSummaryChartToggleVisible(void)
{
    if (!DdhSummaryDisplayEnabled())
    {
        DdhSummaryChartHide();
        return false;
    }
    if (InterlockedCompareExchange(&g_ddhSummaryShown, 0, 0))
    {
        /* 按 ~ 的行为：缩版 → 展开；展开 → 隐藏。 */
        if (g_ddhSummaryCollapsed)
        {
            InterlockedExchange(&g_ddhSummaryCollapsed, 0);
            DdhSummaryChartRender();
            DdhSummaryModelSync();
            InterlockedExchange(&g_ddhSummaryHideAt, (LONG)(GetTickCount() + 20000u));
            LogLine("阵亡总结：按 ~ 展开");
            return true;
        }
        DdhSummaryChartHide();
        LogLine("阵亡总结：按 ~ 隐藏");
        return true;
    }
    if (!g_ddhSummaryChart.valid)
        return false;
    /* 隐藏状态下按 ~ 直接以展开版显示。 */
    InterlockedExchange(&g_ddhSummaryCollapsed, 0);
    DdhSummaryChartRender();
    InterlockedExchange(&g_ddhSummaryShown, 1);
    DdhSummaryModelSync();
    InterlockedExchange(&g_ddhSummaryHideAt, (LONG)(GetTickCount() + 20000u));
    if (g_gameWnd) SetTimer(g_gameWnd, DDH_SUMMARY_CHART_TIMER, 500u, NULL);
    LogLine("阵亡总结：按 ~ 展开显示");
    return true;
}

static void DdhSummaryChartHide(void)
{
    g_ddhModel2Visible = 0;
    DdhSummaryModelTimerSync(0);
    /* 真正销毁模型帧：泄漏的帧会留在引擎 UI 树里，父节点被销毁后变成悬空指针，
       引擎下一帧遍历 UI 就会跳到已释放内存（dump 里 EIP 落在堆地址）。 */
    if (g_ddhModelPanel || g_ddhModel2Ctrl)
        DdhSummaryDestroyModelFrames();
    else
    {
        g_ddhSummaryModel2Code = 0;
        g_ddhModel2ParamsCode = 0;
        g_ddhModel2TexTheme = -1;
    }

    if (!InterlockedExchange(&g_ddhSummaryShown, 0)) return;
    const uint32_t ui = DdhSummaryGetUi();
    if (ui && ui == g_ddhSummaryUi)
        DdhSummaryHideFrames();
    else
        DdhSummaryResetFrames(0);
    InterlockedExchange(&g_ddhSummaryHideAt, 0);
    if (g_gameWnd) KillTimer(g_gameWnd, DDH_SUMMARY_CHART_TIMER);
}

static bool DdhSummaryChartCloseVisible(void)
{
    if (!InterlockedCompareExchange(&g_ddhSummaryShown, 0, 0)) return false;
    DdhSummaryChartHide();
    return true;
}

static void DdhSummaryChartTick(void)
{
    if (!DdhSummaryDisplayEnabled())
    {
        DdhSummaryChartHide();
        return;
    }
    if (g_ddhModel2CameraRetry && g_ddhSummaryChart.fatalCode &&
        InterlockedCompareExchange(&g_ddhStormWarmDone, 0, 0) != 0)
    {
        g_ddhModel2CameraRetry = 0;
        g_ddhModel2ParamsCode = 0;
        DdhSummaryModelSync();
    }
    if (g_ddhModel2Visible && g_ddhModel2Ctrl && g_ddhModel2TeamColorSlot != 0xFFFFFFFFu)
        DdhModel2ApplyTeamColor(g_ddhModel2Ctrl, g_ddhModel2TeamColorSlot);
    const LONG hideAt = InterlockedCompareExchange(&g_ddhSummaryHideAt, 0, 0);
    if (hideAt && (LONG)GetTickCount() >= hideAt)
        DdhSummaryChartHide();
}
