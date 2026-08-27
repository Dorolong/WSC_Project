#include "race_logic.h"
#include "physics.h"

#include <cmath>
#include <algorithm>
#include <limits>

static const double PI = 3.14159265358979323846;
static double toRad(double deg) { return deg * PI / 180.0; }
static double toDeg(double rad) { return rad * 180.0 / PI; }

// ============ 날짜/시간 ============

CalendarResult calendarHandler(double Accum_s) {
    CalendarResult r;
    double total_s = 8 * 3600.0 + Accum_s;
    int DY = 23 + (int)std::floor(total_s / 86400.0);
    int HR = (int)std::floor(std::fmod(total_s, 86400.0) / 3600.0);

    if (HR < 8 || HR >= 17) {
        int next_day = (HR < 8) ? (DY - 23) : (DY - 23 + 1);
        r.action = CalAction::ResetGo;
        r.Accum_s = next_day * 86400.0;
        return r;
    }

    if (DY > 27) {
        r.action = CalAction::Stop;
        r.reason = "27\xec\x9d\xbc \xec\xa0\x9c\xed\x95\x9c\xea\xb8\xb0\xea\xb0\x84 \xec\xb4\x88\xea\xb3\xbc"; // "27일 제한기간 초과"
        return r;
    }

    r.action = CalAction::Go;
    r.Accum_s = Accum_s;
    r.DY = DY;
    r.HR = HR;
    r.total_s = total_s;
    return r;
}

double drivableHoursUntil(int DY, int HR, double target_h) {
    int target_DY = 23 + (int)std::floor(target_h / 24.0);
    double target_HR = std::fmod(target_h, 24.0);
    if (target_HR < 0) target_HR += 24.0;

    if (target_DY < DY) return 0.0;
    if (target_DY == DY) {
        return std::max(0.0, std::min(target_HR, 17.0) - std::max((double)HR, 8.0));
    }

    double today_left = std::max(0.0, 17.0 - std::max((double)HR, 8.0));
    double full_days = std::max(0.0, (double)(target_DY - DY - 1));
    double last_day_hours = std::max(0.0, std::min(target_HR, 17.0) - 8.0);

    return today_left + full_days * 9.0 + last_day_hours;
}

double secondsUntilDriveWindowEnd(double Accum_s) {
    double total_s = 8 * 3600.0 + Accum_s;
    double day_offset = std::floor(total_s / 86400.0);
    double day_end_s = day_offset * 86400.0 + 17 * 3600.0;
    return std::max(0.0, day_end_s - total_s);
}

// ============ 날씨/지형 lookahead ============

double nearestStationDist(double dist_m, const std::vector<double>& stationDists) {
    if (stationDists.empty()) return dist_m;
    auto it = std::lower_bound(stationDists.begin(), stationDists.end(), dist_m);
    if (it == stationDists.begin()) return *it;
    if (it == stationDists.end()) return stationDists.back();
    double hi = *it;
    double lo = *(it - 1);
    return (std::fabs(dist_m - lo) <= std::fabs(hi - dist_m)) ? lo : hi;
}

bool getEnvRow(double stationDist, int DY, int HR, const EnvMap& envMap, EnvRow* out) {
    auto key = EnvKey{(long long)std::llround(stationDist), DY, HR};
    auto it = envMap.find(key);
    if (it == envMap.end()) return false;
    if (out) *out = it->second;
    return true;
}

EnvRow getEnvRowWithFallback(double stationDist, int DY, int HR,
                              double fallbackGenRatio, double fallbackGenRatioStd,
                              double fallbackWindSpeed, double fallbackWindDir,
                              double radMax, const EnvMap& envMap) {
    EnvRow row;
    if (getEnvRow(stationDist, DY, HR, envMap, &row)) return row;

    int baseHour = DY * 24 + HR;
    const int offsets[4] = {-1, 1, -2, 2};
    for (int off : offsets) {
        int candHour = baseHour + off;
        int candDY = candHour / 24;
        int candHR = candHour % 24;
        if (candHR < 0) { candHR += 24; candDY -= 1; }
        if (getEnvRow(stationDist, candDY, candHR, envMap, &row)) return row;
    }

    row.shortwave_radiation = fallbackGenRatio * radMax;
    row.shortwave_radiation_std = fallbackGenRatioStd * radMax;
    row.wind_speed_10m = fallbackWindSpeed;
    row.wind_direction_10m = fallbackWindDir;
    row.temperature_2m = 0.0;
    return row;
}

