/*
 * Compare two EternaJS Vienna 1 Emscripten builds, outside the browser cache.
 * node lib/Vienna1/compare-folds.cjs before/vienna.js after/vienna.js [--large]
 * The optional large cases can take several minutes. Timings are descriptive.
 */
const assert = require('node:assert/strict');
const path = require('node:path');
const {performance} = require('node:perf_hooks');

function measure(engine, sequence, temperature, constraints) {
    const start = performance.now();
    const result = engine.FullFoldTemperature(temperature, sequence, constraints);
    try {
        return {structure: result.structure, energy: result.mfe, ms: performance.now() - start};
    } finally {
        result.delete();
    }
}

function generator() {
    let seed = 420101;
    return () => {
        seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
        return seed / 4294967296;
    };
}

async function main() {
    const [beforePath, afterPath, option] = process.argv.slice(2);
    if (!beforePath || !afterPath || (option && option !== '--large')) {
        throw new Error('Expected paths to the baseline and candidate vienna.js builds and optional --large');
    }
    const before = await require(path.resolve(beforePath))();
    const after = await require(path.resolve(afterPath))();
    let checks = 0;

    function compare(sequence, {temperature = 37, constraints = '', label, reverse = false} = {}) {
        const run = (engine) => measure(engine, sequence, temperature, constraints);
        const [base, candidate] = reverse ? [run(after), run(before)].reverse() : [run(before), run(after)];
        const context = label || `case ${checks + 1}`;
        assert.equal(candidate.structure, base.structure, context);
        assert.equal(candidate.energy, base.energy, context);
        assert.equal(candidate.structure.length, sequence.length, context);
        assert.ok(Number.isFinite(candidate.energy), context);
        if (!constraints && /^A+$/.test(sequence)) {
            assert.equal(candidate.structure, '.'.repeat(sequence.length));
            assert.equal(candidate.energy, 0);
        }
        checks++;
        if (label) {
            console.log([label, sequence.length, reverse ? 'BA' : 'AB',
                base.ms.toFixed(3), candidate.ms.toFixed(3)].join(','));
        }
    }

    console.log('case,length,order,baseline_ms,candidate_ms');
    for (const temperature of [10, 25, 37, 45, 70]) {
        for (const length of [5, 6, 8, 14, 33, 99]) {
            for (const constraints of ['', '.'.repeat(length), 'x'.repeat(length)]) {
                compare('A'.repeat(length), {temperature, constraints});
            }
        }
        compare('GGGGAAAACCCC', {temperature});
        compare('AAAAAAAA', {temperature, constraints: '((....))'});
    }

    // The old fill writes beyond its allocated range for lengths 1 and 2.
    // Check the analytical result directly, without calling the baseline there.
    for (let n = 1; n <= 4; n++) {
        for (const constraint of ['', '.'.repeat(n)]) {
            const result = measure(after, 'UGCA'.slice(0, n), 37, constraint);
            assert.equal(result.structure, '.'.repeat(n));
            assert.equal(result.energy, 0);
        }
    }

    // Include non-A unpairable alphabets and forced pairs that bypass the shortcut.
    for (const alphabet of ['AC', 'AG', 'CU', 'AU', 'GU', 'GC', 'ACGU']) {
        const sequence = alphabet.repeat(20).slice(0, 40);
        compare(sequence);
        compare(sequence, {constraints: '(' + '.'.repeat(38) + ')'});
    }

    // Cross the 32-row ring boundary and switch between sparse and dense scans.
    for (const n of [31, 32, 33, 63, 64, 65, 129]) {
        compare('ACGU'.repeat(Math.ceil(n / 4)).slice(0, n));
        compare('A'.repeat(n - 1) + 'U');
    }

    // Exercise the same binding site in both the sparse and the masked scan.
    const binding = (engine, sequence, bonus) => {
        const result = engine.FullFoldWithBindingSite(sequence, '', 1, 5, 20, 16, bonus);
        try {
            return {structure: result.structure, energy: result.mfe};
        } finally {
            result.delete();
        }
    };
    for (const suffix of ['', 'GC'.repeat(10)]) {
        const sequence = 'GAAAGGGGAAAACCCCAAAC' + suffix;
        const unbound = binding(after, sequence, 0);
        const bound = binding(after, sequence, 2000);
        assert.deepEqual(unbound, binding(before, sequence, 0));
        assert.deepEqual(bound, binding(before, sequence, 2000));
        assert.ok(bound.energy < unbound.energy);
        checks += 2;
        compare(sequence);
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
        compare(state, {temperature: 25});
        compare(input, {constraints: 'x' + '.'.repeat(n - 1)});
        compare(state);
    }

    const random = generator();
    const mixed = (n) => Array.from({length: n}, () => 'ACGU'[Math.floor(4 * random())]).join('');
    for (let i = 0; i < 180; i++) {
        const length = 6 + Math.floor(random() * 85);
        compare(mixed(length), {
            temperature: [10, 20, 37, 42, 55][i % 5],
            constraints: i % 3 === 0 ? 'x' + '.'.repeat(length - 1) : '',
            reverse: i % 2 === 1
        });
    }

    const large = option === '--large';
    for (const length of (large ? [400, 1000, 2000, 4000] : [400])) {
        compare('A'.repeat(length), {label: 'start'});
        for (const edits of [1, 4]) {
            const sequence = 'A'.repeat(length / 2) + 'U'.repeat(edits) + 'A'.repeat(length / 2 - edits);
            for (let trial = 0; trial < (length === 4000 ? 3 : 2); trial++) {
                compare(sequence, {label: 'edit' + edits, reverse: (trial + (edits === 4 ? 1 : 0)) % 2 === 1});
            }
        }
    }
    for (const length of (large ? [400, 1000, 2000] : [400])) {
        compare(mixed(length), {label: 'mixed'});
        compare(mixed(length), {label: 'mixed', reverse: true});
    }
    if (large) compare(mixed(4000), {label: 'mixed'});
    console.error(`${checks} matching structures and energies, plus 8 analytical short cases`);
}

main().catch((error) => {
    console.error(error);
    process.exitCode = 1;
});
