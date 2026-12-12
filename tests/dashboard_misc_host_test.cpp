// 校验喝水、宠物、语音便签和新闻标题解析。
#include "dashboard_date.h"
#include "dashboard_note.h"
#include "dashboard_text.h"
#include "dashboard_pet.h"
#include "dashboard_water.h"
#include "news_parser.h"
#include "news_source.h"

#include <assert.h>
#include <string.h>

namespace {
constexpr uint32_t kToday = 20261212;
constexpr int64_t kT0 = 1'800'000'000;

void test_water()
{
    WaterState w;
    assert(water_roll_day(&w, kToday) && w.date == kToday && !water_roll_day(&w, kToday));
    assert(water_log_cup(&w, kToday, kT0) && w.cups == 1);
    // 10 秒内可撤销，之后不行。
    assert(water_undo(&w, kT0 + 10) && w.cups == 0 && !water_undo(&w, kT0 + 11));
    assert(water_log_cup(&w, kToday, kT0) && !water_undo(&w, kT0 + 11) && w.cups == 1);
    for (int i = 1; i < kWaterDailyCups; ++i) {
        assert(water_log_cup(&w, kToday, kT0 + 100 + i));
    }
    assert(w.cups == 8 && !water_log_cup(&w, kToday, kT0 + 200)); // 满 8 杯不再增加
    assert(!water_reminder_due(w, kT0 + 99999, 12, 0) && !water_is_thirsty(w, kT0 + 99999, 12));
    // 跨天清零，且新一天的第一杯会自动滚日。
    assert(water_log_cup(&w, 20261213, kT0 + 86400) && w.cups == 1 && w.date == 20261213);
}

void test_reminder()
{
    WaterState w;
    water_roll_day(&w, kToday);
    // 提醒时段外不提醒：08 点、21 点、深夜。
    assert(!water_reminder_due(w, kT0, 8, 59) && !water_reminder_due(w, kT0, 21, 0) && !water_reminder_due(w, kT0, 2, 0));
    assert(water_reminder_due(w, kT0, 9, 0) && water_reminder_due(w, kT0, 20, 59)); // 当天还没记录
    water_mark_reminded(&w, kT0);
    assert(!water_reminder_due(w, kT0 + 3599, 10, 0) && water_reminder_due(w, kT0 + 3600, 10, 0));
    // 喝了一杯后重新计时。
    water_log_cup(&w, kToday, kT0 + 3600);
    assert(!water_reminder_due(w, kT0 + 3600 + 3599, 11, 0) && water_reminder_due(w, kT0 + 7200, 11, 0));
    // 口渴：2 小时没喝，且在提醒时段内。
    assert(!water_is_thirsty(w, kT0 + 3600 + 7199, 12) && water_is_thirsty(w, kT0 + 3600 + 7200, 12));
    assert(!water_is_thirsty(w, kT0 + 3600 + 7200, 23)); // 夜里不渴
}

void test_water_pack()
{
    WaterState w;
    water_roll_day(&w, kToday);
    w.cups = 5;
    WaterState back;
    assert(water_unpack(water_pack(w), &back) && back.date == kToday && back.cups == 5);
    assert(!water_unpack(0, &back) && !water_unpack(kToday * 16u + 9, &back) && !water_unpack(20261340u * 16u, &back));
}

void test_pet()
{
    PetInput in;
    assert(pet_mood(in) == PetMood::kNormal);
    in.thirsty = true;
    assert(pet_mood(in) == PetMood::kThirsty);
    in.indoor_valid = true;
    in.indoor_temp_tenths = 305;
    assert(pet_mood(in) == PetMood::kHot); // 热 > 口渴
    in.indoor_temp_tenths = 299;
    assert(pet_mood(in) == PetMood::kThirsty);
    in.focusing = true;
    assert(pet_mood(in) == PetMood::kFocus);
    in.just_cared = true;
    assert(pet_mood(in) == PetMood::kHappy);
    PetInput night;
    night.local_hour = 23;
    assert(pet_mood(night) == PetMood::kSleepy);
    night.local_hour = 5;
    assert(pet_mood(night) == PetMood::kSleepy);
    night.local_hour = 6;
    assert(pet_mood(night) == PetMood::kNormal);
    night.local_hour = 3;
    night.time_valid = false;
    assert(pet_mood(night) == PetMood::kNormal); // 时间没校准不判困
    assert(pet_name_valid("团子") && pet_name_valid("小橘猫咪") && !pet_name_valid("五个字的名") && !pet_name_valid("") &&
           !pet_name_valid("  ") && !pet_name_valid("a\nb") && !pet_name_valid(nullptr));
}

void test_note()
{
    NoteState n;
    assert(!note_visible(n, kT0) && !note_unread(n, kT0));
    assert(note_set(&n, "  记得带伞  ", kT0) && strcmp(n.text, "记得带伞") == 0);
    assert(!note_set(&n, "", kT0) && !note_set(&n, "x", 0) && strcmp(n.text, "记得带伞") == 0); // 失败不破坏旧值
    assert(!note_set(&n, "一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十一", kT0));
    assert(note_set(&n, "一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十", kT0)); // 40 字
    assert(note_pinned(n, kT0) && note_pinned(n, kT0 + 29) && !note_pinned(n, kT0 + 30));
    assert(note_unread(n, kT0 + 3600));
    note_mark_read(&n);
    assert(!note_unread(n, kT0 + 3600) && !note_pinned(n, kT0 + 1) && note_visible(n, kT0 + 3600));
    assert(note_visible(n, kT0 + kNoteExpireSec - 1) && !note_visible(n, kT0 + kNoteExpireSec));
    assert(!note_visible(n, kT0 - 1)); // 时钟倒退
    uint8_t buf[kNoteCodecMaxBytes];
    const size_t len = note_encode(n, buf, sizeof(buf));
    NoteState back;
    assert(len > 0 && note_decode(buf, len, &back) && back.read && back.created_epoch == kT0 &&
           strcmp(back.text, n.text) == 0);
    NoteState keep = back;
    assert(!note_decode(buf, len - 1, &keep) && !note_decode(buf, 5, &keep));
    buf[0] = 7;
    assert(!note_decode(buf, len, &keep));
    note_clear(&n);
    assert(!note_exists(n));

    // 多条留言：新的在前，满了挤掉最旧的，过期的被清掉并靠前排好。
    NoteState list[kNoteMaxCount];
    assert(note_list_add(list, kNoteMaxCount, "一", kT0) && note_list_add(list, kNoteMaxCount, "二", kT0 + 10));
    assert(strcmp(list[0].text, "二") == 0 && strcmp(list[1].text, "一") == 0);
    assert(note_list_visible_count(list, kNoteMaxCount, kT0 + 20) == 2);
    assert(!note_list_add(list, kNoteMaxCount, "", kT0 + 20) && strcmp(list[0].text, "二") == 0);
    assert(note_list_add(list, kNoteMaxCount, "三", kT0 + 20) && note_list_add(list, kNoteMaxCount, "四", kT0 + 30));
    assert(note_list_add(list, kNoteMaxCount, "五", kT0 + 40));
    assert(strcmp(list[0].text, "五") == 0 && strcmp(list[3].text, "二") == 0); // “一”被挤掉
    assert(note_list_any_unread(list, kNoteMaxCount, kT0 + 50));
    for (NoteState &x : list) {
        note_mark_read(&x);
    }
    assert(!note_list_any_unread(list, kNoteMaxCount, kT0 + 50));
    // 最旧的两条（“二”“三”）过期：保留较新的两条并靠前。
    assert(note_list_purge(list, kNoteMaxCount, kT0 + 20 + kNoteExpireSec) == 2);
    assert(strcmp(list[0].text, "五") == 0 && strcmp(list[1].text, "四") == 0 && !note_exists(list[2]));
}

void test_news_ja()
{
    // 日语源：全角空格换成普通空格，字库里没有的符号换成近似符号，没有摘要也正常。
    const char xml[] =
        "<rss><channel><title>ITmedia NEWS</title>"
        "<item><title>OpenAI\xE3\x80\x80\xE2\x80\x9C\xCE\xB2\xE2\x80\x9D\xE2\x86\x92\xE7\x99\xBA\xE8\xA1\xA8</title>"
        "<description>OpenAIは、新モデルを発表した。</description></item>"
        "<item><title>小型機墜落 海保が海底で機体発見</title></item></channel></rss>";
    NewsHeadlines h;
    assert(news_parse_rss(xml, sizeof(xml) - 1, &h, kNewsMaxHeadlines) == 2);
    assert(strcmp(h.items[0], "OpenAI \"B\">発表") == 0);
    assert(strcmp(h.summaries[0], "OpenAIは、新モデルを発表した。") == 0);
    assert(strcmp(h.items[1], "小型機墜落 海保が海底で機体発見") == 0 && h.summaries[1][0] == '\0');
    assert(news_source_select(false, true) == NewsSource::kIthome && news_source_select(true, false) == NewsSource::kItmedia &&
           news_source_select(true, true) == NewsSource::kYahooJp && !news_source_has_alternative(false));
    assert(strncmp(news_source_url(NewsSource::kYahooJp), "https://", 8) == 0);
}

void test_news()
{
    const char xml[] =
        "<?xml version=\"1.0\"?><rss><channel><title>频道名</title>"
        "<item><title><![CDATA[苹果发布 <b>新品</b> &amp; 更新]]></title><link>x</link></item>"
        "<item><title>  第二条\n 标题 &lt;测试&gt;  </title></item>"
        "<item><title>一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十ABCDEFG</title></item>"
        "<item><title>第四条不应出现</title></item></channel></rss>";
    NewsHeadlines h;
    assert(news_parse_rss(xml, sizeof(xml) - 1, &h, 3) == 3);
    assert(strcmp(h.items[0], "苹果发布 新品 & 更新") == 0);
    assert(strcmp(h.items[1], "第二条 标题 <测试>") == 0);
    assert(dashboard_utf8_char_count(h.items[2]) == 40); // 超长按字符截断到 40 个字
    assert(news_parse_rss(xml, sizeof(xml) - 1, &h, 1) == 1 && strcmp(h.items[0], "苹果发布 新品 & 更新") == 0);
    // Atom
    const char atom[] = "<feed><title>站点</title><entry><title type=\"html\">条目一</title></entry></feed>";
    assert(news_parse_rss(atom, sizeof(atom) - 1, &h, 3) == 1 && strcmp(h.items[0], "条目一") == 0);
    // 被 Range 截断：最后一条标题没有结束标签，只返回完整的。
    const char cut[] = "<rss><channel><item><title>完整</title></item><item><title>被截断的标";
    assert(news_parse_rss(cut, sizeof(cut) - 1, &h, 3) == 1 && strcmp(h.items[0], "完整") == 0);
    const char cut2[] = "<rss><channel><item><titl";
    assert(news_parse_rss(cut2, sizeof(cut2) - 1, &h, 3) == 0);
    assert(news_parse_rss("", 0, &h, 3) == 0 && news_parse_rss(nullptr, 5, &h, 3) == 0 && news_parse_rss("x", 1, nullptr, 3) == 0);
    const char none[] = "<html>不是 RSS</html>";
    assert(news_parse_rss(none, sizeof(none) - 1, &h, 3) == 0);
    // 摘要：转义的 HTML 去掉标签，去掉“IT之家 X 月 X 日消息，”前缀。
    const char desc[] =
        "<item><title>标题甲</title><description>&lt;p data-vmark=\"ba9d\"&gt;IT之家 12 月 12 日消息，马斯克发文称，"
        "未来智能体消耗量将大增。&lt;/p&gt;&lt;p&gt;第二段&lt;/p&gt;</description></item>"
        "<item><title>标题乙</title></item>";
    assert(news_parse_rss(desc, sizeof(desc) - 1, &h, 8) == 2);
    assert(strcmp(h.summaries[0], "马斯克发文称，未来智能体消耗量将大增。第二段") == 0);
    assert(h.summaries[1][0] == '\0');
    const char empty_title[] = "<item><title></title></item><item><title>有内容</title></item>";
    assert(news_parse_rss(empty_title, sizeof(empty_title) - 1, &h, 3) == 1 && strcmp(h.items[0], "有内容") == 0);
}
} // namespace

int main()
{
    test_water();
    test_reminder();
    test_water_pack();
    test_pet();
    test_note();
    test_news();
    test_news_ja();
    return 0;
}
