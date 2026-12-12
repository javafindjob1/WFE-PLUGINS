import re
from pathlib import Path

root = Path(__file__).resolve().parents[2]
src = root / "Source" / "web" / "src" / "i18n.ts"
out = root / "Source" / "DesktopNative" / "native_i18n.h"

langs = ["zh", "en", "ru", "se", "de", "vn", "kr", "es", "pt"]
text = src.read_text(encoding="utf-8")
lines = text.splitlines()

blocks = {}
current = None
entry_re = re.compile(r"^\s*'([^']+)':\s*'((?:\\.|[^'\\])*)'\s*,?\s*$")


def unescape(s):
    out_chars = []
    i = 0
    while i < len(s):
        ch = s[i]
        if ch != "\\":
            out_chars.append(ch)
            i += 1
            continue
        if i + 1 >= len(s):
            out_chars.append("\\")
            break
        nxt = s[i + 1]
        if nxt == "\\":
            out_chars.append("\\")
        elif nxt == "'":
            out_chars.append("'")
        elif nxt == '"':
            out_chars.append('"')
        elif nxt == "n":
            out_chars.append("\n")
        elif nxt == "r":
            out_chars.append("\r")
        elif nxt == "t":
            out_chars.append("\t")
        else:
            out_chars.append(nxt)
        i += 2
    return "".join(out_chars)


for line in lines:
    m = re.match(r"^const (zh|en|ru|se|de|vn|kr|es|pt)\b.*= \{", line)
    if m:
        current = m.group(1)
        blocks[current] = {}
        continue
    if current is None:
        continue
    if line.strip().startswith("}"):
        current = None
        continue
    m = entry_re.match(line)
    if m:
        blocks[current][m.group(1)] = unescape(m.group(2))

keys = list(blocks["zh"].keys())
for lang in langs:
    missing = [k for k in keys if k not in blocks[lang]]
    extra = [k for k in blocks[lang] if k not in keys]
    if missing or extra:
        raise SystemExit(f"{lang}: missing={missing} extra={extra}")

