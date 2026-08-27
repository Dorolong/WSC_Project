#include "simulation.h"
#include "physics.h"
#include "race_logic.h"

#include <cmath>
#include <set>

SimulationOutput runSimulation(const std::string& strategyName,
                                SpeedStrategyFn strategyFn, const void* strategyParams,
                                const VehicleConfig& cfg, const SimConst& c) {
    SimulationOutput out;
    const auto& route = *c.route;
    const auto& race = cfg.race;
    const int n = (int)route.size();

    int i = 1;
    std::set<int> visitedCs;
    std::set<int> visitedLights;

    double soc = cfg.sim.soc;
    double Accum_s = cfg.sim.Accum_s;
    int DY = cfg.sim.DY, HR = cfg.sim.HR;
    double prev_radiation = cfg.sim.prev_radiation;
    double prev_radiation_std = 0.0;
    double prev_v = cfg.sim.prev_v;
    double prev_a = cfg.sim.prev_a;
    double prev_wind_speed = cfg.sim.prev_wind_speed;
    double prev_wind_dir = cfg.sim.prev_wind_dir;
    double prev_heading = cfg.sim.prev_heading;
    double prev_V_terminal = linInterp(cfg.sim.soc, cfg.pack.cell.ocv_soc, cfg.pack.cell.ocv_V) * cfg.pack.HV_S;
    double drive_time_s = 0.0;
    double last_cs_dist = 0.0;
    double last_cs_time = 0.0;
    std::string terminationReason = "\xec\x99\x84\xec\xa3\xbc"; // "완주" - break 없이 끝까지 돌면 완주

    while (i < n) {
        CalendarResult cal = calendarHandler(Accum_s);
        if (cal.action == CalAction::Stop) { terminationReason = cal.reason; break; }
        Accum_s = cal.Accum_s;
        if (cal.action == CalAction::ResetGo) continue;
        DY = cal.DY; HR = cal.HR;
        double total_s = cal.total_s;

        StepState step;
        step.curr_dist = route[i].dist_m;
        step.prev_dist = route[i - 1].dist_m;
        step.theta = route[i].theta;
        step.curr_slope = route[i].slope;
        step.curr_lat = route[i].lat; step.curr_lon = route[i].lon;
        step.prev_lat = route[i - 1].lat; step.prev_lon = route[i - 1].lon;
        step.route_idx = i;
        step.wind_speed = prev_wind_speed;
        step.wind_direction = prev_wind_dir;
        step.vehicle_heading = prev_heading;
        step.soc = soc;
        step.a = prev_a;
        step.DY = DY; step.HR = HR;
        step.prev_v = prev_v;
        step.prev_V_terminal = prev_V_terminal;
        step.Accum_s = Accum_s;
        step.gen_ratio = prev_radiation / c.radMax;
        step.gen_ratio_std = prev_radiation_std / c.radMax;

        step.delta_dist = step.curr_dist - step.prev_dist;

        // 다음 Control Stop 탐색 (route/race.control_stops는 거리 오름차순)
        double nextCsDist = race.total_distance;
        double nextCsCloseHour = 0;
        for (const auto& cs : race.control_stops) {
            if (cs.dist_m > step.curr_dist) { nextCsDist = cs.dist_m; nextCsCloseHour = cs.close_hour; break; }
        }
        step.next_cs_dist = nextCsDist;
        step.next_cs_close_hour = nextCsCloseHour;
        step.remaining_dist_km = (nextCsDist - step.curr_dist) / 1000.0;
        step.leg_dist_km = (nextCsDist - last_cs_dist) / 1000.0;

        computeLookahead(step, c, step.avg_gen_ratio, step.slope_ahead);
        computeRequiredPace(step, c, step.required_race_pace, step.required_next_cs_pace);
        step.v_max_derated = computeMotorDerating(step.prev_v, step.prev_V_terminal, cfg);
        step.speed_limit = computeSpeedLimit(step.curr_dist / 1000.0, *c.speedLimits);

        // ---- 속도 결정: 여기만 전략마다 다르다 ----
        step.v = strategyFn(step, strategyParams, cfg, c);

        double dt = (step.v > 0) ? (step.delta_dist / step.v) : 0.0;

        double driveWindowLeft = secondsUntilDriveWindowEnd(Accum_s);
        if (driveWindowLeft <= 0 || dt >= driveWindowLeft) {
            Accum_s += driveWindowLeft;
            continue;
        }

        prev_v = step.v;
        Accum_s += dt;
        drive_time_s += dt;

        cal = calendarHandler(Accum_s);
        if (cal.action == CalAction::Stop) { terminationReason = cal.reason; break; }
        Accum_s = cal.Accum_s;
        if (cal.action == CalAction::ResetGo) continue;
        DY = cal.DY; HR = cal.HR; total_s = cal.total_s;

        double stationDist = nearestStationDist(step.curr_dist, *c.stationDists);
        EnvRow envRow = getEnvRowWithFallback(stationDist, DY, HR,
                                               step.gen_ratio, step.gen_ratio_std,
                                               step.wind_speed, step.wind_direction,
                                               c.radMax, *c.envMap);

        // compute_vehicle_energy 대응
        double heading = calRouteVector(step.prev_lat, step.prev_lon, step.curr_lat, step.curr_lon);
        DriveResResult dr = calDriveRes(step.v, step.prev_v, step.theta, dt,
                                         envRow.wind_speed_10m, envRow.wind_direction_10m, heading, cfg);
        step.P_batt = dr.P_batt;
        step.a = dr.a;
        double P_gen = genSolar(envRow.shortwave_radiation, cfg);
        step.P_gen = P_gen;
        SocUpdateResult su = updateSoc(soc, dr.P_batt, P_gen, dt, cfg);
        soc = su.soc_new;
        prev_V_terminal = su.V_terminal;
        step.P_net = P_gen - dr.P_batt;

        prev_wind_speed = envRow.wind_speed_10m;
        prev_wind_dir = envRow.wind_direction_10m;
        prev_heading = heading;
        prev_a = step.a;

        if (soc < cfg.sim.soc_hard_stop) { terminationReason = "\xeb\xb0\xb0\xed\x84\xb0\xeb\xa6\xac SOC \xed\x95\x98\xed\x95\x9c \xeb\x8f\x84\xeb\x8b\xac"; break; } // "배터리 SOC 하한 도달"

        CsStopResult csRes = controlStopHandler(step, total_s, drive_time_s, Accum_s, soc,
                                                 visitedCs, last_cs_dist, last_cs_time, stationDist, c);
        if (csRes.action == CsAction::Fail) { terminationReason = csRes.reason; break; }
        if (csRes.action == CsAction::Stop) {
            visitedCs = csRes.visitedCs;
            Accum_s = csRes.Accum_s;
            soc = csRes.soc;
            DY = csRes.DY; HR = csRes.HR; total_s = csRes.total_s;
            last_cs_dist = csRes.last_cs_dist;
            last_cs_time = csRes.last_cs_time;
            prev_v = 0;
        }

        int lightHit = lightArrive(step.prev_dist, step.curr_dist, *c.trafficLights, visitedLights);
        if (lightHit >= 0) {
            visitedLights.insert(lightHit);
            if (c.trafficLights->type[lightHit] == "traffic_light") Accum_s += cfg.sim.avg_traffic_light_delay;
            else Accum_s += cfg.sim.avg_pedestrian_light_delay;
        }

        EnvRow stateEnvRow = getEnvRowWithFallback(stationDist, DY, HR,
                                                     step.gen_ratio, step.gen_ratio_std,
                                                     step.wind_speed, step.wind_direction,
                                                     c.radMax, *c.envMap);
        i += 1;

        if (soc < cfg.sim.soc_hard_stop) { terminationReason = "\xeb\xb0\xb0\xed\x84\xb0\xeb\xa6\xac SOC \xed\x95\x98\xed\x95\x9c \xeb\x8f\x84\xeb\x8b\xac"; break; }

        prev_radiation = stateEnvRow.shortwave_radiation;
        prev_radiation_std = stateEnvRow.shortwave_radiation_std;
        prev_wind_speed = stateEnvRow.wind_speed_10m;
        prev_wind_dir = stateEnvRow.wind_direction_10m;

        StepResult sr;
        sr.dist_m = step.curr_dist;
        sr.lat = step.curr_lat; sr.lon = step.curr_lon;
        sr.ele = route[step.route_idx].ele;
        sr.slope = step.curr_slope;
        sr.DY = DY; sr.HR = HR;
        sr.elapsed_s = Accum_s;
        sr.v_kmh = step.v * 3.6;
        sr.v_ms = step.v;
        sr.accel_ms2 = step.a;
        sr.F_aero_N = dr.F_aero; sr.F_roll_N = dr.F_roll; sr.F_slope_N = dr.F_slope; sr.F_acc_N = dr.F_acc;
        sr.P_aero_W = dr.P_aero; sr.P_roll_W = dr.P_roll; sr.P_slope_W = dr.P_slope; sr.P_acc_W = dr.P_acc;
        sr.P_mech_total_W = dr.P_mech_total;
        sr.P_drive_or_regen_W = dr.P_drive_or_regen;
        sr.P_batt_W = step.P_batt;
        sr.P_gen_W = step.P_gen;
        sr.P_net_W = step.P_net;
        sr.soc = soc;
        sr.battery_capacity_Wh = soc * cfg.pack.HV_Energy;
        sr.V_terminal = prev_V_terminal;
        out.rows.push_back(sr);
    }

    out.summary.strategy_name = strategyName;
    out.summary.termination_reason = terminationReason;
    out.summary.final_dist_m = out.rows.empty() ? 0.0 : out.rows.back().dist_m;
    out.summary.final_soc = out.rows.empty() ? soc : out.rows.back().soc;
    out.summary.elapsed_s = Accum_s;

    double avgV = 0.0;
    for (const auto& r : out.rows) avgV += r.v_kmh;
    if (!out.rows.empty()) avgV /= (double)out.rows.size();
    out.summary.avg_speed_kmh = avgV;
    out.summary.finished = out.summary.final_dist_m >= race.total_distance;

    return out;
}
