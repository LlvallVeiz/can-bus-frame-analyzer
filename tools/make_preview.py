#!/usr/bin/env python3
"""Build assets/preview.png from real canalyzer output (JSON mode).

Runs the compiled CLI on examples/drive.log + examples/vehicle.dbc and plots
per-id message rate, estimated bus load over time, and decoded EngineSpeed /
VehicleSpeed time series. Every number in the figure comes from the tool.
"""
import json
import os
import subprocess
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "canalyzer")
LOG = os.path.join(ROOT, "examples", "drive.log")
DBC = os.path.join(ROOT, "examples", "vehicle.dbc")


def run_json(*args):
    out = subprocess.run([BIN, *args], capture_output=True, text=True, check=True)
    return json.loads(out.stdout)


def main():
    if not os.path.exists(BIN):
        sys.exit("build/canalyzer not found — run `make` first")
    stats = run_json("stats", LOG, "--bitrate", "500000", "--json")
    decoded = run_json("decode", LOG, DBC, "--json")
    t0 = decoded[0]["timestamp"]

    fig, axes = plt.subplots(1, 3, figsize=(13, 3.8))
    fig.suptitle(
        f"canalyzer on examples/drive.log — {stats['total_frames']} frames, "
        f"{stats['duration_s']:.1f} s, est. bus load "
        f"{stats['bus_load_percent']:.2f}% @ 500 kbit/s",
        fontsize=11, fontweight="bold")

    ids = [r["id"] for r in stats["per_id"]]
    rates = [r["rate_hz"] for r in stats["per_id"]]
    axes[0].bar(ids, rates, color="#2563eb")
    axes[0].set_title("Message rate per CAN id")
    axes[0].set_ylabel("frames / s")
    axes[0].tick_params(axis="x", rotation=30, labelsize=8)
    for x, y in zip(ids, rates):
        axes[0].annotate(f"{y:.0f}", (x, y), ha="center", va="bottom", fontsize=8)

    tl = stats["timeline"]
    axes[1].plot([b["start_s"] for b in tl], [b["load_percent"] for b in tl],
                 color="#dc2626", marker="o", ms=3)
    axes[1].axhline(stats["bus_load_percent"], color="#dc2626", ls="--", lw=1,
                    label=f"mean {stats['bus_load_percent']:.2f}%")
    axes[1].set_title("Estimated bus load over time")
    axes[1].set_xlabel("seconds into capture")
    axes[1].set_ylabel("load % (worst-case stuffing)")
    axes[1].legend(fontsize=8)

    rpm = [(d["timestamp"] - t0, d["signals"]["EngineSpeed"]["value"])
           for d in decoded if "EngineSpeed" in d["signals"]]
    spd = [(d["timestamp"] - t0, d["signals"]["VehicleSpeed"]["value"])
           for d in decoded if "VehicleSpeed" in d["signals"]]
    ax = axes[2]
    ax.plot([p[0] for p in rpm], [p[1] for p in rpm], color="#059669", lw=1.4,
            label="EngineSpeed (rpm)")
    ax.set_ylabel("rpm", color="#059669")
    ax2 = ax.twinx()
    ax2.plot([p[0] for p in spd], [p[1] for p in spd], color="#7c3aed", lw=1.4,
             label="VehicleSpeed (km/h)")
    ax2.set_ylabel("km/h", color="#7c3aed")
    ax.set_title("Decoded signals (DBC)")
    ax.set_xlabel("seconds into capture")

    for a in axes:
        a.grid(alpha=0.3)
    fig.tight_layout(rect=(0, 0, 1, 0.92))
    out = os.path.join(ROOT, "assets", "preview.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    fig.savefig(out, dpi=130)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
