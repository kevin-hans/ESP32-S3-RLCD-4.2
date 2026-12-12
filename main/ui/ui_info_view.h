// 声明信息页的“视图数据”：渲染器只读这份纯数据，固件和模拟器共用。
#pragma once

#include <stdint.h>

inline constexpr int kInfoScreenCount = 4; // 0 待办/倒数日  1 行情  2 新闻  3 留言/提醒
inline constexpr int kInfoNotesPerPage = 2;
inline constexpr int kInfoMaxRows = 8;

enum InfoRowFlags : uint8_t {
    kInfoRowBold = 1 << 0,
    kInfoRowInverted = 1 << 1, // 黑底白字（今天到期）
    kInfoRowDone = 1 << 2,     // 已完成（框里画勾）
    kInfoRowCheckbox = 1 << 3, // 行首画复选框
    kInfoRowUp = 1 << 4,       // 行情上涨
    kInfoRowDown = 1 << 5,     // 行情下跌
};

struct InfoRow {
    char c0[72] = {};   // 主文本（待办 / 指数名 / 新闻标题 / 闹钟名）
    char c1[24] = {};   // 右侧文字（价格 / 剩余天数 / 时间）
    char c2[16] = {};   // 附加（涨跌幅）
    char sub[104] = {}; // 小字（新闻摘要）
    uint8_t flags = 0;
};

struct InfoColumn {
    char title[20] = {};
    char sub[24] = {};
    char page[8] = {}; // 列表多于一屏时的页码 "1/3"
    int row_count = 0;
    InfoRow rows[kInfoMaxRows];
    char hint[56] = {}; // 没有内容时的提示
    char hint2[56] = {}; // 提示的第二行（可为空）
    static constexpr int kTextSlots = 2;
    char texts[kTextSlots][124] = {}; // 整块文字（留言，每条最多 40 字）
    int text_count = 0;
};

struct InfoView {
    int screen = 0;
    int column_count = 1;
    char meta[24] = {}; // 标题栏右侧（更新时间等）
    InfoColumn col[2];
};