native = {
    "native.map": [
        "地图", "Map", "Карта", "Karta", "Karte", "Bản đồ", "지도", "Mapa", "Mapa",
    ],
    "native.live": [
        "实时", "Live", "В реальном времени", "Live", "Live", "Trực tiếp", "실시간",
        "En vivo", "Ao vivo",
    ],
    "native.historyMode": [
        "历史", "History", "История", "Historik", "Verlauf", "Lịch sử", "기록",
        "Historial", "Histórico",
    ],
    "native.deathsCount": [
        "死亡", "Deaths", "Смерти", "Dödsfall", "Tode", "Số chết", "사망", "Muertes", "Mortes",
    ],
    "native.eventsCount": [
        "事件", "Events", "События", "Händelser", "Ereignisse", "Sự kiện", "이벤트",
        "Eventos", "Eventos",
    ],
    "native.unitsCount": [
        "单位", "Units", "Юниты", "Enheter", "Einheiten", "Đơn vị", "유닛", "Unidades", "Unidades",
    ],
    "native.session": [
        "会话", "Session", "Сессия", "Session", "Sitzung", "Phiên", "세션", "Sesión", "Sessão",
    ],
    "native.currentSession": [
        "当前对局（实时）", "Current match (live)", "Текущий матч (в реальном времени)",
        "Aktuell match (live)", "Aktuelles Spiel (live)", "Trận hiện tại (trực tiếp)",
        "현재 대전 (실시간)", "Partida actual (en vivo)", "Partida atual (ao vivo)",
    ],
    "native.unknownMap": [
        "未知地图", "Unknown map", "Неизвестная карта", "Okänd karta", "Unbekannte Karte",
        "Bản đồ không rõ", "알 수 없는 지도", "Mapa desconocido", "Mapa desconhecido",
    ],
    "native.pager": [
        "共 {total} 条 · 第 {page}/{pages} 页", "Total {total} · Page {page}/{pages}",
        "Всего {total} · Страница {page}/{pages}", "Totalt {total} · Sida {page}/{pages}",
        "Gesamt {total} · Seite {page}/{pages}", "Tổng {total} · Trang {page}/{pages}",
        "총 {total}개 · {page}/{pages} 페이지", "Total {total} · Página {page}/{pages}",
        "Total {total} · Página {page}/{pages}",
    ],
    "native.meta": [
        "{mode} · {map} · 会话 {session} · 死亡 {deaths} · 事件 {events} · 单位 {units}",
        "{mode} · {map} · Session {session} · Deaths {deaths} · Events {events} · Units {units}",
        "{mode} · {map} · Сессия {session} · Смерти {deaths} · События {events} · Юниты {units}",
        "{mode} · {map} · Session {session} · Dödsfall {deaths} · Händelser {events} · Enheter {units}",
        "{mode} · {map} · Sitzung {session} · Tode {deaths} · Ereignisse {events} · Einheiten {units}",
        "{mode} · {map} · Phiên {session} · Số chết {deaths} · Sự kiện {events} · Đơn vị {units}",
        "{mode} · {map} · 세션 {session} · 사망 {deaths} · 이벤트 {events} · 유닛 {units}",
        "{mode} · {map} · Sesión {session} · Muertes {deaths} · Eventos {events} · Unidades {units}",
        "{mode} · {map} · Sessão {session} · Mortes {deaths} · Eventos {events} · Unidades {units}",
    ],
    "native.dbOpenFailed": [
        "无法打开或创建 ddh-events.db。", "Cannot open or create ddh-events.db.",
        "Не удалось открыть или создать ddh-events.db.",
        "Det gick inte att öppna eller skapa ddh-events.db.",
        "ddh-events.db konnte nicht geöffnet oder erstellt werden.",
        "Không thể mở hoặc tạo ddh-events.db.", "ddh-events.db를 열거나 만들 수 없습니다.",
        "No se pudo abrir o crear ddh-events.db.", "Não foi possível abrir ou criar ddh-events.db.",
    ],
    "native.noSessions": [
        "SQLite 中还没有对局会话。", "No match sessions in SQLite yet.",
        "В SQLite пока нет игровых сессий.", "Inga matcher i SQLite ännu.",
        "Noch keine Spielsitzungen in SQLite.", "Chưa có phiên đấu nào trong SQLite.",
        "SQLite에 아직 대전 세션이 없습니다.", "Todavía no hay sesiones de partida en SQLite.",
        "Ainda não há sessões de partida no SQLite.",
    ],
    "native.readSessionFailed": [
        "读取会话信息失败。", "Failed to read session information.",
        "Не удалось прочитать сведения о сессии.",
        "Det gick inte att läsa sessionsinformationen.",
        "Sitzungsinformationen konnten nicht gelesen werden.",
        "Không đọc được thông tin phiên.", "세션 정보를 읽지 못했습니다.",
        "No se pudo leer la información de la sesión.",
        "Não foi possível ler as informações da sessão.",
    ],
    "native.historyStatus": [
        "历史会话", "History session", "Сессия истории", "Historiksession", "Verlaufssitzung",
        "Phiên lịch sử", "기록 세션", "Sesión del historial", "Sessão do histórico",
    ],
    "native.summary": [
        "汇总", "Summary", "Итого", "Summa", "Summe", "Tổng", "합계", "Resumen", "Total",
    ],
    "native.ok": [
        "确定", "OK", "ОК", "OK", "OK", "OK", "확인", "Aceptar", "OK",
    ],
    "native.apply": [
        "应用", "Apply", "Применить", "Använd", "Übernehmen", "Áp dụng", "적용", "Aplicar", "Aplicar",
    ],
    "native.restoreDefaults": [
        "还原默认值", "Restore defaults", "Сбросить настройки", "Återställ standard",
        "Standard wiederherstellen", "Khôi phục mặc định", "기본값 복원",
        "Restaurar valores", "Restaurar padrões",
    ],
    "native.interfaceSection": [
        "界面", "Interface", "Интерфейс", "Gränssnitt", "Oberfläche", "Giao diện", "인터페이스",
        "Interfaz", "Interface",
    ],
    "native.avatarLabel": [
        "阵亡总结头像", "Avatar", "Аватар", "Avatar", "Avatar", "Ảnh đại diện", "아이콘",
        "Avatar", "Avatar",
    ],
    "native.summaryName": [
        "伤害总结名称", "Summary name", "Имя в сводке", "Sammanfattningsnamn",
        "Name der Übersicht", "Tên tổng kết", "요약 이름", "Nombre del resumen",
        "Nome do resumo",
    ],
    "native.detailMeta": [
        "死亡 {time} · 总伤害 {total} · 笔数 {hits} · 最大单次 {maxHit} · 最惨1秒 {worst}",
        "Death {time} · Total {total} · Hits {hits} · Max hit {maxHit} · Worst 1s {worst}",
        "Смерть {time} · Всего {total} · Удары {hits} · Макс. удар {maxHit} · Худшая 1с {worst}",
        "Död {time} · Totalt {total} · Träffar {hits} · Max träff {maxHit} · Värsta 1 s {worst}",
        "Tod {time} · Gesamt {total} · Treffer {hits} · Max. Treffer {maxHit} · Schlechteste 1 s {worst}",
        "Chết {time} · Tổng {total} · Số đòn {hits} · Đòn lớn nhất {maxHit} · Tệ nhất 1 giây {worst}",
        "사망 {time} · 총 피해 {total} · 타격 {hits} · 최대 타격 {maxHit} · 최악 1초 {worst}",
        "Muerte {time} · Total {total} · Impactos {hits} · Golpe máximo {maxHit} · Peor 1 s {worst}",
        "Morte {time} · Total {total} · Acertos {hits} · Golpe máximo {maxHit} · Pior 1 s {worst}",
    ],
    "native.searchCue": [
        "搜索单位 / 类型码 / 地址，回车应用",
        "Search unit / type code / address",
        "Поиск юнита / кода / адреса",
        "Sök enhet / typkod / adress",
        "Einheit / Typcode / Adresse suchen",
        "Tìm đơn vị / mã loại / địa chỉ",
        "유닛 / 타입 코드 / 주소 검색",
        "Buscar unidad / código / dirección",
        "Pesquisar unidade / código / endereço",
    ],
    "native.hotkeyTilde": [
        "展开 / 隐藏", "Expand / hide", "Развернуть / скрыть", "Expandera / dölj",
        "Ein-/ausblenden", "Mở rộng / ẩn", "펼치기 / 숨기기", "Expandir / ocultar",
        "Expandir / ocultar",
    ],
    "native.hotkeyRecord": [
        "记录选中单位", "Record selected unit", "Записать юнита", "Registrera enhet",
        "Einheit erfassen", "Ghi đơn vị", "유닛 기록", "Registrar unidad", "Registrar unidade",
    ],
    "native.hotkeyCancel": [
        "取消 / 清空", "Cancel / clear", "Отмена / очистка", "Avbryt / rensa",
        "Abbrechen / leeren", "Hủy / xóa", "취소 / 지우기", "Cancelar / limpiar",
        "Cancelar / limpar",
    ],
    "native.hotkeyQuery": [
        "查看统计", "View stats", "Статистика", "Visa statistik", "Statistik",
        "Xem thống kê", "통계 보기", "Ver estadísticas", "Ver estatísticas",
    ],
    "native.hotkeySelftest": [
        "自检", "Self-test", "Самопроверка", "Självtest", "Selbsttest", "Tự kiểm tra",
        "자체 점검", "Autoprueba", "Autoteste",
    ],
}

for key, values in native.items():
    if key in blocks["zh"]:
        raise SystemExit(f"duplicate key {key}")
    if len(values) != len(langs):
        raise SystemExit(f"{key}: expected {len(langs)} values, got {len(values)}")
    for i, lang in enumerate(langs):
        blocks[lang][key] = values[i]
    keys.append(key)


def cpp_literal(s):
    s = s.replace("\\", "\\\\").replace('"', '\\"')
    s = s.replace("\r", "\\r").replace("\n", "\\n").replace("\t", "\\t")
    return 'L"' + s + '"'


rows = []
for key in keys:
    values = ", ".join(cpp_literal(blocks[lang][key]) for lang in langs)
    rows.append(f'    {{ L"{key}", {{ {values} }} }},')

header = """// Generated by Source/tools/gen_native_i18n.py from Source/web/src/i18n.ts.
// Do not edit by hand; rerun the generator after changing translations.
#pragma once

struct NativeMessage {
    const wchar_t* key;
    const wchar_t* text[9];
};

static const NativeMessage kNativeMessages[] = {
""" + "\n".join(rows) + """
};
"""
out.write_text(header, encoding="utf-8")
print(f"wrote {out} ({len(keys)} keys x {len(langs)} languages)")
