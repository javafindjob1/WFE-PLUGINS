using System.Drawing;
using System.Globalization;
using System.Runtime.InteropServices;
using DdhWebHost;
using War3DeathSettlement.Core;

namespace War3DeathSettlement.Desktop;

/// <summary>
/// Native fallback window used when WebView2 is unavailable (internet cafés,
/// trimmed Windows images) or when <c>--native</c> / <c>DSS_DESKTOP_NATIVE=1</c>
/// is passed. Reads the same SQLite pages as the Vue UI and keeps the same
/// colours as the desktop theme, but uses only WinForms controls.
/// </summary>
internal sealed class NativeDesktopForm : Form
{
    private const int SettlementPageSize = 200;
    private const int EventPageSize = 500;

    private static readonly Color PageBack = Color.FromArgb(17, 18, 15);
    private static readonly Color PanelBack = Color.FromArgb(23, 24, 21);
    private static readonly Color GridBack = Color.FromArgb(20, 21, 18);
    private static readonly Color GridAltBack = Color.FromArgb(24, 25, 21);
    private static readonly Color GridLine = Color.FromArgb(48, 50, 40);
    private static readonly Color Gold = Color.FromArgb(201, 160, 74);
    private static readonly Color TextMain = Color.FromArgb(238, 226, 195);
    private static readonly Color TextMuted = Color.FromArgb(164, 158, 142);
    private static readonly Color SelectionBack = Color.FromArgb(60, 50, 30);

    private readonly string? _reason;
    private readonly System.Windows.Forms.Timer _timer = new() { Interval = 1500 };
    private readonly Font _titleFont = new("Microsoft YaHei UI", 15.0f, FontStyle.Bold);
    private readonly Font _tabFont = new("Microsoft YaHei UI", 9.5f, FontStyle.Bold);
    private readonly Font _boldFont = new("Microsoft YaHei UI", 9.0f, FontStyle.Bold);
    private readonly Font _bodyFont = new("Microsoft YaHei UI", 9.0f);

    private readonly Label _titleLabel;
    private readonly Label _statusLabel;
    private readonly Label _metaLabel;
    private readonly TextBox _searchBox;
    private readonly ComboBox _historyCombo;
    private readonly Button _refreshButton;
    private readonly Button _liveButton;
    private readonly TabControl _tabs;
    private readonly Grid _settleGrid;
    private readonly Grid _eventGrid;
    private readonly Grid _unitGrid;
    private readonly Label _settlePageLabel;
    private readonly Label _eventPageLabel;
    private readonly Button _settlePrev;
    private readonly Button _settleNext;
    private readonly Button _eventPrev;
    private readonly Button _eventNext;

    private readonly Dictionary<long, SettlementRow> _settlementRows = new();
    private readonly Dictionary<uint, UnitRow> _unitRows = new();

    private string _sessionId = "";
    private string _activeSessionId = "";
    private string _query = "";
    private int _settlePage;
    private int _eventPage;
    private int _settleTotal;
    private int _eventTotal;
    private int _generation;
    private bool _loading;
    private bool _suppressHistory;
    private bool _shown;

