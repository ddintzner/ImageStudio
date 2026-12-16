#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Judges the results of the CI speed test (imagestudio_perftest) against
# tools/perf-test/baselines.json and writes a Markdown report.
#
# The build fails when:
#   * the app crashed, hung or a step broke (smoke test);
#   * a step made the GUI thread wait for the image (the waits behind the
#     "Waiting for image operation to complete..." dialog) for longer than
#     limits.blocking_wait_ms;
#   * the GUI froze for longer than limits.freeze_ms during a step;
#   * a step got slower than its baseline by more than both
#     limits.slower_ratio and limits.slower_min_ms.
#
# Photoshop's times for the same steps (photoshop/speed-test.jsx, saved as
# photoshop/photoshop-targets.json) are shown next to ours as targets. They
# don't fail the build: they come from another machine.
#
# Usage: compare.py results.json [--baselines baselines.json]
#                    [--photoshop photoshop-targets.json]
#                    [--summary report.md] [--new-baselines out.json]

import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

DEFAULT_LIMITS = {
    "blocking_wait_ms": 250,
    "freeze_ms": 500,
    "slower_ratio": 1.5,
    "slower_min_ms": 150,
}


def load(path, default=None):
    try:
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def judge(results, baselines):
    limits = dict(DEFAULT_LIMITS)
    limits.update((baselines or {}).get("limits", {}))
    base_steps = (baselines or {}).get("steps", {})
    # photo_* baselines only count for the same kind of photo (the real one
    # or the generated stand-in): their times differ
    photo_source = ((results or {}).get("photo") or {}).get("source")
    base_photo_source = (baselines or {}).get("photo_source")
    photo_comparable = photo_source is not None and photo_source == base_photo_source
    problems = []
    rows = []

    if results is None:
        return ["No results: the app did not start the speed test (did Python scripting load?)."], rows, limits

    if results.get("fatal"):
        problems.append("The test stopped: " + results["fatal"])
    elif not results.get("finished"):
        last = (results.get("log") or ["(nothing logged)"])[-1]
        problems.append("The app crashed or hung before the test finished. Last log line: " + last)

    for name, step in results.get("steps", {}).items():
        row = {"step": name, "median": step.get("median_ms"), "freeze": step.get("max_freeze_ms"),
               "wait": step.get("max_wait_ms"), "baseline": None, "verdict": "ok"}
        base = base_steps.get(name, {}).get("median_ms")
        if name.startswith("photo_") and not photo_comparable:
            base = None
        row["baseline"] = base
        verdicts = []
        if step.get("error"):
            verdicts.append("broken")
            problems.append("%s broke: %s" % (name, step["error"]))
        elif not step.get("harness_waits"):
            if (step.get("max_wait_ms") or 0) > limits["blocking_wait_ms"]:
                verdicts.append("blocks")
                problems.append("%s made the UI wait for the image for %d ms (limit %d ms; the "
                                "\"Waiting for image operation\" dialog shows after 1 s)"
                                % (name, step["max_wait_ms"], limits["blocking_wait_ms"]))
            if (step.get("max_freeze_ms") or 0) > limits["freeze_ms"]:
                verdicts.append("freezes")
                problems.append("%s froze the UI for %d ms (limit %d ms)"
                                % (name, step["max_freeze_ms"], limits["freeze_ms"]))
        median = step.get("median_ms")
        if base is not None and median is not None:
            if median > base * limits["slower_ratio"] and median - base > limits["slower_min_ms"]:
                verdicts.append("slower")
                problems.append("%s got slower: %d ms, baseline %d ms" % (name, median, base))
        row["verdict"] = ", ".join(verdicts) if verdicts else ("ok" if base is not None else "ok (no baseline yet)")
        rows.append(row)
    return problems, rows, limits


