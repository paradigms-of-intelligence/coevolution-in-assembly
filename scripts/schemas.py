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

"""Frozen CSV schemas and the loading rules the plotting scripts share.

This module is the single source of truth for what the experiment binaries
write and what the plotting scripts read. Two rules follow from the fact that
these figures are published:

  1. Nothing is ever substituted for measured data. A missing file, a missing
     column, or a column of the wrong type is a fatal error naming what was
     wanted and how to produce it. There is no synthetic fallback anywhere in
     this repository, by design.

  2. A statistic is only reported when the sample can support it. Below the
     floors in STAT_FLOORS the panel still shows the real observations and the
     test is left out.

Binaries write counts and denominators, never percentages, rates, means or
normalised values. Everything derived is derived here, so it can be rechecked
against the raw numbers.
"""

import json
import os
import sys

import pandas as pd

# Population and grid constants, from the paper's parameter table.
TOTAL_PROGRAMS = 524288
NUM_NICHES = 32
PROGRAMS_PER_NICHE = 16384
PAPER_MAX_EPOCHS = 1_000_000  # the paper's T_max, for documentation

# Minimum sample size for each derived quantity to be meaningful. Below these
# the panel draws the raw observations and leaves the derived value out.
STAT_FLOORS = {
    "bootstrap_median": 10,
    "boxplot": 5,
    "mean_ci": 5,
}

# name -> (column, dtype-kind) where kind is 'i' integer, 'f' float, 'b' bool,
# 'O' string/categorical. Long format throughout: one row per observation, with
# replicate identity carried explicitly so nothing has to be inferred from a
# filename or a directory.
SCHEMAS = {
    # Fig 2D/2E. One row per (run, epoch, replicator variant).
    "fig2_dynamics": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("tasks_enabled", "b"),
            ("ldir_blocked", "b"),
            ("epoch", "i"),
            ("variant", "O"),
            ("count", "i"),
            ("total_programs", "i"),
            ("tasks_solved", "i"),
        ],
        "produced_by": "./bin/run_fig2_spontaneous_replication --mode dynamics",
        "note": (
            "Family totals are summed here, not stored, so the paper's "
            "definition stays auditable."
        ),
    },
    # Fig 2F. One row per trial, so the Wilson intervals can be recomputed
    # from the raw successes.
    "fig2_robustness": {
        "columns": [
            ("replicator_type", "O"),
            ("num_mutations", "i"),
            ("trial_id", "i"),
            ("seed", "i"),
            ("intact_replication", "b"),
        ],
        "produced_by": (
            "./bin/run_fig2_spontaneous_replication --mode robustness"
        ),
    },
    # Fig 3A. One row per run: a single fresh validation pass over the final
    # grid, averaged across programs.
    "fig3_final_grid": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("penalty_coeff", "f"),
            ("max_epochs", "i"),
            ("mean_validation_steps", "f"),
            ("n_programs", "i"),
        ],
        "produced_by": "./bin/run_fig3_effects_of_tasks --penalty_sweep true",
    },
    # Fig 3B. Counts only; the four categories must sum to n_filtered.
    "fig3_halting": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("penalty_coeff", "f"),
            ("n_filtered", "i"),
            ("n_both", "i"),
            ("n_validation_only", "i"),
            ("n_interaction_only", "i"),
            ("n_neither", "i"),
        ],
        "produced_by": "./bin/run_fig3_effects_of_tasks --penalty_sweep true",
    },
    # Fig 4A/4B. One row per run; the "at least N tasks" curve is derived.
    # single_task_id is the fixed task of the single-task control, -1 on the
    # cross-niche rows.
    "fig4_tasks_solved": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("condition", "O"),
            ("pollination_rate", "f"),
            ("smooth_fitness", "b"),
            ("single_task_id", "i"),
            ("max_epochs", "i"),
            ("tasks_solved", "i"),
        ],
        "produced_by": "./bin/run_fig4_genealogy_heatmaps",
    },
    # Fig 5B. One row per (run, arm, task). On the CNP arm the task is the
    # niche's own task and curriculum_pos is -1; on a curriculum arm the task
    # is the sequence entry at curriculum_pos and solving means the run
    # advanced past it.
    "fig5_curriculum_tasks": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("arm", "O"),
            ("curriculum_pos", "i"),
            ("task_id", "i"),
            ("solved", "b"),
            ("solve_epoch", "i"),
        ],
        "produced_by": "./bin/run_fig5_curriculum",
    },
    # Fig 5A/5C/5D. Raw ancestor counts A, snapshotted at the epoch each niche
    # first crosses the solve threshold. Nothing normalised is written: N, V and
    # W are all derived, because W's row-wise min-max is non-linear and so
    # cannot be averaged across runs after the fact.
    "fig5_ancestry_counts": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("arm", "O"),
            ("mutation_rate", "f"),
            ("target_niche", "i"),
            ("ancestor_niche", "i"),
            ("count", "i"),
        ],
        # run_fig4 writes the emergent arm for panel 5A; run_fig5 writes the
        # emergent and hardwired arms for panels 5C/5D. Each binary writes to
        # its own default output directory.
        "produced_by": (
            "./bin/run_fig4_genealogy_heatmaps (fig 5A) or "
            "./bin/run_fig5_curriculum (fig 5C/5D)"
        ),
        # An empty table is a real result here rather than a malformed file: a
        # snapshot is only taken when a niche crosses its solve threshold, so a
        # run too short for that legitimately records nothing. The mask below
        # still carries a row per niche saying so, and the panel reports it.
        "allow_empty": True,
    },
    # Which (run, niche) cells the averages above may be conditioned on.
    "fig5_ancestry_mask": {
        "columns": [
            ("run_id", "i"),
            ("seed", "i"),
            ("arm", "O"),
            ("mutation_rate", "f"),
            ("target_niche", "i"),
            ("solved", "b"),
            ("solve_epoch", "i"),
        ],
        "produced_by": (
            "./bin/run_fig4_genealogy_heatmaps (fig 5A) or "
            "./bin/run_fig5_curriculum (fig 5C/5D)"
        ),
    },
}

