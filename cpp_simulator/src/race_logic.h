// Functions.Vehicle_Function.py의 나머지 절반: 날짜/시간 처리, Control Stop,
// 신호등, 법정속도, lookahead(발전량/경사 예측), 필요 페이스 계산.
// cal_drive_res/gen_solar/update_soc(물리)만 physics.h로 분리했다.
#pragma once

#include <string>
#include <vector>
#include <set>
#include "types.h"

// -------- 날짜/시간 --------

enum class CalAction { Go, ResetGo, Stop };

struct CalendarResult {
    CalAction action = CalAction::Go;
    double Accum_s = 0;
    int DY = 0, HR = 0;
    double total_s = 0;
    std::string reason; // action==Stop일 때만 의미 있음
};
CalendarResult calendarHandler(double Accum_s);

// target_h: 8/23 00:00 기준 목표 시각 [h]
double drivableHoursUntil(int DY, int HR, double target_h);

double secondsUntilDriveWindowEnd(double Accum_s);

// -------- 날씨/지형 lookahead --------

// route 상 curr_dist_m에 가장 가까운 관측지점 거리를 이분탐색으로 찾는다
// (파이썬의 nearest_map 사전계산과 동일한 결과, 매 스텝 계산만 다름)
double nearestStationDist(double dist_m, const std::vector<double>& stationDists);

bool getEnvRow(double stationDist, int DY, int HR, const EnvMap& envMap, EnvRow* out);

// 주변 시간대(±1,±2시간)까지 찾아보고, 그래도 없으면 step의 직전 값으로 대체
EnvRow getEnvRowWithFallback(double stationDist, int DY, int HR,
                              double fallbackGenRatio, double fallbackGenRatioStd,
                              double fallbackWindSpeed, double fallbackWindDir,
                              double radMax, const EnvMap& envMap);

double calRouteVector(double lat1, double lon1, double lat2, double lon2);

// avg_gen_ratio, slope_ahead 순서로 채운다
void computeLookahead(StepState& step, const SimConst& c, double& outAvgGenRatio, double& outSlopeAhead);

void computeRequiredPace(const StepState& step, const SimConst& c,
                          double& outRequiredRacePace, double& outRequiredNextCsPace);

double computeSpeedLimit(double currDistKm, const SpeedLimitTable& t);

// -------- Control Stop --------

// 도착 판정: 20m 이내로 근접했고 아직 방문 안 한 CS가 있으면 그 인덱스, 없으면 -1
int csArrive(double currDist, const std::vector<ControlStop>& stops, const std::set<int>& visited);

double csStopTimeCal(double soc, const RaceConfig& race);

// Control Stop 정차 중 태양광 충전 시뮬레이션. soc/Accum_s를 갱신한다.
void csStopSimulation(double& soc, double& Accum_s, double stationDist, const SimConst& c);

enum class CsAction { Go, Stop, Fail };
struct CsStopResult {
    CsAction action = CsAction::Go;
    std::string reason;
    std::set<int> visitedCs;
    double Accum_s = 0, soc = 0;
    int DY = 0, HR = 0;
    double total_s = 0;
    double last_cs_dist = 0, last_cs_time = 0;
};
CsStopResult controlStopHandler(const StepState& step, double total_s, double drive_time_s, double Accum_s,
                                 double soc, std::set<int> visitedCs, double last_cs_dist, double last_cs_time,
                                 double stationDist, const SimConst& c);

// -------- 신호등 --------
// 반환: 새로 지나친 신호등 인덱스, 없으면 -1. visitedLights는 호출부가 갱신.
int lightArrive(double prevDist, double currDist, const TrafficLightTable& lights, const std::set<int>& visited);
