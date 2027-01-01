# Vienna 2 · exact loop pruning

This note compares the ViennaRNA 2.1.8 engine shipped as source with EternaJS at `80b1b8b` and the changes in this branch. The claim covers the returned structure as well as the minimum free energy (MFE).

## Equivalence argument

Assume a valid single-strand EternaJS call, the bundled energy model and index types, sufficient memory, and defined integer arithmetic including intermediate sums. The optimized traversal uses 32-bit unsigned masks and the bundled `MAXLOOP = 30`. A separate density estimate can select the original traversal. Its accuracy affects time only.

### Unpaired shortcut

`FullFoldTemperature` takes the shortcut only for a nonempty uppercase A/C/G/U string, empty constraints, ordinary exterior traceback, standard pairing, no nonstandard list and G-quadruplexes disabled. The prefix mask records exactly the letters seen so far. A compatible pair in either orientation would be detected at its second endpoint. If none of AU, GU or GC can occur, the standard pairing matrix gives no permissible inner or outer pair. Additional restrictions can only remove pairs. The exterior recurrence has only unpaired extensions, starting at zero. With zero pairs, `parenthesis_structure` emits one dot per position.

The wrapper sets the temperature and constraint mode before deciding, refreshes the pairing table and parameters, and releases the work arrays. The next ordinary fold sets its circular and constraint flags, initializes its model and sets the G-quadruplex flag before using them.

### Interior loops

Fix outer endpoints `i,j` and write the inner endpoints as `p=i+1+a` and `q=j−1−b`. Both offsets are nonnegative. The original size limit is exactly `a+b ≤ 30`. An inner pair must also have `q−p > TURN` and nonzero pair type.

1. Process rows in descending order of `i`. For each inner right endpoint `q`, bit `a` in its mask denotes the permitted pair `(i+1+a,q)`. The first eligible row starts with a zeroed mask. A row step shifts the old bits left and inserts the new pair at bit zero. The first insertion respects the minimum separation. Intersecting with the low `31−b` bits enforces the size limit exactly. Each set bit is visited once unless covered by the bound below.
2. At insertion, the paired-cell energy `c[p,q]` is final because `p>i`. There are at most 31 consecutive live values of `p`. Their residues modulo 32 are distinct. An overwritten ring slot therefore cannot be read by a live bit.
3. For generic shapes the Vienna 2 function `E_IntLoop` adds the length cost, the capped asymmetry penalty and two mismatch terms. This gives the integer sum `I(p,q) + S(a,b) + O(i,j)`, where `I` includes the energy of the inner cell and its reversed pair type. The generic set has both arms at least two, excluding 2×2, 2×3 and 3×2. The 1×n and n×1 cases with n ≥ 3 use their own `mismatch1nI` table. All remaining shapes, including stacks, use the existing scorer. The shortcut is disabled for a binding site's outer pair and when GU closure is restricted. Stack energy is recorded separately as before.
4. For fixed `q,b`, the smallest cached inner cost ever seen in that column is at most every live inner cost. Expired entries can only weaken this bound. The minimum size cost over all generic shapes for `b` is at most the cost of each feasible shape. Their sum plus the actual outer mismatch is therefore a lower bound, even for negative terms and even if the two minima occur at different offsets. When the bound is at least the current minimum, skipping those generic candidates leaves the minimum unchanged.

### Multiloop splits and ties

Let `M(x,y)` be the final `fML` value. If `MLbase = 0`, each supported dangle mode includes the free left extension, so `M(x,j) ≤ M(x+1,j)` throughout the legal right-fragment range. Keep the first legal split and each strict new minimum of the left cost. For a skipped split `k` there is an earlier retained `s` with `M(i,s) ≤ M(i,k)`. The extension inequality gives `M(s+1,j) ≤ M(k+1,j)`. Adding proves that `k` cannot lower the split minimum. As `j` increases, only one new upper index can enter, and its left cost is final. At nonzero base cost all splits are retained. The coaxial stacking search is separate and unchanged.

Induction over descending rows and ascending endpoints now preserves the paired, multiloop, auxiliary and exterior energies. Only minima are stored by the reordered scans. Traceback visits the original choices in their original order, including ties. No change to the original GU flag handling or circular traceback is included. This argument establishes equivalence to the existing implementation on its defined domain, not the validity of different parameter settings or of the underlying physical model.

## Measurements

![Time per fold and distribution of savings by stage](v2.png)

The [per-state timings](v2.csv) use the first, midpoint and last mixed attempts from each of 100 archived Group 4 solver runs. The midpoint is by attempt index. A mixed state contains at least three bases with no single base above 90%. The last attempt need not be a solution. All 100 boards were replayed with Vienna 2, regardless of their assigned engine. The 100 separate starting states are excluded from the figure and CSV.

Each point uses the median of six trials in a warm Node 24.24.0 process with a fresh EternaJS result cache per call. Three module instances ran in all six orders for each input. A second baseline instance is the timing control. For lengths up to 75 and 76–115, each trial averaged eight and three fresh calls respectively. Longer trials used one call. Time covers `foldSequence` only. Hardware was a Ryzen 7 5800X on Linux, using pinned processes on a shared machine and Emscripten 3.1.39 Release builds.

- Mean over 300 states fell from **17.53 to 4.07 ms**. Total time fell by **76.8%**, computed as one minus the ratio of sums. The median of the individual percentage savings was **70.6%**.
- Across the 42 states on the 14 boards of at least 300 bases, the mean fell from **79.22 to 17.19 ms**.
- Three of 300 states measured slower, all on 39- or 48-base boards. All three measured faster in a separate 36-trial recheck. The chart keeps the original measurements. Treat small differences as noisy.
- Every replay returned the same partner array, including the 100 additional starting states.

## Independent checks

Build each revision in a separate clean tree following the [library instructions](../../README.md). From the updated checkout run

```sh
node lib/Vienna2/compare-folds.cjs /path/to/original/vienna2.js /path/to/updated/vienna2.js
```

The [standalone script](../compare-folds.cjs) checks 188 deterministic structure and energy comparisons, including temperature changes, constraints, binding bonuses and ring boundaries. It does not need the archived inputs. The CSV contains anonymized times for checking the figure and summary statistics. It omits the solver sequences, so the standalone checks do not reproduce the archived workload.