_KIND_NAME = {"i": "integer", "f": "float", "b": "boolean", "O": "string"}


def fail(message):
  """Aborts with a diagnostic. Never returns."""
  sys.stderr.write("FATAL: " + message.rstrip() + "\n")
  sys.exit(2)


def load(input_dir, name):
  """Loads and validates one frozen-schema CSV, or exits with a diagnostic."""
  if name not in SCHEMAS:
    fail("no schema registered under '%s'" % name)
  spec = SCHEMAS[name]
  path = os.path.join(input_dir, name + ".csv")

  if not os.path.exists(path):
    fail(
        "%s\n  file not found\n  required columns: %s\n  produce it with: %s"
        % (path, _describe(spec["columns"]), spec["produced_by"])
    )

  frame = pd.read_csv(path)
  missing = [c for c, _ in spec["columns"] if c not in frame.columns]
  if missing:
    fail(
        "%s\n  missing column(s): %s\n  required: %s\n  present:  %s\n"
        "  produce it with: %s"
        % (
            path,
            ", ".join(missing),
            _describe(spec["columns"]),
            ", ".join(map(str, frame.columns)),
            spec["produced_by"],
        )
    )
  if frame.empty and not spec.get("allow_empty"):
    fail(
        "%s\n  file has a header but no rows\n  produce it with: %s"
        % (path, spec["produced_by"])
    )

  # Coerce to the declared kinds. Booleans are written as 0/1 by the C++
  # writers, and leaving them as integers makes `~column` a bitwise negation
  # that silently indexes by -1 and -2 instead of inverting a mask.
  for column, kind in spec["columns"]:
    if kind == "b":
      frame[column] = frame[column].astype(bool)
    elif kind == "i":
      frame[column] = frame[column].astype("int64")
    elif kind == "f":
      frame[column] = frame[column].astype(float)
  return frame


def _describe(columns):
  return " ".join("%s:%s" % (c, _KIND_NAME[k]) for c, k in columns)


def load_provenance(input_dir, name):
  """Reads the sidecar recording how a CSV was produced.

  A figure that cannot say what produced it is not publishable, so a missing
  sidecar is fatal rather than silently rendered as 'n=?'.
  """
  path = os.path.join(input_dir, name + ".meta.json")
  if not os.path.exists(path):
    fail(
        "%s\n  provenance sidecar not found; every results CSV must be "
        "accompanied by one so a figure can state what produced it" % path
    )
  with open(path) as handle:
    return json.load(handle)


def replicate_count(frame):
  """Number of independent runs represented, from whichever id is present."""
  # trial_id before seed: a robustness sweep varies the trial index under one
  # seed, so keying on seed there would report a single replicate.
  for key in ("run_id", "trial_id", "seed"):
    if key in frame.columns:
      return int(frame[key].nunique())
  return 0


def stat_available(kind, n):
  """True when a sample of size n can support the named statistic."""
  if kind not in STAT_FLOORS:
    fail("no floor defined for statistic '%s'" % kind)
  return n >= STAT_FLOORS[kind]


