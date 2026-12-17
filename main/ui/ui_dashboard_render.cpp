// 把信息看板画到 canvas：版式取自已确认的方案 F（400x300，单色）。
#include "ui_dashboard_render.h"

#include "dashboard_text.h"
#include "ui_fonts.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
const lv_color_t kBlack = LV_COLOR_MAKE(0, 0, 0);
const lv_color_t kWhite = LV_COLOR_MAKE(255, 255, 255);

// 版式常量（设备像素）。
constexpr int kMargin = 18;
constexpr int kRight = 381;
constexpr int kHeaderRuleY = 56;
constexpr int kBoxY = 62;
constexpr int kBoxH = 110;
constexpr int kSplitX = 208;
constexpr int kBottomRuleY = 180;
constexpr int kBottomY = 184;
constexpr int kBottomH = 112;
constexpr int kColA = 140; // 底部第一条竖线
constexpr int kColB = 261; // 底部第二条竖线

void fill(lv_obj_t *c, int x, int y, int w, int h, lv_color_t color)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = color;
    d.bg_opa = LV_OPA_COVER;
    d.border_width = 0;
    d.radius = 0;
    lv_canvas_draw_rect(c, x, y, w, h, &d);
}

void frame(lv_obj_t *c, int x, int y, int w, int h, int bw, int radius = 0)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_opa = LV_OPA_TRANSP;
    d.border_color = kBlack;
    d.border_width = bw;
    d.border_opa = LV_OPA_COVER;
    d.radius = radius;
    lv_canvas_draw_rect(c, x, y, w, h, &d);
}

