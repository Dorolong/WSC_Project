#include "io.h"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <set>

namespace {

// 헤더 한 줄을 컬럼명 -> 인덱스 맵으로 변환. UTF-8 BOM(맨 앞 3바이트)이 있으면 제거.
std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : line) {
        if (c == ',') {
            out.push_back(cur);
            cur.clear();
        } else if (c != '\r') {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

std::string stripBom(std::string s) {
    if (s.size() >= 3 &&
        (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) {
        return s.substr(3);
    }
    return s;
}

std::unordered_map<std::string, int> headerIndex(const std::string& headerLine) {
    auto cols = splitCsvLine(stripBom(headerLine));
    std::unordered_map<std::string, int> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = (int)i;
    return idx;
}

double toD(const std::string& s, double fallback = 0.0) {
    if (s.empty()) return fallback;
    try {
        return std::stod(s);
    } catch (...) {
        return fallback;
    }
}

int toI(const std::string& s, int fallback = 0) {
    if (s.empty()) return fallback;
    try {
        return std::stoi(s);
    } catch (...) {
        return fallback;
    }
}

std::ifstream openOrThrow(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        throw std::runtime_error("파일을 열 수 없습니다: " + path);
    }
    return f;
}

} // namespace

std::vector<RawRoutePoint> loadRouteCsv(const std::string& path) {
    auto f = openOrThrow(path);
    std::string line;
    std::getline(f, line);
    auto idx = headerIndex(line);

    int iDist = idx.at("total_distance_m");
    int iLat = idx.at("lat");
    int iLon = idx.at("lon");
    int iEle = idx.at("ele");

    std::vector<RawRoutePoint> out;
    out.reserve(160000);
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        auto cols = splitCsvLine(line);
        RawRoutePoint p;
        p.dist_m = toD(cols[iDist]);
        p.lat = toD(cols[iLat]);
        p.lon = toD(cols[iLon]);
        p.ele = toD(cols[iEle]);
        out.push_back(p);
    }

    // 파이썬 read_path()가 total_distance_m 기준으로 재정렬하는 것과 동일
    std::sort(out.begin(), out.end(), [](const RawRoutePoint& a, const RawRoutePoint& b) {
        return a.dist_m < b.dist_m;
    });
    return out;
}

EnvMap loadEnvDataCsv(const std::string& path, std::vector<double>& outStationDists, double& outRadMax) {
    auto f = openOrThrow(path);
    std::string line;
    std::getline(f, line);
    auto idx = headerIndex(line);

    int iDY = idx.at("DY");
    int iHR = idx.at("HR");
    int iDist = idx.at("total_distance_m");
    int iRad = idx.at("shortwave_radiation");
    int iRadStd = idx.at("shortwave_radiation_std");
    int iWindSpd = idx.at("wind_speed_10m");
    int iWindDir = idx.at("wind_direction_10m");
    int iTemp = idx.at("temperature_2m");

    EnvMap out;
    std::set<long long> stationSet;
    outRadMax = 0.0;

    while (std::getline(f, line)) {
        if (line.empty()) continue;
        auto cols = splitCsvLine(line);

        int DY = toI(cols[iDY]);
        int HR = toI(cols[iHR]);
        double distRaw = toD(cols[iDist]);
        long long distKey = (long long)std::llround(distRaw);

        EnvRow row;
        row.shortwave_radiation = toD(cols[iRad]);
        row.shortwave_radiation_std = toD(cols[iRadStd]);
        row.wind_speed_10m = toD(cols[iWindSpd]);
        row.wind_direction_10m = toD(cols[iWindDir]);
        row.temperature_2m = toD(cols[iTemp]);

        out[{distKey, DY, HR}] = row;
        stationSet.insert(distKey);
        if (row.shortwave_radiation > outRadMax) outRadMax = row.shortwave_radiation;
    }

    outStationDists.clear();
    outStationDists.reserve(stationSet.size());
    for (long long d : stationSet) outStationDists.push_back((double)d);
    // std::set<long long>는 이미 오름차순 정렬 상태

    return out;
}

SpeedLimitTable loadSpeedLimitsCsv(const std::string& path) {
    auto f = openOrThrow(path);
    std::string line;
    std::getline(f, line);
    auto idx = headerIndex(line);
    int iDist = idx.at("distance_km");
    int iLim = idx.at("speed_limit_kmh");

    SpeedLimitTable t;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        auto cols = splitCsvLine(line);
        t.dist_km.push_back(toD(cols[iDist]));
        t.limit_kmh.push_back(toD(cols[iLim]));
    }
    return t;
}

TrafficLightTable loadTrafficLightsCsv(const std::string& path) {
    auto f = openOrThrow(path);
    std::string line;
    std::getline(f, line);
    auto idx = headerIndex(line);
    int iDist = idx.at("distance_km");
    int iType = idx.at("type");

    TrafficLightTable t;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        auto cols = splitCsvLine(line);
        t.dist_km.push_back(toD(cols[iDist]));
        t.type.push_back(cols[iType]);
    }
    return t;
}

void writeResultsCsv(const std::string& path, const std::vector<StepResult>& rows) {
    std::ofstream f(path);
    if (!f.is_open()) throw std::runtime_error("결과 CSV를 쓸 수 없습니다: " + path);

    f << "dist_m,lat,lon,ele_m,slope,DY,HR,elapsed_s,"
         "v_kmh,v_ms,accel_ms2,"
         "F_aero_N,F_roll_N,F_slope_N,F_acc_N,"
         "P_aero_W,P_roll_W,P_slope_W,P_acc_W,P_mech_total_W,"
         "P_drive_or_regen_W,P_batt_W,P_gen_W,P_net_W,"
         "soc,battery_capacity_Wh,V_terminal\n";

    f.precision(6);
    for (const auto& r : rows) {
        f << r.dist_m << ',' << r.lat << ',' << r.lon << ',' << r.ele << ',' << r.slope << ','
          << r.DY << ',' << r.HR << ',' << r.elapsed_s << ','
          << r.v_kmh << ',' << r.v_ms << ',' << r.accel_ms2 << ','
          << r.F_aero_N << ',' << r.F_roll_N << ',' << r.F_slope_N << ',' << r.F_acc_N << ','
          << r.P_aero_W << ',' << r.P_roll_W << ',' << r.P_slope_W << ',' << r.P_acc_W << ',' << r.P_mech_total_W << ','
          << r.P_drive_or_regen_W << ',' << r.P_batt_W << ',' << r.P_gen_W << ',' << r.P_net_W << ','
          << r.soc << ',' << r.battery_capacity_Wh << ',' << r.V_terminal << '\n';
    }
}
