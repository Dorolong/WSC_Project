// CSV 입출력
//
// 이 프로젝트가 읽는 CSV는 전부 GitHub WSC_Project 파이썬 저장소가 이미
// 만들어둔 파일이다(경로/기상/속도제한/신호등). 여기서는 그 파일들을
// 그대로 읽기만 하고, 파이썬 쪽 전처리 로직(read_path 등)은 route.cpp가
// 별도로 재현한다.
#pragma once

#include <string>
#include <vector>
#include "types.h"

// "2027 BWSC TRACK.csv" 원본 (route,idx,route_distance_m,total_distance_m,lat,lon,ele)
struct RawRoutePoint {
    double dist_m, lat, lon, ele;
};
std::vector<RawRoutePoint> loadRouteCsv(const std::string& path);

// "outputs/env_data.csv" (DY,HR,...,shortwave_radiation,...,total_distance_m,lat,lon)
// outStationDists: 관측지점 거리(total_distance_m) 고유값, 오름차순 정렬되어 나온다.
// outRadMax: shortwave_radiation 열의 최댓값 (compute_lookahead의 gen_ratio 정규화용)
EnvMap loadEnvDataCsv(const std::string& path, std::vector<double>& outStationDists, double& outRadMax);

// "Configs/speed_limits_2025.csv" (distance_km, speed_limit_kmh) - 계단함수
// (SpeedLimitTable 구조체 정의는 types.h)
SpeedLimitTable loadSpeedLimitsCsv(const std::string& path);

// "Configs/traffic_lights_2025.csv" (distance_km, type)
// (TrafficLightTable 구조체 정의는 types.h)
TrafficLightTable loadTrafficLightsCsv(const std::string& path);

// 시뮬레이션 결과를 CSV로 저장
void writeResultsCsv(const std::string& path, const std::vector<StepResult>& rows);