// 单行文本：对齐按实际宽度手工计算，绘制宽度取实际宽度，避免被窄框折行。
void text(lv_obj_t *c, int x, int y, int w, const lv_font_t *font, const char *s, lv_color_t color = kBlack,
          lv_text_align_t align = LV_TEXT_ALIGN_LEFT, bool bold = false)
{
    if (!s || !s[0]) {
        return;
    }
    lv_point_t size;
    lv_txt_get_size(&size, s, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int draw_x = x;
    if (align == LV_TEXT_ALIGN_RIGHT) {
        draw_x = x + w - size.x;
    } else if (align == LV_TEXT_ALIGN_CENTER) {
        draw_x = x + (w - size.x) / 2;
    }
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.color = color;
    d.font = font;
    d.opa = LV_OPA_COVER;
    lv_canvas_draw_text(c, draw_x, y, size.x + 4, &d, s);
    if (bold) {
        lv_canvas_draw_text(c, draw_x + 1, y, size.x + 4, &d, s); // 单色屏上用错位重绘模拟粗体
    }
}

void hline(lv_obj_t *c, int x1, int x2, int y, int thick = 2)
{
    fill(c, x1, y, x2 - x1 + 1, thick, kBlack);
}

void vline(lv_obj_t *c, int x, int y1, int y2, int thick = 2)
{
    fill(c, x, y1, thick, y2 - y1 + 1, kBlack);
}

// 文本宽度（用于右对齐后再画紧随其后的小字）。
int text_width(const lv_font_t *font, const char *s)
{
    lv_point_t size;
    lv_txt_get_size(&size, s, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

void triangle(lv_obj_t *c, int cx, int cy, int half, bool up, bool filled = true)
{
    // 逐行画实心三角（避免依赖多边形接口）。
    for (int i = 0; i <= half * 2; ++i) {
        const int row = up ? i : half * 2 - i;
        const int w = row; // 行宽随行数增加
        const int y = cy - half + i;
        const int left = cx - w / 2;
        if (filled) {
            fill(c, left, y, w + 1, 1, kBlack);
        } else if (i == half * 2 || w <= 1) {
            fill(c, left, y, w + 1, 1, kBlack);
        } else {
            fill(c, left, y, 1, 1, kBlack);
            fill(c, left + w, y, 1, 1, kBlack);
        }
    }
}

void draw_check(lv_obj_t *c, int x, int y)
{
    // 14x14 复选框里的勾。
    for (int i = 0; i < 4; ++i) {
        fill(c, x + 3 + i, y + 7 + i, 2, 2, kBlack);
    }
    for (int i = 0; i < 6; ++i) {
        fill(c, x + 6 + i, y + 9 - i, 2, 2, kBlack);
    }
}

// ---------- 页眉 ----------
void draw_header(lv_obj_t *c, const DashView &v)
{
    if (v.time_valid && v.time[0]) {
        const int w = text_width(&dash_digits_48, v.time);
        text(c, kRight - w + 2, 2, w + 4, &dash_digits_48, v.time);
    } else {
        text(c, 250, 2, 132, &dash_digits_48, "--:--", kBlack, LV_TEXT_ALIGN_RIGHT);
    }
    text(c, 134, 6, 100, &zh_font_16, v.date);
    text(c, 134, 28, 100, &zh_font_16, v.weekday);
    if (v.plan.note_icon) {
        // 便签角标：小方块里一个“✎”的简化笔形。
        fill(c, 20, 40, 14, 12, kBlack);
        fill(c, 22, 42, 10, 8, kWhite);
        fill(c, 24, 46, 6, 2, kBlack);
    }
    hline(c, kMargin, kRight, kHeaderRuleY, 3);
}

// ---------- 左侧 ----------
void draw_left_next_alarm(lv_obj_t *c, const DashView &v)
{
    int y = kBoxY + 4;
    if (v.plan.alert_strip && v.strip_text[0]) {
        fill(c, kMargin + 2, kBoxY + 2, kSplitX - kMargin - 3, 20, kBlack);
        text(c, kMargin + 8, kBoxY + 3, kSplitX - kMargin - 14, &zh_font_16, v.strip_text, kWhite);
        y += 20;
    }
    text(c, kMargin + 8, y, 100, &zh_font_16, v.left_caption);
    text(c, kMargin + 8, y, kSplitX - kMargin - 14, &zh_font_16, v.left_line2, kBlack, LV_TEXT_ALIGN_RIGHT);
    text(c, kMargin + 8, y + 15, 180, &dash_digits_48, v.left_big, kBlack, LV_TEXT_ALIGN_LEFT, true);
    if (v.left_big_unit[0]) {
        const int ux = kMargin + 8 + text_width(&dash_digits_48, v.left_big) + 6;
        text(c, ux, y + 45, kSplitX - 6 - ux, &zh_font_16, v.left_big_unit, kBlack, LV_TEXT_ALIGN_LEFT, true);
    }
    text(c, kMargin + 10, y + 62, 170, &zh_font_16, v.left_line1, kBlack, LV_TEXT_ALIGN_LEFT, true);
    for (int i = 0; i < v.chip_count && i < 2; ++i) {
        const int x = kMargin + 4 + i * 93;
        frame(c, x, kBoxY + kBoxH - 24, 91, 20, 2);
        text(c, x + 2, kBoxY + kBoxH - 23, 87, &zh_font_16, v.chips[i], kBlack, LV_TEXT_ALIGN_CENTER);
    }
}

void draw_left_countdown_last(lv_obj_t *c, const DashView &v)
{
    text(c, kMargin + 10, kBoxY + 6, 170, &zh_font_16, v.left_caption);
    text(c, kMargin + 8, kBoxY + 28, 180, &dash_digits_48, v.left_big, kBlack, LV_TEXT_ALIGN_LEFT, true);
    text(c, kMargin + 10, kBoxY + 84, 170, &zh_font_16, v.left_line1);
}

void draw_left_alert(lv_obj_t *c, const DashView &v)
{
    const int w = kSplitX - kMargin - 1;
    fill(c, kMargin + 1, kBoxY + 1, w, kBoxH - 2, kBlack);
    text(c, kMargin + 10, kBoxY + 6, w - 12, &zh_font_16, v.left_caption, kWhite, LV_TEXT_ALIGN_LEFT, true);
    for (int i = 0; i < 2; ++i) {
        text(c, kMargin + 10, kBoxY + 30 + i * 24, w - 14, &zh_font_16, v.alert_title[i], kWhite, LV_TEXT_ALIGN_LEFT, true);
    }
    text(c, kMargin + 10, kBoxY + kBoxH - 24, w - 14, &zh_font_16, v.alert_foot, kWhite);
}

void draw_left_text_only(lv_obj_t *c, const DashView &v)
{
    text(c, kMargin + 10, kBoxY + 8, 170, &zh_font_16, v.left_caption);
    text(c, kMargin + 10, kBoxY + 36, 170, &zh_font_16, v.left_line1, kBlack, LV_TEXT_ALIGN_LEFT, true);
    text(c, kMargin + 10, kBoxY + 60, 170, &zh_font_16, v.left_line2);
}

// ---------- 右侧 ----------
// 行情交易时段小标记（7x7 像素）：实心圆=盘中，左半实心=盘前，右半实心=盘后，双竖线=午休，空心圆=休市。
void draw_session_mark(lv_obj_t *c, int x, int y, int session)
{
    static const char *const kPre[7] = {"..###..", ".###.#.", "####..#", "####..#", "####..#", ".###.#.", "..###.."};
    static const char *const kOpen[7] = {"..###..", ".#####.", "#######", "#######", "#######", ".#####.", "..###.."};
    static const char *const kLunch[7] = {"..#.#..", "..#.#..", "..#.#..", "..#.#..", "..#.#..", "..#.#..", "..#.#.."};
    static const char *const kPost[7] = {"..###..", ".#.###.", "#..####", "#..####", "#..####", ".#.###.", "..###.."};
    static const char *const kClosed[7] = {"..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.."};
    const char *const *bits = nullptr;
    switch (session) {
    case 1: bits = kPre; break;
    case 2: bits = kOpen; break;
    case 3: bits = kLunch; break;
    case 4: bits = kPost; break;
    case 5: bits = kClosed; break;
    default: return;
    }
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 7; ++col) {
            if (bits[row][col] == '#') {
                fill(c, x + col, y + row, 1, 1, kBlack);
            }
        }
    }
}

void draw_right_list(lv_obj_t *c, const DashView &v)
{
    const int x = kSplitX + 8;
    const int w = kRight - x - 6;
    text(c, x, kBoxY + 5, 70, &zh_font_16, v.right_title, kBlack, LV_TEXT_ALIGN_LEFT, true);
    // 副标题紧跟标题之后（日语的「ToDo」比中文「待办」宽）。
    const int sub_x = x + text_width(&zh_font_16, v.right_title) + 8;
    text(c, sub_x, kBoxY + 5, x + w - 40 - sub_x, &zh_font_16, v.right_sub);
    text(c, x + w - 40, kBoxY + 5, 40, &zh_font_16, v.right_page, kBlack, LV_TEXT_ALIGN_RIGHT);
    hline(c, x, x + w, kBoxY + 24, 1);
    if (v.row_count == 0) {
        text(c, x, kBoxY + 40, w, &zh_font_16, v.hint);
        return;
    }
    for (int i = 0; i < v.row_count && i < kDashViewRows; ++i) {
        const DashViewRow &r = v.rows[i];
        const int y = kBoxY + 28 + i * 20;
        int tx = x;
        if (r.flags & kDashRowCheckbox) {
            if (r.flags & kDashRowInverted) {
                fill(c, x, y + 2, 14, 14, kBlack);
                text(c, x + 4, y + 1, 10, &zh_font_16, "!", kWhite, LV_TEXT_ALIGN_LEFT, true);
            } else {
                frame(c, x, y + 2, 14, 14, 2);
                if (r.flags & kDashRowDone) {
                    draw_check(c, x, y + 2);
                }
            }
            tx = x + 20;
        }
        if (r.session != 0) {
            draw_session_mark(c, x, y + 5, r.session);
            tx = x + 10;
        }
        const bool numeric = r.c1[0] != '\0';
        int name_w = kRight - tx - 6;
        if (numeric) {
            name_w = text_width(&zh_font_16, r.c0) + 6; // 按名称实际宽度留位，给价格多腾地方
            if (name_w > 52) {
                name_w = 52;
            }
        }
        text(c, tx, y, name_w, &zh_font_16, r.c0, kBlack, LV_TEXT_ALIGN_LEFT, (r.flags & kDashRowBold) != 0);
        if (numeric) {
            const int vx = tx + name_w;
            const int pct_w = r.c2[0] ? 48 : 0;
            const int vw = kRight - 6 - vx - pct_w;
            text(c, vx, y, vw, &zh_font_16, r.c1, kBlack, LV_TEXT_ALIGN_RIGHT, true);
            if (r.c2[0]) {
                const int px = kRight - 6 - pct_w + 2;
                if (r.flags & kDashRowUp) {
                    triangle(c, px + 4, y + 9, 4, true);
                } else if (r.flags & kDashRowDown) {
                    triangle(c, px + 4, y + 9, 4, false);
                }
                text(c, px + 9, y, pct_w - 9, &zh_font_16, r.c2);
            }
        }
    }
}

void draw_takeover(lv_obj_t *c, const DashView &v)
{
    const int x = kMargin + 10;
    const int w = kRight - kMargin - 20;
    text(c, x, kBoxY + 5, 150, &zh_font_16, v.takeover_title, kBlack, LV_TEXT_ALIGN_LEFT, true);
    text(c, x + w - 150, kBoxY + 5, 150, &zh_font_16, v.takeover_meta, kBlack, LV_TEXT_ALIGN_RIGHT);
    hline(c, x, x + w, kBoxY + 25, 2);
    // 标题文字最多两行：16px 字体，自动换行。
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.color = kBlack;
    d.font = &zh_font_16;
    d.line_space = 4;
    if (v.takeover_sub[0]) {
        d.line_space = 2; // 标题 + 摘要共 4 行，行距收紧才放得进框里
    }
    const int top = v.takeover_sub[0] ? kBoxY + 29 : kBoxY + 34;
    lv_canvas_draw_text(c, x, top, w, &d, v.takeover_text);
    lv_canvas_draw_text(c, x + 1, top, w, &d, v.takeover_text);
    if (!v.takeover_sub[0]) {
        return;
    }
    // 摘要接在标题下面，一共最多 4 行：标题占几行，摘要就补满剩下的。
    lv_point_t title_size;
    lv_txt_get_size(&title_size, v.takeover_text, &zh_font_16, 0, d.line_space, w, LV_TEXT_FLAG_NONE);
    const int line_h = zh_font_16.line_height + d.line_space;
    int title_lines = (title_size.y + d.line_space) / line_h;
    if (title_lines < 1) {
        title_lines = 1;
    }
    if (title_lines > 2) {
        title_lines = 2;
    }
    // 摘要用 12 px 小字：标题占 1 行时摘要 3 行，占 2 行时摘要 2 行。
    const int sub_lines = title_lines == 1 ? 3 : 2;
    char sub[sizeof(v.takeover_sub)];
    strlcpy(sub, v.takeover_sub, sizeof(sub));
    dashboard_truncate_chars(sub, static_cast<size_t>(sub_lines * (w / 12 - 1)));
    d.font = &zh_font_12;
    d.line_space = 2;
    lv_canvas_draw_text(c, x, top + title_lines * line_h + 3, w, &d, sub);
}

// ---------- 底部左：天气 ----------
void draw_weather(lv_obj_t *c, const DashView &v)
{
    char head[48];
    snprintf(head, sizeof(head), "%s｜%s", v.city[0] ? v.city : "--", v.wtext);
    text(c, kMargin, kBottomY + 1, 96, &zh_font_16, head);
    text(c, kColA - 40, kBottomY - 2, 38, &qweather_icons_36, v.wicon);
    // 室外温度：数字用大字，℃ 用小一号字，给右边的湿度留出位置（栏宽只有约 116 px）。
    char number[12] = {};
    const char *unit = "℃";
    if (v.weather_valid) {
        const char *deg = strstr(v.temp, unit);
        const size_t n = deg ? static_cast<size_t>(deg - v.temp) : strlen(v.temp);
        memcpy(number, v.temp, n < sizeof(number) - 1 ? n : sizeof(number) - 1);
    } else {
        strcpy(number, "--");
    }
    const int number_w = text_width(&dash_digits_36, number) + 2;
    text(c, kMargin, kBottomY + 22, number_w + 2, &dash_digits_36, number, kBlack, LV_TEXT_ALIGN_LEFT, true);
    text(c, kMargin + number_w, kBottomY + 32, 28, &dash_digits_26, unit, kBlack, LV_TEXT_ALIGN_LEFT, true);
    text(c, kColA - 38, kBottomY + 40, 34, &zh_font_16, v.humidity, kBlack, LV_TEXT_ALIGN_RIGHT);
    hline(c, kMargin, kColA - 6, kBottomY + 66, 1);
    text(c, kMargin, kBottomY + 69, 40, &zh_font_16, v.indoor_label);
    text(c, kColA - 66, kBottomY + 69, 60, &zh_font_16, v.indoor_humidity, kBlack, LV_TEXT_ALIGN_RIGHT);
    text(c, kMargin, kBottomY + 84, 90, &dash_digits_26, v.indoor_valid ? v.indoor_temp : "--", kBlack, LV_TEXT_ALIGN_LEFT, true);
    if (v.indoor_valid && v.indoor_trend != 0) {
        triangle(c, kColA - 16, kBottomY + 98, 5, v.indoor_trend > 0);
    }
}

// ---------- 底部中：预报 / 世界时钟 ----------
void draw_mid(lv_obj_t *c, const DashView &v)
{
    const int x = kColA + 8;
    const int w = kColB - x - 6;
    for (int i = 0; i < v.mid_count && i < 3; ++i) {
        const DashViewForecast &f = v.mid[i];
        const int y = kBottomY + (v.plan.bottom_world ? 0 : 2) + i * (v.plan.bottom_world ? 37 : 36);
        if (v.plan.bottom_world) {
            // 第一行：城市名（左）+ 昨天/夜 标注（右）；第二行：大号时间。
            // 每行 37 px：名称字形约 13 px 高，时间用 21 px 字库（字形约 15 px 高）放在 y+16，行间留出空隙。
            text(c, x, y - 2, 96, &zh_font_16, f.label, kBlack, LV_TEXT_ALIGN_LEFT, true);
            text(c, x, y - 2, w, &zh_font_16, f.text, kBlack, LV_TEXT_ALIGN_RIGHT);
            text(c, x, y + 14, w, &dash_digits_21, f.value, kBlack, LV_TEXT_ALIGN_LEFT, true);
        } else {
            text(c, x, y + 2, 56, &zh_font_16, f.label, kBlack, LV_TEXT_ALIGN_LEFT, true);
            text(c, x, y + 19, w, &zh_font_16, f.text);
            text(c, x + 46, y + 2, w - 46, &zh_font_16, f.value, kBlack, LV_TEXT_ALIGN_RIGHT, true);
        }
    }
}

// ---------- 底部右：鲸鱼 + 喝水 ----------
void circle(lv_obj_t *c, int cx, int cy, int r, int bw, bool filled)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = filled ? kBlack : kWhite;
    d.bg_opa = filled ? LV_OPA_COVER : LV_OPA_TRANSP;
    d.border_color = kBlack;
    d.border_width = bw;
    d.border_opa = bw ? LV_OPA_COVER : LV_OPA_TRANSP;
    lv_canvas_draw_rect(c, cx - r, cy - r, r * 2 + 1, r * 2 + 1, &d);
}