double calRouteVector(double lat1, double lon1, double lat2, double lon2) {
    double lat1r = toRad(lat1), lat2r = toRad(lat2);
    double dlon = toRad(lon2 - lon1);
    double x = std::sin(dlon) * std::cos(lat2r);
    double y = std::cos(lat1r) * std::sin(lat2r) - std::sin(lat1r) * std::cos(lat2r) * std::cos(dlon);
    double bearing = toDeg(std::atan2(x, y));
    bearing = std::fmod(bearing + 360.0, 360.0);
    return bearing;
}

void computeLookahead(StepState& step, const SimConst& c, double& outAvgGenRatio, double& outSlopeAhead) {
    const auto& route = *c.route;
    const double totalDistance = c.cfg->race.total_distance;
    const int n = (int)route.size();

    const double target_spacing_km = 70.0;
    int N = std::max(1, (int)std::lround(step.remaining_dist_km / target_spacing_km));

    std::vector<double> genSamples = {step.gen_ratio};
    std::vector<double> weights = {1.0};

    for (int k = 1; k <= N; ++k) {
        double offset_km = step.remaining_dist_km * ((double)k / N);
        double future_dist_m = std::min(step.curr_dist + offset_km * 1000.0, totalDistance);
        double future_h = 8.0 + step.Accum_s / 3600.0 + (step.prev_v > 0 ? (offset_km / (step.prev_v * 3.6)) : 0.0);
        int future_DY = 23 + (int)std::floor(future_h / 24.0);
        int future_HR = (int)std::floor(std::fmod(future_h, 24.0));

        double future_nearest = nearestStationDist(future_dist_m, *c.stationDists);
        EnvRow row;
        double gen_ratio_k = step.gen_ratio;
        if (getEnvRow(future_nearest, future_DY, future_HR, *c.envMap, &row)) {
            gen_ratio_k = row.shortwave_radiation / c.radMax;
        }
        genSamples.push_back(gen_ratio_k);
        weights.push_back(1.0 / (k + 1));
    }

    double wsum = 0, gsum = 0;
    for (size_t i = 0; i < genSamples.size(); ++i) { gsum += genSamples[i] * weights[i]; wsum += weights[i]; }
    outAvgGenRatio = (wsum > 0) ? (gsum / wsum) : step.gen_ratio;

    const double slope_look_ahead_km = 2.0;
    double future_slope_dist_m = std::min(step.curr_dist + slope_look_ahead_km * 1000.0, totalDistance);

    // route_dist는 오름차순 정렬돼 있음 - lower_bound로 searchsorted 대체
    int idx = (int)(std::lower_bound(route.begin(), route.end(), future_slope_dist_m,
                                      [](const RoutePoint& p, double v) { return p.dist_m < v; }) - route.begin());
    idx = std::min(idx, n - 1);

    if (idx > step.route_idx) {
        double sum = 0;
        int cnt = 0;
        for (int k = step.route_idx; k <= idx; ++k) { sum += route[k].slope; ++cnt; }
        outSlopeAhead = (cnt > 0) ? (sum / cnt) : route[idx].slope;
    } else {
        outSlopeAhead = route[idx].slope;
    }
}

void computeRequiredPace(const StepState& step, const SimConst& c,
                          double& outRequiredRacePace, double& outRequiredNextCsPace) {
    const auto& race = c.cfg->race;
    const auto& drive = c.cfg->drive;

    double remaining_race_dist_km = (race.total_distance - step.curr_dist) / 1000.0;
    double hours_to_finish = drivableHoursUntil(step.DY, step.HR, 113.0);
    outRequiredRacePace = (hours_to_finish > 0.01) ? (remaining_race_dist_km / hours_to_finish) : drive.v_max;

    double lastCsDist = race.control_stops.empty() ? race.total_distance : race.control_stops.back().dist_m;
    if (step.curr_dist < lastCsDist) {
        double hours_to_next_cs = drivableHoursUntil(step.DY, step.HR, step.next_cs_close_hour);
        outRequiredNextCsPace = (hours_to_next_cs > 0.01) ? (step.remaining_dist_km / hours_to_next_cs) : drive.v_max;
    } else {
        outRequiredNextCsPace = outRequiredRacePace;
    }
}

double computeSpeedLimit(double currDistKm, const SpeedLimitTable& t) {
    if (t.dist_km.empty()) return std::numeric_limits<double>::infinity();
    auto it = std::upper_bound(t.dist_km.begin(), t.dist_km.end(), currDistKm);
    long idx = (long)(it - t.dist_km.begin()) - 1;
    if (idx < 0) idx = 0;
    return t.limit_kmh[idx];
}

// ============ Control Stop ============

