# WebKit 2.54 with fast JavaScript and WebAssembly on 32-bit ARM

WPE WebKit and WebKitGTK 2.54 switched the JavaScript compilers off on ARMv7 and removed WebAssembly there, so a 32-bit ARM chip only gets an interpreter. 2.52 still had both. These patches put them back on top of 2.54.

**Work in progress, 31 December 2026.** Everything here ran in QEMU on an emulated Cortex-A7, with the `jsc` shell only. Nothing has run on real hardware, and the complete WPE WebKit hasn't been built from this source yet.

## The patches

30 patches on `webkitglib/2.54` at `5bc83b47b348071004f7a448ad3b07b684ffebe4` (2.54.6 and a few fixes). 12 of them are fixes by WebKit's own 32-bit developers, cherry-picked from `webkitglib/2.52` with their authors and links kept.

| Patches | What they do |
|---|---|
| 0001 | Switch the JIT on again: takes back `65307538` (309239@main) |
| 0002, 0003 | Bring WebAssembly back: takes back `1b5bf420` (306366@main), but without B3, OMG and FTL, which 32-bit ARM didn't use in 2.52 either |
| 0004 to 0015 | The 12 fixes from 2.52 |
| 0016 | Only for test builds: JSCOnly without the API tests |
| **0017, 0018** | **Give 32-bit its property inline caches back. This is what broke in March: see [BREAKAGE.md](BREAKAGE.md)** |
| 0019 to 0024 | Bring the 32-bit WebAssembly compiler (BBQ), the DFG and the interpreter's entry up to 2.54 |
| 0025 | `-DOX62_NEVER_C_LOOP=ON` stops the build if the C loop is on or a compiler is off |
| 0026 | The rest that is needed to compile the DFG and the thunks |
| 0027 to 0030 | Mistakes the WebAssembly tests found: 32-bit addresses, and both halves of 64-bit values in `select`, `rotl`/`rotr` and the slow paths |

    git clone --branch webkitglib/2.54 https://github.com/WebKit/WebKit.git webkit
    cd webkit && git checkout 5bc83b47b348071004f7a448ad3b07b684ffebe4
    git am ../patches/*.patch

`git am` mentions a few lines with spaces at the end. They are in WebKit's own old file, which patch 0019 takes out again.

## Results so far

All with `clang-18 -O2`, `-mcpu=cortex-a7`, Thumb-2, hard float.

| Test | Patches | Result |
|---|---|---|
| `JSTests/stress`, every 20th file, default and eager options | 0001 to 0026 | 261 files, all pass. **Not repeated since** |
| `JSTests/wasm` (11 folders), every 5th file, default and eager | 0001 to 0029 | 130 of 142 files pass, 12 fail |
| `test/wasmops.js`: every numeric WebAssembly instruction with many values, each operand form | 0001 to 0029 | No wrong results. The same script found 4,532 in Debian's ready-made 2.52.6 for armhf |
| `test/no-c-loop.sh` | 0001 to 0026 | Passes: compiled by Baseline, DFG and BBQ. A loop needs 6.5 ns a turn, and 357 ns with the compilers off (busy computer, so only roughly) |

The 12 WebAssembly files that fail:

- **Not on 32-bit in this version** (3): `stress/jspi-basic.js`, `jspi-rejection.js`, `jspi-suspending-reentry-from-conversion.js`. JSPI is new since 2.52 and only written for 64-bit; patch 0020 switches it off.
- **Options of the test** (1): `stress/block-signature-create-adhoc-type-definition.js` wants the `fuzzilli` function of a fuzzing build.
- **SIMD** (1): `stress/inline-wasm-simd-into-non-simd.js`. There's no SIMD on 32-bit.
- **Crashes** (7): `gc/arrays.js`, `gc/bug252538.js`, `gc/bug266043.js`, `gc/bug267381.js`, `gc/structs.js`, `regress/298194.js`, `stress/wasm-gc-eliminate-allocations-escape.js`. With patch 0030 five of them pass. `bug267381.js` and `298194.js` haven't been run again.

## Not done yet

- The full test sets, and JavaScript's sample again on the last patches.
- A speed comparison with 2.52 on real pages.
- The complete WPE WebKit, WebGL and video.
- Real hardware.

## Please look here first

1. **0017 and 0018**: is keeping the "data IC without handlers" way for `USE(JSVALUE32_64)` the right mend, or should 32-bit get handlers of its own?
2. **0019**: `InPlaceInterpreter32_64.asm` is left out, because 32-bit never interprets WebAssembly. Is anything else relying on it?
3. **0022**: the largest one that isn't a revert. It brings the 32-bit BBQ up to 2.54's shared interface.
4. Changes to the engine between March and December that nobody tried on 32-bit. The tests found some; what have they missed?

## Try it

The scripts in [test](test) need clang-18, lld, ninja, `g++-arm-linux-gnueabihf`, `libc6-dev-armhf-cross` and `qemu-arm`. `test/env.sh` says which folders they use. They were adapted from the ones used for the results above, and haven't been run from start to end in this form.

    test/make-sysroot.sh                      # ICU for armhf
    test/build.sh                             # the jsc shell
    test/no-c-loop.sh jsc test/jsc.sh         # is it compiled code?
    test/tests.py --every 20 stress           # JavaScript
    test/tests.py --every 5 wasm/stress wasm/gc wasm/v8
    test/jsc.sh test/wasmops.js               # every numeric instruction
    test/random.sh 1 200                      # random programs, compilers against interpreter

## Related work

[robin-webos](https://github.com/mihai2mn/robin-webos) brings JavaScript's compilers back on WPE WebKit 2.54.3 for a 32-bit ARM television (`docs/jit-armv7.md` there), and tested it on the real thing. It leaves WebAssembly out. Its patches 0018 (a register used twice in `put_by_val`), 0019 (r11 can be handed out by the DFG), 0021 (empty value profiles) and the RegExp and CSS selector compilers haven't been compared with this work yet.

## Licence

The patches are under the licences of the files they change (BSD and LGPL 2.1 or later). The scripts in `test` are under the licence of this repository.
