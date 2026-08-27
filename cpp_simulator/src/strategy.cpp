#include "strategy.h"

#include <cmath>
#include <algorithm>

static double clip(double x, double lo, double hi) { return std::max(lo, std::min(x, hi)); }

double clampToPhysicalLimits(double v_kmh, const StepState& step, const VehicleConfig& cfg) {
    v_kmh = std::min(v_kmh, step.v_max_derated);
    v_kmh = std::min(v_kmh, cfg.drive.v_max);
    v_kmh = std::min(v_kmh, step.speed_limit);
    return std::max(0.0, v_kmh);
}

double applyRateLimiter(double target_v_ms, double prev_v_ms, double max_v_delta, double alpha) {
    double delta = target_v_ms - prev_v_ms;
    return prev_v_ms + max_v_delta * std::tanh(alpha * delta / max_v_delta);
}

// mpc/mpc_controller.py mpc_speed() 포팅. LV6(결번)·구 LV7(LV4에 병합됨)
// 제외하고 LV1/2/3/4/5/8 그대로. 변수명도 최대한 맞춰서 원본과 나란히
// 비교하기 쉽게 했다.
double ruleBasedSpeed(StepState& step, const void* paramsVoid, const VehicleConfig& cfg, const SimConst& c) {
    const auto& p = *static_cast<const RuleBasedParams*>(paramsVoid);
    const auto& solar = cfg.solar;
    const auto& pack = cfg.pack;
    const auto& race = cfg.race;
    const auto& drive = cfg.drive;
    const auto& sim = cfg.sim;

    const double PI = 3.14159265358979323846;
    double headwind = step.wind_speed * std::cos((step.wind_direction - step.vehicle_heading) * PI / 180.0);

    // 1. SOC 기반 속도 조절
    double frac = clip((step.soc - p.soc_ramp_low) / (p.soc_ramp_high - p.soc_ramp_low), 0, 1);
    double v = p.v_min + frac * (p.v_soc_high - p.v_min);

    // 2. 경사각 기반 속도 조절
    double slope_severity = clip((step.slope_ahead - 0.02) / 0.02, 0, 1);
    double momentum = clip(step.a * p.momentum_gain, 0, 1) * slope_severity;
    v -= p.slope_k * step.slope_ahead * (1 - momentum);

    // 3. 일사량 기반 속도 조절 (radi_risk로 불확실성 할인)
    double gen_ratio_conservation = step.gen_ratio - p.radi_risk * step.gen_ratio_std;
    v += (gen_ratio_conservation - 0.5) * p.radi_para;

    // 4. 에너지 예산 기반 속도 조절
    if (step.remaining_dist_km > 0) {
        double remaining_HR = step.remaining_dist_km / v;
        double expected_gen_soc = step.avg_gen_ratio * (solar.A_Solar * solar.Solar_eff * 1000.0) * remaining_HR / pack.HV_Energy;
        double available_soc = (step.soc - race.soc_start_min) + expected_gen_soc;
        double expected_soc_per_km = available_soc / step.remaining_dist_km;

        double energy_crit = (race.soc_start_min - p.soc_cutoff) / step.leg_dist_km;
        double deficit = clip((energy_crit - expected_soc_per_km) / energy_crit, 0, 1);
        v -= deficit * p.energy_v;
    }

    // 5. 풍향 고려 속도 조절
    v -= clip(p.winddir_para * headwind, -p.winddir_para, p.winddir_para);

    // 누적 보정으로 v가 0 이하로 내려갈 수 있어, 나눗셈 전에 하한 적용
    v = std::max(v, p.v_min);

    // SOC 하한선 최소 속도 고정 로직
    if (step.soc <= p.soc_cutoff) {
        v = p.v_min;
    } else {
        // 6. 다음 CS/전체 마감에 대해 얼마나 급한가 (SOC 보존 구간에서는 개입 안 함)
        double urgency_total = clip((step.required_race_pace - v) / v, 0, 1);
        double soc_factor_total = clip((step.soc - p.soc_cutoff) / p.margin_total, 0, 1);
        double global_factor = urgency_total * soc_factor_total;

        double urgency_next_cs = clip((step.required_next_cs_pace - v) / v, 0, 1);
        double soc_factor_next_cs = clip((step.soc - p.soc_cutoff) / p.margin_next_cs, 0, 1);
        double next_cs_factor = urgency_next_cs * soc_factor_next_cs;

        double total = 1 + global_factor + next_cs_factor;
        v = (v + global_factor * step.required_race_pace + next_cs_factor * step.required_next_cs_pace) / total;
    }

    // 물리/규정 상한 (배터리 전압 디레이팅 -> 최고속 -> 법정속도, 순서 중요:
    // 법정속도가 v_min보다 뒤여야 CS 진입 저속구간이 v_min에 덮어써지지 않는다)
    v = clampToPhysicalLimits(v, step, cfg);
    v = std::max(v, p.v_min);

    // 스텝 변화량 조절 (EMA+tanh 댐퍼)
    double v_ms = v / 3.6;
    return applyRateLimiter(v_ms, step.prev_v, sim.max_v_delta, p.alpha);
}

// 상수속도 전략: SOC/시간 예산을 안 보고 목표 속도를 그대로 유지한다.
// 배터리/모터 사이징 스터디용 - "이 속도로 계속 달리면 SOC가 얼마나
// 빠듯한가/배터리가 얼마나 필요한가"를 보기 위함. 모터 디레이팅과 법정
// 속도제한만은 그대로 지킨다(안 지키면 물리적으로 말이 안 됨).
double constantSpeed(StepState& step, const void* paramsVoid, const VehicleConfig& cfg, const SimConst& c) {
    const auto& p = *static_cast<const ConstantSpeedParams*>(paramsVoid);
    (void)c;

    double v_kmh = clampToPhysicalLimits(p.target_kmh, step, cfg);
    double v_ms = v_kmh / 3.6;
    return applyRateLimiter(v_ms, step.prev_v, cfg.sim.max_v_delta, p.alpha);
}