int csArrive(double currDist, const std::vector<ControlStop>& stops, const std::set<int>& visited) {
    for (size_t i = 0; i < stops.size(); ++i) {
        if (visited.count((int)i)) continue;
        if (std::fabs(currDist - stops[i].dist_m) < 20.0) return (int)i;
    }
    return -1;
}

double csStopTimeCal(double soc, const RaceConfig& race) {
    double compConst = race.cs_stop_max - race.cs_stop_min;
    return race.cs_stop_max - soc * compConst;
}

void csStopSimulation(double& soc, double& Accum_s, double stationDist, const SimConst& c) {
    const auto& cfg = *c.cfg;
    double dt_cs = 300.0;
    double cs_stop = csStopTimeCal(soc, cfg.race);
    double stop_time = 0.0;

    while (stop_time < cs_stop) {
        double dt_stop = std::min(dt_cs, cs_stop - stop_time);
        double total_s = 8 * 3600.0 + Accum_s;
        int DY = 23 + (int)std::floor(total_s / 86400.0);
        int HR = (int)std::floor(std::fmod(total_s, 86400.0) / 3600.0);

        EnvRow row;
        if (getEnvRow(stationDist, DY, HR, *c.envMap, &row)) {
            double P_gen_cs = genSolar(row.shortwave_radiation, cfg);
            double P_gen_cs_real = P_gen_cs * cfg.power.cs_chg_eff;
            SocUpdateResult res = updateSoc(soc, cfg.power.P_LV_chg, P_gen_cs_real, dt_stop, cfg);
            soc = res.soc_new;
        } else {
            break;
        }

        Accum_s += dt_stop;
        stop_time += dt_stop;
    }
}

CsStopResult controlStopHandler(const StepState& step, double total_s, double drive_time_s, double Accum_s,
                                 double soc, std::set<int> visitedCs, double last_cs_dist, double last_cs_time,
                                 double stationDist, const SimConst& c) {
    const auto& race = c.cfg->race;
    CsStopResult r;

    int csHit = csArrive(step.curr_dist, race.control_stops, visitedCs);
    if (csHit < 0) {
        r.action = CsAction::Go;
        return r;
    }

    visitedCs.insert(csHit);
    const ControlStop& cs = race.control_stops[csHit];

    if (total_s > cs.close_hour * 3600.0) {
        r.action = CsAction::Fail;
        r.reason = cs.name + " \xeb\xa7\x88\xea\xb0\x90\xec\x8b\x9c\xea\xb0\x81 \xec\xb4\x88\xea\xb3\xbc"; // " 마감시각 초과"
        return r;
    }

    double leg_dist_goto = (step.curr_dist - last_cs_dist) / 1000.0;
    double leg_time_hr = (drive_time_s - last_cs_time) / 3600.0;
    if (leg_time_hr > 0 && (leg_dist_goto / leg_time_hr) < race.min_leg_avg_speed) {
        r.action = CsAction::Fail;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s \xea\xb5\xac\xea\xb0\x84 \xed\x8f\x89\xea\xb7\xa0\xec\x86\x8d\xeb\x8f\x84(%.0fkm/h) \xeb\xaf\xb8\xeb\x8b\xac",
                      cs.name.c_str(), race.min_leg_avg_speed); // " 구간 평균속도(...) 미달"
        r.reason = buf;
        return r;
    }

    csStopSimulation(soc, Accum_s, stationDist, c);
    total_s = 8 * 3600.0 + Accum_s;
    int DY = 23 + (int)std::floor(total_s / 86400.0);
    int HR = (int)std::floor(std::fmod(total_s, 86400.0) / 3600.0);

    r.action = CsAction::Stop;
    r.visitedCs = visitedCs;
    r.Accum_s = Accum_s;
    r.soc = soc;
    r.DY = DY;
    r.HR = HR;
    r.total_s = total_s;
    r.last_cs_dist = step.curr_dist;
    r.last_cs_time = drive_time_s;
    return r;
}

// ============ 신호등 ============

int lightArrive(double prevDist, double currDist, const TrafficLightTable& lights, const std::set<int>& visited) {
    double prevKm = prevDist / 1000.0, currKm = currDist / 1000.0;
    double lo = std::min(prevKm, currKm), hi = std::max(prevKm, currKm);
    const double tol = 0.02;

    for (size_t i = 0; i < lights.dist_km.size(); ++i) {
        if (visited.count((int)i)) continue;
        double d = lights.dist_km[i];
        if (lo - tol <= d && d <= hi + tol) return (int)i;
    }
    return -1;
}
