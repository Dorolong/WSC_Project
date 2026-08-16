"""Diagnose whether the 0% baseline finish rate is policy or measurement noise."""

from __future__ import annotations

import argparse
import copy
import io
import json
import os
import re
import sys
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from Functions.Vehicle_Function import run_simulation
from mpc.mpc_controller import mpc_default_params
from scripts.main import (
    WEATHER_SEEDS_TRAIN,
    WEATHER_SEEDS_VALID,
    build_objective,
    evaluate_policy,
)


REPORT_DIR = Path("outputs") / "reports"
BASELINE_PATH = REPORT_DIR / "baseline.json"
DIAG_PATH = REPORT_DIR / "diagnose_baseline.json"
TRACE_WORST = REPORT_DIR / "trace_worst.csv"
TRACE_BEST = REPORT_DIR / "trace_best.csv"

K_FINISHED = "\uc644\uc8fc"
K_FINISH_RATE = "\uc644\uc8fc\uc728"
K_REACH = "\ub3c4\ub2ec\ub960"
K_AVG_SPEED = "\ud3c9\uade0\uc18d\ub3c4"
K_MIN_SOC = "\ucd5c\uc800SOC"
K_START = "\ucd9c\ubc1c"
K_REASON = "\uc885\ub8cc\uc0ac\uc720"
K_VALID_SEEDS = "\uac80\uc99d\uc2dc\ub4dc"

START_NORMAL = "\uc815\uc0c1"
START_DELAYED = "2\uc2dc\uac04 \uc9c0\uc5f0"

LABEL_TRAIN = "\ud0d0\uc0c9"
LABEL_VALID = "\uac80\uc99d"
LABEL_DEFAULT = "\uae30\ubcf8\uac12"
LABEL_TUNED = "\ud29c\ub2dd\uac12"

U_AVG = "\ud3c9\uade0"
U_MIN = "\ucd5c\uc18c"
U_MAX = "\ucd5c\ub300"

DIAG_START_STATES = [
    {"name": START_NORMAL, "soc": 1.00, "delay_h": 0.0},
    {"name": "SOC 70%", "soc": 0.70, "delay_h": 0.0},
    {"name": START_DELAYED, "soc": 1.00, "delay_h": 2.0},
]


class Tee:
    def __init__(self, *streams):
        self.streams = streams

    def write(self, data):
        for stream in self.streams:
            stream.write(data)
        self.flush()
        return len(data)

    def flush(self):
        for stream in self.streams:
            stream.flush()


def say(*args):
    print(*args, flush=True)


def scan_encoding() -> int:
    bad = re.compile(r"[\u3130-\u318f\u4e00-\u9fff]")
    hits = []
    for path in Path(".").rglob("*.py"):
        if any(part in {".git", ".venv", "__pycache__"} for part in path.parts):
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for line_no, line in enumerate(text.splitlines(), 1):
            if bad.search(line):
                hits.append((path, line_no, line.strip()[:90]))
    for path, line_no, snippet in hits:
        say(f"{path}:{line_no}: {snippet}")
    say(f"encoding_scan_hits={len(hits)}")
    return 1 if hits else 0


def load_json(path: Path):
    with io.open(path, encoding="utf-8") as f:
        return json.load(f)


def summarize_runs(runs):
    finished = [r for r in runs if r[K_FINISHED]]
    ratios = [r[K_REACH] for r in runs]
    speeds = [r[K_AVG_SPEED] for r in finished]
    socs = [r[K_MIN_SOC] for r in finished]
    return {
        "runs": runs,
        K_FINISH_RATE: len(finished) / len(runs) if runs else 0.0,
        K_AVG_SPEED: {
            U_AVG: sum(speeds) / len(speeds),
            U_MIN: min(speeds),
            U_MAX: max(speeds),
        } if speeds else None,
        K_MIN_SOC: {
            U_AVG: sum(socs) / len(socs),
            U_MIN: min(socs),
            U_MAX: max(socs),
        } if socs else None,
        K_REACH: {
            U_AVG: sum(ratios) / len(ratios),
            U_MIN: min(ratios),
            U_MAX: max(ratios),
        } if ratios else None,
    }


def compact_summary(result):
    if not result:
        return None
    return {
        K_FINISH_RATE: result[K_FINISH_RATE],
        K_AVG_SPEED: result[K_AVG_SPEED],
        K_MIN_SOC: result[K_MIN_SOC],
        K_REACH: result[K_REACH],
    }


