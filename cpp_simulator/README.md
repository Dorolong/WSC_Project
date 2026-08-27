# WSC 주행 프로파일 시뮬레이터 (C++)

여러 속도 전략으로 3,038km 전 구간을 시뮬레이션해서, 전략별로
**구간마다 필요한 출력·배터리 용량 변화**를 CSV로 뽑아내는 도구.
배터리/모터 용량을 정할 때 "이 속도 전략을 쓰면 배터리가 얼마나
필요한가"를 보기 위한 것 — 실제 레이스 당일 쓸 최종 정책을 만드는
도구가 아니라 **설계 단계 사이징용**이다.

기존에 엑셀로 직접 만든 주행 프로파일(속도를 손으로 채워 넣던 방식)의
문제 — "이 속도가 맞는지 알 방법이 없다" — 을 해결하려고, 자동으로
속도를 결정하는 로직(속도 전략)을 갖춘 시뮬레이터로 다시 만든 것.

## 무엇을 그대로 가져왔나

파이썬 프로젝트(WSC_Project, `main` 브랜치)의 `Functions/Vehicle_Function.py`
`Configs/Vehicle_Params.py` `mpc/mpc_controller.py`를 C++로 그대로
포팅했다. 수식이 다르게 나오면 여기가 아니라 원본 계수가 바뀐 게
먼저인지 확인할 것.

| 파이썬 | C++ | 내용 |
|---|---|---|
| `Configs/Vehicle_Params.py` | `src/types.h`, `src/config.cpp` | 차량 제원, 레이스 규정 |
| `Functions/read_path()` | `src/route.cpp` | 경사도, 오르막/내리막 판정 |
| `Functions/cal_drive_res()` 등 | `src/physics.cpp` | 주행저항, SOC 업데이트, 모터 디레이팅 |
| `Functions/`의 나머지 | `src/race_logic.cpp` | 날짜처리, Control Stop, 신호등, lookahead |
| `mpc/mpc_controller.py` | `src/strategy.cpp` (`ruleBasedSpeed`) | 규칙기반 속도전략(LV1~5,8) |
| `Functions/run_simulation()` | `src/simulation.cpp` | 전 구간 루프 |
| (신규) | `src/strategy.cpp` (`constantSpeed`) | 상수속도 전략(사이징용) |

## 뺀 것

- 웹앱/서버/Optuna 등 UI·튜닝 관련 코드는 애초에 이식하지 않았다.
- 파이썬 쪽 문서(`README.md`/`progress/`/`instructions/` 등)도 없다 —
  이 브랜치는 목적이 다른 독립 개발 라인이라(사이징용 vs 레이스용
  정책 탐색용) 그대로 들고 있을 이유가 없었다.

## 논의가 필요한 부분 — "제약들"

`race_logic.cpp`에 파이썬 원본의 제약을 전부 그대로 옮겨놨는데,
**사이징 용도로는 전부 필요한 게 아닐 수 있다.** 어떤 걸 남기고 끌지는
써보면서 정할 것:

| 제약 | 위치 | 사이징에 필요한가? |
|---|---|---|
| Control Stop 마감시각 초과 시 실격 | `controlStopHandler` | 논의 필요 — 배터리 용량만 보려면 굳이 실격 처리할 필요 없을 수도 |
| 구간(CS~CS) 평균속도 60km/h 미달 시 실격 | 〃 | 〃 (상수속도 60km/h 전략이 이것 때문에 탈락함 — 위 실행결과 참고) |
| 27일 제한기간 초과 시 종료 | `calendarHandler` | 사이징 목적이면 "제한시간 내 완주 가능한 속도가 몇인가"를 보는 데 오히려 유용할 수 있음 |
| 야간(17시~다음날 8시) 주행 금지 | 〃 | 실제 레이스 규정, 유지가 맞을 듯 |
| 신호등/횡단보도 대기시간 | `lightArrive` | 영향 작음(15초/10초), 있어도 무방 |
| SOC 하한(10%) 도달 시 종료 | `simulation.cpp` | 사이징의 핵심 지표라 유지해야 함 |

지금은 전부 켜져 있다. 끄고 싶은 게 있으면 해당 함수 호출부에서
조건을 스킵하면 된다 — 구조상 각 제약이 독립 함수라 하나씩 껐다 켰다
하기 쉽다.

## 빌드 (Visual Studio)

