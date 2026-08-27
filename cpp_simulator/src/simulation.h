// Functions.Vehicle_Function.run_simulation() 대응: 위 전부(physics.h,
// race_logic.h, strategy.h)를 묶어서 전 구간을 한 번 돈다.
#pragma once

#include <string>
#include <vector>
#include "types.h"
#include "strategy.h"

struct SimulationOutput {
    std::vector<StepResult> rows;
    SimulationSummary summary;
};

// c.cfg는 반드시 &cfg와 같은 객체를 가리켜야 한다(호출부 책임).
SimulationOutput runSimulation(const std::string& strategyName,
                                SpeedStrategyFn strategyFn, const void* strategyParams,
                                const VehicleConfig& cfg, const SimConst& c);
