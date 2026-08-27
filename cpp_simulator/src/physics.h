// Functions.Vehicle_Function.py의 cal_drive_res / gen_solar / update_soc /
// compute_motor_derating 대응. 수식은 그대로 옮겼다 - 값이 다르게 나오면
// 여기가 아니라 파이썬 쪽 계수(Configs/Vehicle_Params.py)가 먼저 바뀐 건 아닌지 확인할 것.
#pragma once

#include "types.h"

// numpy.interp 대응 (구간 밖은 끝값으로 clamp)
double linInterp(double x, const std::vector<double>& xs, const std::vector<double>& ys);

struct DriveResResult {
    double F_aero = 0, F_roll = 0, F_slope = 0, F_acc = 0; // [N]
    double P_aero = 0, P_roll = 0, P_slope = 0, P_acc = 0; // [W] = F*v
    double P_mech_total = 0;      // (F_aero+F_roll+F_slope+F_acc)*v [W]
    double P_drive_or_regen = 0;  // 구동계 효율 반영 후: 구동이면 양수, 회생이면 음수
    double P_batt = 0;            // 배터리 관점 순 전력 (LV 소비 포함)
    double a = 0;                 // [m/s^2]
};

// v, prev_v: [m/s], theta: [rad], car_dir/wind_dir: [deg]
DriveResResult calDriveRes(double v, double prev_v, double theta, double dt,
                           double wind_spd, double wind_dir, double car_dir,
                           const VehicleConfig& cfg);

double genSolar(double shortwave_radiation, const VehicleConfig& cfg);

struct SocUpdateResult {
    double soc_new = 0;
    double V_terminal = 0;
};
SocUpdateResult updateSoc(double soc, double P_batt, double P_gen, double dt, const VehicleConfig& cfg);

// prev_v: [m/s]. 반환값: [km/h]
double computeMotorDerating(double prev_v, double prev_V_terminal, const VehicleConfig& cfg);