def load_tuned_params():
    try:
        from mpc.mpc_controller import mpc_tuned_params
    except ImportError:
        return None, "mpc_tuned_params missing"
    except Exception as exc:
        return None, f"mpc_tuned_params import failed: {exc}"
    return dict(mpc_tuned_params), None


def run_one(params, context, seed, start_state, debug_counts=None):
    cfg = copy.deepcopy(context["cfg"])
    cfg.simpara.soc = start_state["soc"]
    cfg.simpara.Accum_s = cfg.simpara.Accum_s + start_state["delay_h"] * 3600.0
    env_dict = context["make_env_dict"](seed)
    run_params = {**params}
    if debug_counts is not None:
        run_params["__debug_counts"] = debug_counts
    return run_simulation(
        {**mpc_default_params, **run_params},
        context["route_np"],
        env_dict,
        context["dist_vals"],
        context["nearest_map"],
        context["rad_max"],
        context["light_dists"],
        context["light_types"],
        context["speed_limit_dists"],
        context["speed_limit_vals"],
        cfg,
        progress_cb=None,
    )


def trace_run(params, context, run_meta, out_path):
    start = next(s for s in DIAG_START_STATES if s["name"] == run_meta[K_START])
    debug_counts = {}
    df, reason = run_one(params, context, run_meta["seed"], start, debug_counts)
    df.to_csv(out_path, index=False)
    soc_cutoff = params.get("soc_cutoff", mpc_default_params.get("soc_cutoff", 0.108))
    collapse = df[df["soc"] <= soc_cutoff]
    hard = df[df["soc"] <= context["cfg"].simpara.soc_hard_stop]
    return {
        "seed": run_meta["seed"],
        K_START: run_meta[K_START],
        K_REASON: reason,
        "rows": int(len(df)),
        "max_dist_m": float(df["dist"].max()),
        "min_soc": float(df["soc"].min()),
        "soc_cutoff": float(soc_cutoff),
        "soc_hard_stop": float(context["cfg"].simpara.soc_hard_stop),
        "soc_cutoff_hits": int(debug_counts.get("soc_cutoff_hits", 0)),
        "cutoff_cross_dist_m": float(collapse.iloc[0]["dist"]) if len(collapse) else None,
        "hard_stop_cross_dist_m": float(hard.iloc[0]["dist"]) if len(hard) else None,
        "csv": str(out_path),
    }


