// 实现闹钟/倒计时响铃弹层：画在 lv_layer_top 上，不受当前显示页面影响。
#include "ui_alarm_overlay.h"

#include "alarm_services.h"
#include "ui_fonts.h"
#include "ui_widgets.h"

#include <string.h>

namespace {
constexpr int kBoxX = 36;
constexpr int kBoxY = 56;
constexpr int kBoxW = 328;
constexpr int kBoxH = 188;
constexpr int kBorder = 3;
constexpr int kInnerX = 12;
constexpr const char *kHintText = "按任意键停止";

struct OverlayObjects {
    lv_obj_t *box = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *big = nullptr;
    lv_obj_t *detail = nullptr;
    lv_obj_t *label = nullptr;
    lv_obj_t *hint = nullptr;
};

OverlayObjects s_overlay;
bool s_visible = false;
bool s_shown_valid = false;
AlarmRingInfo s_shown = {};

bool ring_info_equal(const AlarmRingInfo &a, const AlarmRingInfo &b)
{
    return a.countdown == b.countdown && a.hour == b.hour && a.minute == b.minute &&
           a.countdown_total_seconds == b.countdown_total_seconds &&
           strncmp(a.label, b.label, sizeof(a.label)) == 0;
}

bool ensure_objects()
{
    if (s_overlay.box) {
        return true;
    }
    lv_obj_t *layer = lv_layer_top();
    if (!layer) {
        return false;
    }
    OverlayObjects created;
    created.box = make_bar(layer, kBoxX, kBoxY, kBoxW, kBoxH);
    if (!created.box) {
        return false;
    }
    lv_obj_set_style_border_color(created.box, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_border_width(created.box, kBorder, LV_PART_MAIN);
    lv_obj_set_style_radius(created.box, 0, LV_PART_MAIN);
    lv_obj_clear_flag(created.box, LV_OBJ_FLAG_CLICKABLE);

    const int inner_w = kBoxW - 2 * kBorder - 2 * kInnerX;
    created.title = make_label_with_font(created.box, kInnerX, 8, inner_w, 22, "", &zh_font_16);
    created.big = make_label_with_font(created.box, kInnerX, 30, inner_w, 56, "",
                                       &lv_font_montserrat_48);
    created.detail = make_label_with_font(created.box, kInnerX, 86, inner_w, 20, "", &zh_font_16);
    created.label = make_label_with_font(created.box, kInnerX, 108, inner_w, 40, "", &zh_font_16);
    created.hint = make_label_with_font(created.box, kInnerX, 154, inner_w, 20, kHintText,
                                        &zh_font_16);
    if (!created.title || !created.big || !created.detail || !created.label || !created.hint) {
        lv_obj_del(created.box); // 子对象随父对象一起删除
        return false;
    }
    lv_obj_t *centered[] = {created.title, created.big, created.detail, created.label, created.hint};
    for (lv_obj_t *obj : centered) {
        lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    // 提示文字最长约 31 个汉字，允许换成两行而不是被裁掉。
    lv_label_set_long_mode(created.label, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(created.box, LV_OBJ_FLAG_HIDDEN);
    s_overlay = created;
    return true;
}
} // namespace

bool ui_alarm_overlay_update()
{
    AlarmRingInfo info = {};
    const bool ringing = alarm_get_ring_info(&info) && info.ringing;
    if (!ringing && !s_visible) {
        return false;
    }
    if (!ringing) {
        if (s_overlay.box) {
            lv_obj_add_flag(s_overlay.box, LV_OBJ_FLAG_HIDDEN);
        }
        s_visible = false;
        s_shown_valid = false;
        lv_refr_now(nullptr);
        return true;
    }
    if (!ensure_objects()) {
        return false;
    }
    if (s_visible && s_shown_valid && ring_info_equal(info, s_shown)) {
        return false;
    }
    AlarmOverlayText text;
    alarm_overlay_format(info, &text);
    set_label_text_if_changed(s_overlay.title, text.title);
    set_label_text_if_changed(s_overlay.big, text.big);
    set_label_text_if_changed(s_overlay.detail, text.detail);
    set_label_text_if_changed(s_overlay.label, info.label);
    // 没有 label / 说明文字时把对应行收起，避免留下空白的一行。
    if (text.detail[0] == '\0') {
        lv_obj_add_flag(s_overlay.detail, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s_overlay.detail, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_clear_flag(s_overlay.box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_overlay.box);
    s_visible = true;
    s_shown = info;
    s_shown_valid = true;
    lv_refr_now(nullptr);
    return true;
}
