#!/usr/bin/env python3
# Copyright 2026 Google LLC
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Figure 2: replicator population dynamics and mutational robustness.

Every value plotted here comes from the CSVs named in scripts/schemas.py. There
is no fallback path: if the data is absent the script exits rather than drawing
something that looks like a result.

  2D  populations of each replicator family over time, with and without tasks,
      averaged across runs, plus tasks solved as mean +/- 95% CI.
  2E  the same with the LDIR-family instructions masked except LDD.
  2F  fraction of trials replicating intact after 1, 4 and 8 mutations, with
      95% Wilson score intervals.
"""

import argparse
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import scipy.stats as st

import schemas

# Instruction variants making up each family, per the paper's Methods. Family
# totals are the sum over variants, which double counts a tape carrying two
# patterns; that is the paper's stated definition and is applied literally.
LDIR_FAMILY = ["ldir", "lddr", "ldi", "ldd"]
LOADPUSH_FAMILY = ["lp_bc", "lp_de", "lp_hl", "lp_hl2"]

COLOR_LP = schemas.PAPER_COLORS["loadpush"]
COLOR_LDIR = schemas.PAPER_COLORS["ldir"]
COLOR_LDD = schemas.PAPER_COLORS["ldd"]
COLOR_TASKS = schemas.PAPER_COLORS["tasks"]

# Per the Methods, a trial succeeds when the partner half ends byte-for-byte
# identical to the first half of the executed tape.
SUCCESS_COLUMN = "intact_replication"


def family_series(frame, variants):
  """Mean summed count per epoch across runs, plus the run count."""
  subset = frame[frame["variant"].isin(variants)]
  if subset.empty:
    return None, None, 0
  per_run = subset.groupby(["run_id", "epoch"])["count"].sum().reset_index()
  stats = per_run.groupby("epoch")["count"].agg(["mean", "count"])
  return (
      stats.index.values,
      stats["mean"].values,
      int(per_run["run_id"].nunique()),
  )


def mean_ci(values):
  """Mean and 95% CI half-width, or None when the sample is too small."""
  n = len(values)
  if not schemas.stat_available("mean_ci", n):
    return float(np.mean(values)), None
  sem = st.sem(values)
  if sem == 0:
    return float(np.mean(values)), 0.0
  low, high = st.t.interval(0.95, df=n - 1, loc=np.mean(values), scale=sem)
  return float(np.mean(values)), float((high - low) / 2.0)


def population_formatter(value, _pos):
  if value >= 1000:
    return "%gK" % (value / 1000.0)
  return "%g" % value


def plot_dynamics(ax, frame, title, second_family, second_label, second_color):
  """Draws one population-dynamics panel from real per-run counts."""
  for variants, label, color in (
      (LOADPUSH_FAMILY, "Load-Push", COLOR_LP),
      (second_family, second_label, second_color),
  ):
    for tasks_on, style, alpha in ((True, "-", 1.0), (False, "--", 0.45)):
      arm = frame[frame["tasks_enabled"] == tasks_on]
      if arm.empty:
        continue
      epochs, values, _ = family_series(arm, variants)
      if epochs is None:
        continue
      # Log axis, as in the paper; epoch 0 has no log position.
      keep = epochs >= 1
      ax.plot(
          epochs[keep],
          values[keep],
          style,
          color=color,
          lw=2.2,
          alpha=alpha,
          label="%s (%s)" % (label, "Tasks" if tasks_on else "No tasks"),
      )

  ax.set_xscale("log")
  ax.set_xlabel("Steps (epoch)")
  ax.set_ylabel("Population count")
  ax.yaxis.set_major_formatter(plt.FuncFormatter(population_formatter))
  ax.set_title(title)

  # Tasks solved, mean +/- 95% CI across runs, on a second axis.
  with_tasks = frame[frame["tasks_enabled"]]
  if not with_tasks.empty:
    per_epoch = with_tasks.groupby(["epoch", "run_id"])["tasks_solved"].first()
    grouped = per_epoch.groupby("epoch")
    epochs = np.array(sorted(grouped.groups.keys()))
    means, halves = [], []
    for epoch in epochs:
      mean, half = mean_ci(grouped.get_group(epoch).values)
      means.append(mean)
      halves.append(0.0 if half is None else half)
    twin = ax.twinx()
    twin.spines["top"].set_visible(False)
    means, halves = np.array(means), np.array(halves)
    keep = epochs >= 1
    twin.plot(
        epochs[keep], means[keep], color=COLOR_TASKS, lw=2.2,
        label="Tasks solved",
    )
    twin.fill_between(
        epochs[keep],
        (means - halves)[keep],
        (means + halves)[keep],
        color=COLOR_TASKS,
        alpha=0.3,
    )
    twin.set_ylabel("Tasks solved", color=COLOR_TASKS)
    twin.tick_params(axis="y", labelcolor=COLOR_TASKS, color=COLOR_TASKS)
    twin.spines["right"].set_color(COLOR_TASKS)
    twin.set_ylim(0, schemas.NUM_NICHES + 2)

  ax.legend(loc="upper left", fontsize=8)


def plot_robustness(ax, frame):
  """Panel 2F: intact-replication fractions with Wilson intervals."""
  from statsmodels.stats.proportion import proportion_confint

  levels = sorted(frame["num_mutations"].unique())
  types = ["LoadPush", "LDIR", "LDD"]
  labels = {"LoadPush": "Load-Push", "LDIR": "LDIR", "LDD": "LDD"}
  colors = {"LoadPush": COLOR_LP, "LDD": COLOR_LDD, "LDIR": COLOR_LDIR}
  width = 0.25
  x = np.arange(len(levels))

  for kind in types:
    rates, errs = [], []
    for level in levels:
      cell = frame[
          (frame["replicator_type"] == kind) & (frame["num_mutations"] == level)
      ]
      k, n = int(cell[SUCCESS_COLUMN].sum()), len(cell)
      if n == 0:
        rates.append(0.0)
        errs.append((0.0, 0.0))
        continue
      rate = k / n
      low, high = proportion_confint(k, n, alpha=0.05, method="wilson")
      rates.append(100.0 * rate)
      # At 0% or 100% success the Wilson bounds can land a hair outside
      # [rate] in floating point, and matplotlib rejects negative yerr.
      errs.append((100.0 * max(0.0, rate - low), 100.0 * max(0.0, high - rate)))
    offset = (types.index(kind) - 1) * width
    ax.bar(
        x + offset,
        rates,
        width,
        label=labels[kind],
        color=colors[kind],
        edgecolor="black",
        linewidth=1.0,
        yerr=np.array(errs).T,
        capsize=3,
        error_kw={"lw": 1.2},
    )

  ax.set_xlabel("Number of mutations")
  ax.set_ylabel("Fraction of programs (%)")
  ax.set_title("Fig 2F: Replicator Mutational Robustness")
  ax.set_xticks(x)
  ax.set_xticklabels(
      ["%d byte%s" % (lvl, "" if lvl == 1 else "s") for lvl in levels]
  )
  ax.set_ylim(0, 100)
  ax.legend(loc="upper right", fontsize=9)


def main():
  parser = argparse.ArgumentParser(
      description="Render Figure 2 from measured data."
  )
  parser.add_argument("--input_dir", default="results/fig2")
  parser.add_argument("--output_dir", default="figures")
  parser.add_argument("--formats", default="png,pdf")
  args = parser.parse_args()

  dynamics = schemas.load(args.input_dir, "fig2_dynamics")
  dyn_meta = schemas.load_provenance(args.input_dir, "fig2_dynamics")
  robustness = schemas.load(args.input_dir, "fig2_robustness")
  rob_meta = schemas.load_provenance(args.input_dir, "fig2_robustness")

  os.makedirs(args.output_dir, exist_ok=True)
  schemas.apply_paper_style()
  fig, axes = plt.subplots(1, 3, figsize=(18, 5), dpi=200)

  unmasked = dynamics[~dynamics["ldir_blocked"]]
  masked = dynamics[dynamics["ldir_blocked"]]

  if unmasked.empty:
    schemas.fail(
        "fig2_dynamics.csv has no rows with ldir_blocked=False, "
        "which panel 2D requires"
    )
  plot_dynamics(
      axes[0],
      unmasked,
      "Fig 2D: Replicator Turnover & Task Emergence",
      LDIR_FAMILY,
      "LDIR",
      COLOR_LDIR,
  )
  schemas.stamp(axes[0], dyn_meta, unmasked, "fig2_dynamics", loc="center left")

  if masked.empty:
    schemas.fail(
        "fig2_dynamics.csv has no rows with ldir_blocked=True, which panel "
        "2E requires\n  produce them with: "
        "./bin/run_fig2_spontaneous_replication --mode dynamics"
    )
  plot_dynamics(
      axes[1],
      masked,
      "Fig 2E: LDD Emergence (LDIR Disabled)",
      ["ldd"],
      "LDD Loop",
      COLOR_LDD,
  )

  plot_robustness(axes[2], robustness)
  schemas.stamp(
      axes[2], rob_meta, robustness, "fig2_robustness", loc="below right"
  )

  plt.tight_layout()
  preset = dyn_meta.get("preset", "run")
  for fmt in [f.strip() for f in args.formats.split(",")]:
    out = os.path.join(
        args.output_dir, "fig2_complete_panel_%s.%s" % (preset, fmt)
    )
    fig.savefig(out, bbox_inches="tight", dpi=200)
    print("Saved: %s" % out)
  plt.close(fig)


if __name__ == "__main__":
  main()
