// 진입점: 데이터를 불러와서 여러 속도 전략으로 전 구간 시뮬레이션을 돌리고
// 전략별 CSV(outputs/*.csv)와 요약을 남긴다.
//
// 실행 위치(작업 디렉터리)는 이 파일 기준 상위 폴더(cpp_simulator/)여야
// data/, outputs/ 상대경로가 맞는다. Visual Studio에서 디버그 실행할 때
// 프로젝트 속성 > 디버깅 > 작업 디렉터리를 $(ProjectDir)로 맞출 것.
#include <cstdio>
#include <vector>
#include <string>

#include "types.h"
#include "io.h"
#include "route.h"
#include "strategy.h"
#include "simulation.h"

static void printSummary(const SimulationSummary& s) {
    std::printf("%-16s %-8s %8.1f km/h  elapsed %8.1f h  final SOC %5.3f  %s\n",
                s.strategy_name.c_str(),
                s.finished ? "완주" : "미완주",
                s.avg_speed_kmh,
                s.elapsed_s / 3600.0,
                s.final_soc,
                s.termination_reason.c_str());
}

int main(int argc, char** argv) {
    std::string dataDir = "data";
    std::string outDir = "outputs";
    if (argc > 1) dataDir = argv[1];
    if (argc > 2) outDir = argv[2];

    std::printf("데이터 로딩 중...\n");
    auto rawRoute = loadRouteCsv(dataDir + "/2027_BWSC_TRACK.csv");
    std::printf("  경로 포인트: %zu\n", rawRoute.size());

    std::vector<double> stationDists;
    double radMax = 0;
    EnvMap envMap = loadEnvDataCsv(dataDir + "/env_data.csv", stationDists, radMax);
    std::printf("  기상 관측지점: %zu, radMax=%.1f\n", stationDists.size(), radMax);

    SpeedLimitTable speedLimits = loadSpeedLimitsCsv(dataDir + "/speed_limits_2025.csv");
    TrafficLightTable trafficLights = loadTrafficLightsCsv(dataDir + "/traffic_lights_2025.csv");
    std::printf("  속도제한 구간: %zu, 신호등: %zu\n", speedLimits.dist_km.size(), trafficLights.dist_km.size());

    VehicleConfig cfg = makeDefaultVehicleConfig();
    std::vector<RoutePoint> route = buildRoute(rawRoute, cfg.physics.Crr);

    SimConst c;
    c.cfg = &cfg;
    c.route = &route;
    c.envMap = &envMap;
    c.stationDists = &stationDists;
    c.radMax = radMax;
    c.speedLimits = &speedLimits;
    c.trafficLights = &trafficLights;

    std::printf("\n시뮬레이션 시작 (전 구간 3,038km, 전략마다 수십 초 소요될 수 있음)\n\n");

    // ---- 전략 목록 ----
    // 1) 규칙기반(기존 mpc_controller.py 기본값) - 실전 정책 기준선
    // 2) 상수속도 스윕 - 배터리/모터 사이징용("이 속도를 계속 내려면 배터리가 얼마나 필요한가")
    RuleBasedParams ruleParams; // 기본값 = mpc_default_params

    std::vector<std::pair<std::string, ConstantSpeedParams>> constSpeeds = {
        {"상수_60kmh", {60.0, 0.3}},
        {"상수_70kmh", {70.0, 0.3}},
        {"상수_80kmh", {80.0, 0.3}},
        {"상수_90kmh", {90.0, 0.3}},
    };

    {
        SimulationOutput r = runSimulation("규칙기반", ruleBasedSpeed, &ruleParams, cfg, c);
        printSummary(r.summary);
        writeResultsCsv(outDir + "/규칙기반.csv", r.rows);
    }

    for (auto& [name, params] : constSpeeds) {
        SimulationOutput r = runSimulation(name, constantSpeed, &params, cfg, c);
        printSummary(r.summary);
        writeResultsCsv(outDir + "/" + name + ".csv", r.rows);
    }

    std::printf("\n완료. %s/ 아래 전략별 CSV 확인.\n", outDir.c_str());
    return 0;
}
