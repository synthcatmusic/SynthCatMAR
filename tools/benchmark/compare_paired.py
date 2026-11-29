"""Same-runner ABBA comparison of two identical benchmark matrices."""
import argparse
import csv
import json
import math
import statistics
import subprocess
from pathlib import Path

KEY = ("suite", "mode", "rate_hz", "block_or_fft", "factor", "model")
METRICS = ("mean_us", "p50_us", "p95_us", "max_us", "mean_budget_pct",
           "max_budget_pct", "over_budget", "checksum")
BASELINE = "20a1d9a81122026bcb7d31856eb951ea3a0bf111"


def load(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    data = {}
    for row in rows:
        key = tuple(row[k] for k in KEY)
        if key in data:
            raise ValueError(f"Duplicate case {key}")
        values = {k: float(row[k]) for k in METRICS}
        if not all(math.isfinite(v) for v in values.values()):
            raise ValueError(f"Invalid numerical result {key}")
        if any(values[k] < 0 for k in METRICS if k != "checksum"):
            raise ValueError(f"Negative timing/count {key}")
        if values["mean_us"] <= 0:
            raise ValueError(f"Invalid mean timing {key}")
        data[key] = values
    if len(data) != 396:
        raise ValueError(f"Expected 396 unique cases, got {len(data)}")
    return data


def run(executable, stem, directory):
    path = directory / (stem + ".csv")
    with path.open("wb") as out, (directory / (stem + ".stderr.txt")).open("wb") as err:
        subprocess.run([str(executable.resolve())], stdout=out, stderr=err,
                       check=True, timeout=300)
    return load(path)


def compare(a, b):
    if any(set(data) != set(a[0]) for data in a + b):
        raise ValueError("Benchmark case sets differ")
    rows = []
    for key in a[0]:
        row = dict(zip(KEY, key))
        for metric in METRICS:
            av = [d[key][metric] for d in a]
            bv = [d[key][metric] for d in b]
            row["base_" + metric] = statistics.median(av)
            row["candidate_" + metric] = statistics.median(bv)
        row["mean_ratio"] = row["candidate_mean_us"] / row["base_mean_us"]
        row["base_worst_max_budget_pct"] = max(d[key]["max_budget_pct"] for d in a)
        row["candidate_worst_max_budget_pct"] = max(d[key]["max_budget_pct"] for d in b)
        row["base_over_budget_total"] = sum(d[key]["over_budget"] for d in a)
        row["candidate_over_budget_total"] = sum(d[key]["over_budget"] for d in b)
        row["checksum_delta"] = row["candidate_checksum"] - row["base_checksum"]
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    a, b = [], []
    for label, exe, target in (("A1", args.baseline, a), ("B1", args.candidate, b),
                               ("B2", args.candidate, b), ("A2", args.baseline, a)):
        print("Running", label, flush=True)
        target.append(run(exe, label, args.output))
    rows = compare(a, b)
    with (args.output / "comparison.csv").open("w", encoding="utf-8", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    summary = {}
    for suite in ("saturation", "analysis"):
        selected = [r for r in rows if r["suite"] == suite]
        summary[suite] = {
            "cases": len(selected),
            "median_case_mean_ratio": statistics.median(r["mean_ratio"] for r in selected),
            "cases_faster": sum(r["mean_ratio"] < 1 for r in selected),
            "cases_slower": sum(r["mean_ratio"] > 1 for r in selected),
            "baseline_observations_over_budget": sum(r["base_over_budget_total"] for r in selected),
            "candidate_observations_over_budget": sum(r["candidate_over_budget_total"] for r in selected),
        }
    # Explicit JSON avoids PowerShell's previous column truncation.
    worst = sorted(rows, key=lambda r: r["candidate_mean_budget_pct"], reverse=True)[:12]
    fields = (*KEY, "base_mean_budget_pct", "candidate_mean_budget_pct",
              "base_worst_max_budget_pct", "candidate_worst_max_budget_pct", "mean_ratio")
    summary["highest_candidate_load"] = [{k: row[k] for k in fields} for row in worst]
    summary["baseline_sha"] = BASELINE
    (args.output / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary, indent=2), flush=True)


if __name__ == "__main__":
    main()
