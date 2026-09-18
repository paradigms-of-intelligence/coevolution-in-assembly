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

"""Figure 4 and Figure 5A: pollination sweep and the genealogy heatmap.

  4A  percentage of runs solving at least N tasks, per cross-niche pollination
      rate.
  4B  the same curve for cross-niche pollination against the single-task
      control, under coarse and smooth fitness.
  5A  the ancestor contribution heatmap W, built from raw counts snapshotted at
      the epoch each niche first crossed its solve threshold.

W is derived here rather than by the simulator because its row-wise min-max is
non-linear: normalising per run and then averaging is not the same matrix, so
the binaries write raw counts and the whole chain A -> N -> V -> W is computed
in one place.
"""

import argparse
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

import schemas

NICHES = schemas.NUM_NICHES

# The pollination rate the paper treats as the standard cross-niche setup, and
# so the one panel 4B contrasts against the single-task control.
CNP_REFERENCE_RATE = 0.05


def select(frame, condition, smooth, rate=None):
  """Rows for one experimental cell.

  All three keys are always applied. The conditions share a single file, so
  selecting on fewer keys silently mixes them: filtering only on condition and
  smoothness matches every rate in the sweep, and a later per-run collapse
  then resolves the ambiguity by file order rather than by meaning.
  """
  mask = (frame["condition"] == condition) & (frame["smooth_fitness"] == smooth)
  if rate is not None:
    mask &= np.isclose(frame["pollination_rate"], rate)
  return frame[mask]


def per_run_counts(frame):
  """One task count per run, ordered by run."""
  if frame.empty:
    return np.array([], dtype=int)
  return frame.sort_values("run_id")["tasks_solved"].to_numpy()


def solved_ccdf(counts):
  """Percentage of runs solving at least N tasks, for N in 0..NICHES."""
  counts = np.asarray(counts)
  return np.array([100.0 * np.mean(counts >= n) for n in range(NICHES + 1)])


def plot_pollination(ax, frame):
  sweep = frame[(frame["condition"] == "cnp") & (~frame["smooth_fitness"])]
  rates = sorted(sweep["pollination_rate"].unique())
  colors = plt.cm.viridis(np.linspace(0, 0.9, len(rates)))
  for rate, color in zip(rates, colors):
    counts = per_run_counts(select(frame, "cnp", False, rate))
    ax.plot(
        range(NICHES + 1),
        solved_ccdf(counts),
        color=color,
        lw=2.2,
        marker="o",
        ms=5,
        label="%g" % rate,
    )

  ax.set_xlabel("Number of tasks solved (N)")
  ax.set_ylabel("Seeds solving $\\geq$ N tasks (%)")
  ax.set_title("Fig 4A: Cross-Niche Pollination Sweep")
  ax.set_xticks(range(0, NICHES + 1, 4))
  ax.set_ylim(-3, 105)
  ax.legend(
      title="Cross-niche pollination rate", fontsize=8, title_fontsize=9,
      ncol=2, loc="upper right",
  )


def plot_conditions(ax, frame):
  """Fig 4B: pollination vs single-task control, coarse and smooth."""
  # The four cells the caption compares, named explicitly rather than derived
  # from whatever happens to be in the file. Style follows the paper: purple
  # for coarse fitness, green for smooth; light solid circles for the
  # single-task control, dark dashed diamonds for CNP.
  colors = schemas.PAPER_COLORS
  wanted = [
      ("Coarse / Single task", "single_task", False, None,
       dict(color=colors["coarse_light"], marker="o", ls="-")),
      ("Smooth / Single task", "single_task", True, None,
       dict(color=colors["smooth_light"], marker="o", ls="-")),
      ("Coarse / CNP", "cnp", False, CNP_REFERENCE_RATE,
       dict(color=colors["coarse"], marker="D", ls="--")),
      ("Smooth / CNP", "cnp", True, CNP_REFERENCE_RATE,
       dict(color=colors["smooth"], marker="D", ls="--")),
  ]
  groups = []
  for label, condition, smooth, rate, style in wanted:
    counts = per_run_counts(select(frame, condition, smooth, rate))
    if counts.size:
      groups.append((label, counts, style))

  if not groups:
    schemas.fail(
        "fig4_tasks_solved.csv contains no condition/"
        "smooth_fitness combinations for panel 4B"
    )

  # The single-task control runs the whole grid on one fixed task per
  # invocation, so its curve tops out at one task; the panel names the task.
  single_ids = sorted(
      frame.loc[frame["condition"] == "single_task", "single_task_id"].unique()
  )
  single_note = (
      "single task id: %s" % ", ".join(map(str, single_ids))
      if single_ids
      else None
  )

  for label, counts, style in groups:
    ax.plot(
        range(NICHES + 1),
        solved_ccdf(counts),
        lw=2.2,
        ms=6,
        label=label,
        **style,
    )
  if single_note:
    ax.text(
        0.98,
        0.98,
        single_note,
        transform=ax.transAxes,
        fontsize=6,
        ha="right",
        va="top",
        family="monospace",
    )
  ax.set_xlabel("Number of tasks solved (N)")
  ax.set_ylabel("Seeds solving $\\geq$ N tasks (%)")
  ax.set_title("Fig 4B: Niches vs Single Task")
  ax.set_xticks(range(0, NICHES + 1, 4))
  ax.set_ylim(-3, 105)
  ax.legend(fontsize=8, loc="center right")


