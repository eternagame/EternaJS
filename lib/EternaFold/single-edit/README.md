# ThreshKnot · one-base updates

This draft builds on the portable module from [#990](https://github.com/eternagame/EternaJS/pull/990) at `4d20764`. It reuses part of the Inside calculation on the probability path. Outside, Posterior, probability extraction and the final ThreshKnot decision still run.

## Memory cost and lifetime

**The new dot-plot history can retain up to 32 MiB of float tables per module, in addition to the separate Viterbi history in #990.** If both histories are populated, their combined table budgets are 64 MiB. The two paths are independent. Using only one path need not populate both.

At length `n` the three Inside triangles hold `12(n+1)(n+2)/2` bytes of float data. This is **967,212 bytes (0.922 MiB)** at 400 bases, **6,018,012 bytes** at 1,000 and **33,545,160 bytes** at 2,363. Above 2,363 bases the table budget rules out retention. The saved sequence, model reference, vector metadata and any excess capacity are additional. One predecessor is kept. The active engine borrows these vectors by swapping ownership. They remain live after return, whereas the parent discarded its Inside workspace. The budget does not cap total WebAssembly memory, other work arrays, JavaScript caches or the browser's peak resident memory.

![Single-edit latency, savings by position and retained memory](single-edit.png)

## Equivalence proof

**Claim.** For a valid game call under the conditions below, the ordered output triples and the final partner array are identical to the full evaluation of #990. The argument preserves the actual floating-point operation sequence and does not rely on associativity.

### Eligibility and lifetime

The input must be an unconstrained uppercase A/C/G/U strand under the same fixed prediction model generation, with the same length and the same finite temperature representation. The character comparison must find exactly one substitution. The active model has no profile, isolated-pair or helix-length features. Every call reconstructs sequence data, admissible pairs, windows, constraints and score caches. A new model or length, a temperature change, repeated input, multiple edits or an unsupported configuration takes the full path or the parent's existing shortcut. The all-A shortcut clears dot-plot history. History is invalidated before borrowing the vectors and published only after the new computation succeeds.

### Inside support

Use one-based sequence positions and the original table indices `0 ≤ i ≤ j ≤ n`. A sufficient support interval for each of `FCi`, `FM1i` and `FMi` at `(i,j)` is `[i,j+1] ∩ [1,n]`.

* For `FCi`, the closing pair, hairpin, stack and single-loop features lie within this support. The nested child `FCi[p+1,q−1]` uses `[p+1,q]` with `i ≤ p` and `p+2 ≤ q ≤ j`.
* For `FM1i`, the paired child, the shifted `FM1i[i+1,j]` and the junction score are contained in that interval. The junction can read the right neighbor `j+1`.
* For `FMi`, the split children have supports `[i,k+1]` and `[k,j+1]`. The remaining unpaired-run terms also stay within the interval. The original flattened read at `offset[i]+i−1` for `i>0` is the preceding row's final column, which remains the same negative sentinel.

Take a full calculation as the base case. Traverse decreasing rows, increasing columns and the original cell order. Each child is already final. For edit position `d`, the old cells with `i>d` or `j+1<d` have unchanged support and may be retained. That is `((n−d)(n−d+1) + d(d−1))/2` cells per triangle. All remaining rows start at `max(i,d−1)`. The paired cell is reset to the sentinel before checking admissibility, including when a formerly allowed pair disappears. The other write conditions depend only on indices and length.

### Ordered split accumulation

The row accumulator for split sums starts fresh. Write `h = max(i,d−1)`. For every affected endpoint `end ≥ h`, the skipped prefix contributes splits `i+1 … h−1` in increasing order. The regular loop then appends `h … end−1` subject to the original legal split range. Every operand is final by induction. This reproduces the original ordered log-additions, including the sentinel and rounding behavior. Single-loop traversal order is unchanged. The exterior prefix runs in full. Thus the repaired tables equal a fresh run, and the invariant holds for another edit or undo.

### Why stop here?

The Outside recurrence reads both exterior prefixes and other intervals. A change outside a local Inside interval can change the weight of the surrounding context. Posterior probabilities also depend on global normalization. Across the 93 transitions, **159,623 posterior entries changed at positions with reusable Inside cells**. Every transition exhibited this effect. The Inside rule cannot simply be applied to those other tables.

Both global phases run from the exact repaired Inside values in their original order. Thus probability packing encounters the same values at the same indices with the same cutoff. The TypeScript client sees the same ordered list, maxima, ties and stem filter. This also preserves the final pairing. The conclusion assumes defined indices, successful allocations, the same model and ordinary sequential WASM floating-point execution. Worst-case time remains cubic.

## Measured limits

Across 93 edits the paired median saving for the full client call was **21.6%**. The ten boards of at least 300 bases saved **28.3%** by the same statistic, with **29.2%** on a separate repeat. All 93 board medians improved. Of 744 individual comparisons, 26 were slower. In a separate instrumented run, Inside alone improved by a median 45.8% but one 39-base board regressed by 2.9% in total client time.

The 93 edited states matched on all 208,018 ordered probability triples and 13,269 client partner entries. A separate diagnostic build matched all 9,671,625 checked 32-bit table words in the edited states, including entries suppressed by the output cutoff.

## Replay and independent checks

The [anonymized timing data](timings.csv) cover one pair of consecutive archived solver states on each of 93 Group 4 puzzles. Each transition changes exactly one base. Ten puzzles span 302–400 bases, and eight of those edits are in the outer quarters. The position plot is descriptive. These observations do not estimate the edit distribution of human players.

Both builds processed the preceding state before the timer started. The edited state required an actual engine call. Timing covers the EternaJS `foldSequence` call, including the update, with rendering and network costs excluded. Each board had 8 paired trials with balanced order in warmed Release modules. The measurements used Node 24.24.0 on a shared Ryzen 7 5800X Linux workstation, pinned to one logical CPU per benchmark.

For each board the CSV reports the two median times and the medians of the paired differences and percentage savings. Percentage savings for a trial are `100 × (1 − incremental / full)`. The chart's mean times average the board medians. Aggregate time saved uses the ratio of their sums. The dashed line is the median of board-level paired percentages. These statistics need not agree. Memory estimates use binary MiB and the stated data layouts.

To compare independently, build this branch and its parent PR #990 in separate clean trees using the [library instructions](../../README.md). From the updated checkout run the [standalone regression checks](../compare-predictions.cjs).

```sh
node lib/EternaFold/compare-predictions.cjs /path/to/parent/eternafold.js /path/to/incremental/eternafold.js
```

This checks deterministic fixtures, including chained edits, undo, repeated states and length changes. The local run passed 181 structures, energies and ordered plots with 59,486 probability triples. The project test suite passed all 103 tests in 23 suites with the candidate module installed. The CSV supports checking the timing summaries and chart without publishing solver sequences. The standalone script does not replay those private inputs.
