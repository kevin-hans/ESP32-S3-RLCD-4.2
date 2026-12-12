// 校验日期工具、文本工具和待办清单的规则与编解码。
#include "dashboard_date.h"
#include "dashboard_text.h"
#include "dashboard_todo.h"

#include <assert.h>
#include <initializer_list>
#include <limits.h>
#include <string.h>

namespace {
constexpr uint32_t kToday = 20261212;

void test_date()
{
    assert(civil_days_from_date(1970, 1, 1) == 0);
    assert(civil_days_from_date(2026, 12, 12) == 20799);
    for (int32_t d = -10; d < 30000; d += 37) {
        const CivilDate c = civil_date_from_days(d);
        assert(civil_days_from_date(c.year, c.month, c.day) == d);
    }
    assert(civil_weekday(2026, 12, 12) == 6); // 周六
    assert(civil_weekday(1970, 1, 1) == 4);
    assert(civil_weekday(2024, 2, 29) == 4);
    assert(civil_date_valid(2024, 2, 29) && !civil_date_valid(2025, 2, 29) && !civil_date_valid(2026, 13, 1));
    assert(!civil_date_valid(1969, 1, 1) && !civil_date_valid(2026, 4, 31) && !civil_date_valid(2026, 0, 1));
    assert(civil_days_between(20261212, 20261225) == 13);
    assert(civil_days_between(20261231, 20270101) == 1);
    assert(civil_days_between(20261212, 20261201) == -11);
    assert(civil_days_between(0, 20261212) == INT32_MIN);
    CivilDate c;
    assert(civil_date_unpack(20260301, &c) && c.year == 2026 && c.month == 3 && c.day == 1);
    assert(!civil_date_unpack(20260230, &c));
}

void test_text()
{
    assert(dashboard_utf8_char_count("买牛奶") == 3);
    assert(dashboard_utf8_char_count("abc") == 3);
    assert(dashboard_utf8_char_count("\xff") == 0);
    assert(dashboard_utf8_char_count("\xe4\xb9") == 0); // 截断的序列
    char buf[32];
    dashboard_trim_copy(buf, sizeof(buf), "  买牛奶　 ");
    assert(strcmp(buf, "买牛奶") == 0);
    dashboard_trim_copy(buf, 5, "买牛奶");
    assert(strcmp(buf, "买") == 0); // 5 字节缓冲只能放 1 个汉字 + NUL，且不切半个字符
    dashboard_trim_copy(buf, sizeof(buf), nullptr);
    assert(buf[0] == '\0');
    assert(dashboard_has_control("a\nb") && !dashboard_has_control("买牛奶"));
    char t[] = "一二三四五";
    assert(dashboard_truncate_chars(t, 3) == 9 && strcmp(t, "一二三") == 0);
}

void test_add_validate()
{
    TodoList list;
    assert(todo_add(&list, "买牛奶", 0) == TodoAddStatus::kOk);
    assert(todo_add(&list, "   ", 0) == TodoAddStatus::kInvalidText);
    assert(todo_add(&list, "", 0) == TodoAddStatus::kInvalidText);
    assert(todo_add(&list, nullptr, 0) == TodoAddStatus::kInvalidText);
    assert(todo_add(&list, "一二三四五六七八九十一二三四五六", 0) == TodoAddStatus::kOk); // 16 个字
    assert(todo_add(&list, "一二三四五六七八九十一二三四五六七", 0) == TodoAddStatus::kInvalidText); // 17 个字
    assert(todo_add(&list, "a\nb", 0) == TodoAddStatus::kInvalidText);
    assert(todo_add(&list, "交电费", 20260230) == TodoAddStatus::kBadDue);
    assert(list.count == 2);
    for (int i = list.count; i < kTodoMaxItems; ++i) {
        assert(todo_add(&list, "x", 0) == TodoAddStatus::kOk);
    }
    assert(todo_add(&list, "满了", 0) == TodoAddStatus::kFull);
    assert(todo_find(list, "牛奶") == 0 && todo_find(list, "没有") == -1 && todo_find(list, "") == -1);
    assert(todo_remove(&list, 0) && list.count == kTodoMaxItems - 1 && todo_remove(&list, 99) == false);
}

void test_paging()
{
    TodoList list;
    for (const char *t : {"甲", "乙", "丙", "丁", "戊", "己"}) {
        assert(todo_add(&list, t, 0) == TodoAddStatus::kOk);
    }
    list.items[4].due = kToday;     // 戊 今天到期
    list.items[5].due = 20261201;   // 己 已逾期，同样置顶
    assert(todo_set_done(&list, 1, true, kToday));  // 乙 已完成
    assert(todo_undone_count(list) == 5 && todo_done_count(list) == 1);
    assert(todo_page_count(list) == 2);
    TodoRow rows[kTodoRowsPerPage];
    assert(todo_page_rows(list, kToday, 0, rows) == 4);
    assert(rows[0].index == 4 && rows[0].kind == TodoRowKind::kDueToday);
    assert(rows[1].index == 5 && rows[1].kind == TodoRowKind::kDueToday);
    assert(rows[2].index == 0 && rows[2].kind == TodoRowKind::kNormal);
    assert(rows[3].index == 2);
    // 最后一页：剩 1 个未完成 + 空位给已完成项。
    assert(todo_page_rows(list, kToday, 1, rows) == 2);
    assert(rows[0].index == 3 && rows[1].index == 1 && rows[1].kind == TodoRowKind::kDone);
    assert(todo_page_rows(list, kToday, 2, rows) == 0);
    // 未完成项恰好占满最后一页时，已完成项不显示。
    TodoList full;
    for (int i = 0; i < 4; ++i) {
        todo_add(&full, "x", 0);
    }
    todo_add(&full, "y", 0);
    todo_set_done(&full, 4, true, kToday);
    assert(todo_page_count(full) == 1 && todo_page_rows(full, kToday, 0, rows) == 4);
    for (int i = 0; i < 4; ++i) {
        assert(rows[i].kind != TodoRowKind::kDone);
    }
    // 全部完成：1 页，显示已完成项。
    TodoList alldone;
    todo_add(&alldone, "a", 0);
    todo_set_done(&alldone, 0, true, kToday);
    assert(todo_page_count(alldone) == 1 && todo_page_rows(alldone, kToday, 0, rows) == 1 &&
           rows[0].kind == TodoRowKind::kDone);
    TodoList empty;
    assert(todo_page_count(empty) == 1 && todo_page_rows(empty, kToday, 0, rows) == 0);
}

void test_clear_done()
{
    TodoList list;
    todo_add(&list, "a", 0);
    todo_add(&list, "b", 0);
    todo_add(&list, "c", 0);
    todo_set_done(&list, 0, true, 20261211);
    todo_set_done(&list, 1, true, kToday);
    assert(todo_clear_done_before(&list, kToday) == 1 && list.count == 2);
    assert(strcmp(list.items[0].text, "b") == 0 && list.items[0].done_date == kToday);
    assert(todo_clear_done_before(&list, 20261213) == 1 && list.count == 1);
    todo_set_done(&list, 0, true, kToday);
    todo_set_done(&list, 0, false, kToday);
    assert(list.items[0].done_date == 0);
}

void test_codec()
{
    TodoList list;
    todo_add(&list, "买牛奶", kToday);
    todo_add(&list, "一二三四五六七八九十一二三四五六", 0);
    todo_set_done(&list, 1, true, kToday);
    uint8_t buf[kTodoCodecMaxBytes];
    const size_t n = todo_encode(list, buf, sizeof(buf));
    assert(n > 0 && n <= kTodoCodecMaxBytes);
    TodoList back;
    assert(todo_decode(buf, n, &back) && back.count == 2);
    assert(strcmp(back.items[0].text, "买牛奶") == 0 && back.items[0].due == kToday);
    assert(back.items[1].done_date == kToday);
    // 满载 16 条 16 字也放得下，且不超过 1 KB。
    TodoList big;
    for (int i = 0; i < kTodoMaxItems; ++i) {
        assert(todo_add(&big, "一二三四五六七八九十一二三四五六", kToday) == TodoAddStatus::kOk);
    }
    const size_t big_n = todo_encode(big, buf, sizeof(buf));
    assert(big_n > 0 && big_n < 1024);
    // 异常输入保持 out 不变。
    TodoList keep = back;
    assert(!todo_decode(buf, 1, &keep) && keep.count == 2);
    uint8_t bad[] = {1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 'x'}; // 长度不匹配（缺 1 字节文本头）
    assert(!todo_decode(bad, sizeof(bad) - 1, &keep));
    uint8_t ver[] = {9, 0};
    assert(!todo_decode(ver, 2, &keep));
    uint8_t trailing[] = {1, 0, 0};
    assert(!todo_decode(trailing, 3, &keep));
    uint8_t zero_len[] = {1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    assert(!todo_decode(zero_len, sizeof(zero_len), &keep));
    uint8_t bad_date[] = {1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 'x'};
    assert(!todo_decode(bad_date, sizeof(bad_date), &keep));
    assert(todo_encode(list, buf, 3) == 0 && todo_encode(list, nullptr, 10) == 0);
}
} // namespace

int main()
{
    test_date();
    test_text();
    test_add_validate();
    test_paging();
    test_clear_done();
    test_codec();
    return 0;
}
