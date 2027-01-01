/*
 * node lib/Vienna2/compare-folds.cjs baseline/vienna2.js candidate/vienna2.js
 * Standalone regression cases. These do not require the archived game states.
 */
const assert = require('node:assert/strict');
const path = require('node:path');

function read(result) {
    try {
        return [result.structure, result.mfe];
    } finally {
        result.delete();
    }
}

async function main() {
    const paths = process.argv.slice(2);
    assert.equal(paths.length, 2, 'Pass the baseline and candidate Vienna 2 modules');
    const [before, after] = await Promise.all(paths.map((file) => require(path.resolve(file))()));
    let cases = 0;
    function compare(sequence, temperature = 37, constraints = '') {
        const run = (lib) => read(lib.FullFoldTemperature(temperature, sequence, constraints));
        const ref = run(before);
        assert.equal(ref[0].length, sequence.length);
        assert.ok(Number.isFinite(ref[1]));
        assert.deepEqual(run(after), ref, 'Mismatch at case ' + cases);
        cases++;
    }

    for (const temp of [10, 37, 55]) {
        for (const pattern of ['A', 'AC', 'AG', 'CU', 'AU', 'GC', 'GU', 'ACGU']) {
            const seq = pattern.repeat(40).slice(0, 40);
            compare(seq, temp);
            compare(seq, temp, '(' + '.'.repeat(38) + ')');
        }
    }

    // Straddle the ring size and change the scan density between calls.
    let seed = 420101;
    for (const n of [30, 31, 32, 33, 63, 64, 65, 99, 129, 301, 400]) {
        compare('A'.repeat(n - 1) + 'U');
        compare('GC'.repeat(Math.ceil(n / 2)).slice(0, n));
        for (let k = 0; k < (n > 150 ? 2 : 12); k++) {
            const seq = Array.from({length: n}, () => {
                seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
                return 'ACGU'[seed >>> 30];
            }).join('');
            compare(seq, [20, 37, 45][k % 3], k % 2 ? 'x' + '.'.repeat(n - 1) : '');
        }
    }

    // Exercise one-edit reuse, including boundary reads, undo and invalidation.
    for (const n of [31, 32, 33, 65, 129]) {
        const input = 'ACGU'.repeat(Math.ceil(n / 4)).slice(0, n);
        let state = input;
        compare(state);
        for (const at of [0, n - 1, 1, n - 2, Math.floor(n / 2)]) {
            const base = state[at] === 'A' ? 'U' : 'A';
            const next = state.slice(0, at) + base + state.slice(at + 1);
            compare(next);
            compare(state);
            compare(next);
            state = next;
        }
        compare(state);
        compare(input);
        compare('A'.repeat(n));
        compare(input);
        compare(state, 25);
        compare(input, 37, 'x' + '.'.repeat(n - 1));
        compare(state);
    }

    // Binding-site scoring must still run when the generic shortcut is disabled.
    for (const suffix of ['', 'GC'.repeat(10)]) {
        const seq = 'GAAAGGGGAAAACCCCAAAC' + suffix;
        const bind = (lib, bonus) => read(lib.FullFoldWithBindingSite(seq, '', 1, 5, 20, 16, bonus));
        const unbound = bind(before, 0);
        const bound = bind(before, 2000);
        assert.ok(bound[1] < unbound[1]);
        assert.deepEqual(bind(after, 0), unbound);
        assert.deepEqual(bind(after, 2000), bound);
        cases += 2;
        compare(seq);
    }
    console.log(cases + ' matching structures and energies');
}

main().catch((err) => {
    console.error(err);
    process.exitCode = 1;
});