def markdown(results, problems, rows, limits, photoshop=None):
    ps_steps = (photoshop or {}).get("steps", {})
    ps_photo_source = ((photoshop or {}).get("photo") or {}).get("source")
    our_photo_source = ((results or {}).get("photo") or {}).get("source")
    out = ["## Speed test", ""]
    if results:
        doc = results.get("document", {})
        out.append("Document: %sx%s, %d layers. App %s, %s. %s samples per step."
                   % (doc.get("width", "?"), doc.get("height", "?"), len(doc.get("layers", [])),
                      results.get("app_version", "?"), results.get("pyqt", "?"), results.get("repeat", "?")))
        photo = results.get("photo") or {}
        if photo.get("skipped"):
            out.append("Photo steps skipped: %s." % photo["skipped"])
        elif photo:
            out.append("Photo steps (photo_*): %s photo, %sx%s, on a duplicated layer with an "
                       "elliptical layer mask and five effects." % (photo.get("source", "?"), photo.get("width", "?"),
                                         photo.get("height", "?")))
        out.append("")
    out.append("**%s**" % ("PASSED" if not problems else "FAILED"))
    out.append("")
    for p in problems:
        out.append("- " + p)
    if problems:
        out.append("")
    out.append("| Step | Median ms | Baseline ms | Photoshop ms | vs Photoshop | Worst UI freeze ms | Worst blocking wait ms | Verdict |")
    out.append("|---|---:|---:|---:|---:|---:|---:|---|")

    def fmt(v):
        return "" if v is None else "%d" % v
    for r in rows:
        ps = ps_steps.get(r["step"], {}).get("median_ms")
        if r["step"].startswith("photo_") and ps_photo_source != our_photo_source:
            ps = None  # Photoshop timed another photo (the real one vs the stand-in)
        ratio = ""
        if ps is not None and r["median"] is not None:
            ratio = "%.1fx" % (r["median"] / max(ps, 1))
        out.append("| %s | %s | %s | %s | %s | %s | %s | %s |" % (
            r["step"], fmt(r["median"]), fmt(r["baseline"]), fmt(ps), ratio,
            fmt(r["freeze"]), fmt(r["wait"]), r["verdict"]))
    out.append("")
    if photoshop:
        out.append("Photoshop times: %s on %s (%s); timed until Photoshop finished redrawing. "
                   "They are targets only: a different machine." % (
                       photoshop.get("app", "?"), photoshop.get("machine", photoshop.get("os", "?")),
                       photoshop.get("started", "?")))
        out.append("")
    # where the time went (performance recorder, slowest sample of each step)
    perf_rows = []
    for name, step in (results or {}).get("steps", {}).items():
        perf = step.get("perf")
        if not perf or "error" in perf:
            continue
        fx = perf.get("fx", {})
        full = [f for k, f in fx.items() if " lod0" in k and not k.endswith(" kept")]
        low = [f for k, f in fx.items() if " lod0" not in k and not k.endswith(" kept")]
        top = sorted(fx.items(), key=lambda kv: -kv[1]["ms"])[:3]
        g = perf.get("groups", {})
        rc = g.get("recomposite", {})
        fp = perf.get("first_paint_ms")
        perf_rows.append("| %s | %s | %d | %.0f | %.1f | %.0f | %d | %.0f | %.1f of %d | %s |" % (
            name, "" if fp is None else "%d" % fp,
            sum(f["jobs"] for f in full), sum(f["ms"] for f in full), sum(f["mpix"] for f in full),
            sum(f["ms"] for f in low),
            rc.get("jobs", 0), rc.get("ms", 0.0),
            perf.get("busy_cores", 0.0), perf.get("cores", 0),
            ", ".join("%s %.0f ms" % (k, f["ms"]) for k, f in top)))
    if perf_rows:
        out.append("### Where the time went (slowest sample)")
        out.append("")
        out.append("Effect time is inside recomposite time. MP = megapixels rendered; compare with the layer's size "
                   "to see how much work was repeated.")
        out.append("")
        out.append("| Step | First repaint ms | Full-res effect renders | Full-res effect ms | Full-res effect MP | "
                   "Low-res effect ms | Recomposite jobs | Recomposite ms | Cores busy | Slowest effects |")
        out.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---|")
        out.extend(perf_rows)
        out.append("")
    out.append("Limits: blocking wait %(blocking_wait_ms)d ms, UI freeze %(freeze_ms)d ms, "
               "slower than baseline by x%(slower_ratio)g and %(slower_min_ms)d ms." % limits)
    return "\n".join(out) + "\n"


def new_baselines(results, baselines):
    out = {"limits": (baselines or {}).get("limits", DEFAULT_LIMITS), "steps": {}}
    photo_source = ((results or {}).get("photo") or {}).get("source")
    if photo_source:
        out["photo_source"] = photo_source
    for name, step in (results or {}).get("steps", {}).items():
        if step.get("median_ms") is not None and not step.get("error"):
            out["steps"][name] = {"median_ms": step["median_ms"]}
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("results")
    ap.add_argument("--baselines", default=os.path.join(HERE, "baselines.json"))
    ap.add_argument("--photoshop", default=os.path.join(HERE, "photoshop", "photoshop-targets.json"))
    ap.add_argument("--summary")
    ap.add_argument("--new-baselines")
    args = ap.parse_args()

    results = load(args.results)
    baselines = load(args.baselines, {})
    problems, rows, limits = judge(results, baselines)
    report = markdown(results, problems, rows, limits, load(args.photoshop))
    print(report)
    if args.summary:
        with open(args.summary, "a", encoding="utf-8") as f:
            f.write(report)
    if args.new_baselines and results:
        with open(args.new_baselines, "w", encoding="utf-8") as f:
            json.dump(new_baselines(results, baselines), f, indent=2)
            f.write("\n")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
