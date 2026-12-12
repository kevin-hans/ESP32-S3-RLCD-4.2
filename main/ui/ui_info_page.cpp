// 构建和刷新“信息页”：待办/倒数日、行情、新闻、留言/提醒 4 屏共用一个页面位，BOOT 依次翻屏。
#include "ui_work_pages.h"

#include "i18n.h"

#include "app_constexpr.h"
#include "app_metadata.h"
#include "battery_runtime_state.h"
#include "ui_battery.h"
#include "ui_canvas_primitives.h"
#include "ui_dashboard.h"
#include "ui_dashboard_render.h"
#include "ui_info_view.h"
#include "ui_page_state.h"
#include "ui_progress.h"
#include "ui_widgets.h"
#include "ui_work_status.h"
#include "work_page_ids.h"

#include <esp_attr.h>
#include <esp_log.h>

#include <atomic>
#include <string.h>

namespace {
constexpr int kInfoCanvasX = 18;
constexpr int kInfoCanvasY = 63;
constexpr int kInfoTopLineX = 18;
constexpr int kInfoTopLineY = 54;
constexpr int kInfoTopLineW = 364;
constexpr int kInfoTopLineH = 4;

lv_obj_t *s_canvas = nullptr;
lv_color_t *s_buffer = nullptr;
EXT_RAM_BSS_ATTR InfoView s_view;
EXT_RAM_BSS_ATTR InfoView s_last_view;
bool s_has_last = false;
std::atomic<int> s_screen{0};
} // namespace

int info_page_screen()
{
    return s_screen.load(std::memory_order_acquire);
}

void info_page_reset_screen()
{
    s_screen.store(0, std::memory_order_release);
}

bool info_page_advance_screen()
{
    const int screen = s_screen.load(std::memory_order_acquire);
    if (screen + 1 >= kInfoScreenCount) {
        s_screen.store(0, std::memory_order_release);
        return false; // 已经是最后一屏：调用方应切到下一个页面
    }
    s_screen.store(screen + 1, std::memory_order_release);
    return true;
}

bool update_info_page(const struct tm &local)
{
    build_info_page();
    if (!s_canvas) {
        return false;
    }
    bool changed = false;
    dashboard_info_fill(info_page_screen(), local, &s_view);
    if (!s_has_last || memcmp(&s_view, &s_last_view, sizeof(s_view)) != 0) {
        info_render(s_canvas, s_view);
        memcpy(&s_last_view, &s_view, sizeof(s_view));
        s_has_last = true;
        changed = true;
    }
    changed |= update_work_page_status_time(kWorkPageInfo, local);
    return changed;
}

void invalidate_info_page()
{
    s_has_last = false;
}

void build_info_page()
{
    if (work_page_root(kWorkPageInfo)) {
        return;
    }
    lv_obj_t *screen = create_page_root();
    if (!screen) {
        return;
    }
    set_work_page_root(kWorkPageInfo, screen);

    build_work_page_battery_icon(screen, kWorkPageInfo);
    build_work_page_status_bar(screen, kWorkPageInfo, true, true);

    lv_obj_t *top_line = make_bar(screen, kInfoTopLineX, kInfoTopLineY, kInfoTopLineW, kInfoTopLineH);
    set_obj_black(top_line, true);
    build_work_page_day_progress(screen, kWorkPageInfo);

    if (!s_buffer) {
        s_buffer = alloc_canvas_buffer(kInfoCanvasWidth, kInfoCanvasHeight);
    }
    if (!s_buffer) {
        lv_obj_add_flag(screen, LV_OBJ_FLAG_HIDDEN);
        update_work_page_battery_icon(kWorkPageInfo, battery_percent_load());
        return;
    }
    s_canvas = lv_canvas_create(screen);
    if (s_canvas) {
        configure_canvas_base(s_canvas, s_buffer, kInfoCanvasX, kInfoCanvasY, kInfoCanvasWidth, kInfoCanvasHeight);
        lv_canvas_fill_bg(s_canvas, lv_color_white(), LV_OPA_COVER);
    } else {
        ESP_LOGW(TAG, "info canvas create failed");
    }
    s_has_last = false;
    lv_obj_add_flag(screen, LV_OBJ_FLAG_HIDDEN);
    update_work_page_battery_icon(kWorkPageInfo, battery_percent_load());
}

void clear_info_page_object_refs()
{
    s_canvas = nullptr;
    s_has_last = false;
}