def print_policy_table(results):
    say("\n[train seed vs validation seed] x [default vs tuned]")
    say(f"{'seed':<12}{'policy':<12}{'finish':>9}{'reach avg':>12}{'reach min':>12}{'note':>22}")
    say("-" * 79)
    for seed_name in (LABEL_TRAIN, LABEL_VALID):
        for policy_name in (LABEL_DEFAULT, LABEL_TUNED):
            cell = results.get(seed_name, {}).get(policy_name)
            if cell and cell.get("result"):
                result = cell["result"]
                say(
                    f"{seed_name:<12}{policy_name:<12}{result[K_FINISH_RATE]*100:>8.1f}%"
                    f"{result[K_REACH][U_AVG]:>12.3f}"
                    f"{result[K_REACH][U_MIN]:>12.3f}{'':>22}"
                )
            else:
                reason = cell.get("reason") if cell else None
                reason = reason or "not run"
                say(f"{seed_name:<12}{policy_name:<12}{'-':>9}{'-':>12}{'-':>12}{reason:>22}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--scan-encoding", action="store_true")
    args = parser.parse_args()
    if args.scan_encoding:
        return scan_encoding()

    REPORT_DIR.mkdir(parents=True, exist_ok=True)
    log_handle = io.open(REPORT_DIR / "diagnose.log", "w", encoding="utf-8", newline="\n")
    original_stdout = sys.stdout
    original_stderr = sys.stderr
    sys.stdout = Tee(original_stdout, log_handle)
    sys.stderr = Tee(original_stderr, log_handle)
    t0 = time.time()
    objective, context = build_objective()
    del objective

    baseline = load_json(BASELINE_PATH)
    baseline_runs = baseline["runs"]
    sorted_runs = sorted(baseline_runs, key=lambda r: r[K_REACH])
    say("[baseline sorted by reach ratio]")
    for r in sorted_runs:
        say(
            f"  seed {r['seed']:>3} | {r[K_START]:<9} | "
            f"reach {r[K_REACH]:.3f} | min_soc {r[K_MIN_SOC]:.3f} | reason {r[K_REASON]}"
        )

    tuned_params, tuned_reason = load_tuned_params()
    results = {
        LABEL_TRAIN: {},
        LABEL_VALID: {
            LABEL_DEFAULT: {"result": summarize_runs(baseline_runs), "source": str(BASELINE_PATH)},
        },
    }

    say("\n[train seeds default: 15 runs]")
    train_default = evaluate_policy(
        mpc_default_params,
        context,
        seeds=WEATHER_SEEDS_TRAIN,
        start_states=DIAG_START_STATES,
        verbose=True,
        allow_train_seeds=True,
    )
    results[LABEL_TRAIN][LABEL_DEFAULT] = {"result": train_default}

    if tuned_params:
        say("\n[train seeds tuned: 15 runs]")
        train_tuned = evaluate_policy(
            tuned_params,
            context,
            seeds=WEATHER_SEEDS_TRAIN,
            start_states=DIAG_START_STATES,
            verbose=True,
            allow_train_seeds=True,
        )
        results[LABEL_TRAIN][LABEL_TUNED] = {"result": train_tuned}

        say("\n[validation seeds tuned: 30 runs]")
        valid_tuned = evaluate_policy(
            tuned_params,
            context,
            seeds=WEATHER_SEEDS_VALID[:10],
            start_states=DIAG_START_STATES,
            verbose=True,
        )
        results[LABEL_VALID][LABEL_TUNED] = {"result": valid_tuned}
    else:
        results[LABEL_TRAIN][LABEL_TUNED] = {"result": None, "reason": tuned_reason}
        results[LABEL_VALID][LABEL_TUNED] = {"result": None, "reason": tuned_reason}

    worst = sorted_runs[0]
    best = sorted_runs[-1]
    say("\n[trace reproduction]")
    worst_trace = trace_run(mpc_default_params, context, worst, TRACE_WORST)
    best_trace = trace_run(mpc_default_params, context, best, TRACE_BEST)
    say(f"  worst -> {TRACE_WORST} cutoff_dist={worst_trace['cutoff_cross_dist_m']}")
    say(f"  best  -> {TRACE_BEST} cutoff_dist={best_trace['cutoff_cross_dist_m']}")

    train_debug_counts = {
        f"{row['seed']}:{row[K_START]}": int(row.get("soc_cutoff_hits", 0))
        for row in train_default["runs"]
    }

    payload = {
        "generated_at": datetime.now().isoformat(timespec="seconds"),
        "baseline_source": str(BASELINE_PATH),
        "train_seeds": WEATHER_SEEDS_TRAIN,
        "valid_seeds_reused": baseline.get(K_VALID_SEEDS),
        "start_states": [s["name"] for s in DIAG_START_STATES],
        "tuned_params_status": tuned_reason or "mpc_tuned_params used",
        "policy_table": {
            seed_name: {
                policy_name: {
                    "summary": compact_summary(cell.get("result")),
                    "reason": cell.get("reason"),
                    "source": cell.get("source"),
                }
                for policy_name, cell in row.items()
            }
            for seed_name, row in results.items()
        },
        "baseline_sorted_by_distance_ratio": sorted_runs,
        "trace": {
            "worst": worst_trace,
            "best": best_trace,
        },
        "soc_cutoff_hits_by_train_seed_run": train_debug_counts,
        "soc_cutoff_hits_train_total": sum(train_debug_counts.values()),
        "soc_cutoff_hits_trace": {
            "worst": worst_trace["soc_cutoff_hits"],
            "best": best_trace["soc_cutoff_hits"],
        },
        "elapsed_seconds": round(time.time() - t0, 1),
    }
    io.open(DIAG_PATH, "w", encoding="utf-8").write(json.dumps(payload, ensure_ascii=False, indent=2))

    print_policy_table(results)
    say(f"\nsoc_cutoff_hits_train_total={payload['soc_cutoff_hits_train_total']}")
    say(f"soc_cutoff_hits_trace_worst={worst_trace['soc_cutoff_hits']}")
    say(f"soc_cutoff_hits_trace_best={best_trace['soc_cutoff_hits']}")
    say(f"elapsed_seconds={payload['elapsed_seconds']}")
    say(f"wrote {DIAG_PATH}")
    sys.stdout = original_stdout
    sys.stderr = original_stderr
    log_handle.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
