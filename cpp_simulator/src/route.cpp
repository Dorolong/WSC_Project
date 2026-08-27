#include "route.h"

#include <cmath>
#include <algorithm>

std::vector<RoutePoint> buildRoute(const std::vector<RawRoutePoint>& raw, double Crr) {
    const size_t n = raw.size();
    std::vector<RoutePoint> route(n);

    // 1) 거리/고도 변화량, 경사도 (Vehicle_Function.read_path)
    std::vector<double> deltaDist(n, 1.0); // index 0은 python처럼 1로 채움(0번 나눗셈 방지)
    std::vector<double> deltaEle(n, 0.0);

    for (size_t i = 0; i < n; ++i) {
        route[i].dist_m = raw[i].dist_m;
        route[i].lat = raw[i].lat;
        route[i].lon = raw[i].lon;
        route[i].ele = raw[i].ele;

        if (i > 0) {
            deltaDist[i] = raw[i].dist_m - raw[i - 1].dist_m;
            deltaEle[i] = raw[i].ele - raw[i - 1].ele;
        }

        double slope;
        if (deltaDist[i] == 0.0) {
            slope = 0.0; // 파이썬: delta_dist==0 -> NaN -> fillna(0)
        } else {
            slope = deltaEle[i] / deltaDist[i];
        }
        // 10% 내외 클리핑
        slope = std::max(-0.1, std::min(0.1, slope));
        route[i].slope = slope;
        route[i].theta = std::atan(slope);
    }

    // 2) 500m 이동평균 (오르막/내리막 판정용, is_downhill/is_uphill은 현재
    //    시뮬레이션 루프가 참조하지 않는 미사용 필드 - README 4장 "코스팅" 항목 참고)
    std::vector<double> sortedDelta(deltaDist.begin(), deltaDist.end());
    std::nth_element(sortedDelta.begin(), sortedDelta.begin() + sortedDelta.size() / 2, sortedDelta.end());
    double medianDelta = sortedDelta[sortedDelta.size() / 2];
    if (medianDelta <= 0.0) medianDelta = 20.0; // 방어적 기본값

    int windowPts = std::max(1, (int)std::lround(500.0 / medianDelta));
    int half = windowPts / 2;

    for (size_t i = 0; i < n; ++i) {
        long long lo = std::max<long long>(0, (long long)i - half);
        long long hi = std::min<long long>((long long)n - 1, (long long)i + (windowPts - 1 - half));
        double sum = 0.0;
        int cnt = 0;
        for (long long k = lo; k <= hi; ++k) {
            sum += route[k].slope;
            ++cnt;
        }
        route[i].slope_smooth = (cnt > 0) ? (sum / cnt) : route[i].slope;
    }

    // 3) 경사 임계값 판정: Crr*cos(theta)+sin(theta) ~= Crr + slope (소각 근사)
    const double threshold = 0.003;
    for (size_t i = 0; i < n; ++i) {
        double decisionCoeff = route[i].slope_smooth + Crr;
        route[i].is_downhill = decisionCoeff < -threshold;
        route[i].is_uphill = decisionCoeff > threshold;
    }

    return route;
}
