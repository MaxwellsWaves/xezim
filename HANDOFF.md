# Handoff: `#0` after a VPI read-write callback

Testing to finish before opening a pull request to `aionhw/xezim`.

- **`fix/vpi-rw-inactive`** (4fc27a22): the fix and its regression test, one commit on
  `b51bd3be` (0.11.8). This is the branch to open the pull request from.
- **`handoff/vpi-rw-inactive`**: the same plus this file. Do not merge it.

## The bug

A process woken by a value written from `cbReadWriteSynch` that then executes
`#0` does not resume in that time slot. It resumes in the next slot, or never
if nothing else is scheduled. cocotb applies its writes from that callback, so
a testbench mixing cocotb and UVM stalls: UVM steps its phases with `#0`.

After the callback, `vpi_open_delta()` (`src/compiler/simulator/vpi_cb.rs`)
runs what the write woke. The `#0` parks the process in `inactive_queue`,
which the event loop does not look at when it picks the next time. An ordinary
tick is safe because `run_one_tick` ends with `promote_inactive_to_active()`.

### Standalone reproduction

`handoff/vpi-rw-inactive/` (this branch only) holds the regression test's
scenario as plain files: a VPI driver in C and two small designs. No cocotb or
UVM needed.

```bash
handoff/vpi-rw-inactive/run.sh [xezim-binary] [xezim-source-tree]
```

It exits 0 with the fix and 1 without it. Unpatched, steps 2 and 3 never happen
in `top.sv`, and happen at 50 instead of 0 in `top_later.sv`.

## The fix

`vpi_open_delta()` now makes the same call, unless `sva_post_nba_busy` is
set: `sva_post_nba` promotes its own.

## Status

| Check | Result |
|---|---|
| Regression scenario, driver and design run by hand | unpatched: only step 1 at time 0; patched: all 3 steps at time 0 |
| Five small cocotb cases (`#0`, mailbox, fork) | unpatched: 3 of 5 stall; patched: all finish at time 0 |
| AVL `examples/uvm/phases` and `adder` (UVM 2020.3.1) | unpatched: both fail; patched: both pass |
| New test in the `strings` suite | passes with the fix; not run without it |
| Full test suite, release build | 10,746 passed, 0 failed, 3 ignored |
| **Documentation test** | **not run** |
| **clippy, instruction count, JIT, seed comparison** | **not run** |

The suite was built with LTO off, 16 codegen units and no debug info, and the
test programs were run directly rather than through `cargo test`, with 3 test
threads. The build was made just before the fix was committed, from the same
source.

AVL's 89 other examples pass on both unpatched 0.11.8 and the patched build.

## Setup

Needs Rust 1.100 or later, `clang`, `clang++`, `llvm-ar`, `llvm-ranlib`, `cc`
and network access (the build clones UVM).

One `rustc` compiling xezim used about 6 GB, and more than one can run at once.
With less than 32 GB, set `CARGO_BUILD_JOBS=1` and
`CARGO_PROFILE_RELEASE_DEBUG=0`, and keep the target directory off a tmpfs.

```bash
git clone https://github.com/MaxwellsWaves/xezim.git && cd xezim
git switch fix/vpi-rw-inactive
git worktree add ../xezim-base b51bd3be    # unpatched, for comparison
```

## To do

1. **The new test fails without the fix.** It is known to pass with it.

   ```bash
   git restore -s b51bd3be src/compiler/simulator/vpi_cb.rs
   cargo test --release --test strings vpi_rw_write_inactive   # must fail
   git restore src/compiler/simulator/vpi_cb.rs
   ```

2. **Full suite, if anything changed.** `CONTRIBUTING.md` asks for the result in
   the pull request. It passes on `b51bd3be` plus the fix, so rerun it only
   after a rebase, or to have a plain `cargo test` result to quote. (The 9,906
   in `CONTRIBUTING.md` is older than this commit; expect 10,746 plus the
   documentation test.) Do not commit while it builds: the binary records the
   git revision, so cargo starts again. Run any failure in `../xezim-base` too, to see whether it is new.

   ```bash
   cargo test --release --no-fail-fast 2>&1 | tee suite.log
   grep -E '^test result|FAILED|^error' suite.log
   ```

   Look hardest at `strings` (`vpi_callbacks`, `vpi_deferred_rw_writes`,
   `vpi_sva_*`, `vpi_clocking_357`) and `scheduling`: they cover the order of
   the regions this change touches.

3. **The other CI steps** (`.github/workflows/test.yml`).

   ```bash
   cargo test --features jit --test perf --test scheduling --no-fail-fast -- --exact \
     cmp_branch_const::constant_comparison_branches_execute_on_each_native_backend \
     next_twelve_finish_barrier_371::native_finish_stops_following_assignment
   XEZIM_DPI_FIBERS=0 cargo test --test strings --no-fail-fast -- \
     dpi_export_task_waits dpi_semantics dpi_export_types
   ```

4. **Lint.** `cargo clippy --release`: nothing new against the base. The new
   test file is rustfmt-clean. `vpi_cb.rs` already differs from rustfmt in
   places this change does not touch; leave those alone.

5. **cocotb and UVM, after a rebase.** All of this passes on `b51bd3be` plus the
   fix. With cocotb 2.x and AVL's development install active,
   and both xezim trees built with `cargo build --release`:

   ```bash
   git clone -b feature/xezim https://github.com/MaxwellsWaves/avl.git
   git clone -b 2020.3.1 https://github.com/accellera-official/uvm-core.git
   export UVM_HOME=$PWD/uvm-core XEZIM_BIN_DIR=/path/to/xezim/target/release
   make -C avl/examples/uvm/phases sim SIM=xezim    # ends at 320 ns
   make -C avl/examples/uvm/adder  sim SIM=xezim    # 20 items, ends at 510 ns
   make -C avl/examples -j 4 sim SIM=xezim          # 89 passed
   ```

   Both UVM examples must fail with `XEZIM_BIN_DIR` pointing at the base. In
   the 89, `constraints/ml_float` alone takes over 3 minutes.

6. **Instruction count.** Required for event loop changes. The new call runs
   only after a VPI callback has fired, so use a cocotb design: run
   `avl/examples/adder/uvm_style` with each build, adding
   `SIM_CMD_PREFIX="perf stat -e instructions"`, and check the output matches.
   A design without VPI should not change at all.

7. **Determinism.** Run one design twice with `+seed=1` and diff the output.

## Worth a reviewer's attention

- `vpi_open_delta` is also called at the end of a slot, for leftover
  `cbNBASynch`/`cbReadWriteSynch` and for `cbAtEndOfSimTime`. The change
  applies there too, but only the `cbReadWriteSynch` route has been exercised.
- The nested scheduler (`src/compiler/simulator/processes/event_runs.rs`) also
  reaches it through `vpi_slot_end`. That route has not been tested.

## Before opening the pull request

- Rebase `fix/vpi-rw-inactive` on current `upstream/main` and rerun steps 1
  and 2 if anything came in.
- Include the suite result and instruction counts, and follow the wording rules
  in `CONTRIBUTING.md`.