// 实心圆盘（可指定颜色，白色用来盖住后面的图形）。
void disc(lv_obj_t *c, int cx, int cy, int r, lv_color_t color)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = color;
    d.bg_opa = LV_OPA_COVER;
    d.border_width = 0;
    lv_canvas_draw_rect(c, cx - r, cy - r, r * 2 + 1, r * 2 + 1, &d);
}

void seg(lv_obj_t *c, int x0, int y0, int x1, int y1, int w = 2, lv_color_t color = kBlack)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = color;
    d.width = w;
    d.round_start = 1;
    d.round_end = 1;
    lv_point_t pts[2] = {{(lv_coord_t)x0, (lv_coord_t)y0}, {(lv_coord_t)x1, (lv_coord_t)y1}};
    lv_canvas_draw_line(c, pts, 2, &d);
}

// 团子有三种造型（0 小朋友 / 1 熊猫 / 2 兔子），动作和表情完全一样，只换头和配色：头发、刘海、呆毛、表情和手脚齐全，动作随场景变化——
// 平时挥手；开心举手欢呼；口渴端着空杯子吐舌头；热了扇扇子流汗；困了戴睡帽打瞌睡；专注时戴眼镜看书。
// frame_no（0/1）每分钟切换一次，让挥手和扇风有个摆动。by 是脚底的纵坐标。
void draw_kid(lv_obj_t *c, PetMood mood, int frame_no, int kind, int cx, int by)
{
    const bool kid = kind == 0;
    const bool panda = kind == 1;
    const bool rabbit = kind == 2;
    const lv_color_t ink = panda ? kWhite : kBlack; // 熊猫的眼睛长在黑眼圈里，要画成白色
    const int hy = by - 41; // 头的圆心
    const int sy = by - 26; // 肩膀高度
    // ---- 腿和鞋 ----
    seg(c, cx - 5, by - 12, cx - 5, by - 5, 3);
    seg(c, cx + 5, by - 12, cx + 5, by - 5, 3);
    fill(c, cx - 11, by - 5, 10, 5, kBlack);
    fill(c, cx + 1, by - 5, 10, 5, kBlack);
    // ---- 身体（带条纹的衣服）----
    frame(c, cx - 10, by - 29, 20, 18, 2, 7);
    if (kid) {
        hline(c, cx - 8, cx + 7, by - 23, 1);
        hline(c, cx - 8, cx + 7, by - 18, 1);
    } else if (panda) {
        circle(c, cx, by - 20, 5, 1, false); // 白白的大肚皮
    } else {
        circle(c, cx, by - 20, 3, 1, false); // 兔子的小肚脐毛球
    }
    // ---- 手臂 ----
    int lhx = cx - 16, lhy = by - 15; // 左手默认垂下
    int rhx = cx + 16, rhy = by - 15;
    switch (mood) {
    case PetMood::kHappy: // 举手欢呼
        lhx = cx - 17;
        lhy = by - 39;
        rhx = cx + 17;
        rhy = by - 39;
        break;
    case PetMood::kThirsty: // 右手端着空杯子
        rhx = cx + 17;
        rhy = by - 22;
        break;
    case PetMood::kHot: // 右手拿扇子
        rhx = cx + 17;
        rhy = by - 27;
        break;
    case PetMood::kFocus: // 双手捧书
        lhx = cx - 9;
        lhy = by - 19;
        rhx = cx + 9;
        rhy = by - 19;
        break;
    case PetMood::kSleepy: // 手臂软软垂着
        lhx = cx - 14;
        lhy = by - 13;
        rhx = cx + 14;
        rhy = by - 13;
        break;
    default: // 平时：右手挥一挥
        rhx = cx + 17;
        rhy = frame_no ? by - 36 : by - 31;
        break;
    }
    seg(c, cx - 10, sy, lhx, lhy, 3);
    seg(c, cx + 10, sy, rhx, rhy, 3);
    circle(c, lhx, lhy, 2, 0, true);
    circle(c, rhx, rhy, 2, 0, true);
    // ---- 耳朵（画在头后面）----
    if (panda) {
        circle(c, cx - 11, hy - 11, 5, 0, true);
        circle(c, cx + 11, hy - 11, 5, 0, true);
    } else if (rabbit) {
        const int tilt = mood == PetMood::kSleepy ? 5 : 0; // 困了耳朵耷拉下来
        if (tilt) {
            seg(c, cx - 6, hy - 12, cx - 17, hy - 4, 5);
            seg(c, cx + 6, hy - 12, cx + 17, hy - 4, 5);
        } else {
            frame(c, cx - 10, hy - 31, 8, 20, 2, 4);
            frame(c, cx + 3, hy - 31, 8, 20, 2, 4);
            vline(c, cx - 7, hy - 27, hy - 17, 1);
            vline(c, cx + 6, hy - 27, hy - 17, 1);
        }
    }
    // ---- 头 ----
    disc(c, cx, hy, 14, kWhite); // 先铺白底，盖住耳朵伸进头里的部分
    circle(c, cx, hy, 14, 2, false);
    // 头发：头顶一圈黑色，下缘是三撮刘海（只有小朋友有）
    for (int dy = -14; kid && dy <= -6; ++dy) {
        const int half = static_cast<int>(sqrtf(static_cast<float>(196 - dy * dy)));
        fill(c, cx - half, hy + dy, half * 2 + 1, 1, kBlack);
    }
    for (int k = 0; kid && k < 3; ++k) {
        const int fx = cx - 8 + k * 7;
        fill(c, fx - 2, hy - 5, 5, 1, kBlack);
        fill(c, fx - 1, hy - 4, 3, 1, kBlack);
        fill(c, fx, hy - 3, 1, 1, kBlack);
    }
    if (mood == PetMood::kSleepy && !rabbit) {
        // 睡帽：黑色小三角 + 帽顶小球
        triangle(c, cx + 2, hy - 15, 5, true);
        circle(c, cx + 2, hy - 21, 2, 0, true);
    } else if (kid) {
        // 呆毛
        seg(c, cx + 1, hy - 14, cx - 1, hy - 18, 2);
        seg(c, cx - 1, hy - 18, cx + 3, hy - 21, 2);
    }
    // ---- 眼睛 ----
    const int ey = hy + 2;
    const int ex = 6;
    if (panda) {
        disc(c, cx - ex, ey + 1, 4, kBlack); // 黑眼圈
        disc(c, cx + ex, ey + 1, 4, kBlack);
        fill(c, cx - 1, hy + 5, 3, 2, kBlack); // 鼻子
    } else if (rabbit) {
        fill(c, cx - 1, hy + 5, 3, 2, kBlack); // 粉鼻子
    }
    switch (mood) {
    case PetMood::kHappy: // ^ ^
        seg(c, cx - ex - 3, ey + 1, cx - ex, ey - 2, 2, ink);
        seg(c, cx - ex, ey - 2, cx - ex + 3, ey + 1, 2, ink);
        seg(c, cx + ex - 3, ey + 1, cx + ex, ey - 2, 2, ink);
        seg(c, cx + ex, ey - 2, cx + ex + 3, ey + 1, 2, ink);
        break;
    case PetMood::kSleepy: // 闭眼
        seg(c, cx - ex - 3, ey, cx - ex + 3, ey, 2, ink);
        seg(c, cx + ex - 3, ey, cx + ex + 3, ey, 2, ink);
        break;
    case PetMood::kHot: // > <
        seg(c, cx - ex - 3, ey - 3, cx - ex + 2, ey, 2, ink);
        seg(c, cx - ex + 2, ey, cx - ex - 3, ey + 3, 2, ink);
        seg(c, cx + ex + 3, ey - 3, cx + ex - 2, ey, 2, ink);
        seg(c, cx + ex - 2, ey, cx + ex + 3, ey + 3, 2, ink);
        break;
    case PetMood::kFocus: // 眼镜
        circle(c, cx - ex, ey, panda ? 6 : 5, 2, false);
        circle(c, cx + ex, ey, panda ? 6 : 5, 2, false);
        seg(c, cx - ex + 5, ey, cx + ex - 5, ey, 2);
        fill(c, cx - ex, ey - 1, 2, 3, ink);
        fill(c, cx + ex, ey - 1, 2, 3, ink);
        break;
    default: // 圆眼睛
        fill(c, cx - ex - 1, ey - 2, 3, 5, ink);
        fill(c, cx + ex - 1, ey - 2, 3, 5, ink);
        break;
    }
    // 腮红
    if (!panda && mood != PetMood::kSleepy && mood != PetMood::kFocus) {
        const int bc = 2;
        for (int i = 0; i < bc; ++i) {
            seg(c, cx - 12 + i * 2, hy + 8, cx - 10 + i * 2, hy + 6, 1);
            seg(c, cx + 8 + i * 2, hy + 8, cx + 10 + i * 2, hy + 6, 1);
        }
    }
    // ---- 嘴 ----
    const int my = hy + 9;
    switch (mood) {
    case PetMood::kHappy: // 张大嘴笑
        fill(c, cx - 4, my - 1, 9, 2, kBlack);
        fill(c, cx - 3, my + 1, 7, 2, kBlack);
        fill(c, cx - 2, my + 3, 5, 1, kBlack);
        break;
    case PetMood::kSleepy: // 小小的 o
        circle(c, cx, my + 1, 2, 2, false);
        break;
    case PetMood::kThirsty: // 张嘴吐舌头
        frame(c, cx - 4, my - 1, 9, 7, 2, 3);
        fill(c, cx - 2, my + 3, 5, 3, kBlack);
        break;
    case PetMood::kHot: // 波浪嘴
        seg(c, cx - 4, my + 1, cx - 2, my - 1, 2);
        seg(c, cx - 2, my - 1, cx, my + 1, 2);
        seg(c, cx, my + 1, cx + 2, my - 1, 2);
        seg(c, cx + 2, my - 1, cx + 4, my + 1, 2);
        break;
    case PetMood::kFocus:
        seg(c, cx - 2, my, cx + 2, my, 2);
        break;
    default: // 微笑
        seg(c, cx - 3, my - 1, cx, my + 1, 2);
        seg(c, cx, my + 1, cx + 3, my - 1, 2);
        break;
    }
    // ---- 道具和情绪标记 ----
    switch (mood) {
    case PetMood::kThirsty: { // 空杯子 + 汗滴
        frame(c, rhx - 4, rhy - 10, 9, 10, 2, 1);
        hline(c, rhx - 3, rhx + 3, rhy - 4, 1); // 杯底剩一点点
        circle(c, cx - 19, hy - 3, 2, 0, true);
        seg(c, cx - 19, hy - 8, cx - 19, hy - 5, 1);
        break;
    }
    case PetMood::kHot: { // 扇子 + 汗滴
        const int fx = rhx + 3 + (frame_no ? 2 : -2);
        const int fy = rhy - 9;
        seg(c, rhx, rhy, fx, fy + 5, 2);
        circle(c, fx, fy, 6, 2, false);
        seg(c, fx - 3, fy - 2, fx + 3, fy - 2, 1);
        seg(c, fx - 4, fy + 1, fx + 4, fy + 1, 1);
        circle(c, cx - 19, hy - 3, 2, 0, true);
        seg(c, cx - 19, hy - 8, cx - 19, hy - 5, 1);
        circle(c, cx - 21, hy + 6, 1, 0, true);
        break;
    }
    case PetMood::kFocus: { // 摊开的书（盖住身体前面）
        fill(c, cx - 9, by - 27, 19, 11, kWhite);
        frame(c, cx - 10, by - 28, 21, 12, 2, 1);
        vline(c, cx, by - 27, by - 17, 1);
        seg(c, cx - 7, by - 24, cx - 3, by - 24, 1);
        seg(c, cx + 3, by - 24, cx + 7, by - 24, 1);
        seg(c, cx - 7, by - 21, cx - 3, by - 21, 1);
        seg(c, cx + 3, by - 21, cx + 7, by - 21, 1);
        circle(c, lhx, lhy, 2, 0, true);
        circle(c, rhx, rhy, 2, 0, true);
        break;
    }
    case PetMood::kSleepy: // 打瞌睡
        text(c, cx + 18, hy - 12, 12, &zh_font_16, "z", kBlack, LV_TEXT_ALIGN_LEFT, true);
        text(c, cx + 26, hy - 26, 12, &zh_font_16, "Z", kBlack, LV_TEXT_ALIGN_LEFT, true);
        break;
    case PetMood::kHappy: // 音符和星光
        // 音符（字库里没有 ♪，自己画：符头 + 符杆 + 符旗）
        circle(c, cx + 24, hy - 8, 2, 0, true);
        seg(c, cx + 26, hy - 8, cx + 26, hy - 20, 2);
        seg(c, cx + 26, hy - 20, cx + 30, hy - 16, 2);
        seg(c, cx - 26, hy - 12, cx - 26, hy - 4, 1);
        seg(c, cx - 30, hy - 8, cx - 22, hy - 8, 1);
        break;
    default:
        break;
    }
}