    public NativeDesktopForm(string? reason = null)
    {
        _reason = reason;

        Text = "魔兽死亡结算（原生模式）";
        StartPosition = FormStartPosition.CenterScreen;
        Size = new Size(1280, 820);
        MinimumSize = new Size(980, 620);
        BackColor = PageBack;
        ForeColor = TextMain;
        Font = _bodyFont;
        KeyPreview = true;
        DoubleBuffered = true;
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

        _titleLabel = new Label
        {
            Text = "魔兽死亡结算 · 原生模式",
            Dock = DockStyle.Fill,
            TextAlign = ContentAlignment.MiddleLeft,
            ForeColor = Gold,
            Font = _titleFont,
            BackColor = PanelBack,
        };
        _statusLabel = new Label
        {
            Text = reason ?? "正在读取 SQLite…",
            Dock = DockStyle.Fill,
            TextAlign = ContentAlignment.MiddleLeft,
            ForeColor = reason is null ? TextMuted : Color.FromArgb(226, 178, 96),
            Font = _bodyFont,
            BackColor = PanelBack,
            AutoEllipsis = true,
        };
        _metaLabel = new Label
        {
            Text = "",
            Dock = DockStyle.Fill,
            TextAlign = ContentAlignment.MiddleLeft,
            ForeColor = TextMuted,
            Font = _bodyFont,
            BackColor = PanelBack,
            AutoEllipsis = true,
        };

        _searchBox = new TextBox
        {
            Width = 250,
            BorderStyle = BorderStyle.FixedSingle,
            BackColor = Color.FromArgb(28, 29, 25),
            ForeColor = TextMain,
            Font = _bodyFont,
            PlaceholderText = "搜索单位 / 类型码 / 地址，回车应用",
        };
        _searchBox.KeyDown += (_, e) =>
        {
            if (e.KeyCode == Keys.Enter)
            {
                e.SuppressKeyPress = true;
                ApplySearch();
            }
        };

        _refreshButton = MakeButton("刷新");
        _refreshButton.Click += (_, _) => RefreshData();
        _liveButton = MakeButton("当前对局");
        _liveButton.Click += (_, _) => SelectLive();

        _historyCombo = new ComboBox
        {
            Width = 430,
            DropDownStyle = ComboBoxStyle.DropDownList,
            FlatStyle = FlatStyle.Flat,
            BackColor = Color.FromArgb(28, 29, 25),
            ForeColor = TextMain,
            Font = _bodyFont,
        };
        _historyCombo.SelectedIndexChanged += (_, _) =>
        {
            if (_suppressHistory) return;
            if (_historyCombo.SelectedItem is not HistoryItem item) return;
            _sessionId = item.SessionId;
            _settlePage = 0;
            _eventPage = 0;
            _timer.Enabled = _sessionId.Length == 0;
            RefreshData();
        };
        _historyCombo.DropDown += (_, _) => ReloadHistory();
        _historyCombo.DrawMode = DrawMode.OwnerDrawFixed;
        _historyCombo.ItemHeight = 22;
        _historyCombo.DrawItem += (_, e) =>
        {
            if (e.Index < 0) return;
            bool selected = (e.State & DrawItemState.Selected) != 0;
            using (var back = new SolidBrush(selected ? SelectionBack : PanelBack))
            {
                e.Graphics.FillRectangle(back, e.Bounds);
            }
            string text = _historyCombo.Items[e.Index]?.ToString() ?? "";
            TextRenderer.DrawText(
                e.Graphics,
                text,
                _bodyFont,
                e.Bounds,
                selected ? Gold : TextMain,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
        };

        var bar = new FlowLayoutPanel
        {
            Dock = DockStyle.Fill,
            FlowDirection = FlowDirection.LeftToRight,
            WrapContents = false,
            BackColor = PanelBack,
            Padding = new Padding(0, 3, 0, 0),
        };
        bar.Controls.Add(_searchBox);
        bar.Controls.Add(_refreshButton);
        bar.Controls.Add(MakeGap(12));
        bar.Controls.Add(MakeLabel("历史"));
        bar.Controls.Add(_historyCombo);
        bar.Controls.Add(_liveButton);

        var top = new TableLayoutPanel
        {
            Dock = DockStyle.Top,
            Height = 130,
            ColumnCount = 1,
            RowCount = 4,
            BackColor = PanelBack,
            Padding = new Padding(14, 8, 14, 6),
        };
        top.RowStyles.Add(new RowStyle(SizeType.Absolute, 32));
        top.RowStyles.Add(new RowStyle(SizeType.Absolute, 22));
        top.RowStyles.Add(new RowStyle(SizeType.Absolute, 20));
        top.RowStyles.Add(new RowStyle(SizeType.Absolute, 36));
        top.Controls.Add(_titleLabel, 0, 0);
        top.Controls.Add(_statusLabel, 0, 1);
        top.Controls.Add(_metaLabel, 0, 2);
        top.Controls.Add(bar, 0, 3);

        _tabs = new DarkTabs(_tabFont)
        {
            Dock = DockStyle.Fill,
            ItemSize = new Size(120, 32),
            SizeMode = TabSizeMode.Fixed,
            Font = _tabFont,
        };

        _settleGrid = MakeGrid(
            Col("时间", 110), Col("触发单位", 180), Col("类型码", 92), Col("实例ID", 104),
            Col("玩家", 78), Col("结局", 62), Col("实例", 52), Col("受击", 58),
            Col("总伤害", 92), Col("最大单次", 92), Col("最惨1秒", 92), Col("秒伤", 82),
            Col("存活s", 70), Col("战斗s", 70));
        _settleGrid.CellDoubleClick += (_, e) =>
        {
            if (e.RowIndex < 0) return;
            if (_settleGrid.Rows[e.RowIndex].Tag is long seq) ShowDetail(seq);
        };

        _eventGrid = MakeGrid(
            Col("时间", 110), Col("触发单位", 180), Col("伤害来源", 180),
            Col("攻击 / 远程 / 攻击类型 / 伤害类型", 230), Col("层", 46),
            Col("原始伤害", 84), Col("引擎伤害", 84), Col("地图伤害", 84),
            Col("净掉血", 84), Col("倍数", 64), Col("本层前血→后血", 160),
            Col("实例ID", 104), Col("触发玩家", 82), Col("实例ID", 104),
            Col("来源玩家", 82));

        _unitGrid = MakeGrid(
            Col("类型码", 92), Col("单位名称（称谓）", 210), Col("最小攻击力", 90),
            Col("最大攻击力", 90), Col("攻击范围", 80), Col("护甲", 60),
            Col("攻击速度", 80), Col("攻击间隔", 80), Col("攻击频率", 80),
            Col("单位总伤害", 96), Col("蝗虫", 54), Col("镜像", 54), Col("玩家", 72),
            Col("地址", 100));
        _unitGrid.CellDoubleClick += (_, e) =>
        {
            if (e.RowIndex < 0) return;
            if (_unitGrid.Rows[e.RowIndex].Tag is long addr &&
                _unitRows.TryGetValue((uint)addr, out UnitRow? unit))
            {
                ShowUnitDetail(unit);
            }
        };

        _settlePageLabel = MakePageLabel();
        _settlePrev = MakeButton("上一页");
        _settleNext = MakeButton("下一页");
        _settlePrev.Click += (_, _) =>
        {
            if (_settlePage <= 0) return;
            _settlePage--;
            RefreshData();
        };
        _settleNext.Click += (_, _) =>
        {
            if ((_settlePage + 1) * SettlementPageSize >= _settleTotal) return;
            _settlePage++;
            RefreshData();
        };
        var settlePager = MakePager(_settlePageLabel, _settlePrev, _settleNext);
        AddGridTab("死亡结算", _settleGrid, settlePager);

        _eventPageLabel = MakePageLabel();
        _eventPrev = MakeButton("上一页");
        _eventNext = MakeButton("下一页");
        _eventPrev.Click += (_, _) =>
        {
            if (_eventPage <= 0) return;
            _eventPage--;
            RefreshData();
        };
        _eventNext.Click += (_, _) =>
        {
            if ((_eventPage + 1) * EventPageSize >= _eventTotal) return;
            _eventPage++;
            RefreshData();
        };
        var eventPager = MakePager(_eventPageLabel, _eventPrev, _eventNext);
        AddGridTab("伤害事件", _eventGrid, eventPager);

        AddGridTab("战场单位", _unitGrid, null);

        Controls.Add(_tabs);
        Controls.Add(top);

        _timer.Tick += (_, _) => RefreshData();
        Shown += (_, _) =>
        {
            if (_shown) return;
            _shown = true;
            ApplyDarkTitleBar();
            ReloadHistory();
            RefreshData();
            _timer.Start();
        };
        FormClosed += (_, _) =>
        {
            _timer.Stop();
            _titleFont.Dispose();
            _tabFont.Dispose();
            _boldFont.Dispose();
            _bodyFont.Dispose();
        };
        KeyDown += (_, e) =>
        {
            if (e.KeyCode == Keys.F5)
            {
                e.SuppressKeyPress = true;
                RefreshData();
            }
            else if (e.Control && e.KeyCode == Keys.F)
            {
                e.SuppressKeyPress = true;
                _searchBox.Focus();
                _searchBox.SelectAll();
            }
        };
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        ApplyDarkTitleBar();
    }

    private void ApplyDarkTitleBar()
    {
        try
        {
            int dark = 1;
            DwmSetWindowAttribute(Handle, 20, ref dark, sizeof(int));
            int border = 0x000F1211;
            DwmSetWindowAttribute(Handle, 34, ref border, sizeof(int));
        }
        catch
        {
        }
    }

    private static Label MakeLabel(string text) => new()
    {
        Text = text,
        AutoSize = true,
        ForeColor = TextMuted,
        Font = new Font("Microsoft YaHei UI", 9.0f),
        Margin = new Padding(8, 8, 4, 0),
        BackColor = PanelBack,
    };

    private static Control MakeGap(int width) => new Panel
    {
        Width = width,
        Height = 1,
        BackColor = PanelBack,
    };

    private static Button MakeButton(string text) => new()
    {
        Text = text,
        AutoSize = false,
        Width = 86,
        Height = 28,
        FlatStyle = FlatStyle.Flat,
        BackColor = PanelBack,
        ForeColor = TextMain,
        Font = new Font("Microsoft YaHei UI", 9.0f),
        Margin = new Padding(6, 0, 0, 0),
        FlatAppearance =
        {
            BorderColor = Color.FromArgb(86, 76, 48),
            MouseOverBackColor = Color.FromArgb(45, 40, 28),
            MouseDownBackColor = Color.FromArgb(55, 48, 32),
        },
    };

    private static DataGridViewTextBoxColumn Col(string header, int width) => new()
    {
        HeaderText = header,
        Width = width,
        ReadOnly = true,
        SortMode = DataGridViewColumnSortMode.NotSortable,
        AutoSizeMode = DataGridViewAutoSizeColumnMode.None,
        DefaultCellStyle = new DataGridViewCellStyle { Padding = new Padding(6, 0, 0, 0) },
    };

    private Grid MakeGrid(params DataGridViewColumn[] columns)
    {
        var grid = new Grid
        {
            Dock = DockStyle.Fill,
            AllowUserToAddRows = false,
            AllowUserToDeleteRows = false,
            AllowUserToResizeRows = false,
            ReadOnly = true,
            RowHeadersVisible = false,
            MultiSelect = false,
            SelectionMode = DataGridViewSelectionMode.FullRowSelect,
            BackgroundColor = PageBack,
            BorderStyle = BorderStyle.None,
            CellBorderStyle = DataGridViewCellBorderStyle.SingleHorizontal,
            GridColor = GridLine,
            EnableHeadersVisualStyles = false,
            ColumnHeadersHeight = 32,
            ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.DisableResizing,
            AutoSizeRowsMode = DataGridViewAutoSizeRowsMode.None,
            RowTemplate = { Height = 26 },
            ColumnHeadersDefaultCellStyle = new DataGridViewCellStyle
            {
                BackColor = PanelBack,
                ForeColor = Gold,
                Font = _boldFont,
                Alignment = DataGridViewContentAlignment.MiddleLeft,
                Padding = new Padding(6, 0, 0, 0),
            },
            DefaultCellStyle = new DataGridViewCellStyle
            {
                BackColor = GridBack,
                ForeColor = TextMain,
                SelectionBackColor = SelectionBack,
                SelectionForeColor = TextMain,
                Font = _bodyFont,
            },
            AlternatingRowsDefaultCellStyle = new DataGridViewCellStyle { BackColor = GridAltBack },
        };
        grid.Columns.AddRange(columns);
        return grid;
    }

    private void AddGridTab(string title, Grid grid, Control? pager)
    {
        var page = new TabPage(title)
        {
            BackColor = PageBack,
            UseVisualStyleBackColor = false,
            Padding = new Padding(0),
        };
        if (pager is null)
        {
            page.Controls.Add(grid);
        }
        else
        {
            var layout = new TableLayoutPanel
            {
                Dock = DockStyle.Fill,
                ColumnCount = 1,
                RowCount = 2,
                BackColor = PageBack,
            };
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 36));
            layout.Controls.Add(grid, 0, 0);
            layout.Controls.Add(pager, 0, 1);
            page.Controls.Add(layout);
        }
        _tabs.TabPages.Add(page);
    }

    private static Label MakePageLabel() => new()
    {
        Text = "",
        AutoSize = true,
        ForeColor = TextMuted,
        Font = new Font("Microsoft YaHei UI", 9.0f),
        Margin = new Padding(10, 8, 0, 0),
    };

    private static Panel MakePager(Label label, Button prev, Button next)
    {
        var panel = new Panel { Dock = DockStyle.Fill, BackColor = PanelBack };
        var flow = new FlowLayoutPanel
        {
            Dock = DockStyle.Fill,
            FlowDirection = FlowDirection.LeftToRight,
            WrapContents = false,
            BackColor = PanelBack,
        };
        flow.Controls.Add(label);
        flow.Controls.Add(prev);
        flow.Controls.Add(next);
        panel.Controls.Add(flow);
        return panel;
    }

    private void ApplySearch()
    {
        _query = _searchBox.Text.Trim();
        _settlePage = 0;
        _eventPage = 0;
        RefreshData();
    }

    private void SelectLive()
    {
        _sessionId = "";
        _settlePage = 0;
        _eventPage = 0;
        _timer.Enabled = true;
        if (_historyCombo.Items.Count > 0)
        {
            _suppressHistory = true;
            _historyCombo.SelectedIndex = 0;
            _suppressHistory = false;
        }
        RefreshData();
    }

    private void ReloadHistory()
    {
        string current = _sessionId;
        List<HistoryFileInfo> list;
        try
        {
            list = DdhHistoryReader.List(DdhEventDb.FixedPath);
        }
        catch
        {
            return;
        }

        _suppressHistory = true;
        try
        {
            _historyCombo.Items.Clear();
            _historyCombo.Items.Add(new HistoryItem("", "当前对局（实时）"));
            foreach (HistoryFileInfo info in list)
            {
                string map = string.IsNullOrWhiteSpace(info.MapName) ? "未知地图" : info.MapName;
                string when = info.StartedAt.LocalDateTime.ToString("MM-dd HH:mm", CultureInfo.InvariantCulture);
                _historyCombo.Items.Add(new HistoryItem(
                    info.SessionId,
                    $"{when} · {map} · 死亡{info.SettlementCount} · 事件{info.EventCount}"));
            }
            int index = 0;
            for (int i = 0; i < _historyCombo.Items.Count; i++)
            {
                if (_historyCombo.Items[i] is HistoryItem item && item.SessionId == current)
                {
                    index = i;
                    break;
                }
            }
            _historyCombo.SelectedIndex = index;
        }
        finally
        {
            _suppressHistory = false;
        }
    }

    private async void RefreshData()
    {
        if (_loading || IsDisposed) return;
        _loading = true;
        int generation = ++_generation;
        string session = _sessionId;
        string query = _query;
        int settlePage = _settlePage;
        int eventPage = _eventPage;

        try
        {
            var loaded = await Task.Run(() =>
            {
                string database = DdhEventDb.FixedPath;
                SettlementSnapshot snapshot = SnapshotReader.Read(database, 0, session);
                string sid = snapshot.SessionId.Length > 0 ? snapshot.SessionId : session;
                SettlementPage settlements = SnapshotReader.ReadSettlementPage(
                    database, sid, query, settlePage, SettlementPageSize, "", 0);
                EventPage events = SnapshotReader.ReadEventPage(
                    database, sid, query, eventPage, EventPageSize, "", false, "", false, 0);
                return (snapshot, settlements, events);
            });

            if (IsDisposed || generation != _generation) return;

            _activeSessionId = loaded.snapshot.SessionId;
            _settlePage = loaded.settlements.Page;
            _eventPage = loaded.events.Page;
            _settleTotal = loaded.settlements.Total;
            _eventTotal = loaded.events.Total;

            ApplySnapshot(loaded.snapshot);
            ApplySettlements(loaded.settlements);
            ApplyEvents(loaded.events);
            ApplyUnits(loaded.snapshot.Units);
        }
        catch (Exception ex)
        {
            if (!IsDisposed) _statusLabel.Text = "读取失败：" + ex.Message;
        }
        finally
        {
            _loading = false;
        }
    }

    private void ApplySnapshot(SettlementSnapshot snapshot)
    {
        string status = snapshot.Desktop?.Status ?? snapshot.Message;
        if (string.IsNullOrWhiteSpace(status)) status = "SQLite 已连接";
        if (snapshot.SessionId.Length == 0 && snapshot.Message.Length > 0) status = snapshot.Message;
        _statusLabel.Text = _reason is null ? status : _reason + " · " + status;

        string map = string.IsNullOrWhiteSpace(snapshot.MapName) ? "未知地图" : snapshot.MapName;
        string sid = snapshot.SessionId.Length > 12 ? snapshot.SessionId[..12] : snapshot.SessionId;
        string mode = _sessionId.Length > 0 ? "历史" : "实时";
        _metaLabel.Text =
            $"{mode} · {map} · 会话 {sid} · 死亡 {snapshot.Counts.Settlements} · " +
            $"事件 {snapshot.Counts.Events} · 单位 {snapshot.Counts.Units}";
    }

    private void ApplySettlements(SettlementPage page)
    {
        long selected = SelectedSeq(_settleGrid);
        _settlementRows.Clear();
        _settleGrid.SuspendLayout();
        _settleGrid.Rows.Clear();
        foreach (SettlementRow row in page.Rows)
        {
            _settlementRows[row.Seq] = row;
            int index = _settleGrid.Rows.Add(
                row.DiedAt,
                UnitCell(row.VictimName, row.VictimCode),
                row.VictimCode,
                $"0x{row.Victim:X8}",
                PlayerLabel(row.VictimOwner),
                row.Kind,
                row.InstanceIndex,
                row.Hits,
                N(row.TotalDamage),
                N(row.MaxHit),
                N(row.Peak1s),
                N(row.Dps),
                row.LifetimeSeconds.ToString("F1", CultureInfo.InvariantCulture),
                row.CombatSeconds.ToString("F1", CultureInfo.InvariantCulture));
            _settleGrid.Rows[index].Tag = row.Seq;
        }
        _settleGrid.ResumeLayout();
        RestoreSelection(_settleGrid, selected);

        int pages = Math.Max(1, (page.Total + SettlementPageSize - 1) / SettlementPageSize);
        _settlePageLabel.Text = page.Error.Length > 0
            ? page.Error
            : $"共 {page.Total} 条 · 第 {page.Page + 1}/{pages} 页";
        _settlePrev.Enabled = page.Page > 0;
        _settleNext.Enabled = (page.Page + 1) * SettlementPageSize < page.Total;
    }

    private void ApplyEvents(EventPage page)
    {
        long selected = SelectedSeq(_eventGrid);
        _eventGrid.SuspendLayout();
        _eventGrid.Rows.Clear();
        foreach (DamageEventRow row in page.Rows)
        {
            string composition =
                $"{(row.IsAttack ? 1 : 0)} / {(row.IsRanged ? 1 : 0)} / {row.AttackType} / " +
                DamageTypeText(row);
            int depth = row.Depth > 1 ? row.Depth : 1;
            string rate = row.Rate > 0 ? Compact(row.Rate) + "×" : "";
            string transition = row.HpValid
                ? $"{N(row.HpBefore)}→{N(row.HpAfter)}"
                : "";
            int index = _eventGrid.Rows.Add(
                row.Time,
                UnitCell(row.VictimName, row.VictimCode),
                UnitCell(row.SourceName, row.SourceCode),
                composition,
                depth,
                N(row.Amount),
                row.EngineValid ? N(row.Engine) : "?",
                row.EffectiveValid ? N(row.Effective) : "?",
                row.HpValid ? N(row.Actual) : "?",
                rate,
                transition,
                $"0x{row.Victim:X8}",
                PlayerLabel(row.VictimOwner),
                $"0x{row.Source:X8}",
                PlayerLabel(row.SourceOwner));
            _eventGrid.Rows[index].Tag = row.Seq;
        }
        _eventGrid.ResumeLayout();
        RestoreSelection(_eventGrid, selected);

        int pages = Math.Max(1, (page.Total + EventPageSize - 1) / EventPageSize);
        _eventPageLabel.Text = page.Error.Length > 0
            ? page.Error
            : $"共 {page.Total} 条 · 第 {page.Page + 1}/{pages} 页";
        _eventPrev.Enabled = page.Page > 0;
        _eventNext.Enabled = (page.Page + 1) * EventPageSize < page.Total;
    }

    private void ApplyUnits(List<UnitRow> units)
    {
        long selected = SelectedSeq(_unitGrid);
        var illusionCodes = new HashSet<string>(
            units.Where(u => u.Illusion)
                .Select(u => (u.TypeCode ?? "").ToUpperInvariant()));
        string term = (_query ?? "").Trim().ToLowerInvariant();
        _unitGrid.SuspendLayout();
        _unitGrid.Rows.Clear();
        _unitRows.Clear();
        foreach (UnitRow row in units)
        {
            if (row.OwnerSlot >= 12) continue;
            string code = (row.TypeCode ?? "").ToUpperInvariant();
            if (!row.Illusion && row.Locust && !illusionCodes.Contains(code)) continue;
            if (term.Length > 0)
            {
                bool match = (row.Name ?? "").ToLowerInvariant().Contains(term)
                    || (row.Title ?? "").ToLowerInvariant().Contains(term)
                    || (row.TypeCode ?? "").ToLowerInvariant().Contains(term)
                    || $"0x{row.Addr:X8}".ToLowerInvariant().Contains(term);
                if (!match) continue;
            }

            bool hasDamage = row.DamageMin > 0 || row.DamageMax > 0;
            string damageMin = hasDamage ? Compact(row.DamageMin) : "?";
            string damageMax = hasDamage ? Compact(row.DamageMax) : "?";
            string range = row.AttackRange > 0 ? Compact(row.AttackRange) : "?";
            string speed = row.AttackSpeed > 0 ? Compact(row.AttackSpeed) : "?";
            string interval = row.AttackInterval > 0 ? Compact(row.AttackInterval) : "?";
            string frequency = row.AttackSpeed > 0 && row.AttackInterval > 0
                ? Compact(Math.Min(row.AttackSpeed, 5) / row.AttackInterval)
                : "?";
            int index = _unitGrid.Rows.Add(
                row.TypeCode,
                UnitIdentity(row.Name, row.Title, row.TypeCode, row.Illusion),
                damageMin,
                damageMax,
                range,
                Compact(row.Armor),
                speed,
                interval,
                frequency,
                Compact(row.TotalDamage),
                row.Locust ? "是" : "否",
                row.Illusion ? "是" : "否",
                PlayerLabel(row.OwnerSlot),
                $"0x{row.Addr:X8}");
            _unitGrid.Rows[index].Tag = (long)row.Addr;
            _unitRows[row.Addr] = row;
        }
        _unitGrid.ResumeLayout();
        RestoreSelection(_unitGrid, selected);
    }

    private async void ShowDetail(long seq)
    {
        if (!_settlementRows.TryGetValue(seq, out SettlementRow? row)) return;
        string session = _activeSessionId;
        try
        {
            SettlementDetail detail = await Task.Run(() =>
                SnapshotReader.ReadSettlementDetail(DdhEventDb.FixedPath, session, seq, 0));
            if (IsDisposed) return;
            using var dialog = new DetailDialog(row, detail);
            dialog.ShowDialog(this);
        }
        catch (Exception ex)
        {
            if (!IsDisposed) _statusLabel.Text = "读取伤害构成失败：" + ex.Message;
        }
    }

    private async void ShowUnitDetail(UnitRow unit)
    {
        string session = _activeSessionId;
        try
        {
            UnitDetail detail = await Task.Run(() =>
                SnapshotReader.ReadUnitDetail(
                    DdhEventDb.FixedPath, session, unit.TypeCode, unit.Illusion, 0));
            if (IsDisposed) return;
            string title = "伤害构成 · " +
                Cell(UnitIdentity(unit.Name, unit.Title, unit.TypeCode, unit.Illusion));
            string meta = detail.Error.Length > 0
                ? detail.Error
                : $"总伤害 {N(unit.TotalDamage)} · 笔数 {detail.EventCount}";
            using var dialog = new DetailDialog(title, meta, detail.Rows, showSource: false);
            dialog.ShowDialog(this);
        }
        catch (Exception ex)
        {
            if (!IsDisposed) _statusLabel.Text = "读取伤害构成失败：" + ex.Message;
        }
    }

    private static long SelectedSeq(DataGridView grid)
    {
        if (grid.SelectedRows.Count == 0) return long.MinValue;
        return grid.SelectedRows[0].Tag is long value ? value : long.MinValue;
    }

    private static void RestoreSelection(DataGridView grid, long seq)
    {
        if (seq == long.MinValue) return;
        foreach (DataGridViewRow row in grid.Rows)
        {
            if (row.Tag is long value && value == seq)
            {
                row.Selected = true;
                return;
            }
        }
    }

    private static string Cell(string? text) =>
        (text ?? "").Replace('\n', ' ').Replace('\r', ' ').Replace('\t', ' ');

    private static string UnitCell(string name, string code) =>
        Cell(string.IsNullOrWhiteSpace(name) ? code : name);

    private static string UnitIdentity(string? name, string? title, string? code, bool illusion)
    {
        name = (name ?? "").Trim();
        title = (title ?? "").Trim();
        if (string.Equals(title, name, StringComparison.Ordinal)) title = "";
        string text = title.Length > 0 && name.Length > 0 ? title + "\n" + name
            : title.Length > 0 ? title
            : name.Length > 0 ? name
            : code ?? "";
        if (illusion &&
            !text.Contains("镜像", StringComparison.Ordinal) &&
            !text.Contains("illusion", StringComparison.OrdinalIgnoreCase))
        {
            text += "（镜像）";
        }
        return Cell(text);
    }

    private static string Compact(double value)
    {
        string text = value.ToString("F2", CultureInfo.InvariantCulture)
            .TrimEnd('0').TrimEnd('.');
        return text == "-0" ? "0" : text;
    }

    private static string DamageTypeText(DamageEventRow row)
    {
        if (row.DamageType < 0) return "?";
        bool single = row.DamageMask != 0 && (row.DamageMask & (row.DamageMask - 1)) == 0;
        return single
            ? row.DamageType.ToString(CultureInfo.InvariantCulture)
            : $"{row.DamageType}(多类型0x{row.DamageMask:X})";
    }

    private static string UnitLabel(SettlementRow row)
    {
        if (!string.IsNullOrWhiteSpace(row.VictimName))
        {
            return Cell(row.VictimName) +
                (row.VictimCode.Length > 0 ? $" ({row.VictimCode})" : "");
        }
        return row.VictimCode.Length > 0 ? row.VictimCode : $"0x{row.Victim:X8}";
    }

    private static string PlayerLabel(int slot) => slot >= 0
        ? "Player " + (slot + 1).ToString(CultureInfo.InvariantCulture)
        : "?";

    private static string N(double value) => value.ToString("F2", CultureInfo.InvariantCulture);

    private sealed record HistoryItem(string SessionId, string Text)
    {
        public override string ToString() => Text;
    }

    private sealed class DarkTabs : TabControl
    {
        private readonly Font _font;

        public DarkTabs(Font font)
        {
            _font = font;
            SetStyle(
                ControlStyles.UserPaint |
                ControlStyles.AllPaintingInWmPaint |
                ControlStyles.OptimizedDoubleBuffer,
                true);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            using (var background = new SolidBrush(PageBack))
            {
                e.Graphics.FillRectangle(background, ClientRectangle);
            }
            for (int i = 0; i < TabCount; i++)
            {
                Rectangle bounds = GetTabRect(i);
                bool selected = SelectedIndex == i;
                using (var back = new SolidBrush(selected ? PanelBack : PageBack))
                {
                    e.Graphics.FillRectangle(back, bounds);
                }
                TextRenderer.DrawText(
                    e.Graphics,
                    TabPages[i].Text,
                    _font,
                    bounds,
                    selected ? Gold : TextMuted,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
                if (selected)
                {
                    using var pen = new Pen(Gold, 2);
                    e.Graphics.DrawLine(
                        pen,
                        bounds.Left + 8,
                        bounds.Bottom - 2,
                        bounds.Right - 8,
                        bounds.Bottom - 2);
                }
            }
        }
    }

    private sealed class Grid : DataGridView
    {
        public Grid()
        {
            DoubleBuffered = true;
        }
    }

    private sealed class DetailDialog : Form
    {
        public DetailDialog(SettlementRow row, SettlementDetail detail)
            : this("伤害构成 · " + UnitLabel(row),
                detail.Error.Length > 0
                    ? detail.Error
                    : $"死亡 {row.DiedAt} · 总伤害 {N(row.TotalDamage)} · 笔数 {row.Hits} · " +
                      $"最大单次 {N(row.MaxHit)} · 最惨1秒 {N(row.Peak1s)}",
                detail.Rows)
        {
        }

        public DetailDialog(string titleText, string metaText, List<BreakdownRow> rows,
            bool showSource = true)
        {
            Text = "伤害构成";
            StartPosition = FormStartPosition.CenterParent;
            Size = new Size(980, 640);
            MinimumSize = new Size(720, 420);
            BackColor = PageBack;
            ForeColor = TextMain;
            Font = new Font("Microsoft YaHei UI", 9.0f);
            ShowInTaskbar = false;

            var title = new Label
            {
                Dock = DockStyle.Top,
                Height = 52,
                TextAlign = ContentAlignment.MiddleLeft,
                Padding = new Padding(14, 0, 0, 0),
                ForeColor = Gold,
                Font = new Font("Microsoft YaHei UI", 13.0f, FontStyle.Bold),
                Text = titleText,
                BackColor = PanelBack,
            };
            var meta = new Label
            {
                Dock = DockStyle.Top,
                Height = 26,
                TextAlign = ContentAlignment.MiddleLeft,
                Padding = new Padding(14, 0, 0, 0),
                ForeColor = TextMuted,
                Text = metaText,
                BackColor = PageBack,
            };

            var grid = new Grid
            {
                Dock = DockStyle.Fill,
                AllowUserToAddRows = false,
                AllowUserToDeleteRows = false,
                ReadOnly = true,
                RowHeadersVisible = false,
                MultiSelect = false,
                SelectionMode = DataGridViewSelectionMode.FullRowSelect,
                BackgroundColor = PageBack,
                BorderStyle = BorderStyle.None,
                CellBorderStyle = DataGridViewCellBorderStyle.SingleHorizontal,
                GridColor = GridLine,
                EnableHeadersVisualStyles = false,
                ColumnHeadersHeight = 32,
                RowTemplate = { Height = 26 },
                AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.None,
                ScrollBars = ScrollBars.Both,
                ColumnHeadersDefaultCellStyle = new DataGridViewCellStyle
                {
                    BackColor = PanelBack,
                    ForeColor = Gold,
                    Font = new Font("Microsoft YaHei UI", 9.0f, FontStyle.Bold),
                    Alignment = DataGridViewContentAlignment.MiddleLeft,
                    Padding = new Padding(6, 0, 0, 0),
                },
                DefaultCellStyle = new DataGridViewCellStyle
                {
                    BackColor = GridBack,
                    ForeColor = TextMain,
                    SelectionBackColor = SelectionBack,
                    SelectionForeColor = TextMain,
                },
                AlternatingRowsDefaultCellStyle = new DataGridViewCellStyle { BackColor = GridAltBack },
            };
            grid.Columns.AddRange(
                new DataGridViewTextBoxColumn { HeaderText = "伤害来源", Width = 220, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "是否攻击", Width = 80, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "是否远程", Width = 80, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "攻击类型", Width = 90, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "伤害类型", Width = 90, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "笔数", Width = 60, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "原始伤害", Width = 90, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "引擎伤害", Width = 90, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "地图伤害", Width = 90, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "净掉血", Width = 90, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable },
                new DataGridViewTextBoxColumn { HeaderText = "占比", Width = 70, ReadOnly = true, SortMode = DataGridViewColumnSortMode.NotSortable });
            if (!showSource) grid.Columns[0].Visible = false;

            foreach (BreakdownRow item in rows)
            {
                grid.Rows.Add(
                    Cell(item.Source),
                    item.IsAttack,
                    item.IsRanged,
                    item.AttackType,
                    item.DamageType,
                    item.Count,
                    item.Count > 0 ? N(item.Raw) : "?",
                    item.EngineValid ? N(item.Engine) : "?",
                    item.EffectiveValid ? N(item.Effective) : "?",
                    item.NetValid ? N(item.Net) : "?",
                    item.Percent.ToString("F1", CultureInfo.InvariantCulture) + "%");
                if (item.Summary && grid.Rows.Count > 0)
                {
                    grid.Rows[grid.Rows.Count - 1].DefaultCellStyle = new DataGridViewCellStyle
                    {
                        BackColor = GridAltBack,
                        ForeColor = Gold,
                        Font = new Font("Microsoft YaHei UI", 9.0f, FontStyle.Bold),
                    };
                }
            }

            var host = new Panel
            {
                Dock = DockStyle.Fill,
                BackColor = PageBack,
                Padding = new Padding(12, 0, 12, 12),
            };
            host.Controls.Add(grid);
            Controls.Add(host);
            Controls.Add(meta);
            Controls.Add(title);
            FormClosed += (_, _) =>
            {
                title.Font.Dispose();
                foreach (DataGridViewRow gridRow in grid.Rows)
                {
                    gridRow.DefaultCellStyle?.Font?.Dispose();
                }
            };
        }
    }

    [DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);
}
