// Configs.Vehicle_Params.build_default_cfg() 대응
#include "types.h"

VehicleConfig makeDefaultVehicleConfig() {
    VehicleConfig cfg; // 각 struct의 in-class 기본값 사용 (Vehicle_Params.py 기본값과 동일)

    cfg.pack.recompute();
    cfg.drive.recompute();

    // 2025 Control Stop (Configs/Vehicle_Params.py RaceConfig 기본값)
    // dist_m, 이름, open_hour, close_hour [h, 8/23 00:00 기준]
    cfg.race.control_stops = {
        {322000,  "CS1", 35,  41},
        {631000,  "CS2", 39,  62},
        {988000,  "CS3", 58,  83},
        {1212300, "CS4", 61,  87},
        {1496000, "CS5", 80,  106.5},
        {1694000, "CS6", 83,  110},
        {2181000, "CS7", 88,  133},
        {2434000, "CS8", 106, 137},
        {2720500, "CS9", 110, 157},
    };

    return cfg;
}
