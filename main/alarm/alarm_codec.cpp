// 实现多闹钟列表的字节级编码和带校验的解码。
#include "alarm_codec.h"

#include "alarm_list_policy.h"

#include <string.h>

namespace {
bool entry_fields_valid(const AlarmEntry &entry)
{
    return entry.id != 0 && alarm_time_fields_valid(entry.hour, entry.minute) &&
           alarm_weekday_mask_valid(entry.weekday_mask);
}

bool ids_unique(const AlarmList &list)
{
    for (int i = 0; i < list.count; ++i) {
        for (int j = i + 1; j < list.count; ++j) {
            if (list.entries[i].id == list.entries[j].id) {
                return false;
            }
        }
    }
    return true;
}
} // namespace

size_t alarm_codec_encode(const AlarmList &list, uint8_t *out, size_t capacity)
{
    if (!out || list.count > kAlarmMaxCount) {
        return 0;
    }
    const size_t needed = kAlarmCodecHeaderSize + list.count * kAlarmCodecRecordSize;
    if (capacity < needed) {
        return 0;
    }
    for (int i = 0; i < list.count; ++i) {
        if (!entry_fields_valid(list.entries[i])) {
            return 0;
        }
    }
    if (!ids_unique(list)) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = kAlarmCodecVersion;
    out[pos++] = list.count;
    out[pos++] = list.next_id;
    for (int i = 0; i < list.count; ++i) {
        const AlarmEntry &entry = list.entries[i];
        out[pos++] = entry.id;
        out[pos++] = entry.enabled ? 1 : 0;
        out[pos++] = entry.hour;
        out[pos++] = entry.minute;
        out[pos++] = entry.weekday_mask;
        // label 总是以 NUL 结尾；NUL 之后补零，让相同内容得到相同字节（便于免写判断）。
        char label[kAlarmLabelLen] = {};
        strncpy(label, entry.label, kAlarmLabelLen - 1);
        memcpy(out + pos, label, kAlarmLabelLen);
        pos += kAlarmLabelLen;
    }
    return pos;
}

AlarmDecodeStatus alarm_codec_decode(const uint8_t *data, size_t length, AlarmList *out)
{
    if (!out) {
        return AlarmDecodeStatus::kBadLength;
    }
    if (!data || length == 0) {
        return AlarmDecodeStatus::kEmpty;
    }
    if (length < kAlarmCodecHeaderSize) {
        return AlarmDecodeStatus::kBadLength;
    }
    if (data[0] != kAlarmCodecVersion) {
        return AlarmDecodeStatus::kBadVersion;
    }
    const size_t count = data[1];
    if (count > static_cast<size_t>(kAlarmMaxCount) ||
        length != kAlarmCodecHeaderSize + count * kAlarmCodecRecordSize) {
        return AlarmDecodeStatus::kBadLength;
    }
    AlarmList decoded;
    alarm_list_init(&decoded);
    decoded.count = static_cast<uint8_t>(count);
    decoded.next_id = data[2] == 0 ? 1 : data[2];
    size_t pos = kAlarmCodecHeaderSize;
    for (size_t i = 0; i < count; ++i) {
        AlarmEntry &entry = decoded.entries[i];
        entry.id = data[pos++];
        const uint8_t enabled = data[pos++];
        entry.hour = data[pos++];
        entry.minute = data[pos++];
        entry.weekday_mask = data[pos++];
        if (enabled > 1 || !entry_fields_valid(entry)) {
            return AlarmDecodeStatus::kBadEntry;
        }
        entry.enabled = enabled != 0;
        memcpy(entry.label, data + pos, kAlarmLabelLen);
        entry.label[kAlarmLabelLen - 1] = '\0'; // 即使存储被破坏也保证可当作 C 字符串
        pos += kAlarmLabelLen;
        entry.fired_stamp = kAlarmStampNever;
    }
    if (!ids_unique(decoded)) {
        return AlarmDecodeStatus::kBadEntry;
    }
    *out = decoded;
    return AlarmDecodeStatus::kOk;
}
