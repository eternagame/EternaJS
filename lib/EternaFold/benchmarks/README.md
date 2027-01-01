# EternaFold and ThreshKnot · shared prediction engine

This branch changes two paths through the same EternaFold library. The editor can request a Viterbi structure without also computing a constrained partition score. ThreshKnot still consumes a full ordered probability list. The legacy energy-returning interface remains available.

## Equivalence argument

The reference is the EternaJS implementation at `80b1b8b`, including its patch on EternaFold `62fbb1c`. The claim concerns valid nonempty single-strand game inputs, the fixed bundled weights and feature flags, sequential calls, representable sizes, successful allocations and the same floating-point semantics. The proof compares outputs to the original implementation. It makes no claim that the scoring model is physically exact.

### Shared model and API boundaries

The embedded parameter file is fixed. With zero evidence sources, registration maps logical weights to score fields. Loading weights fills those fields and invalidates derived caches. Loading a sequence initializes indices, bases and admissibility independently of those weights. These steps therefore commute for the prediction path. The frozen template drops the registration pointer and owns no sequence. Per-call copies hold their own numerical fields and workspace. The only inter-call optimization state is the structure-only edit history, scoped to a model generation.

The original unconstrained Inside pass writes Inside tables and a deterministic score cache. Viterbi initializes the cache itself and reads no Inside tables. Omitting that pass cannot affect the structure. For `FullFoldDefault`, the engine loads the chosen mapping again, applies its constraints and recomputes Inside with fresh tables. The ordinary Inside path retains the original order of operations. Its skipped empty loops have lower endpoint greater than upper endpoint. Thus the same mapping produces the same negative log partition score. The new `FoldStructure` entry point returns only the structure. Older library builds still use `FullFoldDefault` in the client.

### Ordered single-loop enumeration

For outer indices `i,j` and left index `p`, the old descending scan visits eligible right endpoints from `j` down to

```text
max(p + 2, p − i + j − 30, last_required_pair[j]).
```

The last term encodes the first position the old loop could reach but could not pass without leaving a required base unpaired. The left-side break is unchanged. For `p > j−2` the range is empty. Otherwise it contains at most 31 consecutive positions. Bit `t` denotes the allowed pair `(p+1,j−t)`. Selecting and clearing the lowest set bit enumerates exactly the old surviving endpoints in descending order. Viterbi retains 31 rows because only `i ≤ p ≤ i+30` can be read. The probability paths rebuild their bit windows for the current constraints.

### Viterbi bounds, splits and ties

For a fixed `p−i ≥ 2`, the enabled nucleotide-specific extras vanish. Only 0×1, 1×0 and 1×1 have such extras in the bundled model. Stacking has its own expression. An interval of at most 31 right endpoints intersects at most two aligned blocks of 32. For each additive term, its maximum over the covering blocks or legal sizes bounds its value at every candidate. Maxima may come from different positions. This makes the bound looser but never smaller.

The bound adds these maxima in the scoring order. Rounded finite addition is monotone in each operand, so the bound remains an upper bound after rounding. Skipping a group whose bound is at most the incumbent is safe because the original update accepts only a strict improvement. Surviving scores retain the same operand order and tie rule.

For each endpoint, the split accumulator receives the same eligible `FM1[i,k] + FM[k,j]` terms in increasing `k`. A contribution can be sent when `FM1[i,k]` becomes final because the later row `FM[k,·]` is already final. The candidate admission test is unchanged. Vector lanes update different endpoints, with the same float addition and strict comparison as the scalar loop. No horizontal reduction occurs. Thus both the score and the first winning split are preserved.

### Reuse after edits

The induction invariant is that the saved values and traceback indices match a full computation for the saved sequence, model generation and length. With the active feature set, a cell `(i,j)` depends only on the inclusive interval `[i,j+1]` including its flanking positions and fixed boundary sentinels. Local scoring reads within it. Every child interval of the inner-pair and split recurrences is contained in it.

Proceed by descending row and ascending endpoint. A cell whose dependency interval has no edit remains valid by the invariant. Affected paired entries are reset, and affected cells are recomputed from already valid children. Unchanged prefixes still contribute their splits to later endpoints. The rolling single-loop rows are rebuilt far enough beyond the last change to cover every dirty cell. The global exterior table is always recomputed. Consequently the selected structure and traceback agree after every edit. A length or model change invalidates history, and a call that bypasses history cannot change the saved sequence associated with its tables. The six retained tables are capped at 32 MiB per module.

### ThreshKnot probabilities and postprocessing