def ancestor_matrix(counts, mask):
  """Builds W from raw counts, conditioned on the niche having been solved.

  A -> N row-normalise per run -> V average over runs where the row was
  solved -> W row-wise min-max.
  """
  solved = mask[mask["solved"]][["run_id", "target_niche"]].drop_duplicates()
  if solved.empty:
    return None, 0
  keep = counts.merge(solved, on=["run_id", "target_niche"], how="inner")
  if keep.empty:
    return None, 0

  totals = keep.groupby(["run_id", "target_niche"])["count"].transform("sum")
  keep = keep.assign(share=np.where(totals > 0, keep["count"] / totals, 0.0))
  v = (
      keep.groupby(["target_niche", "ancestor_niche"])["share"]
      .mean()
      .unstack(fill_value=0.0)
      .reindex(index=range(NICHES), columns=range(NICHES), fill_value=0.0)
  )

  values = v.values.astype(float)
  span = values.max(axis=1, keepdims=True) - values.min(axis=1, keepdims=True)
  w = np.where(
      span > 1e-12,
      (values - values.min(axis=1, keepdims=True))
      / np.where(span > 1e-12, span, 1.0),
      0.0,
  )
  return w, int(solved["run_id"].nunique())


def plot_heatmap(ax, counts, mask, title):
  w, n_runs = ancestor_matrix(counts, mask)
  if w is None:
    # The snapshot only exists once a niche solves, so short runs can
    # legitimately have nothing to show here.
    ax.text(
        0.5,
        0.5,
        "no niche solved in these runs",
        transform=ax.transAxes,
        ha="center",
        va="center",
        fontsize=9,
        color="0.35",
    )
    ax.set_xticks([])
    ax.set_yticks([])
    ax.set_title(title)
    return
  image = ax.imshow(
      w, cmap="viridis", origin="upper", aspect="auto", vmin=0.0, vmax=1.0
  )
  ax.set_xlabel("Parent task")
  ax.set_ylabel("Child task")
  ax.set_xticks(range(NICHES))
  ax.set_xticklabels(schemas.TASK_LABELS, rotation=90, fontsize=5.5)
  ax.set_yticks(range(NICHES))
  ax.set_yticklabels(schemas.TASK_LABELS, fontsize=5.5)
  ax.tick_params(length=2)
  ax.set_title("%s (n=%d runs)" % (title, n_runs))
  plt.colorbar(
      image, ax=ax, fraction=0.046, label="Contribution (normalized)"
  )


def main():
  parser = argparse.ArgumentParser(
      description="Render Figure 4 and the Fig 5A heatmap from measured data."
  )
  parser.add_argument("--input_dir", default="results/fig4")
  parser.add_argument("--output_dir", default="figures")
  parser.add_argument("--formats", default="png,pdf")
  args = parser.parse_args()

  solved = schemas.load(args.input_dir, "fig4_tasks_solved")
  solved_meta = schemas.load_provenance(args.input_dir, "fig4_tasks_solved")
  counts = schemas.load(args.input_dir, "fig5_ancestry_counts")
  mask = schemas.load(args.input_dir, "fig5_ancestry_mask")

  os.makedirs(args.output_dir, exist_ok=True)
  schemas.apply_paper_style()
  fig, axes = plt.subplots(1, 3, figsize=(19, 5.5), dpi=200)

  plot_pollination(axes[0], solved)
  schemas.stamp(
      axes[0], solved_meta, solved, "fig4_tasks_solved", loc="center left"
  )
  plot_conditions(axes[1], solved)
  plot_heatmap(axes[2], counts, mask, "Fig 5A: Ancestor Contribution W")

  plt.tight_layout()
  preset = solved_meta.get("preset", "run")
  for fmt in [f.strip() for f in args.formats.split(",")]:
    out = os.path.join(
        args.output_dir, "fig4_fig5a_complete_panel_%s.%s" % (preset, fmt)
    )
    fig.savefig(out, bbox_inches="tight", dpi=200)
    print("Saved: %s" % out)
  plt.close(fig)


if __name__ == "__main__":
  main()
