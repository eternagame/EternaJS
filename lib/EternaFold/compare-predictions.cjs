/*
 * node lib/EternaFold/compare-predictions.cjs before.js after.js [other-build.js ...]
 * Tests deterministic inputs, independently of the archived replay timings.
 */
const assert = require('node:assert/strict');
const path = require('node:path');

function full(lib, seq) {
    const result = lib.FullFoldDefault(seq, 0.7);
    try {
        return [result.structure, result.mfe];
    } finally {
        result.delete();
    }
}

function plot(lib, seq) {
    const result = lib.GetDotPlot(0, seq);
    const values = result.plot;
    try {
        const data = Array.from({length: values.size()}, (_, index) => values.get(index));
        assert.equal(data.length % 3, 0);
        return [result.energy, data];
    } finally {
        values.delete();
        result.delete();
    }
}

async function main() {
    const paths = process.argv.slice(2);
    assert.ok(paths.length >= 2, 'Pass a baseline and at least one candidate');
    const [original, ...candidates] = await Promise.all(paths.map((file) => require(path.resolve(file))()));
    let cases = 0;
    let triples = 0;

    function check(seq) {
        const ref = full(original, seq);
        const expected = plot(original, seq);
        assert.equal(ref[0].length, seq.length);
        assert.ok(Number.isFinite(ref[1]));
        triples += expected[1].length / 3;
        for (const lib of candidates) {
            // Interleave all three APIs so that previous edits can affect the next call.
            assert.equal(lib.FoldStructure(seq), ref[0]);
            assert.deepEqual(plot(lib, seq), expected);
            assert.deepEqual(full(lib, seq), ref);
        }
        cases++;
    }

    let seed = 420101;
    for (const n of [8, 31, 32, 33, 64, 65, 129, 80, 31]) {
        const seq = Array.from({length: n}, () => {
            seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
            return 'ACGU'[seed >>> 30];
        });
        check(seq.join(''));
        for (const index of [0, n - 1, Math.floor(n / 2), 1]) {
            seq[index] = seq[index] === 'A' ? 'U' : 'A';
            check(seq.join(''));
        }
        check('A'.repeat(n));
        check(seq.join(''));
        check('U' + 'A'.repeat(n - 1));
        check('GC'.repeat(Math.ceil(n / 2)).slice(0, n));
    }
    // Exercise one-edit reuse, including boundary reads, undo and invalidation.
    for (const n of [31, 32, 33, 65, 129]) {
        const input = 'ACGU'.repeat(Math.ceil(n / 4)).slice(0, n);
        let state = input;
        check(state);
        for (const at of [0, n - 1, 1, n - 2, Math.floor(n / 2)]) {
            const base = state[at] === 'A' ? 'U' : 'A';
            const next = state.slice(0, at) + base + state.slice(at + 1);
            check(next);
            check(state);
            check(next);
            state = next;
        }
        check(state);
        check(input);
        check('A'.repeat(n));
        check(input);
    }

    assert.ok(triples > 0);
    console.log(cases + ' matching structures, energies and ordered plots with ' + triples + ' triples');
}

main().catch((err) => {
    console.error(err);
    process.exitCode = 1;
});
