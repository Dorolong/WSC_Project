// Functions.Vehicle_Function.read_path() 대응: 원본 위경도/고도 포인트에서
// 경사도·오르막/내리막 판정을 만든다.
#pragma once

#include <vector>
#include "types.h"
#include "io.h"

std::vector<RoutePoint> buildRoute(const std::vector<RawRoutePoint>& raw, double Crr);
