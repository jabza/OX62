# WebKit 2.54 with fast JavaScript and WebAssembly on 32-bit ARM

WPE WebKit and WebKitGTK 2.54 switched the JavaScript compilers off on ARMv7 and removed WebAssembly there, so a 32-bit ARM chip only gets an interpreter. 2.52 still had both. These patches put them back on top of 2.54.

**Paused on 31 December 2026, to be continued.** Everything here ran in QEMU on an emulated Cortex-A7, with the `jsc` shell only. Nothing has run on real hardware, and the complete WPE WebKit hasn't been built from this source yet.

## The patches

34 patches on `webkitglib/2.54` at `5bc83b47b348071004f7a448ad3b07b684ffebe4` (2.54.6 and a few fixes). 12 of them are fixes by WebKit's own 32-bit developers, cherry-picked from `webkitglib/2.52` with their authors and links kept.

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
| 0031 | Loads aligned pairs with one instruction again: 59 instead of 70 instructions a turn in a small loop with one load and one store |
| **0032** | `for (… of map)` and `for (… of set)` killed the process as soon as the DFG compiled them. From robin-webos |
| **0033** | An empty value profile looked like the number 0.0 on 32-bit. `Map.prototype.forEach` could hand out the first entry twice. From robin-webos |
| 0034 | `array.length = n` uses the inline cache on 32-bit too. After robin-webos |

[not-built-yet](not-built-yet) holds five more patches for the browser around the engine. They apply on top of these 34, but **nobody has compiled them on 2.54.6 yet**:

