// 속도 전략(=제어기) 인터페이스.
//
// 여러 속도 전략을 CSV로 뽑아 비교하는 게 이 프로그램의 핵심 목적이라,
// 함수 포인터 하나로 전략을 갈아끼울 수 있게 만들었다(C 스타일).
// 새 전략을 추가하려면:
//   1) 이 파일에 Params 구조체 + 함수 선언 추가
//   2) strategy.cpp에 구현 추가
//   3) main.cpp의 전략 목록에 등록
#pragma once

#include "types.h"

// step.v_max_derated / step.speed_limit / drive.v_max 등 "물리적/규정 상한"은
// 모든 전략에 공통으로 마지막에 적용한다(clampToPhysicalLimits). 전략 함수는
// "하고 싶은 속도"만 반환하면 된다.
double clampToPhysicalLimits(double v_kmh, const StepState& step, const VehicleConfig& cfg);

// v를 prev_v(m/s)로부터 max_v_delta 이내로 부드럽게 변화시킨다 (EMA+tanh 댐퍼).
// alpha가 클수록 목표속도에 더 빨리 붙는다.
double applyRateLimiter(double target_v_ms, double prev_v_ms, double max_v_delta, double alpha);

using SpeedStrategyFn = double (*)(StepState& step, const void* params, const VehicleConfig& cfg, const SimConst& c);

// ---- 전략 1: 규칙기반 (mpc/mpc_controller.py mpc_speed 포팅, LV1/2/3/4/5/8) ----
struct RuleBasedParams {
    double v_min = 60;
    double v_soc_high = 92;
    double soc_ramp_high = 0.7424;
    double soc_ramp_low = 0.2762;
    double slope_k = 75;
    double momentum_gain = 1.0;
    double radi_para = 19;
    double radi_risk = 0.0;
    double energy_v = 16.8;
    double winddir_para = 9;
    double margin_total = 0.5;
    double margin_next_cs = 0.5;
    double soc_cutoff = 0.108;
    double alpha = 0.3;
};
double ruleBasedSpeed(StepState& step, const void* paramsVoid, const VehicleConfig& cfg, const SimConst& c);

// ---- 전략 2: 상수속도 (배터리/모터 사이징용 - "이 속도를 계속 유지하면?") ----
// SOC/시간 제약을 안 보고 그냥 목표 속도를 유지하되, 물리/규정 상한(모터
// 디레이팅, 법정 속도제한)만 지킨다. 회생제동 구간에서도 목표 속도를 유지.
struct ConstantSpeedParams {
    double target_kmh = 70.0;
    double alpha = 0.3;
};
double constantSpeed(StepState& step, const void* paramsVoid, const VehicleConfig& cfg, const SimConst& c);
