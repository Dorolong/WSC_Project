// 차량 제원 / 경로 / 날씨 자료구조
//
// Configs/Vehicle_Params.py (WSC_Project 파이썬 저장소)를 그대로 옮긴 것.
// 값이 바뀌면 두 곳(파이썬/이 파일)을 같이 고쳐야 한다 - 자동 동기화 없음.
#pragma once

#include <string>
#include <vector>
#include <map>

// ---- 차량 물리 ----
struct VehiclePhysics {
    double mass = 250.0;        // [kg]
    double Cd = 0.081;          // [-]
    double A_f = 1.0;           // [m^2]
    double Crr = 0.001;         // [-]
    double Drive_eff = 0.99;    // [-] 구동계 효율
    double Air_Density = 1.225; // [kg/m^3]
    double a_g = 9.81;          // [m/s^2]
};

// ---- 태양광 패널 ----
struct SolarPanel {
    double A_Solar = 6.0;   // [m^2]
    double Solar_eff = 0.27; // [-]
};

// ---- 배터리 셀 (Molicel P60B) ----
struct BatteryCell {
    double V_batt_max = 4.2;  // [V]
    double V_batt_nom = 3.6;  // [V]
    double V_batt_min = 3.0;  // [V]
    double Capa_batt = 6000;  // [mAh]
    double R_cell = 0.0128;   // [Ohm]

    std::vector<double> ocv_soc = {0.00, 0.05, 0.10, 0.20, 0.30, 0.40, 0.50, 0.60, 0.70, 0.80, 0.90, 1.00};
    std::vector<double> ocv_V   = {3.00, 3.10, 3.25, 3.42, 3.52, 3.58, 3.63, 3.72, 3.80, 3.90, 4.07, 4.20};
};

// ---- 배터리 팩 ----
struct BatteryPack {
    int HV_S = 40;
    int HV_P = 3;
    int LV_S = 5;
    int LV_P = 2;
    BatteryCell cell;

    // Vehicle_Params.py의 __post_init__()에 해당 - 파생값, recompute() 호출 필요
    double HV_Vmax = 0, HV_Vnom = 0, HV_Vmin = 0, HV_Capa = 0, HV_Req = 0, HV_Energy = 0;
    double LV_Vmax = 0, LV_Vnom = 0, LV_Vmin = 0, LV_Capa = 0, LV_Req = 0, LV_Energy = 0;

    void recompute() {
        HV_Vmax = HV_S * cell.V_batt_max;
        HV_Vnom = HV_S * cell.V_batt_nom;
        HV_Vmin = HV_S * cell.V_batt_min;
        HV_Capa = HV_P * cell.Capa_batt;
        HV_Req = (cell.R_cell * HV_S) / HV_P;
        HV_Energy = HV_S * HV_P * cell.V_batt_nom * cell.Capa_batt / 1000.0; // [Wh]

        LV_Vmax = LV_S * cell.V_batt_max;
        LV_Vnom = LV_S * cell.V_batt_nom;
        LV_Vmin = LV_S * cell.V_batt_min;
        LV_Capa = LV_P * cell.Capa_batt;
        LV_Req = (cell.R_cell * LV_S) / LV_P;
        LV_Energy = LV_S * LV_P * cell.V_batt_nom * cell.Capa_batt / 1000.0; // [Wh]
    }
};

// ---- 전력계 ----
struct PowerSystem {
    double P_LV_race = 50.0;  // [W]
    double P_LV_chg = 25.0;   // [W]
    double Regen_eff = 0.6;   // [-]
    double cs_chg_eff = 0.8;  // [-]
};

// ---- 구동계(모터) ----
struct DriveSystem {
    double speed_constant = 0.45;   // [Vs/rad], Kv
    double torque_constant = 0.44;  // [-]
    int motor_nom_dcV = 150;        // [V]
    int motor_nom_speed = 111;      // [rad/s]
    int motor_max_speed = 157;      // [rad/s]
    int motor_nom_power = 1800;     // [W]
    double nom_torque = 16.2;       // [Nm]
    int max_torque = 80;            // [Nm]
    int cont_max_torque = 42;       // [Nm]
    double phase_res = 0.0575;      // [Ohm]
    double total_loss = 55.7;       // [W]
    double motor_eff = 0.97;        // [-]
    double inverter_eff = 0.95;     // [-]
    double wheel_radius = 0.275;    // [m]

