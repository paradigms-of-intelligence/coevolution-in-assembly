# Co-evolution of self-replication and function in a digital primordial soup

Code for the simulations and figures of the paper:

> **"Co-evolution of self-replication and function in a digital primordial soup"**
> *Francesco Cicala\*, Eyvind Niklasson\*, Ettore Randazzo\*, Sami Boukortt,
> Alessio Basti, Mayalen Etcheverry, Rif A. Saurous, Ben Laurie, James Manyika,
> Blaise Agüera y Arcas, Blake A. Richards*
> [arXiv:2607.09211](https://arxiv.org/abs/2607.09211)

The simulation places a grid of random 32-byte Z80 programs into 32 spatial
niches, each niche assigned a polynomial task. Every epoch mutates the
population, validates each selected program on its niche's task, and pairs
programs for interaction: the two tapes are concatenated, executed on an
emulated Z80, and the result written back in their place. Replication is never
built in; a program persists only if its own code copies it. The experiments
measure how self-replication and task solving co-evolve from random bytes.

<img src="assets/soup.gif" width="384" alt="Primordial soup">

*A single 128x128 niche over 20,000 epochs with the task layer disabled. Each
pixel is one program, colored by averaging a fixed opcode-to-RGB map over its
32 bytes (unmapped bytes are black). Random noise is dark; the salmon sweep is
the spontaneous takeover of the first Load-Push replicators, later displaced
by a competing green Load-Push variant.*

Everything is standard C++17 with no external libraries; the Z80 emulator is
embedded and the simulation is multi-threaded with `std::thread`. Figures are
rendered by Python scripts from CSV output.

## Layout

```
experiment binary  ->  results/<fig>/*.csv  ->  plotting script  ->  figures/*.png
   (C++, bin/)         + *.meta.json            (Python, scripts/)
```

The binaries write raw counts in long format, one row per observation, with run
id and seed on every row. Percentages, means, confidence intervals and test
statistics are computed at plot time, so every derived number can be checked
against the raw rows. The column schemas live in `scripts/schemas.py`.

If a CSV is missing, lacks a column, or has the wrong type, the plot script
prints what it expected, names the command that produces the file, and exits
without writing a figure. There are no fallback values. When a sample is too
small for a statistic, the panel draws the observations, skips the test, and
says so on the axes.

Every CSV is written together with a `<name>.meta.json` file recording the
command line and parameters that produced it; the plot scripts read it. Keep
`--output_dir` under `results/`; both `results/` and `figures/` are gitignored.

## Building

Needs a C++17 compiler, a C11 compiler and pthreads.

```bash
make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu)
make test
```

or with CMake:

```bash
mkdir -p cmake_build && cd cmake_build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu)
ctest --output-on-failure
cd ..
```

Both put the binaries in `bin/`. The test suite is six targets and takes about
ten seconds.

## Smoke test

Exercises every binary and every script end to end in about two minutes:

```bash
python3 -m venv .venv && . .venv/bin/activate
pip install -r requirements.txt

./bin/run_fig2_spontaneous_replication --mode dynamics   --epochs 5 --replicates 2 --threads 4 --preset smoke --output_dir results/fig2
./bin/run_fig2_spontaneous_replication --mode robustness --trials 20             --threads 4 --preset smoke --output_dir results/fig2
./bin/run_fig3_effects_of_tasks --penalty_sweep true     --epochs 5 --replicates 2 --threads 4 --preset smoke --output_dir results/fig3
./bin/run_fig4_genealogy_heatmaps                        --epochs 5 --replicates 2 --threads 4 --preset smoke --output_dir results/fig4
./bin/run_fig5_curriculum                                --epochs 5 --replicates 2 --threads 4 --preset smoke --output_dir results/fig5

python3 scripts/plot_fig2.py            --input_dir results/fig2 --output_dir figures
python3 scripts/plot_fig3.py            --input_dir results/fig3 --output_dir figures
python3 scripts/plot_fig4_heatmaps.py   --input_dir results/fig4 --output_dir figures
python3 scripts/plot_fig5_curriculum.py --input_dir results/fig5 --output_dir figures
```

## Reproducing the experiments

One binary per figure; each binary runs all of its figure's arms. Figure 2 needs
two invocations into the same `--output_dir` (dynamics and robustness).

```bash
# Figure 2D/2E: replicator dynamics, four arms:
# {tasks, no tasks} x {LDIR allowed, LDIR blocked}.
./bin/run_fig2_spontaneous_replication --mode dynamics --epochs 5000 --replicates 100 --output_dir results/fig2

# Figure 2F: mutational robustness.
./bin/run_fig2_spontaneous_replication --mode robustness --trials 100 --output_dir results/fig2

# Figure 3A/3B: metabolic penalty sweep, C in {0.0, 0.1, ..., 0.7}.
./bin/run_fig3_effects_of_tasks --penalty_sweep true --epochs 2000 --replicates 100 --output_dir results/fig3

# Figure 4A/4B and the Figure 5A genealogy snapshot: seven pollination rates,
# the smooth-fitness arm, and the single-task control.
./bin/run_fig4_genealogy_heatmaps --epochs 10000 --replicates 100 --output_dir results/fig4

# Figure 5B/5C/5D: three curriculum arms, plus emergent vs hard-wired
# replication across four mutation rates.
./bin/run_fig5_curriculum --epochs 10000 --replicates 100 --output_dir results/fig5
```

All binaries take `--epochs`, `--seed`, `--threads` (0 = auto), `--replicates`,
`--preset`, `--output_dir`, and `--grid HxW` (default `512x1024`, the paper's
configuration; smaller power-of-two grids such as `256x128` run much faster,
with the 32 niches scaled down accordingly). In addition,
`run_fig2_spontaneous_replication` takes `--mode {dynamics,robustness}` and
`--trials`; `run_fig3_effects_of_tasks` takes `--penalty_sweep`;
`run_fig4_genealogy_heatmaps` takes `--single_task_id`. Unknown flags and
unparseable values are an error, not a warning. `--help` prints the full table.

The single-task control of Figure 4B evaluates the whole grid on one fixed task,
set by `--single_task_id` (default 21, `n^2+n`). The paper runs this control for
every task; one invocation covers one task, so repeat with other ids for wider
coverage.

## Rendering the figures

```bash
python3 scripts/plot_fig2.py            --input_dir results/fig2 --output_dir figures
python3 scripts/plot_fig3.py            --input_dir results/fig3 --output_dir figures
python3 scripts/plot_fig4_heatmaps.py   --input_dir results/fig4 --output_dir figures
python3 scripts/plot_fig5_curriculum.py --input_dir results/fig5 --output_dir figures
```

Error bars are computed from the CSVs at plot time: Wilson score intervals for
the robustness fractions, 95% confidence bands for the tasks-solved means, and
a fixed-seed bootstrap for the halting medians.

## Tests

`make test` / `ctest` runs six suites: the Z80 instruction set and 64-byte
circular addressing; the polynomial tasks; the canonical replicators and the
evolved paper genomes; grid geometry, duplicate-free pairing, cross-niche
pairing rates, and the `--grid` override; the lineage tracker; and short
simulation runs checking seed reproducibility, bit-identical results across
thread counts, curriculum advancement, and CSV export.

## Citation

```bibtex
@article{cicala2026coevolution,
  title={Co-evolution of self-replication and function in a digital primordial soup},
  author={Cicala, Francesco and Niklasson, Eyvind and Randazzo, Ettore and Boukortt, Sami and Basti, Alessio and Etcheverry, Mayalen and Saurous, Rif A. and Laurie, Ben and Manyika, James and Ag{\"u}era y Arcas, Blaise and Richards, Blake A.},
  journal={arXiv preprint arXiv:2607.09211},
  year={2026},
  url={https://arxiv.org/abs/2607.09211}
}
```

## License

Apache License 2.0, see [LICENSE](LICENSE). The Z80 emulator (`third_party/z80/`) is derived from
[superzazu/z80](https://github.com/superzazu/z80) (MIT License, Nicolas
Allemand), with a local extension for masking the LDIR-family instructions.

## Disclaimer

This is not an officially supported Google product. This project is not eligible
for the [Google Open Source Software Vulnerability Rewards Program](https://bughunters.google.com/open-source-security).