void draw_pet(lv_obj_t *c, const DashView &v)
{
    const int x = kColB + 6;
    const int w = kRight - x;
    if (v.show_cat) {
        draw_kid(c, v.mood, v.pet_frame, v.pet_kind, x + w / 2 - 2, kBottomY + 84);
    }
    // 8 个水杯
    const int cup_w = 8;
    const int total = v.cups_total > 0 ? v.cups_total : 8;
    for (int i = 0; i < total; ++i) {
        const int cx = x + 2 + i * 10;
        frame(c, cx, kBottomY + 88, cup_w, 14, 2);
        if (i < v.cups) {
            fill(c, cx, kBottomY + 88, cup_w, 14, kBlack);
        }
    }
    char cups[24];
    snprintf(cups, sizeof(cups), "%d/%d", v.cups, total);
    text(c, x + 84, kBottomY + 88, 36, &zh_font_16, cups, kBlack, LV_TEXT_ALIGN_RIGHT);
}
// ---------- 信息页（364x228 的局部画布） ----------
constexpr int kInfoW = kInfoCanvasWidth;
constexpr int kInfoH = kInfoCanvasHeight;
constexpr int kInfoColW = 176;
constexpr int kInfoColX[2] = {2, 188};

int info_text_lines(const lv_font_t *font, const char *s, int w, int line_space)
{
    lv_point_t size;
    lv_txt_get_size(&size, s, font, 0, line_space, w, LV_TEXT_FLAG_NONE);
    const int line_h = font->line_height + line_space;
    const int lines = (size.y + line_space) / line_h;
    return lines < 1 ? 1 : lines;
}

