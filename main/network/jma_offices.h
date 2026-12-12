// 声明日本气象厅（JMA）预报区（office）与坐标匹配接口。
#pragma once

struct JmaOffice {
    const char *code;  // 预报/警报 JSON 的文件名，如 "130000"
    const char *name;  // 气象台所在地，仅用于日志
    double lat;
    double lon;
};

// 坐标离最近气象台超过该距离就认为不在日本（单位 km）。
inline constexpr double kJmaMaxOfficeDistanceKm = 150.0;

// 返回距离坐标最近的预报区；不在日本范围内返回 nullptr。dist_km 可为空。
const JmaOffice *jma_nearest_office(double lat, double lon, double *dist_km = nullptr);
// 大圆距离（km）。
double jma_distance_km(double lat1, double lon1, double lat2, double lon2);
int jma_office_count();
const JmaOffice *jma_office_at(int index);