    double v_max = 0; // [km/h], 파생값

    void recompute() {
        v_max = motor_max_speed * wheel_radius * 3.6;
    }
};

// ---- Control Stop ----
struct ControlStop {
    double dist_m;
    std::string name;
    double open_hour;   // [h], 8/23 00시 기준
    double close_hour;  // [h], 8/23 00시 기준
};

// ---- 레이스 규정 ----
struct RaceConfig {
    double soc_start_min = 0.2;   // [-]
    double cs_stop_max = 3600;    // [s]
    double cs_stop_min = 1800;    // [s]
    std::vector<ControlStop> control_stops; // dist_m 오름차순 정렬 필요
    double min_leg_avg_speed = 60.0; // [km/h]
    double total_distance = 3038326; // [m]
};

// ---- 시뮬레이션 초기상태 ----
struct SimParams {
    double soc = 1.0;
    double Accum_s = 1800.0;   // 08:00 출발
    int DY = 23;                // 2027-08-23
    int HR = 8;
    double prev_radiation = 0.0;
    double prev_a = 0.0;
    double prev_v = 0.0;        // [m/s]
    double prev_wind_speed = 0.0;
    double prev_wind_dir = 0.0;
    double prev_heading = 0.0;
    double soc_hard_stop = 0.10;
    double max_v_delta = 2.0;   // [m/s]
    double avg_traffic_light_delay = 15;    // [s]
    double avg_pedestrian_light_delay = 10; // [s]
};

// ---- 위 전부를 묶은 차량 설정 번들 (파이썬의 cfg에 해당) ----
struct VehicleConfig {
    VehiclePhysics physics;
    SolarPanel solar;
    BatteryPack pack;
    PowerSystem power;
    DriveSystem drive;
    RaceConfig race;
    SimParams sim;
};

// 기본값으로 채워진 VehicleConfig 생성 (Configs.Vehicle_Params.build_default_cfg() 대응)
VehicleConfig makeDefaultVehicleConfig();

// ---- 경로 포인트 (2027 BWSC TRACK.csv 가공 결과, Functions.read_path() 대응) ----
struct RoutePoint {
    double dist_m = 0;
    double lat = 0, lon = 0;
    double ele = 0;
    double slope = 0;        // 원본 경사(diff 기반, ±0.1 클리핑)
    double slope_smooth = 0; // 500m 이동평균 (오르막/내리막 판정용)
    double theta = 0;        // atan(slope) [rad]
    bool is_downhill = false; // 미사용(향후 코스팅 기능용, README 4장 참고)
    bool is_uphill = false;
};

// ---- 날씨 격자 한 칸 (outputs/env_data.csv 한 행) ----
struct EnvRow {
    double shortwave_radiation = 0;     // [W/m^2]
    double shortwave_radiation_std = 0;
    double wind_speed_10m = 0;          // [m/s]
    double wind_direction_10m = 0;      // [deg]
    double temperature_2m = 0;          // [deg C] (현재 물리엔진 미사용, 향후 열모델용)
};

// key: (가장 가까운 관측지점 거리[m, 반올림], DY, HR)
using EnvKey = std::tuple<long long, int, int>;
using EnvMap = std::map<EnvKey, EnvRow>;

// ---- 시뮬레이션 한 스텝의 출력 행 (CSV 한 줄) ----
struct StepResult {
    double dist_m = 0;
    double lat = 0, lon = 0;
    double ele = 0;
    double slope = 0;
    int DY = 0, HR = 0;
    double elapsed_s = 0;      // Accum_s (야간 점프 포함 누적 경과시간)

    double v_kmh = 0;
    double v_ms = 0;
    double accel_ms2 = 0;

