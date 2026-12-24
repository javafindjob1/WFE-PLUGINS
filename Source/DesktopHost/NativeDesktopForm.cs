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
    private readonly Dictionary<long, DamageEventRow> _eventRows = new();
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
            if (_settleGrid.Rows[e.RowIndex].Tag is long seq)
            {
                if (e.ColumnIndex == 4 && _settlementRows.TryGetValue(seq, out SettlementRow? row))
                {
                    ShowPlayerChart(row.VictimOwner);
                    return;
                }
                ShowDetail(seq);
            }
        };

        _eventGrid = MakeGrid(
            Col("时间", 110), Col("触发单位", 180), Col("伤害来源", 180),
            Col("攻击 / 远程 / 攻击类型 / 伤害类型", 230), Col("层", 46),
            Col("原始伤害", 84), Col("引擎伤害", 84), Col("地图伤害", 84),
            Col("净掉血", 84), Col("倍数", 64), Col("本层前血→后血", 160),
            Col("实例ID", 104), Col("触发玩家", 82), Col("实例ID", 104),
            Col("来源玩家", 82));
        _eventGrid.CellDoubleClick += (_, e) =>
        {
            if (e.RowIndex < 0 || (e.ColumnIndex != 12 && e.ColumnIndex != 14)) return;
            if (_eventGrid.Rows[e.RowIndex].Tag is not long seq ||
                !_eventRows.TryGetValue(seq, out DamageEventRow? row)) return;
            ShowPlayerChart(e.ColumnIndex == 12 ? row.VictimOwner : row.SourceOwner);
        };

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
                if (e.ColumnIndex == 12)
                {
                    ShowPlayerChart(unit.OwnerSlot);
                    return;
                }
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
        _eventRows.Clear();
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
            _eventRows[row.Seq] = row;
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

    private async void ShowPlayerChart(int ownerSlot)
    {
        string session = _activeSessionId;
        bool live = _sessionId.Length == 0;
        try
        {
            PlayerChart chart = await Task.Run(() =>
                SnapshotReader.ReadPlayerChart(DdhEventDb.FixedPath, session, ownerSlot, 0));
            if (IsDisposed) return;
            if (chart.Error.Length > 0 && chart.Players.Count == 0)
            {
                _statusLabel.Text = "读取玩家伤害趋势失败：" + chart.Error;
                return;
            }
            using var dialog = new PlayerChartDialog(chart, session, live);
            dialog.ShowDialog(this);
        }
        catch (Exception ex)
        {
            if (!IsDisposed) _statusLabel.Text = "读取玩家伤害趋势失败：" + ex.Message;
        }
    }

    private async void ShowUnitDetail(UnitRow unit)
    {
        string session = _activeSessionId;
        try
        {
            UnitDetail detail = await Task.Run(() =>
                SnapshotReader.ReadUnitDetail(
                    DdhEventDb.FixedPath, session, unit.OwnerSlot,
                    unit.TypeCode, unit.Illusion, 0));
            if (IsDisposed) return;
            string title = "伤害构成 · " +
                Cell(UnitIdentity(unit.Name, unit.Title, unit.TypeCode, unit.Illusion));
            string meta = detail.Error.Length > 0
                ? detail.Error
                : $"总伤害 {N(unit.TotalDamage)} · 笔数 {detail.EventCount}";
            using var dialog = new DetailDialog(title, meta, detail.Rows);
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
        private readonly List<BreakdownPlayer>? _players;
        private readonly List<BreakdownRow> _rows;
        private readonly DataGridView _grid;
        private readonly Font _boldFont;
        private readonly string[] _baseHeaders =
        {
            "伤害来源", "是否攻击", "是否远程", "攻击类型", "伤害类型", "笔数",
            "原始伤害", "引擎伤害", "地图伤害", "净掉血", "占比",
        };
        private int _selectedOwner = int.MinValue;
        private int _sortColumn = 6;
        private bool _sortDescending = true;

        public DetailDialog(SettlementRow row, SettlementDetail detail)
            : this("伤害构成 · " + UnitLabel(row),
                detail.Error.Length > 0
                    ? detail.Error
                    : $"死亡 {row.DiedAt} · 总伤害 {N(row.TotalDamage)} · 笔数 {row.Hits} · " +
                      $"最大单次 {N(row.MaxHit)} · 最惨1秒 {N(row.Peak1s)}",
                detail.Players.Count > 0 ? detail.Players : null,
                detail.Rows)
        {
        }

        public DetailDialog(string titleText, string metaText, List<BreakdownRow> rows)
            : this(titleText, metaText, null, rows)
        {
        }

        private DetailDialog(
            string titleText,
            string metaText,
            List<BreakdownPlayer>? players,
            List<BreakdownRow> rows)
        {
            _players = players;
            _rows = rows;
            _boldFont = new Font("Microsoft YaHei UI", 9.0f, FontStyle.Bold);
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

            _grid = new Grid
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
            int[] widths = { 220, 80, 80, 90, 90, 60, 90, 90, 90, 90, 70 };
            for (int i = 0; i < _baseHeaders.Length; i++)
            {
                bool sortable = players != null && i >= 6 && i <= 10;
                _grid.Columns.Add(new DataGridViewTextBoxColumn
                {
                    HeaderText = _baseHeaders[i],
                    Width = widths[i],
                    ReadOnly = true,
                    SortMode = sortable
                        ? DataGridViewColumnSortMode.Programmatic
                        : DataGridViewColumnSortMode.NotSortable,
                });
            }
            _grid.CellClick += OnCellClick;
            _grid.ColumnHeaderMouseClick += OnHeaderClick;
            Populate();

            var host = new Panel
            {
                Dock = DockStyle.Fill,
                BackColor = PageBack,
                Padding = new Padding(12, 0, 12, 12),
            };
            host.Controls.Add(_grid);
            Controls.Add(host);
            Controls.Add(meta);
            Controls.Add(title);
            FormClosed += (_, _) =>
            {
                title.Font.Dispose();
                _boldFont.Dispose();
            };
        }

        private (bool Valid, double Value) SortValue(BreakdownRow row) => _sortColumn switch
        {
            6 => (row.Count > 0, row.Raw),
            7 => (row.EngineValid, row.Engine),
            8 => (row.EffectiveValid, row.Effective),
            9 => (row.NetValid, row.Net),
            _ => (true, row.Percent),
        };

        private int CompareRows(BreakdownRow a, BreakdownRow b)
        {
            (bool av, double an) = SortValue(a);
            (bool bv, double bn) = SortValue(b);
            if (av != bv) return av ? -1 : 1;
            if (an == bn) return 0;
            if (_sortDescending) return bn.CompareTo(an);
            return an.CompareTo(bn);
        }

        private void UpdateHeaderArrows()
        {
            for (int i = 0; i < _grid.Columns.Count; i++)
            {
                _grid.Columns[i].HeaderText = _baseHeaders[i];
            }
            if (_players == null) return;
            string arrow = _sortDescending ? " ▼" : " ▲";
            _grid.Columns[_sortColumn].HeaderText = _baseHeaders[_sortColumn] + arrow;
        }

        private void OnHeaderClick(object? sender, DataGridViewCellMouseEventArgs e)
        {
            if (_players == null || e.ColumnIndex < 6 || e.ColumnIndex > 10) return;
            if (_sortColumn == e.ColumnIndex)
                _sortDescending = !_sortDescending;
            else
            {
                _sortColumn = e.ColumnIndex;
                _sortDescending = true;
            }
            UpdateHeaderArrows();
            Populate();
        }

        private void OnCellClick(object? sender, DataGridViewCellEventArgs e)
        {
            if (_players == null || e.RowIndex < 0) return;
            if (_grid.Rows[e.RowIndex].Tag is not int ownerSlot) return;
            _selectedOwner = _selectedOwner == ownerSlot ? int.MinValue : ownerSlot;
            Populate();
        }

        private void AddRow(BreakdownRow item, bool summary, int indent, string? sourceOverride = null)
        {
            _grid.Rows.Add(
                sourceOverride ?? Cell(item.Source),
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
            DataGridViewRow row = _grid.Rows[_grid.Rows.Count - 1];
            if (summary)
            {
                row.DefaultCellStyle = new DataGridViewCellStyle
                {
                    BackColor = GridAltBack,
                    ForeColor = Gold,
                    Font = _boldFont,
                };
            }
            if (indent > 0)
            {
                row.Cells[0].Style.Padding = new Padding(indent, 0, 0, 0);
            }
        }

        private void Populate()
        {
            _grid.Rows.Clear();
            if (_players == null)
            {
                foreach (BreakdownRow item in _rows)
                {
                    AddRow(item, item.Summary, 0);
                }
                return;
            }

            UpdateHeaderArrows();
            var comparer = Comparer<BreakdownRow>.Create(CompareRows);
            foreach (BreakdownPlayer player in _players.OrderBy(x => x.Summary, comparer))
            {
                bool expanded = player.OwnerSlot == _selectedOwner;
                AddRow(player.Summary, true, 0, (expanded ? "▾ " : "▸ ") + Cell(player.Summary.Source));
                _grid.Rows[_grid.Rows.Count - 1].Tag = player.OwnerSlot;
                if (!expanded) continue;
                foreach (BreakdownRow row in player.Rows.Where(x => x.Summary).OrderBy(x => x, comparer))
                {
                    AddRow(row, true, 14);
                }
                foreach (BreakdownRow row in player.Rows.Where(x => !x.Summary).OrderBy(x => x, comparer))
                {
                    AddRow(row, false, 22);
                }
            }
        }
    }

    private sealed class PlayerChartDialog : Form
    {
        private static readonly Color[] Palette =
        {
            Color.FromArgb(255, 3, 3), Color.FromArgb(0, 66, 255),
            Color.FromArgb(28, 230, 185), Color.FromArgb(84, 0, 129),
            Color.FromArgb(255, 252, 1), Color.FromArgb(254, 138, 14),
            Color.FromArgb(32, 192, 0), Color.FromArgb(229, 91, 176),
            Color.FromArgb(149, 150, 151), Color.FromArgb(126, 191, 241),
            Color.FromArgb(16, 98, 70), Color.FromArgb(78, 42, 4),
        };

        private PlayerChart _chart;
        private readonly string _sessionId;
        private readonly int _ownerSlot;
        private readonly bool _live;
        private readonly System.Windows.Forms.Timer _timer = new() { Interval = 1500 };
        private bool _refreshing;

        public PlayerChartDialog(PlayerChart chart, string sessionId, bool live)
        {
            _chart = chart;
            _sessionId = sessionId;
            _ownerSlot = chart.OwnerSlot;
            _live = live;
            Text = "玩家阵营伤害趋势";
            StartPosition = FormStartPosition.CenterParent;
            Size = new Size(1040, 760);
            MinimumSize = new Size(760, 560);
            BackColor = PageBack;
            ForeColor = TextMain;
            Font = new Font("Microsoft YaHei UI", 9.0f);
            ShowInTaskbar = false;
            DoubleBuffered = true;
            ResizeRedraw = true;
            SetStyle(
                ControlStyles.AllPaintingInWmPaint |
                ControlStyles.OptimizedDoubleBuffer |
                ControlStyles.UserPaint,
                true);
            _timer.Tick += async (_, _) => await RefreshLiveAsync();
            if (_live) _timer.Start();
            FormClosed += (_, _) => _timer.Dispose();
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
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

        private async Task RefreshLiveAsync()
        {
            if (_refreshing || IsDisposed) return;
            _refreshing = true;
            try
            {
                PlayerChart latest = await Task.Run(() =>
                    SnapshotReader.ReadPlayerChart(DdhEventDb.FixedPath, _sessionId, _ownerSlot, 0));
                if (!IsDisposed && latest.Error.Length == 0)
                {
                    _chart = latest;
                    Invalidate();
                }
            }
            catch
            {
            }
            finally
            {
                _refreshing = false;
            }
        }

        private static Color PaletteColor(int index)
        {
            int n = Palette.Length;
            return Palette[((index % n) + n) % n];
        }

        private static double NiceMax(double value)
        {
            if (!double.IsFinite(value) || value <= 0) return 1;
            double exp = Math.Floor(Math.Log10(value));
            double baseValue = Math.Pow(10, exp);
            double fraction = value / baseValue;
            double nice = fraction <= 1 ? 1 : fraction <= 2 ? 2 : fraction <= 2.5 ? 2.5 : fraction <= 5 ? 5 : 10;
            return nice * baseValue;
        }

        private static string FormatTime(double seconds)
        {
            int total = Math.Max(0, (int)Math.Round(seconds));
            int h = total / 3600;
            int m = (total % 3600) / 60;
            int s = total % 60;
            return h > 0
                ? $"{h}:{m:D2}:{s:D2}"
                : $"{m:D2}:{s:D2}";
        }

        private string BuildMeta(PlayerChart chart)
        {
            string meta = "";
            if (chart.DurationSeconds > 0) meta = "时长 " + FormatTime(chart.DurationSeconds);
            if (chart.Error.Length > 0)
            {
                if (meta.Length > 0) meta += " · ";
                meta += chart.Error;
            }
            return meta;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
            using (var background = new SolidBrush(PageBack))
            {
                g.FillRectangle(background, ClientRectangle);
            }

            int width = ClientSize.Width;
            int height = ClientSize.Height;
            using var titleFont = new Font("Microsoft YaHei UI", 13.5f, FontStyle.Bold);
            using var metaFont = new Font("Microsoft YaHei UI", 9.0f);
            using var smallFont = new Font("Microsoft YaHei UI", 8.5f);
            using var goldBrush = new SolidBrush(Gold);
            using var mutedBrush = new SolidBrush(TextMuted);
            using var textBrush = new SolidBrush(TextMain);
            using var centerFormat = new StringFormat
            {
                Alignment = StringAlignment.Center,
                LineAlignment = StringAlignment.Center,
            };
            using var rightFormat = new StringFormat
            {
                Alignment = StringAlignment.Far,
                LineAlignment = StringAlignment.Center,
            };

            g.DrawString("玩家阵营伤害趋势 · " + PlayerLabel(_ownerSlot),
                titleFont, goldBrush, 18, 14);

            PlayerChart? chart = _chart;
            if (chart != null)
                g.DrawString(BuildMeta(chart), metaFont, mutedBrush, 20, 50);

            if (chart == null || chart.Players.Count == 0 || chart.Error.Length > 0)
            {
                string message = chart != null && chart.Error.Length > 0
                    ? chart.Error
                    : "该阵营还没有可统计的伤害事件";
                g.DrawString(message, metaFont, mutedBrush,
                    new RectangleF(0, height / 2f - 20, width, 40), centerFormat);
                return;
            }

            double totalMax = chart.Players.Max(p => p.Total);
            if (totalMax <= 0)
            {
                g.DrawString("该阵营还没有可统计的伤害事件", metaFont, mutedBrush,
                    new RectangleF(0, height / 2f - 20, width, 40), centerFormat);
                return;
            }

            double duration = Math.Max(1, chart.DurationSeconds);
            foreach (PlayerChartPlayer player in chart.Players)
            {
                foreach (PlayerChartPoint point in player.Points)
                    duration = Math.Max(duration, point.T);
            }

            int left = 86;
            int right = 28;
            int top = 88;
            int bottom = 176;
            int plotW = Math.Max(120, width - left - right);
            int plotH = Math.Max(100, height - top - bottom);
            int plotRight = left + plotW;
            int plotBottom = top + plotH;
            double yMax = NiceMax(totalMax);

            using var gridPen = new Pen(GridLine, 1);
            for (int i = 0; i <= 4; i++)
            {
                float y = plotBottom - plotH * (i / 4f);
                g.DrawLine(gridPen, left, y, plotRight, y);
                double tick = yMax * i / 4.0;
                g.DrawString(Compact(tick), smallFont, mutedBrush,
                    new RectangleF(0, y - 9, left - 8, 18), rightFormat);
            }
            for (int i = 0; i <= 4; i++)
            {
                float x = left + plotW * (i / 4f);
                g.DrawLine(gridPen, x, top, x, plotBottom);
                string label = FormatTime(duration * i / 4.0);
                StringFormat format = i == 0 || i == 4
                    ? new StringFormat
                    {
                        Alignment = i == 0 ? StringAlignment.Near : StringAlignment.Far,
                        LineAlignment = StringAlignment.Center,
                    }
                    : centerFormat;
                g.DrawString(label, smallFont, mutedBrush,
                    new RectangleF(x - 40, plotBottom + 6, 80, 18), format);
                if (!ReferenceEquals(format, centerFormat)) format.Dispose();
            }
            g.DrawString("累计伤害", smallFont, mutedBrush, 12, 66);
            g.DrawString("时间", smallFont, mutedBrush,
                new RectangleF(left, plotBottom + 26, plotW, 18), centerFormat);

            foreach (PlayerChartPlayer player in chart.Players)
            {
                using var linePen = new Pen(PaletteColor(player.Color), 2.3f)
                {
                    LineJoin = System.Drawing.Drawing2D.LineJoin.Round,
                };
                PointF? previous = null;
                foreach (PlayerChartPoint point in player.Points)
                {
                    float x = left + (float)(Math.Clamp(point.T / duration, 0, 1) * plotW);
                    float y = plotBottom - (float)(Math.Clamp(point.Total / yMax, 0, 1) * plotH);
                    if (previous is PointF prev)
                    {
                        if (Math.Abs(prev.X - x) > 0.01f || Math.Abs(prev.Y - y) > 0.01f)
                        {
                            g.DrawLine(linePen, prev.X, prev.Y, x, prev.Y);
                            g.DrawLine(linePen, x, prev.Y, x, y);
                        }
                    }
                    previous = new PointF(x, y);
                }
            }

            int legendTop = plotBottom + 44;
            int rowsPerColumn = Math.Max(1, (int)Math.Ceiling(chart.Players.Count / 2.0));
            int columnWidth = Math.Max(200, (width - 56) / 2);
            int rowHeight = 22;
            List<PlayerChartPlayer> sorted = chart.Players
                .OrderByDescending(p => p.Total)
                .ThenBy(p => p.Slot)
                .ToList();
            for (int i = 0; i < sorted.Count; i++)
            {
                PlayerChartPlayer player = sorted[i];
                int column = i / rowsPerColumn;
                int row = i % rowsPerColumn;
                float x0 = 28 + column * columnWidth;
                float y0 = legendTop + row * rowHeight;
                using var swatch = new Pen(PaletteColor(player.Color), 3f);
                g.DrawLine(swatch, x0, y0 + 9, x0 + 22, y0 + 9);
                g.DrawString(PlayerLabel(player.Slot), smallFont, textBrush, x0 + 30, y0);
                g.DrawString(player.Total.ToString("F2", CultureInfo.InvariantCulture),
                    smallFont, goldBrush,
                    new RectangleF(x0 + columnWidth - 160, y0, 150, 18), rightFormat);
            }
        }
    }

    [DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);
}
