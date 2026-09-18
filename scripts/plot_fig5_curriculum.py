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

"""Figure 5B-D: curriculum progression, hard-wired genealogy, lineage diversity.

  5B  per-task success rate across runs for each curriculum arm.
  5C  the ancestor contribution heatmap for the hard-wired control, built by the
      same A -> N -> V -> W chain as Fig 5A.
  5D  ancestor-niche entropy across tasks, per mutation rate, comparing the
      emergent arm against the hard-wired control.
"""

import argparse
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

import schemas
from plot_fig4_heatmaps import ancestor_matrix, plot_heatmap

NICHES = schemas.NUM_NICHES


def shannon_entropy_bits(shares):
  shares = np.asarray(shares, dtype=float)
  shares = shares[shares > 0]
  if shares.size == 0:
    return 0.0
  return float(-np.sum(shares * np.log2(shares)))


def per_task_entropy(counts, mask, arm, rate):
  """Entropy of the ancestor distribution for each solved niche, per run."""
  sub_counts = counts[
      (counts["arm"] == arm) & np.isclose(counts["mutation_rate"], rate)
  ]
  sub_mask = mask[
      (mask["arm"] == arm)
      & np.isclose(mask["mutation_rate"], rate)
      & mask["solved"]
  ]
  if sub_counts.empty or sub_mask.empty:
    return {}
  keep = sub_counts.merge(
      sub_mask[["run_id", "target_niche"]].drop_duplicates(),
      on=["run_id", "target_niche"],
      how="inner",
  )
  out = {}
  for (_, niche), group in keep.groupby(["run_id", "target_niche"]):
    total = group["count"].sum()
    if total <= 0:
      continue
    out.setdefault(int(niche), []).append(
        shannon_entropy_bits(group["count"].values / total)
    )
  return out


def median_by_task(entropies):
  return {task: float(np.median(values)) for task, values in entropies.items()}


def plot_curriculum(ax, frame):
  """Per-task success as a heat strip per arm, as in the paper's panel 5B.

  A curriculum arm only ever visits the tasks in its sequence; the tasks it
  never visits are blank rather than zero.
  """
  arm_order = ["cnp", "simple", "optimal"]
  present = [a for a in arm_order if (frame["arm"] == a).any()]
  present += [a for a in sorted(frame["arm"].unique()) if a not in present]
  arm_labels = {"cnp": "CNP", "simple": "Simple", "optimal": "Optimal"}

  matrix = np.full((len(present), NICHES), np.nan)
  for row, arm in enumerate(present):
    sub = frame[frame["arm"] == arm]
    rate = sub.groupby("task_id")["solved"].mean() * 100.0
    for task_id, value in rate.items():
      if 0 <= int(task_id) < NICHES:
        matrix[row, int(task_id)] = value

  cmap = plt.get_cmap("Blues").copy()
  cmap.set_bad("0.97")
  image = ax.imshow(
      np.ma.masked_invalid(matrix),
      cmap=cmap,
      aspect="auto",
      vmin=0.0,
      vmax=100.0,
  )
  ax.set_yticks(range(len(present)))
  ax.set_yticklabels([arm_labels.get(a, a) for a in present])
  ax.set_xticks(range(NICHES))
  ax.set_xticklabels(schemas.TASK_LABELS, rotation=90, fontsize=5.5)
  ax.tick_params(length=2)
  ax.set_xlabel("Task")
  ax.set_title("Fig 5B: Per-Task Success by Curriculum")
  plt.colorbar(image, ax=ax, fraction=0.03, label="Success rate (%)")


