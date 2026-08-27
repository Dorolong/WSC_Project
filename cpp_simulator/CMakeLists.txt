cmake_minimum_required(VERSION 3.16)
project(wsc_drive_simulator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(wsc_sim
    src/main.cpp
    src/config.cpp
    src/io.cpp
    src/route.cpp
    src/physics.cpp
    src/race_logic.cpp
    src/strategy.cpp
    src/simulation.cpp
)

# 실행 파일과 같은 폴더에 outputs/를 두면 기본 상대경로(data, outputs)가 맞는다.
# 비주얼 스튜디오에서 "폴더로 열기"(Open Folder, CMake 통합) 방식으로 열면
# 자동으로 CMakeLists.txt를 인식한다. 디버그 실행 시 작업 디렉터리를
# cpp_simulator/ 로 맞출 것 (launch.vs.json 또는 프로젝트 속성에서 설정).
