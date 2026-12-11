// 验证闹钟列表编解码的往返一致性，以及对损坏、越界和重复数据的拒绝。
#include "alarm_codec.h"
#include "alarm_list_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace {

AlarmList sample_list()
{
    AlarmList list;
    alarm_list_init(&list);
    alarm_list_add(&list, 7, 0, kAlarmWeekdayWorkdays, "上班", 123);
    alarm_list_add(&list, 22, 30, kAlarmWeekdayOnce, "", 456);
    alarm_list_add(&list, 12, 15, (1U << 2) | (1U << 4), "午休 Nap", 789);
    list.entries[1].enabled = false;
    return list;
}

std::vector<uint8_t> encode(const AlarmList &list)
{
    std::vector<uint8_t> bytes(kAlarmCodecMaxBytes);
    const size_t length = alarm_codec_encode(list, bytes.data(), bytes.size());
    assert(length > 0);
    bytes.resize(length);
    return bytes;
}

void test_round_trip()
{
    const AlarmList original = sample_list();
    const std::vector<uint8_t> bytes = encode(original);
    assert(bytes.size() == kAlarmCodecHeaderSize + 3 * kAlarmCodecRecordSize);

    AlarmList decoded;
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &decoded) == AlarmDecodeStatus::kOk);
    assert(decoded.count == original.count && decoded.next_id == original.next_id);
    for (int i = 0; i < original.count; ++i) {
        const AlarmEntry &a = original.entries[i];
        const AlarmEntry &b = decoded.entries[i];
        assert(a.id == b.id && a.enabled == b.enabled && a.hour == b.hour && a.minute == b.minute);
        assert(a.weekday_mask == b.weekday_mask && strcmp(a.label, b.label) == 0);
        // 运行时字段不持久化：解码后必须回到“未上膛”。
        assert(b.fired_stamp == kAlarmStampNever);
    }

    // 相同内容必然得到相同字节，免写判断才可靠（label NUL 之后的残留字节不能泄漏进去）。
    AlarmList dirty = original;
    memset(dirty.entries[0].label + strlen(dirty.entries[0].label) + 1, 0x5A,
           kAlarmLabelLen - strlen(dirty.entries[0].label) - 1);
    assert(encode(dirty) == bytes);
}

void test_empty_and_full()
{
    AlarmList empty;
    alarm_list_init(&empty);
    empty.next_id = 9;
    const std::vector<uint8_t> bytes = encode(empty);
    assert(bytes.size() == kAlarmCodecHeaderSize);
    AlarmList decoded;
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &decoded) == AlarmDecodeStatus::kOk);
    assert(decoded.count == 0 && decoded.next_id == 9);

    AlarmList full;
    alarm_list_init(&full);
    for (int i = 0; i < kAlarmMaxCount; ++i) {
        assert(alarm_list_add(&full, i, i, kAlarmWeekdayAll, "满", 0).status == AlarmAddStatus::kAdded);
    }
    const std::vector<uint8_t> full_bytes = encode(full);
    assert(full_bytes.size() == kAlarmCodecMaxBytes);
    assert(alarm_codec_decode(full_bytes.data(), full_bytes.size(), &decoded) == AlarmDecodeStatus::kOk);
    assert(decoded.count == kAlarmMaxCount);
}

void test_encode_rejects_bad_input()
{
    AlarmList list = sample_list();
    uint8_t small[8];
    assert(alarm_codec_encode(list, small, sizeof(small)) == 0);
    assert(alarm_codec_encode(list, nullptr, 100) == 0);

    AlarmList bad_time = list;
    bad_time.entries[0].hour = 24;
    std::vector<uint8_t> buffer(kAlarmCodecMaxBytes);
    assert(alarm_codec_encode(bad_time, buffer.data(), buffer.size()) == 0);
    AlarmList bad_mask = list;
    bad_mask.entries[0].weekday_mask = 0x80;
    assert(alarm_codec_encode(bad_mask, buffer.data(), buffer.size()) == 0);
    AlarmList zero_id = list;
    zero_id.entries[0].id = 0;
    assert(alarm_codec_encode(zero_id, buffer.data(), buffer.size()) == 0);
    AlarmList duplicate = list;
    duplicate.entries[1].id = duplicate.entries[0].id;
    assert(alarm_codec_encode(duplicate, buffer.data(), buffer.size()) == 0);
    AlarmList too_many = list;
    too_many.count = kAlarmMaxCount + 1;
    assert(alarm_codec_encode(too_many, buffer.data(), buffer.size()) == 0);
}

void test_decode_rejects_corruption()
{
    const std::vector<uint8_t> good = encode(sample_list());
    AlarmList out;
    alarm_list_init(&out);
    out.next_id = 77;

    assert(alarm_codec_decode(nullptr, 0, &out) == AlarmDecodeStatus::kEmpty);
    assert(alarm_codec_decode(good.data(), 0, &out) == AlarmDecodeStatus::kEmpty);
    assert(alarm_codec_decode(good.data(), 2, &out) == AlarmDecodeStatus::kBadLength);
    assert(alarm_codec_decode(good.data(), good.size(), nullptr) == AlarmDecodeStatus::kBadLength);

    std::vector<uint8_t> bytes = good;
    bytes[0] = 99;
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadVersion);

    // 截断、多余字节、count 与长度不符。
    assert(alarm_codec_decode(good.data(), good.size() - 1, &out) == AlarmDecodeStatus::kBadLength);
    bytes = good;
    bytes.push_back(0);
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadLength);
    bytes = good;
    bytes[1] = kAlarmMaxCount + 1;
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadLength);

    const size_t first = kAlarmCodecHeaderSize;
    bytes = good;
    bytes[first] = 0; // id = 0
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadEntry);
    bytes = good;
    bytes[first + 1] = 2; // enabled 只能是 0/1
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadEntry);
    bytes = good;
    bytes[first + 2] = 24; // hour
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadEntry);
    bytes = good;
    bytes[first + 3] = 60; // minute
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadEntry);
    bytes = good;
    bytes[first + 4] = 0x80; // weekday mask
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadEntry);
    bytes = good;
    bytes[first + kAlarmCodecRecordSize] = bytes[first]; // 重复 id
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &out) == AlarmDecodeStatus::kBadEntry);

    // 任何失败都不能改动 out。
    assert(out.next_id == 77 && out.count == 0);

    // label 没有结尾 NUL 时被强制截断，仍可当作 C 字符串使用。
    bytes = good;
    memset(&bytes[first + 5], 'x', kAlarmLabelLen);
    AlarmList decoded;
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &decoded) == AlarmDecodeStatus::kOk);
    assert(strlen(decoded.entries[0].label) == kAlarmLabelLen - 1);

    // next_id 为 0 的旧/损坏数据被规整为 1。
    bytes = good;
    bytes[2] = 0;
    assert(alarm_codec_decode(bytes.data(), bytes.size(), &decoded) == AlarmDecodeStatus::kOk);
    assert(decoded.next_id == 1);
}

} // namespace

int main()
{
    test_round_trip();
    test_empty_and_full();
    test_encode_rejects_bad_input();
    test_decode_rejects_corruption();
    puts("alarm_codec_host_test: ok");
    return 0;
}