In dot-plot Inside, just before endpoint `j` is read, the row accumulator contains the ordered log-addition of `FM1[i,k] + FM[k,j]` for `i < k < j`. Its initial value and increasing order of `k` match the original. This holds by induction as each completed split sends its contribution to later endpoints. It includes the finite negative sentinel terms. Outside and Posterior keep their update order. The removed Posterior split sum had no consumer.

For a stored float `x`, the old extraction first retained `x ≥ float(1e−5)` and then discarded values below the double literal `1e−5`. The float cutoff rounds slightly downward, so the combined test is exactly `double(x) ≥ 1e−5`. NaNs fail the first test and the new test. Traversal order is unchanged. Reading the live posterior vector also removes the old mismatched array deallocation. Equivalence concerns the values produced before that old cleanup.

An all-A input has no permitted pair. Its ordered plot is empty and its structure entirely unpaired. With just one non-A position, all candidate contacts must share that position. Even if tied contacts survive and the partner array is asymmetric, the stem scan only visits ordered pairs with the left endpoint first, once per left endpoint. Contacts sharing a right endpoint cannot be adjacent nested pairs. A contact ending at the shared base and another starting there cannot be nested either. No two-pair stem survives the existing minimum length of two. This latter shortcut applies **only to the final structure**, never to a requested plot. For all other inputs the ordered triples, per-iteration membership test (`Set.has` and `Array.includes` both use SameValueZero), thresholds, tie handling and final filtering are unchanged.

## Measurements

The figures compare the ordinary portable Release build to the original. The optional SIMD build is a separate column in each CSV.

![EternaFold times and distribution of savings](ef.png)

![ThreshKnot times and distribution of savings](tk.png)

|Path|Mean before|Mean after|Total time saved|Median individual saving|Mean with optional SIMD|
|-|-|-|-|-|-|
|[EternaFold](ef.csv)|66.94 ms|3.79 ms|94.3%|94.2%|3.46 ms|
|[ThreshKnot](tk.csv)|121.35 ms|88.34 ms|27.2%|32.0%|88.95 ms|

All 300 mixed states were faster on each portable path. On the 42 states from 14 boards of at least 300 bases, mean time fell from 301.18 to 16.56 ms for EternaFold and from 574.93 to 422.80 ms for ThreshKnot. SIMD gave no clear additional benefit for ThreshKnot. No initial download or module startup cost is included.

### Method and limits

The sample covers 100 Group 4 puzzles at three points in archived solver runs. We used the first attempt, a distinct attempt nearest the midpoint by index and the last attempt. Each contains at least three bases with none above 90%. The last attempt need not be a solution. These puzzles were originally assigned to Vienna engines. Replaying them with both paths compares identical workloads and does not establish a typical human workload or native ThreshKnot puzzle distribution.

Each point is the median of six trials with all six orders of baseline, updated portable and optional SIMD modules. Modules were warm and each timed EternaJS `foldSequence` call used a fresh result cache. The compiled model stays loaded. The replay does not intentionally prime single-edit history. EternaFold trials up to 75 bases average two calls. Other trials use one. Timings exclude rendering and networking. Host was a shared Ryzen 7 5800X Linux workstation with pinned processes, Node 24.24.0 and Emscripten 3.1.39. Total time saved is one minus the ratio of summed times. Each lower plot uses the individual ratios. The CSVs contain anonymized times without the underlying solver sequences.

Both candidate builds matched the original partner arrays on all 400 inputs per path, including 100 extra factory starts excluded from the charts. Ordered probability triples matched exactly across 719,891 entries, counting each input once.

## Independent checks

Build each revision in a separate clean tree following the [library instructions](../../README.md). Run the [deterministic differential checks](../compare-predictions.cjs) from the updated checkout.

```sh
node lib/EternaFold/compare-predictions.cjs /path/to/original/eternafold.js /path/to/updated/eternafold.js
```

The script interleaves edits, full energy requests and plot requests. It covers 81 states and 26,481 ordered probability triples. These fixtures are independent of the archived timing sample.

### Optional SIMD packaging

The default build stays portable. For the optional variant, build a second clean Release tree with `EMCC_CFLAGS=-msimd128` for both configuration and compilation. Keep the two outputs in separate directories. With the tested Emscripten 3.1.39 single-file loader, run

```sh
python3 lib/EternaFold/pack-prediction-wasm.py portable/eternafold.js simd/eternafold.js combined.js
node lib/EternaFold/compare-predictions.cjs original/eternafold.js portable/eternafold.js simd/eternafold.js combined.js
```

The packer checks that both builds have the same JavaScript glue and that their bytes can be reconstructed exactly. It rejects unsupported loader layouts. The combined loader selects the SIMD payload only when the runtime validates its feature probe. The dual file is larger than the portable build and requires a separate packaging step.
