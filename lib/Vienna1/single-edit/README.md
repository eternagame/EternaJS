# Vienna 1 · one-base updates

This draft builds on [#988](https://github.com/eternagame/EternaJS/pull/988) at `2cb9660`. It reuses interval minima after a single substitution in the normal game fold. The previous answer is never returned in place of solving the new state.

## Memory cost and lifetime

**One eligible fold now leaves about 0.92 MiB live at 400 bases, or 24.01 MiB at the 2,048-base limit, per module.** The previous wrapper released the folding arrays after each call. There is one saved state, including after the first eligible call even if no edit follows. A longer input takes the full path.

With `T = n(n+1)/2 + 2` and 32-bit integers, the three retained triangles and sequence occupy `12T + n + 1` bytes. Two existing work arrays change ownership. Only the saved split triangle and sequence, `4T + n + 1` bytes, are additional allocations beyond those work arrays during a full fill. At 400 bases those two figures are **962,825 bytes retained** and **321,209 additional bytes**. At 1,000 bases the retained payload is 6,007,025 bytes. These are storage calculations. They exclude bookkeeping, temporary work buffers and allocator overhead. Freeing a buffer need not shrink WebAssembly linear memory.

![Single-edit latency, savings by position and retained memory](single-edit.png)

## Equivalence proof

**Claim.** For a supported call following a completed eligible predecessor, the returned dot-bracket structure and MFE are the same as a full evaluation by the parent PR. We assume the stock model, defined indices and integer arithmetic, successful ordinary allocations and a synchronous module instance.

### Domain and initialization

The incremental entry requires one standard uppercase A/C/G/U strand of 5–2,048 bases, an empty constraint string, ordinary exterior traceback, `dangles=1`, standard pairing and energy settings, no binding site, no lonely-pair filter, and the other model guards in `fold_game_edit`. The current temperature must be in [0,100] °C and exactly equal to the saved temperature. The two strings must have equal length and differ at exactly one position.

Nonmatching calls use a full calculation or the parent's existing unpairable shortcut. Incompatible state is discarded. If allocating optional history fails, the ordinary calculation remains available. A full eligible calculation seeds the induction by storing the paired energy `c`, multiloop energy `fML` and split minimum `D` before row rotation. Short-interval sentinels are initialized as in the parent.

### Locality

Let `h` be the one-based edit position. For a legal interval `[i,j]`, all three stored quantities depend only on this interval under the guarded model.

1. For `c(i,j)`, the closing bases, hairpin features, stack and mismatch positions are inside the endpoints. Each nested pair and each fragment used to close a multiloop is strictly inside.
2. For `fML(i,j)`, a shorter fragment has contained support. In the single-dangle mode the exposed bases are at the interval ends. Other dangle modes and the lonely-pair rule would require a different argument and are excluded.
3. The split cost `D(i,j)` is the minimum over allowed splits of `fML(i,k) + fML(k+1,j)`, initialized with the same sentinel. Both children are shorter subintervals.

### Preservation and ties

Traverse decreasing `i` and increasing `j`. Assume every processed child has its full new value. When `j < h` or `i > h`, the support is unchanged, so the three stored minima equal their new full values. Restore `Fmi[j]` and `DMLi[j]` from these minima. For a permitted pair the guarded model gives `cc[j] = c(i,j)`. For a disallowed pair leave the fresh row's original sentinel untouched. The usual rotations thus supply the same live values to subsequent rows.

The split list is extended before deciding to skip a cell. It only reads an earlier column, so the prefix seen by the next recomputed cell is identical. Pair types, rolling masks, mismatch costs and column bounds are rebuilt. The parent's density selector chooses between equivalent scans, and a column bound only rejects candidates that cannot lower the current minimum. The proof does not require the scan choice to stay constant.

For an interval containing `h`, the original recurrence reads the correct children by induction and writes the new minima. This proves the invariant over the entire traversal. All exterior prefixes are then recalculated in order. Original traceback tests the same integer equalities in the same order, so every tied decision and the selected structure agree. The completed state is a valid predecessor for the next edit, including an undo.

If `L(m) = max(0,m−4) max(0,m−3)/2`, exactly `L(h−1) + L(n−h)` legal cells avoid their interior and split searches on an eligible edit. Work remains at least quadratic in the traversal. A central edit can still require cubic work.

## Measured limits

Across 93 edits the paired median saving was **34.0%**. The ten boards of at least 300 bases saved **60.9%** by the same statistic, with **60.7%** on a separate repeat. All 93 board medians improved, although 59 of 1,116 individual comparisons were slower. Preparing the predecessor cost a median **2.7% extra**. Counting both calls reduced the median saving to **15.9%**. A 62-base case was 0.8% slower for the two calls together.

The full partner arrays, MFE and ordered energy breakdown matched on all 93 archived edits. Checks also covered eight verified ties. A separate native audit compared 4,855,635 cells across 343 requests.

## Replay and independent checks

The [anonymized timing data](timings.csv) cover one pair of consecutive archived solver states on each of 93 Group 4 puzzles. Each transition changes exactly one base. Ten puzzles span 302–400 bases, and eight of those edits are in the outer quarters. The position plot is descriptive. These observations do not estimate the edit distribution of human players.

Both builds processed the preceding state before the timer started. The edited state required an actual engine call. Timing covers the EternaJS `foldSequence` call, including the update, with rendering and network costs excluded. Each board had 12 paired trials with balanced order in warmed Release modules. The measurements used Node 24.24.0 on a shared Ryzen 7 5800X Linux workstation, pinned to one logical CPU per benchmark.

For each board the CSV reports the two median times and the medians of the paired differences and percentage savings. Percentage savings for a trial are `100 × (1 − incremental / full)`. The chart's mean times average the board medians. Aggregate time saved uses the ratio of their sums. The dashed line is the median of board-level paired percentages. These statistics need not agree. Memory estimates use binary MiB and the stated data layouts.

To compare independently, build this branch and its parent PR #988 in separate clean trees using the [library instructions](../../README.md). From the updated checkout run the [standalone regression checks](../compare-folds.cjs).

```sh
node lib/Vienna1/compare-folds.cjs /path/to/parent/vienna.js /path/to/incremental/vienna.js
```

This checks deterministic fixtures, including chained edits, undo, repeated states and length changes. The local run passed 436 structure and energy comparisons plus eight analytical short cases. The project test suite passed all 103 tests in 23 suites with the candidate module installed. The CSV supports checking the timing summaries and chart without publishing solver sequences. The standalone script does not replay those private inputs.
