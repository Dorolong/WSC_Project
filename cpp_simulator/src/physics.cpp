#include "physics.h"

#include <cmath>
#include <algorithm>

static const double PI = 3.14159265358979323846;
static double toRad(double deg) { return deg * PI / 180.0; }

double linInterp(double x, const std::vector<double>& xs, const std::vector<double>& ys) {
    if (xs.empty()) return 0.0;
    if (x <= xs.front()) return ys.front();
    if (x >= xs.back()) return ys.back();
    for (size_t i = 1; i < xs.size(); ++i) {
        if (x <= xs[i]) {
            double t = (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
            return ys[i - 1] + t * (ys[i] - ys[i - 1]);
        }
    }
    return ys.back();
}

DriveResResult calDriveRes(double v, double prev_v, double theta, double dt,
                           double wind_spd, double wind_dir, double car_dir,
                           const VehicleConfig& cfg) {
    const auto& physics = cfg.physics;
    const auto& drive = cfg.drive;
    const auto& power = cfg.power;

    double a = (dt > 0) ? (v - prev_v) / dt : 0.0;

    // 풍향 고려 (헤딩 기준 상대풍속)
    double angleDiff = wind_dir - car_dir;
    double headwind = wind_spd * std::cos(toRad(angleDiff));
    double v_eff = v + headwind;

    DriveResResult r;
    r.F_aero = 0.5 * physics.Air_Density * physics.Cd * physics.A_f * v_eff * std::fabs(v_eff);
    r.F_roll = physics.Crr * physics.mass * physics.a_g * std::cos(theta);
    r.F_slope = physics.mass * physics.a_g * std::sin(theta);
    r.F_acc = physics.mass * a;
    r.a = a;

    r.P_aero = r.F_aero * v;
    r.P_roll = r.F_roll * v;
    r.P_slope = r.F_slope * v;
    r.P_acc = r.F_acc * v;

    double F_tot = r.F_aero + r.F_roll + r.F_slope + r.F_acc;
    double P_tot = F_tot * v;
    r.P_mech_total = P_tot;

    double driveEffTot = physics.Drive_eff * drive.motor_eff * drive.inverter_eff;

    if (P_tot >= 0) {
        double P_drive = P_tot / driveEffTot;
        r.P_drive_or_regen = P_drive;
        r.P_batt = P_drive + power.P_LV_race;
    } else {
        double P_regen = P_tot * power.Regen_eff;
        r.P_drive_or_regen = P_regen;
        r.P_batt = P_regen + power.P_LV_race;
    }

    return r;
}

double genSolar(double shortwave_radiation, const VehicleConfig& cfg) {
    return shortwave_radiation * cfg.solar.A_Solar * cfg.solar.Solar_eff;
}

SocUpdateResult updateSoc(double soc, double P_batt, double P_gen, double dt, const VehicleConfig& cfg) {
    const auto& cell = cfg.pack.cell;
    const auto& pack = cfg.pack;

    double V_cell = linInterp(soc, cell.ocv_soc, cell.ocv_V);
    double V_pack = V_cell * pack.HV_S;

    // 1C 충전 가정, 팩 최대 충전 전류/전력
    double I_max_chg = cell.Capa_batt * pack.HV_P / 1000.0; // [A]
    double P_max_chg = V_pack * I_max_chg + I_max_chg * I_max_chg * pack.HV_Req; // [W]

    double P_net_raw = P_gen - P_batt;
    double P_net_lo = -(V_pack * V_pack) / (4.0 * pack.HV_Req);
    double P_net = std::max(P_net_lo, std::min(P_net_raw, P_max_chg));

    double ans = V_pack * V_pack + 4.0 * pack.HV_Req * P_net;
    ans = std::max(0.0, ans); // 수치오차로 인한 음수 방지 (물리적으로는 클리핑 범위상 항상 >=0)
    double I = (-V_pack + std::sqrt(ans)) / (2.0 * pack.HV_Req);
    double V_terminal = V_pack + I * pack.HV_Req;

    double P_loss = I * I * pack.HV_Req;
    double P_real = P_net - P_loss;

    double dE = P_real * dt / 3600.0; // [Wh]
    double soc_new = soc + dE / pack.HV_Energy;
    soc_new = std::max(0.0, std::min(1.0, soc_new));

    return {soc_new, V_terminal};
}

double computeMotorDerating(double prev_v, double prev_V_terminal, const VehicleConfig& cfg) {
    const auto& drive = cfg.drive;

    double omegaWheel = prev_v / drive.wheel_radius;
    double backEmfDc = drive.speed_constant * omegaWheel * std::sqrt(6.0); // SVPWM

    if (prev_V_terminal < backEmfDc) {
        double omegaMax = prev_V_terminal / (drive.speed_constant * std::sqrt(6.0));
        return omegaMax * drive.wheel_radius * 3.6;
    }
    return drive.motor_nom_speed * drive.wheel_radius * 3.6;
}