void info_draw_header(lv_obj_t *c, const InfoView &v)
{
    // 页码圆点（当前屏实心）
    for (int i = 0; i < kInfoScreenCount; ++i) {
        circle(c, kInfoW - 8 - (kInfoScreenCount - 1 - i) * 13, 11, 4, 2, i == v.screen);
    }
    const int right = kInfoW - 8 - (kInfoScreenCount - 1) * 13 - 12;
    if (v.meta[0]) {
        const int w = text_width(&zh_font_16, v.meta);
        text(c, right - w, 3, w + 2, &zh_font_16, v.meta);
    }
    for (int i = 0; i < v.column_count; ++i) {
        const InfoColumn &col = v.col[i];
        if (!col.title[0]) {
            continue;
        }
        text(c, kInfoColX[i] + 2, 3, 90, &zh_font_16, col.title, kBlack, LV_TEXT_ALIGN_LEFT, true);
        if (col.page[0]) {
            const int pw = text_width(&zh_font_16, col.page);
            // 右列的右端是页码圆点，页码文字要让到圆点左边。
            const int right_edge = i == 1 ? right - 6 : kInfoColX[i] + kInfoColW - 4;
            text(c, right_edge - pw, 3, pw + 2, &zh_font_16, col.page);
        }
        if (col.sub[0] && i == 0) {
            const int tw = text_width(&zh_font_16, col.title);
            text(c, kInfoColX[i] + 2 + tw + 8, 3, 80, &zh_font_16, col.sub);
        }
    }
    hline(c, 0, kInfoW - 1, 24, 2);
    if (v.column_count == 2) {
        vline(c, kInfoColX[1] - 6, 28, kInfoH - 2, 1);
    }
}