    double F_aero_N = 0, F_roll_N = 0, F_slope_N = 0, F_acc_N = 0;
    double P_aero_W = 0, P_roll_W = 0, P_slope_W = 0, P_acc_W = 0;
    double P_mech_total_W = 0;   // 순수 기계적 요구 출력 (=합력*v)
    double P_drive_or_regen_W = 0; // 구동계 효율 반영 후 (양수: 구동, 음수: 회생)
    double P_batt_W = 0;         // 배터리에서 보는 순 전력(LV 소비 포함)
    double P_gen_W = 0;          // 태양광 발전
    double P_net_W = 0;          // P_gen - P_batt

    double soc = 0;
    double battery_capacity_Wh = 0; // soc * pack.HV_Energy
    double V_terminal = 0;
};

// 시뮬레이션 종료 요약 (CSV 마지막에 별도로 남기거나 콘솔에 출력)
struct SimulationSummary {
    std::string strategy_name;
    std::string termination_reason;
    double final_dist_m = 0;
    double final_soc = 0;
    double elapsed_s = 0;
    double avg_speed_kmh = 0;
    bool finished = false; // final_dist_m >= race.total_distance
};

// ---- 법정 속도제한 (Configs/speed_limits_2025.csv, 계단함수) ----
struct SpeedLimitTable {
    std::vector<double> dist_km;
    std::vector<double> limit_kmh;
};

// ---- 신호등/횡단보도 (Configs/traffic_lights_2025.csv) ----
struct TrafficLightTable {
    std::vector<double> dist_km;
    std::vector<std::string> type; // "traffic_light" | "pedestrian_light"
};

// ---- 매 스텝마다 새로 채워지는 상태 (파이썬 run_simulation()의 step dict 대응) ----
// 물리 계산 + lookahead + 속도전략이 전부 이 구조체를 읽고 쓴다.
struct StepState {
    // 위치/지형
    double curr_dist = 0, prev_dist = 0;
    double theta = 0;       // [rad]
    double curr_slope = 0;
    double curr_lat = 0, curr_lon = 0, prev_lat = 0, prev_lon = 0;
    int route_idx = 0;      // route 배열 인덱스 i

    // 날씨(직전 스텝 값 - 파이썬과 동일하게 "한 스텝 지연"으로 사용)
    double wind_speed = 0, wind_direction = 0;
    double vehicle_heading = 0;

    // 차량 상태
    double soc = 0;
    double a = 0;            // 직전 가속도 [m/s^2]
    double prev_v = 0;       // [m/s]
    double prev_V_terminal = 0;

    // 시간
    int DY = 0, HR = 0;
    double Accum_s = 0;

    // 일사량 비율(직전 스텝 기준, 0~1)
    double gen_ratio = 0, gen_ratio_std = 0;

    double delta_dist = 0;

    // Control Stop 관련
    double next_cs_dist = 0;        // 다음 CS까지 없으면 total_distance
    double next_cs_close_hour = 0;  // 다음 CS 마감시각 [h, 8/23 00:00 기준]
    double remaining_dist_km = 0;   // 다음 CS까지 남은 거리 [km]
    double leg_dist_km = 0;         // 직전 CS ~ 다음 CS 거리 [km]

    // lookahead 결과
    double avg_gen_ratio = 0;
    double slope_ahead = 0;

    // 페이스 결과
    double required_race_pace = 0;    // [km/h]
    double required_next_cs_pace = 0; // [km/h]

    // 상한
    double v_max_derated = 0; // [km/h]
    double speed_limit = 0;   // [km/h]

    // 전략이 채우는 값
    double v = 0; // [m/s] - 최종 결정 속도

    // 물리 계산 결과(로깅용)
    double P_batt = 0, P_gen = 0, P_net = 0;
};

// ---- 한 번의 시뮬레이션 동안 바뀌지 않는 입력 전부를 묶은 번들 ----
// (파이썬 run_simulation()의 인자 + const dict에 대응)
struct SimConst {
    const VehicleConfig* cfg = nullptr;
    const std::vector<RoutePoint>* route = nullptr;
    const EnvMap* envMap = nullptr;
    const std::vector<double>* stationDists = nullptr; // 오름차순 정렬
    double radMax = 0;
    const SpeedLimitTable* speedLimits = nullptr;
    const TrafficLightTable* trafficLights = nullptr;
};
