// 验证设备菜单里闹钟列表的行顺序、文字、分页和指示点。
#include "alarm_menu_policy.h"

#include "alarm_list_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace {
AlarmMenuModel make_model()
{
    AlarmMenuModel model = {};
    alarm_list_init(&model.alarms);
    countdown_list_init(&model.countdowns);
    return model;
}

void add_alarm(AlarmMenuModel *m, int h, int min, uint8_t mask, const char *label)
{
    const AlarmAddResult r = alarm_list_add(&m->alarms, h, min, mask, label, kAlarmStampNever);
    assert(r.status == AlarmAddStatus::kAdded);
}

std::string text_of(const AlarmMenuModel &m, int row, size_t cap = 56)
{
    char buffer[128] = {};
    alarm_menu_row_text(m, row, buffer, cap);
    assert(strlen(buffer) < cap);
    return buffer;
}
} // namespace

int main()
{
    AlarmMenuModel model = make_model();
    // 空列表：只有一行占位，不可操作、没有指示点。
    assert(alarm_menu_row_count(model) == 1);
    assert(alarm_menu_row(model, 0).kind == AlarmMenuRowKind::kEmpty);
    assert(!alarm_menu_row(model, 0).dot_visible);
    assert(text_of(model, 0) == "暂无闹钟 可语音设置");
    assert(alarm_menu_row(model, 1).kind == AlarmMenuRowKind::kNone);
    assert(alarm_menu_row(model, -1).kind == AlarmMenuRowKind::kNone);

    add_alarm(&model, 22, 5, kAlarmWeekdayOnce, "");
    add_alarm(&model, 7, 30, kAlarmWeekdayWorkdays, "吃药");
    uint32_t id = 0;
    (void)id;
    CountdownAddResult cd = countdown_list_add(&model.countdowns, 0, 600, "泡茶");
    assert(cd.status == CountdownAddStatus::kAdded);
    cd = countdown_list_add(&model.countdowns, 0, 90, "");
    assert(cd.status == CountdownAddStatus::kAdded);

    // 2 个闹钟（按时间排序）+ 2 个倒计时 + 清空全部。
    assert(alarm_menu_row_count(model) == 5);
    assert(text_of(model, 0) == "07:30 工作日 吃药");
    assert(text_of(model, 1) == "22:05 单次");
    assert(text_of(model, 2) == "倒计时 10分钟 泡茶");
    assert(text_of(model, 3) == "倒计时 1分30秒");
    assert(text_of(model, 4) == "清空全部");
    assert(alarm_menu_row(model, 0).kind == AlarmMenuRowKind::kAlarm);
    assert(alarm_menu_row(model, 0).dot_visible && alarm_menu_row(model, 0).dot_on);
    assert(alarm_menu_row(model, 2).kind == AlarmMenuRowKind::kCountdown);
    assert(alarm_menu_row(model, 2).dot_visible && alarm_menu_row(model, 2).dot_on);
    assert(alarm_menu_row(model, 4).kind == AlarmMenuRowKind::kClearAll);
    assert(!alarm_menu_row(model, 4).dot_visible);

    // 关闭一个闹钟：指示点熄灭，行号和 id 对应。
    const uint8_t second_id = alarm_menu_row(model, 1).id;
    assert(alarm_list_set_enabled(&model.alarms, second_id, false, kAlarmStampNever));
    assert(alarm_menu_row(model, 1).dot_visible && !alarm_menu_row(model, 1).dot_on);
    assert(alarm_menu_row(model, 1).id == second_id);

    // 倒计时行的 id 是倒计时自己的编号，不是闹钟的编号。
    assert(alarm_menu_row(model, 2).id == model.countdowns.entries[0].id);

    // 文字缓冲区很小时按整字截断，不出现半个汉字，并且始终以 NUL 结尾。
    for (size_t cap = 1; cap <= 24; ++cap) {
        char buffer[32];
        memset(buffer, 'x', sizeof(buffer));
        alarm_menu_row_text(model, 0, buffer, cap);
        assert(strlen(buffer) < cap);
        for (const unsigned char *p = reinterpret_cast<unsigned char *>(buffer); *p; ++p) {
            if ((*p & 0xC0U) == 0x80U) {
                assert(p != reinterpret_cast<unsigned char *>(buffer)); // 不以续字节开头
            }
        }
        // 截断结果必须是完整文本的前缀，且在字符边界处结束。
        const std::string full = text_of(model, 0, 128);
        assert(full.compare(0, strlen(buffer), buffer) == 0);
        const size_t n = strlen(buffer);
        assert(n == full.size() || (static_cast<unsigned char>(full[n]) & 0xC0U) != 0x80U);
    }
    alarm_menu_row_text(model, 0, nullptr, 8); // 空指针安全
    alarm_menu_row_text(model, 0, reinterpret_cast<char *>(&id), 0);

    // 长标签：按能放下的整字截断。
    AlarmMenuModel longer = make_model();
    add_alarm(&longer, 6, 0, kAlarmWeekdayAll,
              "一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十");
    const std::string text = text_of(longer, 0);
    assert(text.rfind("06:00 每天 ", 0) == 0 && text.size() <= 55);

    // 分页和选择限制。
    assert(alarm_menu_page_start(0) == 0 && alarm_menu_page_start(4) == 0);
    assert(alarm_menu_page_start(5) == 5 && alarm_menu_page_start(9) == 5);
    assert(alarm_menu_page_start(10) == 10 && alarm_menu_page_start(-3) == 0);
    assert(alarm_menu_clamp_selection(model, 4) == 4);
    assert(alarm_menu_clamp_selection(model, 5) == 0); // 列表缩短后回到第一行
    assert(alarm_menu_clamp_selection(model, -1) == 0);

    // 最大规模：16 个闹钟 + 4 个倒计时 + 清空 = 21 行，分 5 页。
    AlarmMenuModel full = make_model();
    for (int i = 0; i < 16; ++i) {
        add_alarm(&full, i, 0, kAlarmWeekdayAll, "");
    }
    for (int i = 0; i < 4; ++i) {
        assert(countdown_list_add(&full.countdowns, 0, 60 + i, "").status == CountdownAddStatus::kAdded);
    }
    assert(alarm_menu_row_count(full) == 21);
    assert(alarm_menu_row(full, 20).kind == AlarmMenuRowKind::kClearAll);
    assert(alarm_menu_page_start(20) == 20);
    puts("alarm_menu_policy_host_test: ok");
    return 0;
}