void info_draw_hint(lv_obj_t *c, const InfoColumn &col, int x, int w)
{
    if (!col.hint[0]) {
        return;
    }
    text(c, x, 80, w, &zh_font_16, col.hint, kBlack, LV_TEXT_ALIGN_CENTER);
}

void info_draw_list(lv_obj_t *c, const InfoColumn &col, int x, int w)
{
    constexpr int kRowH = 32;
    constexpr int kTop = 30;
    for (int i = 0; i < col.row_count; ++i) {
        const InfoRow &r = col.rows[i];
        const int y = kTop + i * kRowH;
        const bool inverted = (r.flags & kInfoRowInverted) != 0;
        const lv_color_t fg = inverted ? kWhite : kBlack;
        if (inverted) {
            fill(c, x, y, w, kRowH - 4, kBlack);
        }
        int tx = x + 4;
        if (r.flags & kInfoRowCheckbox) {
            if (inverted) {
                fill(c, tx, y + 7, 14, 14, kWhite); // 黑底行里的复选框画成白框
                fill(c, tx + 2, y + 9, 10, 10, kBlack);
            } else {
                frame(c, tx, y + 7, 14, 14, 2, 0);
                if (r.flags & kInfoRowDone) {
                    draw_check(c, tx, y + 7);
                }
            }
            tx += 22;
        }
        text(c, tx, y + 6, w - (tx - x) - 4, &zh_font_16, r.c0, fg, LV_TEXT_ALIGN_LEFT, (r.flags & kInfoRowBold) != 0);
        if (r.c1[0]) {
            text(c, x, y + 6, w - 6, &zh_font_16, r.c1, fg, LV_TEXT_ALIGN_RIGHT, true);
        }
    }
}

