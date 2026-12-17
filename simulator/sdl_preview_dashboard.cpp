// 实现 SDL 信息看板预览：按模式名选择示例场景（正常/预警/便签/新闻/世界时钟/空状态等）。
#include "sdl_preview_dashboard.h"

#include "app_language.h"
#include "i18n.h"
#include "sdl_preview_weather.h"
#include "news_parser.h"
#include "ui_dashboard_render.h"

#include <array>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr int kW = kDashCanvasWidth;
constexpr int kH = kDashCanvasHeight;
std::array<lv_color_t, kW * kH> g_pixels;

void set(char *dst, size_t n, const char *s)
{
    snprintf(dst, n, "%s", s);
}
#define SET(field, s) set(field, sizeof(field), s)

void row(DashView &v, int i, const char *c0, const char *c1, const char *c2, uint8_t flags)
{
    SET(v.rows[i].c0, c0);
    SET(v.rows[i].c1, c1);
    SET(v.rows[i].c2, c2);
    v.rows[i].flags = flags;
    v.row_count = i + 1;
}

DashView base_view()
{
    DashView v;
    SET(v.time, "11:18");
    SET(v.date, "2026-12-12");
    SET(v.weekday, tr(Str::DashWeekdaySat));
    SET(v.left_caption, tr(Str::DashNextAlarm));
    SET(v.left_big, "23:00");
    SET(v.left_line1, tr(Str::DashSampleAlarmLabel));
    SET(v.left_line2, tr(Str::DashSampleAlarmIn));
    v.chip_count = 2;
    SET(v.chips[0], tr(Str::DashSampleChip1));
    SET(v.chips[1], tr(Str::DashSampleChip2));
    SET(v.right_title, tr(Str::DashTodo));
    SET(v.right_sub, tr(Str::DashSampleTodoDone));
    SET(v.right_page, "1/3");
    row(v, 0, tr(Str::DashSampleTodo1), "", "", kDashRowCheckbox | kDashRowInverted);
    row(v, 1, tr(Str::DashSampleTodo2), "", "", kDashRowCheckbox);
    row(v, 2, tr(Str::DashSampleTodo3), "", "", kDashRowCheckbox);
    row(v, 3, tr(Str::DashSampleTodo4), "", "", kDashRowCheckbox | kDashRowDone);
    v.weather_valid = true;
    SET(v.city, tr(Str::DashSampleCity));
    SET(v.wtext, tr(Str::DashSampleWeather));
    SET(v.wicon, preview_weather_icon_text("100"));
    SET(v.temp, "26℃");
    SET(v.humidity, "58%");
    v.indoor_valid = true;
    SET(v.indoor_label, tr(Str::DashIndoor));
    SET(v.indoor_temp, "24.6℃");
    SET(v.indoor_humidity, "58.0%");
    v.indoor_trend = 1;
    v.mid_count = 3;
    const char *days[] = {tr(Str::DashToday), tr(Str::DashTomorrow), tr(Str::DashDayAfter)};
    const char *texts[] = {tr(Str::WmoClear), tr(Str::WmoPartlyCloudy), tr(Str::WmoRain)};
    const char *vals[] = {"22/29", "23/30", "19/24"};
    for (int i = 0; i < 3; ++i) {
        SET(v.mid[i].label, days[i]);
        SET(v.mid[i].text, texts[i]);
        SET(v.mid[i].value, vals[i]);
    }
    SET(v.pet_name, tr(Str::DashPetName));
    v.cups = 3;
    return v;
}

void info_row(InfoColumn &col, const char *c0, const char *c1, const char *c2, uint8_t flags, const char *sub = "")
{
    InfoRow &r = col.rows[col.row_count++];
    SET(r.c0, c0);
    SET(r.c1, c1);
    SET(r.c2, c2);
    SET(r.sub, sub);
    r.flags = flags;
}

std::array<lv_color_t, kInfoCanvasWidth * kInfoCanvasHeight> g_info_pixels;

