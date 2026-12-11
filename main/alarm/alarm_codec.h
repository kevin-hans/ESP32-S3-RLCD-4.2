// 声明多闹钟列表与 NVS blob 之间的纯编解码，解码时逐项校验，拒绝损坏数据。
#pragma once

#include "alarm_model.h"

#include <stddef.h>
#include <stdint.h>

inline constexpr uint8_t kAlarmCodecVersion = 1;
inline constexpr size_t kAlarmCodecHeaderSize = 3; // version, count, next_id
inline constexpr size_t kAlarmCodecRecordSize = 5 + kAlarmLabelLen;
inline constexpr size_t kAlarmCodecMaxBytes =
    kAlarmCodecHeaderSize + kAlarmMaxCount * kAlarmCodecRecordSize;

enum class AlarmDecodeStatus {
    kOk,
    kEmpty,       // 零字节
    kBadVersion,
    kBadLength,   // 长度与 count 不符，或超过上限
    kBadEntry,    // 字段越界、id 为 0 或重复
};

// 返回写入的字节数；缓冲不足或列表本身非法时返回 0。
size_t alarm_codec_encode(const AlarmList &list, uint8_t *out, size_t capacity);
// 成功时 out 被完整替换（fired_stamp 一律置为“未上膛”）；失败时 out 不变。
AlarmDecodeStatus alarm_codec_decode(const uint8_t *data, size_t length, AlarmList *out);