void info_draw_quotes(lv_obj_t *c, const InfoView &v)
{
    constexpr int kRowH = 48;
    constexpr int kTop = 30;
    for (int col = 0; col < v.column_count; ++col) {
        const InfoColumn &column = v.col[col];
        const int x = kInfoColX[col];
        for (int i = 0; i < column.row_count; ++i) {
            const InfoRow &r = column.rows[i];
            const int y = kTop + i * kRowH;
            text(c, x + 4, y + 4, 80, &zh_font_16, r.c0, kBlack, LV_TEXT_ALIGN_LEFT, true);
            text(c, x, y + 2, kInfoColW - 4, &dash_digits_21, r.c1, kBlack, LV_TEXT_ALIGN_RIGHT, true);
            if (r.flags & (kInfoRowUp | kInfoRowDown)) {
                triangle(c, x + 10, y + 33, 5, (r.flags & kInfoRowUp) != 0);
            }
            text(c, x + 22, y + 25, 90, &zh_font_16, r.c2, kBlack, LV_TEXT_ALIGN_LEFT, true);
            if (r.sub[0]) {
                text(c, x + kInfoColW - 4 - 72, y + 25, 72, &zh_font_16, r.sub, kBlack, LV_TEXT_ALIGN_RIGHT);
            }
            hline(c, x, x + kInfoColW - 4, y + kRowH - 3, 1);
        }
    }
    info_draw_hint(c, v.col[0], 0, kInfoW);
}

