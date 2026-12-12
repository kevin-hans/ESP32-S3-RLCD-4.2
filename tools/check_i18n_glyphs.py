#!/usr/bin/env python3
"""检查 i18n_strings.def 里的每条文案，所有字符都能在字库里找到真实字形。

用法：python3 -I tools/check_i18n_glyphs.py
字库按后备链 zh_font_16 -> jp_kana_16 查找；任一语言缺字时返回非零退出码。
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEF = ROOT / "main/core/i18n_strings.def"
FONTS = [ROOT / "main/assets/zh_font_16.c", ROOT / "main/assets/jp_kana_16.c"]


def parse_array(src, name, ctype):
    m = re.search(r"static const %s %s\[\] = \{(.*?)\};" % (ctype, name), src, re.S)
    return [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", m.group(1))] if m else None


class Font:
    def __init__(self, path):
        src = path.read_text(encoding="utf-8")
        g0 = src.index("glyph_dsc[] = {")
        g1 = src.index("};", g0)
        self.dsc = [tuple(map(int, m.groups())) for m in re.finditer(
            r"\.bitmap_index = (\d+), \.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+)", src[g0:g1])]
        c0 = src.index("cmaps[] =\n{")
        c1 = src.index("};", c0)
        self.cmaps = []
        for m in re.finditer(
                r"\.range_start = (\d+), \.range_length = (\d+), \.glyph_id_start = (\d+),\s*"
                r"\.unicode_list = (\w+), \.glyph_id_ofs_list = (\w+), \.list_length = (\d+), \.type = (\w+)",
                src[c0:c1]):
            rs, rl, gs, ul, ol, _, ty = m.groups()
            self.cmaps.append(dict(
                rs=int(rs), rl=int(rl), gs=int(gs), ty=ty,
                ul=parse_array(src, ul, "uint16_t") if ul != "NULL" else None,
                ol=parse_array(src, ol, "uint8_t") if ol != "NULL" else None))

    def glyph_id(self, cp):
        for c in self.cmaps:
            if not c["rs"] <= cp < c["rs"] + c["rl"]:
                continue
            r = cp - c["rs"]
            ty = c["ty"]
            if ty.endswith("FORMAT0_TINY"):
                return c["gs"] + r
            if ty.endswith("FORMAT0_FULL"):
                o = c["ol"][r]
                return c["gs"] + o if o else 0
            if ty.endswith("SPARSE_TINY"):
                return c["gs"] + c["ul"].index(r) if r in c["ul"] else 0
            if ty.endswith("SPARSE_FULL"):
                return c["gs"] + c["ol"][c["ul"].index(r)] if r in c["ul"] else 0
        return 0

    def advance(self, ch):
        """字符的横向步进（像素），按 LVGL 的 1/16 像素单位换算。"""
        g = self.glyph_id(ord(ch))
        return self.dsc[g][1] / 16.0 if 0 < g < len(self.dsc) else 0.0

    def has(self, ch):
        g = self.glyph_id(ord(ch))
        return 0 < g < len(self.dsc) and self.dsc[g][2] > 0 and self.dsc[g][3] > 0


# 按标识前缀限定显示宽度（像素）。占位符按典型值代入再量。
# 顺序匹配，第一个命中的前缀生效。
WIDTH_LIMITS = [("SettingsNavHint", 352), ("SettingsTitle", 352), ("SettingsPrimary", 104),
                ("Fb", 352), ("OtaHint", 228), ("Settings", 228),
                # 天气看板各标签的像素宽度（见 ui_weather_board.cpp）；日历格约 48px。
                ("BoardSunCountdownFmt", 200),  # 占位符取样偏保守（%d→100），实际 "日の入まで 05:32" 约 130px
                ("BoardHumidity", 86), ("BoardWind", 142), ("BoardSunrise", 110), ("BoardSunset", 98),
                ("BoardSunCountdown", 142), ("BoardTodayRange", 134), ("BoardAdvice", 360),
                ("AlarmOverlayHint", 352), ("NetDiag", 352), ("Xz", 352)]
SAMPLE = {"%d": "100", "%s": "24h", "%%": "%"}


def text_width(fonts, text):
    for k, v in SAMPLE.items():
        text = text.replace(k, v)
    total = 0.0
    for ch in text:
        for f in fonts:
            if f.has(ch):
                total += f.advance(ch)
                break
    return total


def main():
    fonts = [Font(p) for p in FONTS]
    pattern = re.compile(r'^I18N\((\w+),\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\)\s*$')
    bad = 0
    count = 0
    for lineno, line in enumerate(DEF.read_text(encoding="utf-8").splitlines(), 1):
        if not line.startswith("I18N("):
            continue
        m = pattern.match(line)
        if not m:
            print(f"{DEF.name}:{lineno}: 无法解析：{line}")
            bad += 1
            continue
        count += 1
        ident, zh, ja = m.groups()
        limit = next((v for k, v in WIDTH_LIMITS if ident.startswith(k)), None)
        if limit:
            for lang, text in (("zh", zh), ("ja", ja)):
                w = text_width(fonts, text)
                if w > limit:
                    print(f"{DEF.name}:{lineno}: {ident}[{lang}] 宽 {w:.0f}px 超过 {limit}px")
                    bad += 1
        for lang, text in (("zh", zh), ("ja", ja)):
            text = text.replace("%%", "%")
            for ch in text:
                if ord(ch) < 0x20 or not any(f.has(ch) for f in fonts):
                    print(f"{DEF.name}:{lineno}: {ident}[{lang}] 缺字 {ch!r} U+{ord(ch):04X}")
                    bad += 1
    print(f"检查 {count} 条文案，{'全部字符都有字形' if bad == 0 else f'发现 {bad} 处问题'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
