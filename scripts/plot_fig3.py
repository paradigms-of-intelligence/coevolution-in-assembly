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

"""Figure 3: metabolic penalty scaling and halting behaviour.

  3A  per-run average validation execution length against the penalty
      coefficient, as a box plot with the individual runs overlaid.
  3B  the four halting categories, each as its own subplot, showing the median
      percentage across runs with a bootstrap 95% confidence interval.
"""

import argparse
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import scipy.stats as st

import schemas

# Fixed so the bootstrap caps are reproducible: error bars that move between
# runs of the plotting script are indistinguishable from invented ones.
BOOTSTRAP_SEED = 20260820
BOOTSTRAP_RESAMPLES = 1000

CATEGORIES = [
    ("n_both", "Both"),
    ("n_validation_only", "Validation"),
    ("n_interaction_only", "Interaction"),
    ("n_neither", "Neither"),
]


def plot_scaling(ax, frame, meta):
  coeffs = sorted(frame["penalty_coeff"].unique())
  groups = [
      frame[frame["penalty_coeff"] == c]["mean_validation_steps"].values
      for c in coeffs
  ]
  n_per = min(len(g) for g in groups)

  # Individual runs drawn first, behind the boxes.
  for i, values in enumerate(groups):
    jitter = (
        np.random.default_rng(BOOTSTRAP_SEED + i).random(len(values)) - 0.5
    ) * 0.25
    ax.plot(
        i + jitter, values, "o", ms=3.5, alpha=0.55, color="#9BA6B4",
        markeredgewidth=0, zorder=1,
    )

  if schemas.stat_available("boxplot", n_per):
    ax.boxplot(
        groups,
        positions=range(len(coeffs)),
        widths=0.6,
        whis=1.5,
        showfliers=False,
        boxprops={"facecolor": "none", "linewidth": 1.4},
        whiskerprops={"linewidth": 1.4},
        capprops={"linewidth": 1.4},
        medianprops={"color": "black", "linewidth": 1.4},
        patch_artist=True,
        zorder=2,
    )

  ax.set_xticks(range(len(coeffs)))
  ax.set_xticklabels(["%.1f" % c for c in coeffs])
  ax.set_xlabel("Penalty coefficient ($C$)")
  ax.set_ylabel("Execution steps ($k$)")
  ax.set_title("Fig 3A: Execution Length vs Metabolic Penalty")


def plot_halting(axes, frame):
  coeffs = sorted(frame["penalty_coeff"].unique())
  rng = np.random.default_rng(BOOTSTRAP_SEED)

  for ax, (column, label) in zip(axes, CATEGORIES):
    pct = 100.0 * frame[column] / frame["n_filtered"].replace(0, np.nan)
    working = frame.assign(pct=pct).dropna(subset=["pct"])
    medians, lows, highs = [], [], []
    for c in coeffs:
      values = working[working["penalty_coeff"] == c]["pct"].values
      if len(values) == 0:
        medians.append(np.nan)
        lows.append(0.0)
        highs.append(0.0)
        continue
      med = float(np.median(values))
      medians.append(med)
      if schemas.stat_available("bootstrap_median", len(values)):
        res = st.bootstrap(
            (values,),
            np.median,
            n_resamples=BOOTSTRAP_RESAMPLES,
            confidence_level=0.95,
            method="percentile",
            random_state=rng,
        )
        lows.append(max(0.0, med - res.confidence_interval.low))
        highs.append(max(0.0, res.confidence_interval.high - med))
      else:
        lows.append(0.0)
        highs.append(0.0)

    ax.bar(
        range(len(coeffs)),
        medians,
        color=schemas.PAPER_COLORS["halting"][column],
        edgecolor="black",
        linewidth=1.0,
        yerr=[lows, highs],
        capsize=3,
        error_kw={"lw": 1.2},
    )
    ax.set_xticks(range(len(coeffs)))
    ax.set_xticklabels(["%.1f" % c for c in coeffs], fontsize=8)
    ax.set_xlabel("Penalty coefficient ($C$)")
    ax.set_ylabel("Fraction of programs (%)")
    ax.set_title("Fig 3B: %s" % label)



def main():
  parser = argparse.ArgumentParser(
      description="Render Figure 3 from measured data."
  )
  parser.add_argument("--input_dir", default="results/fig3")
  parser.add_argument("--output_dir", default="figures")
  parser.add_argument("--formats", default="png,pdf")
  args = parser.parse_args()

  scaling = schemas.load(args.input_dir, "fig3_final_grid")
  scaling_meta = schemas.load_provenance(args.input_dir, "fig3_final_grid")
  halting = schemas.load(args.input_dir, "fig3_halting")
  halting_meta = schemas.load_provenance(args.input_dir, "fig3_halting")

  totals = halting[[c for c, _ in CATEGORIES]].sum(axis=1)
  if not (totals == halting["n_filtered"]).all():
    schemas.fail(
        "fig3_halting.csv: the four category counts must sum to "
        "n_filtered on every row; %d row(s) do not"
        % int((totals != halting["n_filtered"]).sum())
    )

  os.makedirs(args.output_dir, exist_ok=True)
  schemas.apply_paper_style()
  fig = plt.figure(figsize=(18, 5), dpi=200)
  gs = fig.add_gridspec(1, 5)
  ax_scaling = fig.add_subplot(gs[0, 0])
  halting_axes = [fig.add_subplot(gs[0, i]) for i in range(1, 5)]

  plot_scaling(ax_scaling, scaling, scaling_meta)
  schemas.stamp(
      ax_scaling, scaling_meta, scaling, "fig3_final_grid", loc="upper right"
  )
  plot_halting(halting_axes, halting)

  plt.tight_layout()
  preset = scaling_meta.get("preset", "run")
  for fmt in [f.strip() for f in args.formats.split(",")]:
    out = os.path.join(
        args.output_dir, "fig3_complete_panel_%s.%s" % (preset, fmt)
    )
    fig.savefig(out, bbox_inches="tight", dpi=200)
    print("Saved: %s" % out)
  plt.close(fig)


if __name__ == "__main__":
  main()
