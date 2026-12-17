// 声明信息看板的“视图数据”：渲染器只读这份纯数据，不依赖任何业务模块，便于模拟器和固件共用。
#pragma once

#include "dashboard_model.h"
#include "dashboard_pet.h"

#include <stdint.h>

inline constexpr int kDashViewRows = 4;
inline constexpr int kDashViewTextLen = 48;

enum DashRowFlags : uint8_t {
    kDashRowBold = 1 << 0,
    kDashRowInverted = 1 << 1, // 黑底白字（紧急项）
    kDashRowDone = 1 << 2,     // 已完成（框里画勾）
    kDashRowCheckbox = 1 << 3, // 行首画复选框
    kDashRowUp = 1 << 4,       // 行情上涨三角
    kDashRowDown = 1 << 5,     // 行情下跌三角
};

struct DashViewRow {
    char c0[kDashViewTextLen] = {}; // 主文本（待办内容 / 指数名 / 日期名）
    char c1[24] = {};               // 右对齐数值（价格 / 剩余天数 / 时间）
    char c2[16] = {};               // 附加（涨跌幅）
    uint8_t flags = 0;
    uint8_t session = 0; // 行情交易时段：0 未知 1 盘前 2 盘中 3 午休 4 盘后 5 休市（与 MarketSession 同序）
};

struct DashViewForecast {
    char label[12] = {}; // 今天/明天/后天，或城市名
    char text[16] = {};  // 天气文字，或世界时钟的“昨天/夜”标注
    char value[16] = {}; // 22/29 或 11:19
};

struct DashView {
    DashPlan plan;
    // 页眉（状态图标仍由原有对象绘制）
    bool time_valid = true;
    char time[8] = {};     // "11:18"
    char date[16] = {};    // "2026-12-12"
    char weekday[16] = {}; // "星期六"
    // 左侧
    char left_caption[kDashViewTextLen] = {};
    char left_big[12] = {};    // "23:00" / "0:48"
    char left_big_unit[16] = {}; // 大数字右侧的单位（待办“项待办”、倒数日“天”）
    char left_line1[kDashViewTextLen] = {};
    char left_line2[kDashViewTextLen] = {};
    int chip_count = 0;
    char chips[2][24] = {};
    char alert_title[2][kDashViewTextLen] = {}; // 橙/红预警标题（最多 2 行）
    char alert_foot[kDashViewTextLen] = {};
    char strip_text[kDashViewTextLen] = {};     // 蓝/黄预警顶部条
    // 右侧
    char right_title[16] = {};
    char right_sub[24] = {};
    char right_page[8] = {};
    DashViewRow rows[kDashViewRows];
    int row_count = 0;
    char hint[kDashViewTextLen] = {};           // 右侧列表为空时的提示
    char takeover_title[24] = {};
    char takeover_meta[24] = {};
    char takeover_text[160] = {};
    char takeover_sub[224] = {}; // 新闻摘要（可为空）
    // 底部左：天气
    bool weather_valid = false;
    char city[20] = {};
    char wtext[16] = {};
    char wicon[8] = {}; // 图标字体的 UTF-8 字符
    char temp[8] = {};
    char humidity[8] = {};
    bool indoor_valid = false;
    char indoor_label[12] = {};
    char indoor_temp[10] = {};
    char indoor_humidity[10] = {};
    int8_t indoor_trend = 0; // -1 下降 / 0 持平 / +1 上升
    // 底部中：三日预报或世界时钟
    DashViewForecast mid[3];
    int mid_count = 0;
    // 底部右：宠物 + 喝水
    PetMood mood = PetMood::kNormal;
    uint8_t pet_kind = 0;   // 0 小朋友 / 1 熊猫 / 2 兔子
    uint8_t pet_frame = 0;  // 0/1：每分钟换一帧，团子的动作（挥手、扇风）据此摆动
    char pet_name[16] = {};
    int cups = 0;
    int cups_total = 8;
    bool show_cat = true;   // false 表示用户上传了自定义 GIF 占位，不画猫
    // 全局状态提示（断网/未校时等）
    char status_note[kDashViewTextLen] = {};
};