// 信息页示例：白底 + 顶部粗线 + 364x228 内容画布（页眉时间等由真实页面的其它对象负责，这里只看内容区）。
void build_info_sample(lv_obj_t *screen, int which, bool empty)
{
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_pos(bar, 18, 54);
    lv_obj_set_size(bar, 364, 4);
    lv_obj_set_style_bg_color(bar, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
    lv_obj_t *canvas = lv_canvas_create(screen);
    lv_obj_clear_flag(canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(canvas, 18, 63);
    lv_obj_set_size(canvas, kInfoCanvasWidth, kInfoCanvasHeight);
    lv_obj_set_style_border_width(canvas, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(canvas, 0, LV_PART_MAIN);
    lv_canvas_set_buffer(canvas, g_info_pixels.data(), kInfoCanvasWidth, kInfoCanvasHeight, LV_IMG_CF_TRUE_COLOR);

    static InfoView v;
    v = InfoView{};
    v.screen = which;
    if (which == 1) {
        v.column_count = 2;
        SET(v.col[0].title, tr(Str::DashQuotes));
        SET(v.meta, "5分前");
        if (empty) {
            SET(v.col[0].hint, tr(Str::DashNoQuotes));
        } else {
            info_row(v.col[0], tr(Str::DashSampleQ1), "3629.1", "0.65%", kInfoRowDown);
            info_row(v.col[0], tr(Str::DashSampleQ2), "22227.4", "0.88%", kInfoRowDown);
            info_row(v.col[0], tr(Str::DashSampleQ3), "7056.4", "0.14%", kInfoRowUp);
            info_row(v.col[0], tr(Str::DashSampleQ4), "23394.0", "0.26%", kInfoRowUp);
            info_row(v.col[1], "深证", "11234.5", "0.31%", kInfoRowUp);
            info_row(v.col[1], "创业板", "2456.7", "1.02%", kInfoRowDown);
            info_row(v.col[1], "日经", "50123.4", "0.44%", kInfoRowUp);
            info_row(v.col[1], "道指", "44210.1", "0.09%", kInfoRowDown);
        }
    } else if (which == 2) {
        v.column_count = 1;
        SET(v.col[0].title, tr(Str::DashNews));
        SET(v.meta, "1-4/8 12分前");
        if (const char *path = getenv("SIM_NEWS_XML")) {
            // 用真实抓回的 RSS 走一遍解析器，只看排版。
            static char xml[40000];
            FILE *fp = fopen(path, "rb");
            const size_t n = fp ? fread(xml, 1, sizeof(xml) - 1, fp) : 0;
            if (fp) {
                fclose(fp);
            }
            static NewsHeadlines h;
            news_parse_rss(xml, n, &h, kNewsMaxHeadlines);
            const int start = getenv("SIM_NEWS_START") ? atoi(getenv("SIM_NEWS_START")) : 0;
            bool any = false;
            for (int i = 0; i < h.count; ++i) {
                any = any || h.summaries[i][0];
            }
            for (int i = start; i < h.count && i < start + (any ? 4 : 5); ++i) {
                info_row(v.col[0], h.items[i], "", "", kInfoRowBold, h.summaries[i]);
            }
            info_render(canvas, v);
            return;
        }
        const char *sub = language_get() == Language::kJa ? "OpenAIは、最上位AIモデルを発表した。新たに動画や音声の直接理解に対応し、気象庁は警戒を呼びかけた。" : "据称这款耳夹式耳机内置摄像头，可以拍摄周围的环境并交给 AI 识别，预计明年上半年正式发布。";
        info_row(v.col[0], tr(Str::DashSampleNews), "", "", kInfoRowBold, sub);
        info_row(v.col[0], "马斯克：2 至 3 年内，智能体 Token 消耗量将达人类 1000 倍", "", "", kInfoRowBold, sub);
        info_row(v.col[0], "苹果发布新品", "", "", kInfoRowBold, "摘要内容也可以很短。");
        info_row(v.col[0], "华为新机发布，搭载自研芯片，支持卫星通话和更长续航时间的电池技术", "", "", kInfoRowBold, sub);
    } else if (which == 3) {
        v.column_count = 2;
        SET(v.col[0].title, tr(Str::DashNote));
        SET(v.col[1].title, tr(Str::DashUpcoming));
        if (empty) {
            SET(v.col[0].hint, "暂无留言");
            SET(v.col[0].hint2, "对我说「帮我留言」");
            SET(v.col[1].hint, tr(Str::DashNoAlarmHint));
        } else {
            SET(v.col[0].texts[0], tr(Str::DashSampleNote));
            SET(v.col[0].texts[1], "周六下午三点牙科复诊，别忘了带医保卡");
            v.col[0].text_count = 2;
            SET(v.col[0].page, "1/2");
            info_row(v.col[1], tr(Str::DashSampleUp1), "18:00", "", 0);
            info_row(v.col[1], tr(Str::DashSampleUp2), "07:30", "", 0);
            info_row(v.col[1], tr(Str::DashSampleUp3), "09:00", "", 0);
        }
    } else {
        v.column_count = 2;
        SET(v.col[0].title, tr(Str::DashTodo));
        SET(v.col[0].sub, tr(Str::DashSampleTodoDone));
        SET(v.col[1].title, tr(Str::DashDays));
        SET(v.col[0].page, "1/3");
        SET(v.col[1].page, "1/2");
        if (empty) {
            SET(v.col[0].hint, "暂无待办");
            SET(v.col[1].hint, "暂无倒数日");
        } else {
            info_row(v.col[0], tr(Str::DashSampleTodo1), "", "", kInfoRowCheckbox | kInfoRowInverted);
            info_row(v.col[0], tr(Str::DashSampleTodo2), "", "", kInfoRowCheckbox);
            info_row(v.col[0], tr(Str::DashSampleTodo3), "", "", kInfoRowCheckbox);
            info_row(v.col[0], tr(Str::DashSampleTodo4), "", "", kInfoRowCheckbox | kInfoRowDone);
            info_row(v.col[0], "整理照片", "", "", kInfoRowCheckbox);
            info_row(v.col[0], "给花浇水", "", "", kInfoRowCheckbox);
            info_row(v.col[1], tr(Str::DashSampleDay1), "3天", "", kInfoRowBold);
            info_row(v.col[1], tr(Str::DashSampleDay2), "13天", "", kInfoRowBold);
            info_row(v.col[1], tr(Str::DashSampleDay3), "20天", "", kInfoRowBold);
        }
    }
    info_render(canvas, v);
}
} // namespace

void build_dashboard_preview(lv_obj_t *screen, const char *mode)
{
    lv_obj_clean(screen);
    lv_obj_t *canvas = lv_canvas_create(screen);
    lv_obj_clear_flag(canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(canvas, 0, 0);
    lv_obj_set_size(canvas, kW, kH);
    lv_obj_set_style_border_width(canvas, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(canvas, 0, LV_PART_MAIN);
    lv_canvas_set_buffer(canvas, g_pixels.data(), kW, kH, LV_IMG_CF_TRUE_COLOR);

    const bool has = mode != nullptr;
    auto is = [&](const char *name) { return has && strstr(mode, name) != nullptr; };
    if (is("info")) {
        build_info_sample(screen, is("info1") ? 1 : is("info2") ? 2 : is("info3") ? 3 : 0, is("empty"));
        return;
    }
    DashView v = base_view();
    v.plan.left = DashLeftMode::kNextAlarm;
    v.plan.right = DashRightMode::kTodo;
    if (is("alert")) {
        v.plan.left = DashLeftMode::kAlert;
        SET(v.left_caption, tr(Str::DashAlertOrange));
        SET(v.alert_title[0], tr(Str::DashSampleAlert1));
        SET(v.alert_title[1], tr(Str::DashSampleAlert2));
        SET(v.alert_foot, tr(Str::DashSampleAlertUntil));
        v.plan.note_icon = true;
    } else if (is("minor")) {
        v.plan.alert_strip = true;
        SET(v.strip_text, tr(Str::DashSampleStrip));
    } else if (is("countdown")) {
        v.plan.left = DashLeftMode::kCountdownLast;
        SET(v.left_caption, tr(Str::DashSampleCountdownName));
        SET(v.left_big, "0:48");
        SET(v.left_line1, tr(Str::DashCountdownSoon));
    } else if (is("quotes")) {
        v.plan.right = DashRightMode::kQuotes;
        SET(v.right_title, tr(Str::DashQuotes));
        snprintf(v.right_sub, sizeof(v.right_sub), "%% %s", tr(Str::DashSampleQuoteAge));
        SET(v.right_page, "3/3");
        v.row_count = 0;
        row(v, 0, tr(Str::DashSampleQ1), "3629.1", "0.65", kDashRowDown);
        row(v, 1, tr(Str::DashSampleQ2), "22227.4", "0.88", kDashRowDown);
        row(v, 2, tr(Str::DashSampleQ3), "7056.4", "0.14", kDashRowUp);
        row(v, 3, tr(Str::DashSampleQ4), "23394.0", "0.26", kDashRowUp);
    } else if (is("days")) {
        v.plan.right = DashRightMode::kDays;
        SET(v.right_title, tr(Str::DashDays));
        SET(v.right_sub, "");
        SET(v.right_page, "1/1");
        v.row_count = 0;
        row(v, 0, tr(Str::DashSampleDay1), "3", "", kDashRowBold);
        row(v, 1, tr(Str::DashSampleDay2), "13", "", kDashRowBold);
        row(v, 2, tr(Str::DashSampleDay3), "20", "", kDashRowBold);
    } else if (is("upcoming") || is("empty")) {
        v.plan.right = DashRightMode::kUpcoming;
        SET(v.right_title, tr(Str::DashUpcoming));
        SET(v.right_sub, "");
        SET(v.right_page, "");
        v.row_count = 0;
        if (is("empty")) {
            SET(v.hint, tr(Str::DashEmptyHint));
        } else {
            row(v, 0, tr(Str::DashSampleUp1), "18:00", "", 0);
            row(v, 1, tr(Str::DashSampleUp2), "07:30", "", 0);
            row(v, 2, tr(Str::DashSampleUp3), "09:00", "", 0);
        }
    } else if (is("note")) {
        v.plan.takeover = true;
        v.plan.right = DashRightMode::kNote;
        v.plan.note_icon = true;
        SET(v.takeover_title, tr(Str::DashNote));
        SET(v.takeover_meta, tr(Str::DashSampleNoteMeta));
        SET(v.takeover_text, tr(Str::DashSampleNote));
    } else if (is("news")) {
        v.plan.takeover = true;
        v.plan.right = DashRightMode::kNews;
        SET(v.takeover_title, tr(Str::DashNews));
        SET(v.takeover_meta, tr(Str::DashSampleNewsMeta));
        SET(v.takeover_text, tr(Str::DashSampleNews));
        SET(v.takeover_sub, "据称这款耳夹式耳机内置摄像头，可以拍摄周围的环境并交给 AI 识别，预计明年上半年正式发布。");
    }
    if (is("world")) {
        v.plan.bottom_world = true;
        const char *names[] = {tr(Str::CityTokyo), tr(Str::CityLondon), tr(Str::CityNewYork)};
        const char *marks[] = {"", tr(Str::DashNight), tr(Str::DashYesterday)};
        const char *times[] = {"11:19", "02:19", "21:19"};
        for (int i = 0; i < 3; ++i) {
            SET(v.mid[i].label, names[i]);
            SET(v.mid[i].text, marks[i]);
            SET(v.mid[i].value, times[i]);
        }
    }
    v.pet_kind = is("panda") ? 1 : (is("rabbit") ? 2 : 0);
    if (is("hot")) {
        v.mood = PetMood::kHot;
    } else if (is("sleepy")) {
        v.mood = PetMood::kSleepy;
    } else if (is("thirsty")) {
        v.mood = PetMood::kThirsty;
    } else if (is("happy")) {
        v.mood = PetMood::kHappy;
    } else if (is("focus")) {
        v.mood = PetMood::kFocus;
    }
    dashboard_render(canvas, v);
}