def plot_entropy(ax, counts, mask):
  rates = sorted(set(counts["mutation_rate"].unique()))
  arms = set(counts["arm"].unique())
  if counts.empty:
    # The snapshot is only taken when a niche crosses its solve threshold,
    # so an empty table means nothing solved rather than a malformed input.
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
    ax.set_title("Fig 5D: Lineage Diversity")
    return
  if not {"emergent", "hardwired"} <= arms:
    ax.text(
        0.5,
        0.5,
        "fig5_ancestry_counts.csv needs both an 'emergent' and a\n"
        "'hardwired' arm for panel 5D; found: %s"
        % ", ".join(sorted(arms)),
        transform=ax.transAxes,
        ha="center",
        va="center",
        fontsize=8,
        color="0.35",
    )
    ax.set_xticks([])
    ax.set_yticks([])
    ax.set_title("Fig 5D: Lineage Diversity")
    return

  medians = {}
  for arm in ("emergent", "hardwired"):
    for rate in rates:
      by_task = median_by_task(per_task_entropy(counts, mask, arm, rate))
      if by_task:
        medians[(arm, rate)] = by_task

  if not medians:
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
    ax.set_title("Fig 5D: Lineage Diversity")
    return

  # One pair of boxes per mutation rate, one box per arm, each box over the
  # per-task median entropies, with the tasks overlaid as points; the paper's
  # panel 5D.
  colors = schemas.PAPER_COLORS
  series = (
      ("emergent", "Emergent self-replication",
       colors["emergent_fill"], colors["emergent_dot"]),
      ("hardwired", "Hard-wired copy",
       colors["hardwired_fill"], colors["hardwired_dot"]),
  )
  rng = np.random.default_rng(20260824)
  for group_index, rate in enumerate(rates):
    for side, (arm, _, fill, dot) in enumerate(series):
      values = np.array(
          sorted(medians.get((arm, rate), {}).values()), dtype=float
      )
      if values.size == 0:
        continue
      position = group_index + (side - 0.5) * 0.42
      ax.boxplot(
          [values],
          positions=[position],
          widths=0.34,
          whis=1.5,
          showfliers=False,
          patch_artist=True,
          boxprops={"facecolor": fill, "linewidth": 1.2},
          whiskerprops={"linewidth": 1.2},
          capprops={"linewidth": 1.2},
          medianprops={"color": "black", "linewidth": 1.4},
          zorder=2,
      )
      jitter = (rng.random(values.size) - 0.5) * 0.2
      ax.plot(
          position + jitter, values, "o", ms=3.5, color=dot,
          markeredgewidth=0, alpha=0.85, zorder=3,
      )

  ax.axhline(np.log2(NICHES), color="black", ls="--", lw=1.4, zorder=1)
  ax.text(
      len(rates) - 0.5, np.log2(NICHES) + 0.08, "Max entropy",
      ha="right", va="bottom", fontsize=9,
  )
  ax.set_xticks(range(len(rates)))
  ax.set_xticklabels(["1/%d" % round(1.0 / r) for r in rates])
  ax.set_xlim(-0.6, len(rates) - 0.4)
  ax.set_ylim(0, np.log2(NICHES) + 0.5)
  ax.set_xlabel("Mutation rate")
  ax.set_ylabel("Task ancestor entropy (bits)")
  ax.set_title("Fig 5D: Lineage Diversity")
  handles = [
      plt.Rectangle((0, 0), 1, 1, facecolor=fill, edgecolor="black", lw=1.0)
      for _, _, fill, _ in series
  ]
  ax.legend(
      handles, [label for _, label, _, _ in series], fontsize=8,
      loc="lower left",
  )


def main():
  parser = argparse.ArgumentParser(
      description="Render Figure 5B-D from measured data."
  )
  parser.add_argument("--input_dir", default="results/fig5")
  parser.add_argument("--output_dir", default="figures")
  parser.add_argument("--formats", default="png,pdf")
  args = parser.parse_args()

  curriculum = schemas.load(args.input_dir, "fig5_curriculum_tasks")
  curriculum_meta = schemas.load_provenance(
      args.input_dir, "fig5_curriculum_tasks"
  )
  counts = schemas.load(args.input_dir, "fig5_ancestry_counts")
  mask = schemas.load(args.input_dir, "fig5_ancestry_mask")

  os.makedirs(args.output_dir, exist_ok=True)
  schemas.apply_paper_style()
  fig, axes = plt.subplots(1, 3, figsize=(19, 5.5), dpi=200)

  plot_curriculum(axes[0], curriculum)
  schemas.stamp(
      axes[0],
      curriculum_meta,
      curriculum,
      "fig5_curriculum_tasks",
      loc="upper right",
  )

  hardwired_counts = counts[counts["arm"] == "hardwired"]
  hardwired_mask = mask[mask["arm"] == "hardwired"]
  if hardwired_counts.empty:
    reason = (
        "no niche solved in these runs"
        if counts.empty or (mask["arm"] == "hardwired").any()
        else "no 'hardwired' arm in fig5_ancestry_counts.csv"
    )
    axes[1].text(
        0.5,
        0.5,
        reason,
        transform=axes[1].transAxes,
        ha="center",
        va="center",
        fontsize=8,
        color="0.35",
    )
    axes[1].set_xticks([])
    axes[1].set_yticks([])
    axes[1].set_title("Fig 5C: Hard-wired Ancestor Contribution W")
  else:
    plot_heatmap(
        axes[1],
        hardwired_counts,
        hardwired_mask,
        "Fig 5C: Hard-wired Ancestor Contribution W",
    )

  plot_entropy(axes[2], counts, mask)

  plt.tight_layout()
  preset = curriculum_meta.get("preset", "run")
  for fmt in [f.strip() for f in args.formats.split(",")]:
    out = os.path.join(
        args.output_dir, "fig5_complete_panel_%s.%s" % (preset, fmt)
    )
    fig.savefig(out, bbox_inches="tight", dpi=200)
    print("Saved: %s" % out)
  plt.close(fig)


if __name__ == "__main__":
  main()