| Patch | What it does |
|---|---|
| 0001 | Scrolling by script no longer lays out every sticky box. WebKit's own pull request 82406 |
| 0002 | Memory relief not at every look, and a page isn't ended because of one short peak |
| 0003 | No download buffer for video when the media disk cache is off |
| 0004 | WebCodecs' decoders hand GStreamer an `int` where it expects one: a crash on 32-bit |
| 0005 | Compiles CSS selectors on 32-bit ARM too |

    git clone --branch webkitglib/2.54 https://github.com/WebKit/WebKit.git webkit
    cd webkit && git checkout 5bc83b47b348071004f7a448ad3b07b684ffebe4
    git am ../patches/*.patch
    # git apply ../not-built-yet/*.patch

`git am` mentions a few lines with spaces at the end. They are in WebKit's own old file, which patch 0019 takes out again.

## Results so far

All with `clang-18 -O2`, `-mcpu=cortex-a7`, Thumb-2, hard float.

| Test | Patches | Result |
|---|---|---|
| `JSTests/stress`, every 20th file, default and eager options | 0001 to 0031 | 261 files, all pass |
| `JSTests/wasm` (11 folders), every 5th file, default and eager | 0001 to 0029 | 130 of 142 files pass |
| The same with every 5th file from the third on | 0001 to 0030 | 148 of 152 files pass |
| The 7 of these files that crashed | 0001 to 0031, 5 of them 0001 to 0030 | All pass |
| `test/wasmops.js`: every numeric WebAssembly instruction with many values, each operand form | 0001 to 0031 | No wrong results. The same script found 4,532 in Debian's ready-made 2.52.6 for armhf |
| `test/no-c-loop.sh` | 0001 to 0026 | Passes: compiled by Baseline, DFG and BBQ |
| The plain loop of that test, instructions counted | 0001 to 0031 | 19 a turn, and 692 with the compilers off |

| `JSTests/stress`, a second sample of 269 files | 0001 to 0031 | 531 runs pass, 7 fail: see below |
| The two files of these that crashed (`iterator-dfg-fast-path-no-generic.js`, `set-iterator-fast-watchpoint-invalidate-symbol-iterator.js`) | 0001 to 0034 | Pass |
| `JSTests/stress`, 421 files about regular expressions, default options, their compiler off | 0001 to 0031 | All pass |

The 7 failing runs of the second sample: 4 were the crash that patch 0032 mends, 2 were `date-two-digit-years.js`, which wants Californian time (`tests.py` sets that now), and `waitasync-promise-timeout-finite-gc.js` ran out of time once on a very busy computer.

**One more test fails and is open:** `stress/for-of-const-closure-captured-tier-up.js` with the eager options. The function is compiled 3 times by the DFG and the test allows 2. The result is right, it only costs time.

Of the WebAssembly files 10 still fail, all for reasons outside what 32-bit has:

- **JSPI** (5): `stress/jspi-basic.js`, `jspi-rejection.js`, `jspi-suspending-reentry-from-conversion.js`, `jspi-exceptions-from-wasm.js`, `jspi-stack-traces.js`. It's new since 2.52 and only written for 64-bit; patch 0020 switches it off.
- **SIMD** (3): `stress/inline-wasm-simd-into-non-simd.js`, `stress/simd-multimemory.js`, `gc/struct-new-default-v128.js`. There's no SIMD on 32-bit. (`struct-new-default-v128.js` was run on its own.)
- **Not for this build** (2): `stress/block-signature-create-adhoc-type-definition.js` wants the `fuzzilli` function of a fuzzing build. `v8/exceptions-utils.js` is a helper of other tests, not a test.

These are samples: about three fifths of the WebAssembly files haven't run yet.

## The compiler for regular expressions: fast, but not safe yet

WebKit leaves it off on 32-bit (`useRegExpJIT`), and so do we for now. With `--useRegExpJIT=1` many patterns are 5 to 300 times faster:

| `test/regexp-speed.js`, milliseconds in the emulator | Off | On |
|---|---|---|
| Words | 34.0 | 6.9 |
| Web addresses | 16.5 | 0.05 |
| Dates with groups | 37.0 | 0.10 |
| Trimming | 82.1 | 9.0 |
| Repeated groups, back references | 115.2, 28.2 | 108.7, 31.0 |

But it isn't always right. `test/regexp-random.js` makes random patterns and strings; run it with the compiler on and off and compare. **Seed 105 with 1500 cases gives two different answers**, every time, and the interpreter's look right:

- case 159, `/K*A\d+/is` in a long string: found at 585 instead of 584, so the `k` before the `A` is missed;
- case 1175, `/[α-ωa-cb]{3}\s*\nK/gi`: a match at 286 isn't found at all.

Both ignore case and have a `K`, and both strings hold characters above U+00FF. Short strings of that kind come out right. Seeds 101 to 104 show no difference, and WebKit's own tests don't find it either: 237 runs with the compiler on all passed before we stopped. Whether a 64-bit WebKit does the same hasn't been tried.

## Not done yet

- The fault above.
- Why `for-of-const-closure-captured-tier-up.js` compiles once too often.
- Build and try the five patches in `not-built-yet`.

- `test/no-c-loop.sh` measures time, and can fail on a very busy computer because the DFG compiles in the background. It did once with patches 0001 to 0031. It should wait for the compiler, and count instructions.
- The full test sets.
- A speed comparison with 2.52 on real pages.
- The complete WPE WebKit, WebGL and video.
- Real hardware.

## Please look here first

1. **0017 and 0018**: they keep the "data IC without handlers" way for `USE(JSVALUE32_64)`, as 2.52 had it. Handlers don't exist for 32-bit: in `InlineCacheCompiler.cpp` all of them, and `compileHandler`, are empty outside `CPU(ADDRESS64)`. A 32-bit engine that only uses the new form of the caches never stores one.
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
    test/jsc.sh test/regexp-random.js -- 105 1500   # once like this, once with --useRegExpJIT=1 before the file
    test/jsc.sh test/regexp-speed.js
    test/jsc.sh test/bench.js -- objects      # fixed pieces of work for comparing two builds, hardly used yet

## Related work

[robin-webos](https://github.com/mihai2mn/robin-webos) brings JavaScript's compilers back on WPE WebKit 2.54.3 for a 32-bit ARM television (`docs/jit-armv7.md` there), and tested it on the real thing. It leaves WebAssembly out. What we took over keeps its authors' names and says where it's from: patches 0032 to 0034 here, and four of the five in `not-built-yet`. Some of it began in [webos-browser-lab](https://github.com/ViieeS/webos-browser-lab) (MIT). The comparison isn't finished.

## Licence

The patches are under the licences of the files they change (BSD and LGPL 2.1 or later). The scripts in `test` are under the licence of this repository.
