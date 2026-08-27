# WSC 주행 프로파일 시뮬레이터 (C++)

이 브랜치(`cpp-simulator`)는 원래 파이썬 프로젝트(`main` 브랜치)와
**의도적으로 분리된** 별도 개발 라인이다. 목적이 다르다:

- `main`: 실전 레이스용 권장속도표(DP)를 만드는 파이썬 MPC 프로젝트
- 이 브랜치: **여러 속도 전략**으로 시뮬레이션을 돌려 구간별 요구출력·
  배터리 용량 변화를 CSV로 뽑아내는 **차량 사이징(배터리/모터 용량 결정)용
  Visual Studio C++ 프로젝트**

파이썬 쪽 문서(`README.md`/`AGENTS.md`/`CLAUDE.md`/`progress/`/
`instructions/` 등)와 소스(`Functions/`/`mpc/`/`scripts/`/`telemetry/`
등)는 여기서는 지웠다. 필요하면 `main` 브랜치에서 그대로 볼 수 있다.

## 내용물

```
cpp_simulator/
  src/     C++ 소스 (물리엔진 · 데이터 입출력 · 속도전략 · 시뮬레이션 루프)
  data/    시뮬레이션 입력 데이터 (경로 3,038km · 기상 · 속도제한 · 신호등)
  README.md   빌드 방법, 포팅 노트, 남은 작업
```

자세한 내용은 `cpp_simulator/README.md` 참고.