CMake 기반이라 Visual Studio 2019/2022에서 **"폴더 열기"(Open Folder)**로
`cpp_simulator/` 폴더를 열면 `CMakeLists.txt`를 자동 인식한다.

1. Visual Studio 실행 → 파일 → 열기 → 폴더 → `cpp_simulator/` 선택
2. 자동으로 CMake 캐시 생성됨 (우측 솔루션 탐색기에 `CMakeLists.txt` 트리 표시)
3. 상단 실행 대상에서 `wsc_sim.exe` 선택 후 F5

**작업 디렉터리 주의**: `main.cpp`가 상대경로 `data/`, `outputs/`를 쓴다.
VS가 기본으로 잡는 실행 작업 디렉터리가 `cpp_simulator/`가 아니면
`data/2027_BWSC_TRACK.csv`를 못 찾는다 — CMakeSettings.json이나
프로젝트 속성의 "작업 디렉터리"를 `${projectDir}`(=`cpp_simulator/`)로
맞출 것. 또는 실행 시 인자로 절대경로를 넘겨도 된다:
`wsc_sim.exe "C:\...\cpp_simulator\data" "C:\...\cpp_simulator\outputs"`

### 명령줄(리눅스/맥/터미널)에서 빌드하려면

```bash
cd cpp_simulator
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make            # 또는 cmake --build .
./wsc_sim ../data ../outputs
```

## 실행 결과 (동작 확인 완료, 2026-08-27)

```
규칙기반     미완주   76.6 km/h  elapsed  120.0 h  final SOC 0.123  27일 제한기간 초과
상수_60kmh   미완주   59.9 km/h  elapsed    5.9 h  final SOC 1.000  CS1 구간 평균속도(60km/h) 미달
상수_70kmh   미완주   69.6 km/h  elapsed  120.0 h  final SOC 0.519  27일 제한기간 초과
상수_80kmh   미완주   79.3 km/h  elapsed   26.9 h  final SOC 0.100  배터리 SOC 하한 도달
상수_90kmh   미완주   88.4 km/h  elapsed    3.8 h  final SOC 0.100  배터리 SOC 하한 도달
```

규칙기반 전략이 미완주로 나오는 건 파이썬 원본의 최근 기준선 진단
(검증시드 완주율 0%)과 같은 방향이라, 포팅이 원본과 일치하게 됐다는
신호로 보고 있다. 다만 이 숫자 자체가 "맞는 정책"이라는 뜻은 아니다 —
지금 목적은 정책 검증이 아니라 사이징이다.

## 출력 CSV 컬럼

`outputs/<전략명>.csv`에 구간(포인트)마다 한 줄:

```
dist_m, lat, lon, ele_m, slope, DY, HR, elapsed_s,
v_kmh, v_ms, accel_ms2,
F_aero_N, F_roll_N, F_slope_N, F_acc_N,          # 힘 [N]
P_aero_W, P_roll_W, P_slope_W, P_acc_W,          # 각 저항의 소요전력 [W] (=F*v)
P_mech_total_W,                                   # 순수 기계적 요구출력 [W]
P_drive_or_regen_W,                                # 구동계 효율 반영 후 (회생이면 음수)
P_batt_W, P_gen_W, P_net_W,                        # 배터리 전력 / 발전량 / 순전력
soc, battery_capacity_Wh, V_terminal
```

`battery_capacity_Wh = soc * pack.HV_Energy` — 배터리 용량 사이징에
바로 쓸 수 있는 절대값(Wh)이다.

## 아직 안 된 것 / 다음 할 일

- 전략은 지금 2종류(규칙기반, 상수속도)뿐. 새 전략 추가는
  `src/strategy.h`/`strategy.cpp`에 함수 하나 추가하고 `main.cpp`의
  전략 목록에 등록하면 된다.
- 열(온도) 모델 없음 — 파이썬 원본도 아직 없다(README `main` 브랜치
  3.4절 참고).
- 코스팅/회생제동 캡 미구현 — `route.cpp`의 `is_downhill`/`is_uphill`
  필드는 계산은 해뒀지만 시뮬레이션 루프가 아직 안 씀(파이썬 원본도
  동일 상태).
- 단위테스트 없음 — 지금은 파이썬 원본과 나란히 코드 읽어서 대조
  검증한 수준. 값 하나씩 파이썬 쪽과 비교하는 회귀테스트를 추가하면
  좋을 것.
