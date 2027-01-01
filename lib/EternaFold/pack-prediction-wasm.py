"""Pack portable and SIMD single-file Emscripten modules sharing the same JS ABI."""

import argparse
import base64
import difflib
import json
import re
from pathlib import Path


def pack(portable, simd, output):
    pattern = (
        r'wasmBinaryFile = "data:application/octet-stream;base64,([A-Za-z0-9+/=]+)";'
    )

    def read(path):
        glue = path.read_text()
        match = re.search(pattern, glue)
        if not match or glue.count("var asm = createWasm();") != 1:
            raise ValueError("Unsupported Emscripten single-file loader")
        wasm = base64.b64decode(match[1], validate=True)
        return re.sub(
            pattern, 'wasmBinaryFile = "data:application/octet-stream;base64,";', glue
        ), wasm

    glue, a = read(portable)
    other, b = read(simd)
    if glue != other:
        raise ValueError("The portable and SIMD glue must match")

    # Match whole stretches of bytecode/data, then merge small matches into
    # their neighbors. The module bytes are reconstructed verbatim at load time.
    def tokens(wasm):
        pieces = wasm.split(b"\x0b")
        return [s + b"\x0b" for s in pieces[:-1]] + [pieces[-1]]

    x, y = tokens(a), tokens(b)
    matches = difflib.SequenceMatcher(None, x, y, autojunk=False).get_matching_blocks()
    blocks = []

    def take(z, i, j):
        return b"".join(z[i:j])

    ax = by = 0
    for i, j, n in matches:
        common = take(x, i, i + n)
        if 0 < len(common) < 192:
            continue
        if ax < i or by < j:
            blocks.append((take(x, ax, i), take(y, by, j)))
        if n:
            blocks.append((common, common))
        ax, by = i + n, j + n
    if (
        b"".join(left for left, _ in blocks) != a
        or b"".join(right for _, right in blocks) != b
    ):
        raise ValueError("The packed payloads do not reproduce the original WASM bytes")

    def enc(value):
        return json.dumps(base64.b64encode(value).decode())

    parts = ",\n".join(
        enc(left) if left == right else f"(useSIMD ? {enc(right)} : {enc(left)})"
        for left, right in blocks
    )
    # A minimal, valid module returning v128.const 0. No required instruction
    # is introduced into the portable payload.
    probe = (
        [
            0,
            97,
            115,
            109,
            1,
            0,
            0,
            0,
            1,
            5,
            1,
            96,
            0,
            1,
            123,
            3,
            2,
            1,
            0,
            10,
            22,
            1,
            20,
            0,
            253,
            12,
        ]
        + [0] * 16
        + [11]
    )
    code = f"""if (!wasmBinary) wasmBinary = (function selectViterbiModule() {{
 var useSIMD = typeof WebAssembly.validate === "function" && WebAssembly.validate(new Uint8Array({json.dumps(probe)}));
 var parts = [{parts}];
 var selected = new Uint8Array(useSIMD ? {len(b)} : {len(a)});
 var offset = 0;
 for (var part of parts) {{
  var bytes = intArrayFromBase64(part);
  selected.set(bytes, offset);
  offset += bytes.length;
 }}
 return selected;
}})();
"""
    output.write_text(
        glue.replace("var asm = createWasm();", code + "var asm = createWasm();")
    )
    print(
        "portable",
        len(a),
        "SIMD",
        len(b),
        "blocks",
        len(blocks),
        "packed JS",
        output.stat().st_size,
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("portable", "simd", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    pack(args.portable, args.simd, args.output)
