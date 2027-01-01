# Vienna 2 · one-base updates

This draft builds on [#989](https://github.com/eternagame/EternaJS/pull/989) at `f5d27c7`. It reuses the paired and multiloop tables while preserving the original traceback.

## Memory cost and lifetime

**The cache retains 0.813 MiB at 400 bases and has no separate byte cap.** The source length guard is a representability check. It is not a practical memory budget. At 4,000 bases the retained payload alone would be about **61.25 MiB per module**. The largest timed case was 400 bases. A deployment limit for long inputs is an open review decision.

Let `T = n(n+1)/2 + 2`. Two 32-bit integer triangles, the scaled parameter record and the terminated sequence retain `8T + 210,336 + n + 1` bytes in this WASM32 build. That is **852,353 bytes** at 400 bases and **4,215,353 bytes** at 1,000. The cache descriptor and two control integers add 36 bytes. Only one predecessor is retained. The parent freed its tables after returning the fold. Here their ownership changes, and eligible edits update them in place. The saved parameter record coexists with the next freshly scaled record during comparison. The retained payload is distinct from peak heap usage, allocator overhead and total browser memory.

![Single-edit latency, savings by position and retained memory](single-edit.png)

## Equivalence proof

**Claim.** On the guarded synchronous EternaJS path, each incremental result has the parent's full MFE and exact chosen structure. Assume valid inputs, successful allocation and defined arithmetic in the parent and candidate.

### Preconditions

The wrapper accepts a normal linear single strand of uppercase A/C/G/U with no constraints or binding site, finite temperature, ordinary exterior traceback and the stock `dangles=2` model. The guard excludes G-quadruplexes, nonstandard energy or pairing modes, the lonely-pair filter and the other unsupported flags in `fold_temperature_edit`. The current sequence must have the same length and exactly one substitution relative to the retained sequence.

The freshly scaled parameter bytes from `stack` up to `model_details` must match, including temperature, loop energies and special-loop strings. The compared span is 210,292 bytes on the tested build. The leading identifier counts calls. The guard fixes the relevant model flags. The comparison uses alignment-safe loads and checks any remaining bytes. Differences in padding can only cause a full recomputation. The separate `MAX_NINIO` value and the direct-versus-masked scan selection must also agree. Failure of these tests disables reuse. Other entry points either invalidate history or cannot modify the detached arrays. The parent's unpaired shortcut clears the history.

### Dependency interval

Let `I = [i,j]` and let `I+` also contain its left and right neighbors. For `i=1` the left neighbor is `n`. For `j=n` the right neighbor is 1, following the encoded boundary bases. This is a conservative support set.

* The pair type depends on the endpoints. Every hairpin, mismatch and nested pair used by `c(i,j)` stays inside `I`. An inner multiloop split at `[i+1,j−1]` also has both exterior neighbors inside `I`.
* A multiloop stem in `fML(i,j)` can read both exterior neighbors under double dangles. Shorter fragments and each child of a split use only bases in `I+`. Thus the split minimum `D(i,j)` and `fML(i,j)` both have support within `I+`.
* Consequently if the edit lies outside `I+`, the two cached energies are equal to those of a new full calculation. The extra boundary tests in `edit_hits` are essential when the first or last base changes.

### Traversal and traceback

Start with the exact tables of a completed full fold. Process decreasing rows and increasing columns. On unchanged cells restore `Fmi[j]` from `fML(i,j)` and restore `cc[j]` from `c(i,j)` only if a pair is allowed. Otherwise preserve the row sentinel. The guard disables the lonely-pair filter, so the paired `cc` identity holds. All other cells use the parent's recurrence on already correct children.

The split list is rebuilt at every column, even in an unchanged prefix. Its insertion reads a strictly earlier column. The contribution of a skipped split minimum to its own `fML` is already present. With double dangles, the only other live consumer of `D(i,j)` is the enclosing `c(i−1,j+1)`. If that cell exists and is being recomputed, reconstruct `D(i,j)` from the exact list before row rotation. Otherwise no later transition needs this slot. This is why the implementation can retain two triangles instead of three.

Pair types, masks, the two mismatch rings and their bounds are rebuilt from the current input and completed child rows. The parent's lower bounds discard only non-improving candidates. The exterior prefix loop runs in full. By induction the tables read by traceback agree with a full fold. Every equality test is executed in the original order, so ties select the same branch. The final structure and MFE agree, and the resulting tables satisfy the predecessor invariant for chained edits and undo.

The worst-case running time is still cubic. Even a favorable edit requires quadratic work to visit intervals and rebuild supporting data.

## Measured limits

Across 93 edited states the paired median saving was **33.3%**. All ten boards of at least 300 bases improved, with a median saving of **65.8%**. Two short cases regressed, by 1.7% at 40 bases and 4.5% at 39 bases. The larger absolute median penalty was 0.010 ms. The overhead of checking the parameter record matters on short inputs.

All 93 archived transitions matched the parent in structure, MFE and ordered energy breakdown, including two end states with tied optimal choices. An additional check covered 5,174 ordered energy entries across the 186 endpoints. Native checks included 24 transitions across the direct/masked scan threshold.

## Replay and independent checks

The [anonymized timing data](timings.csv) cover one pair of consecutive archived solver states on each of 93 Group 4 puzzles. Each transition changes exactly one base. Ten puzzles span 302–400 bases, and eight of those edits are in the outer quarters. The position plot is descriptive. These observations do not estimate the edit distribution of human players.

Both builds processed the preceding state before the timer started. The edited state required an actual engine call. Timing covers the EternaJS `foldSequence` call, including the update, with rendering and network costs excluded. Each board had 8 paired trials with balanced order in warmed Release modules. The measurements used Node 24.24.0 on a shared Ryzen 7 5800X Linux workstation, pinned to one logical CPU per benchmark.

For each board the CSV reports the two median times and the medians of the paired differences and percentage savings. Percentage savings for a trial are `100 × (1 − incremental / full)`. The chart's mean times average the board medians. Aggregate time saved uses the ratio of their sums. The dashed line is the median of board-level paired percentages. These statistics need not agree. Memory estimates use binary MiB and the stated data layouts.

To compare independently, build this branch and its parent PR #989 in separate clean trees using the [library instructions](../../README.md). From the updated checkout run the [standalone regression checks](../compare-folds.cjs).

```sh
node lib/Vienna2/compare-folds.cjs /path/to/parent/vienna2.js /path/to/incremental/vienna2.js
```

This checks deterministic fixtures, including chained edits, undo, repeated states and length changes. The local run passed 303 structure and energy comparisons. The project test suite passed all 103 tests in 23 suites with the candidate module installed. The CSV supports checking the timing summaries and chart without publishing solver sequences. The standalone script does not replay those private inputs.
