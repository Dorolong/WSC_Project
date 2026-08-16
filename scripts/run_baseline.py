"""기준선 측정 - 현재 규칙 기반 정책의 진짜 실력.

지금까지 Optuna 는 시드 1~5 로 탐색하고 **같은 1~5 로 채점**했다(in-sample).
검증 전용 시드로 처음 재보는 것이다. DP 로 만든 표가 나중에 이보다
나은지 판단하려면 이 숫자가 먼저 있어야 한다.
"""
import io, json, os, sys, time
from datetime import datetime

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from scripts.main import build_objective, evaluate_policy, WEATHER_SEEDS_VALID
from mpc.mpc_controller import mpc_default_params

N_SEEDS = int(os.environ.get("WSC_BASELINE_SEEDS", "10"))
OUT = os.path.join("outputs", "reports", "baseline.json")

def main():
    t0 = time.time()
    objective, ctx = build_objective()
    seeds = WEATHER_SEEDS_VALID[:N_SEEDS]
    starts = [
        {"name": "정상",      "soc": 1.00, "delay_h": 0.0},
        {"name": "SOC 70%",   "soc": 0.70, "delay_h": 0.0},
        {"name": "2시간 지연", "soc": 1.00, "delay_h": 2.0},
    ]
    print(f"기준선 측정: 검증시드 {len(seeds)}개 x 출발상태 {len(starts)}개 "
          f"= {len(seeds)*len(starts)}회 (1회 약 45초)\n", flush=True)
    res = evaluate_policy(mpc_default_params, ctx, seeds=seeds, start_states=starts)

    payload = {
        "정책": "규칙기반 mpc_default_params",
        "측정일": datetime.now().isoformat(timespec="seconds"),
        "검증시드": seeds,
        "출발상태": [s["name"] for s in starts],
        "완주율": res["완주율"],
        "평균속도": res["평균속도"],
        "최저SOC": res["최저SOC"],
        "도달률": res["도달률"],
        "runs": res["runs"],
        "소요초": round(time.time() - t0, 1),
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    io.open(OUT, "w", encoding="utf-8").write(
        json.dumps(payload, ensure_ascii=False, indent=2))

    print(f"\n{'='*58}\n기준선 결과")
    print(f"  완주율   {res['완주율']*100:.0f}%  ({len(res['runs'])}회 중 "
          f"{sum(r['완주'] for r in res['runs'])}회)")
    if res["평균속도"]:
        print(f"  평균속도 {res['평균속도']['평균']:.1f} km/h "
              f"(최소 {res['평균속도']['최소']:.1f})")
        print(f"  최저SOC  {res['최저SOC']['최소']:.3f}")
    print(f"  도달률   평균 {res['도달률']['평균']:.3f} · "
          f"최소 {res['도달률']['최소']:.3f}")
    print(f"  소요 {payload['소요초']:.0f}초 -> {OUT}")

    # 출발상태별 집계 - 어느 상태에서 무너지는지가 표의 필요성을 보여준다
    print(f"\n{'출발상태':<12}{'완주율':>8}{'평균 도달률':>12}")
    print("─" * 34)
    for st in starts:
        rows = [r for r in res["runs"] if r["출발"] == st["name"]]
        fr = sum(r["완주"] for r in rows) / len(rows)
        ar = sum(r["도달률"] for r in rows) / len(rows)
        print(f"{st['name']:<12}{fr*100:>7.0f}%{ar:>12.3f}")

if __name__ == "__main__":
    main()