# Colors sampled from the paper's figures, so the rendered panels match the
# published ones.
PAPER_COLORS = {
    "loadpush": "#2AA87E",
    "ldir": "#6B2D90",
    "ldd": "#F04E23",
    "tasks": "#5FBFE8",
    "halting": {
        "n_both": "#C9A7D8",
        "n_validation_only": "#A8CEE9",
        "n_interaction_only": "#2E9E77",
        "n_neither": "#F5B9CB",
    },
    "coarse": "#6B2D90",
    "coarse_light": "#CDB2DC",
    "smooth": "#3BAF85",
    "smooth_light": "#B7E0CD",
    "emergent_fill": "#B9DDEC",
    "emergent_dot": "#3FA0C8",
    "hardwired_fill": "#F8BCA6",
    "hardwired_dot": "#EF6540",
}

# Formula labels for the 32 standard tasks, indexed by task id. Mirrors the
# metadata table in src/core/tasks.cc, which the tests check against the
# implementation.
TASK_LABELS = [
    "n", "n+1", "n+2", "n+3", "n-1", "n-2", "-n", "2n",
    "3n", "4n", "2n+1", "-2n+3", "3n+1", "3n+7", "5n+2", "7n+3",
    "5n-2", "11n+7", "n$^2$", "-n$^2$+1", "n$^2$+2", "n$^2$+n", "n$^2$+2n",
    "n$^2$+n+1", "n$^2$+3n+2", "n$^2$-n", "2n$^2$+n", "-n$^2$+2n+1",
    "n$^3$", "n$^3$+n", "n$^3$+n$^2$+n", "n$^3$+n$^2$+n+3",
]


def apply_paper_style():
  """Matplotlib defaults matching the look of the paper's figures."""
  import matplotlib.pyplot as plt

  plt.rcParams.update({
      "font.family": "sans-serif",
      "font.sans-serif": ["Helvetica", "Arial", "DejaVu Sans"],
      "font.size": 11,
      "axes.labelsize": 13,
      "axes.titlesize": 12,
      "axes.spines.top": False,
      "axes.spines.right": False,
      "axes.linewidth": 1.2,
      "xtick.direction": "out",
      "ytick.direction": "out",
      "xtick.major.width": 1.2,
      "ytick.major.width": 1.2,
      "xtick.major.size": 4,
      "ytick.major.size": 4,
      "legend.frameon": False,
      "figure.facecolor": "white",
      "savefig.facecolor": "white",
  })


def config_box_text(meta, frame=None):
  """Summarizes key experiment configuration parameters for a corner box."""
  lines = []
  n = replicate_count(frame) if frame is not None else meta.get("n_replicates")
  if n:
    lines.append(f"Runs: {n}")
  if meta.get("max_epochs"):
    lines.append(f"Epochs: {meta['max_epochs']:,}")
  if meta.get("seed_start") is not None:
    lines.append(f"Base seed: {meta['seed_start']}")
  if meta.get("grid_rows") and meta.get("grid_cols"):
    lines.append(f"Grid: {meta['grid_rows']}x{meta['grid_cols']}")
  elif meta.get("grid"):
    lines.append(f"Grid: {meta['grid']}")
  return "\n".join(lines)


def stamp(ax, meta, frame=None, name="", loc="upper left", fontsize=7.5):
  """Draws a neat config summary box in the corner of a panel."""
  text = config_box_text(meta, frame)
  if not text:
    return
  bbox_props = dict(
      boxstyle="round,pad=0.35",
      facecolor="white",
      alpha=0.8,
      edgecolor="0.75",
      linewidth=0.75,
  )
  coords = {
      "upper left": (0.03, 0.96, "top", "left"),
      "upper right": (0.97, 0.96, "top", "right"),
      "lower left": (0.03, 0.04, "bottom", "left"),
      "lower right": (0.97, 0.04, "bottom", "right"),
      "center left": (0.03, 0.50, "center", "left"),
      "center right": (0.97, 0.50, "center", "right"),
      # Below the axes, clear of any data; for panels with no free corner.
      "below right": (0.98, -0.18, "top", "right"),
  }
  x, y, va, ha = coords.get(loc, (0.03, 0.96, "top", "left"))
  ax.text(
      x,
      y,
      text,
      transform=ax.transAxes,
      fontsize=fontsize,
      verticalalignment=va,
      horizontalalignment=ha,
      bbox=bbox_props,
      family="sans-serif",
      zorder=15,
  )