void info_draw_news(lv_obj_t *c, const InfoView &v)
{
    constexpr int kTop = 28;
    const InfoColumn &col = v.col[0];
    const int kRowH = col.row_count > 4 ? 40 : 50; // 每屏 5 条（无摘要）时行更紧凑
    for (int i = 0; i < col.row_count; ++i) {
        const InfoRow &r = col.rows[i];
        const int y = kTop + i * kRowH;
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.color = kBlack;
        d.font = &zh_font_16;
        d.line_space = 0;
        lv_canvas_draw_text(c, 4, y, kInfoW - 8, &d, r.c0);
        lv_canvas_draw_text(c, 5, y, kInfoW - 8, &d, r.c0);
        const int lines = info_text_lines(&zh_font_16, r.c0, kInfoW - 8, 0) > 1 ? 2 : 1;
        if (r.sub[0]) {
            char sub[sizeof(r.sub)];
            strlcpy(sub, r.sub, sizeof(sub));
            dashboard_truncate_chars(sub, static_cast<size_t>((kInfoW - 8) / 12 - 1));
            d.font = &zh_font_12;
            lv_canvas_draw_text(c, 4, y + lines * 17, kInfoW - 8, &d, sub);
        }
    }
    info_draw_hint(c, col, 0, kInfoW);
}

void info_draw_note(lv_obj_t *c, const InfoColumn &col, int x, int w)
{
    if (col.text_count <= 0) {
        frame(c, x, 30, w - 2, 192, 2, 8);
        info_draw_hint(c, col, x, w);
        if (col.hint2[0]) {
            text(c, x, 108, w, &zh_font_16, col.hint2, kBlack, LV_TEXT_ALIGN_CENTER);
        }
        return;
    }
    // 1 条占满整块，2 条上下各一半。
    const int gap = 6;
    const int h = col.text_count == 1 ? 192 : (192 - gap) / 2;
    for (int i = 0; i < col.text_count; ++i) {
        const int y = 30 + i * (h + gap);
        frame(c, x, y, w - 2, h, 2, 8);
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.color = kBlack;
        d.font = &zh_font_16;
        d.line_space = 4;
        lv_canvas_draw_text(c, x + 8, y + 8, w - 20, &d, col.texts[i]);
        lv_canvas_draw_text(c, x + 9, y + 8, w - 20, &d, col.texts[i]);
    }
}

} // namespace

void dashboard_render(lv_obj_t *canvas, const DashView &v)
{
    if (!canvas) {
        return;
    }
    lv_canvas_fill_bg(canvas, kWhite, LV_OPA_COVER);
    draw_header(canvas, v);
    // 中间大框
    frame(canvas, kMargin, kBoxY, kRight - kMargin + 1, kBoxH, 2);
    if (v.plan.takeover) {
        draw_takeover(canvas, v);
    } else {
        switch (v.plan.left) {
        case DashLeftMode::kNextAlarm:
        case DashLeftMode::kTodoFocus:
        case DashLeftMode::kDaysFocus:
            draw_left_next_alarm(canvas, v);
            break;
        case DashLeftMode::kCountdownLast:
            draw_left_countdown_last(canvas, v);
            break;
        case DashLeftMode::kAlert:
            draw_left_alert(canvas, v);
            break;
        default:
            draw_left_text_only(canvas, v);
            break;
        }
        vline(canvas, kSplitX, kBoxY + 5, kBoxY + kBoxH - 5, 2);
        draw_right_list(canvas, v);
    }
    hline(canvas, kMargin, kRight, kBottomRuleY, 3);
    vline(canvas, kColA, kBottomY - 2, kBottomY + kBottomH - 6, 2);
    vline(canvas, kColB, kBottomY - 2, kBottomY + kBottomH - 6, 2);
    draw_weather(canvas, v);
    draw_mid(canvas, v);
    draw_pet(canvas, v);
}

void info_render(lv_obj_t *canvas, const InfoView &v)
{
    if (!canvas) {
        return;
    }
    lv_canvas_fill_bg(canvas, kWhite, LV_OPA_COVER);
    info_draw_header(canvas, v);
    switch (v.screen) {
    case 1:
        info_draw_quotes(canvas, v);
        break;
    case 2:
        info_draw_news(canvas, v);
        break;
    case 3:
        info_draw_note(canvas, v.col[0], kInfoColX[0], kInfoColW);
        info_draw_list(canvas, v.col[1], kInfoColX[1], kInfoColW - 2);
        info_draw_hint(canvas, v.col[1], kInfoColX[1], kInfoColW);
        break;
    default:
        info_draw_list(canvas, v.col[0], kInfoColX[0], kInfoColW);
        info_draw_list(canvas, v.col[1], kInfoColX[1], kInfoColW - 2);
        info_draw_hint(canvas, v.col[0], kInfoColX[0], kInfoColW);
        info_draw_hint(canvas, v.col[1], kInfoColX[1], kInfoColW);
        break;
    }
}
