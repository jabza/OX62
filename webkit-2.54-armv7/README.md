# WebKit 2.54 with fast JavaScript and WebAssembly on 32-bit ARM

WPE WebKit and WebKitGTK 2.54 switched the JavaScript compilers off on ARMv7 and removed WebAssembly there, so a 32-bit ARM chip only gets an interpreter. 2.52 still had both. These patches put them back on top of 2.54, and add the compiler for regular expressions, which 32-bit didn't have in 2.52 either.

**State of 1 January 2027, work goes on.** The engine ran in QEMU on an emulated Cortex-A7, with the `jsc` shell. The complete WPE WebKit has been built for 32-bit ARM with 0001 to 0035 and the patches in [browser](browser), and starts under the same emulator. It is being built again with the rest. **Nothing has run on real hardware.**

## The patches

43 patches on `webkitglib/2.54` at `5bc83b47b348071004f7a448ad3b07b684ffebe4` (2.54.6 and a few fixes). 12 of them are fixes by WebKit's own 32-bit developers, cherry-picked from `webkitglib/2.52` with their authors and links kept.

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
| 0031 | Loads aligned pairs with one instruction again |
| **0032** | `for (… of map)` and `for (… of set)` killed the process as soon as the DFG compiled them. From robin-webos |
| **0033** | An empty value profile looked like the number 0.0 on 32-bit. `Map.prototype.forEach` could hand out the first entry twice. From robin-webos |
| 0034 | `array.length = n` uses the inline cache on 32-bit too. After robin-webos |
| **0035** | The regular expressions' interpreter, on every kind of computer: `/\u212a/i` found a `k` and `/\u017f/i` an `S`. They mustn't |
| 0036 | The list of all time zones is made when it's first needed, not at every start. Saves 52 million instructions per process |
| **0037** | The compiler for regular expressions is on, on 32-bit too |
| 0038 | `array["length"] = n`: a mistake in 0034 that ended the process |
| 0039 | The DFG took a whole number for no number, and compiled again and again |
| **0040 to 0043** | **WebAssembly's 64-bit integers: wrong results from `mul`, `div`, `rem`, `and`, `or`, `xor`, shifts and rotates, or the process ended, as soon as a few other values were in registers. 2.52 has the same mistakes** |

[browser](browser) holds 11 more patches for the browser around the engine. They go on top of these 43:

| Patch | What it does |
|---|---|
| 0001 | Scrolling by script no longer lays out every sticky box. WebKit's own pull request 82406 |
| 0002 | Memory relief not at every look, and a page isn't ended because of one short peak |
| 0003 | No download buffer for video when the media disk cache is off |
| 0004 | WebCodecs' decoders hand GStreamer an `int` where it expects one: a crash on 32-bit |
| 0005, 0010 | Compile CSS selectors on 32-bit ARM too |
| 0006 | WPE starts OpenGL only when the settings want it |
| 0007 | The accessibility bus can be left out (`USE_ATSPI=OFF`) |
| 0008 | A program can keep all pages in one process, to save memory. A page that broke out could then read what the last site left |
| 0009, 0011 | Recording a microphone: MP4 files were empty, and WebM files claimed to be as long as the computer had been on |

    git clone --branch webkitglib/2.54 https://github.com/WebKit/WebKit.git webkit
    cd webkit && git checkout 5bc83b47b348071004f7a448ad3b07b684ffebe4
    git am ../patches/*.patch
    git apply ../browser/*.patch     # only for the complete browser

`git am` mentions a few lines with spaces at the end. They are in WebKit's own old file, which patch 0019 takes out again.

## Tests

All with `clang-18 -O2`, `-mcpu=cortex-a7`, Thumb-2, hard float, and the patches the table names.

| Test | Patches | Result |
|---|---|---|
| All of `JSTests/stress`, default options | before 0038 | 5,343 pass, 6 fail, 241 left out |
| Every second file of it, eager options | before 0038 | 2,617 pass, 4 fail, 175 left out |
| All of `JSTests/wasm`, default options | before 0038 | 1,125 pass, 35 fail, 360 left out |
| A part of it, eager options | before 0038 | 189 pass, 2 fail. Stopped before the end |
| The tests about regular expressions in `stress`, `mozilla` and `LayoutTests`, their compiler on | before 0038 | 711, 222 and 104 pass, none fail |
| `test/wasm-random.js`, 4,000 random programs | all 43 | The same results as node on all |
| `test/no-c-loop.sh` | all 43 | Passes: compiled by Baseline, DFG and BBQ |

**The full sets are running again now with all 43 patches.** So far that is 3,295 runs of `stress`, with 2 failures.

What fails:

- **Mended since by 0038 and 0039**: `array-length-store-ic-by-val.js`, `dfg-number-check-takes-int32.js`. Both tests came with the patches.
- **Still fail with all 43, and not explained yet**: `async-iterator-open-next-loljit.js` (the process ends), `finalization-registry-dead-token-key-is-pruned.js`.
- **Not run again yet, and not explained**: `int8-repeat-in-then-out-of-bounds.js`, `sampling-profiler-display-name.js` (the process ends), `shadow-chicken-enabled.js`.
- **WebAssembly**: 12 of the 35 are about JSPI and 7 about SIMD, which 32-bit doesn't have. The other 16 are being looked into. A list comes with the finished run.

**Two things that were open:**

- The regular expressions' compiler was off because it and the interpreter gave different answers. The compiler was right. The interpreter had the mistake that 0035 mends, and a 64-bit WebKit has it too.
- `stress/for-of-const-closure-captured-tier-up.js` fails with the eager options because the DFG compiles a function 3 times and the test allows 2. A 64-bit WebKit with the same options does the same. The test is meant for its own options, and passes with them.

**What WebAssembly still got wrong.** 2.52's own 32-bit compiler, and so ours until patch 0040, kept 64-bit values right only while registers were free. `i64.rem_u` by a constant could divide by 0, which ends the process; 128-bit multiplication, which `long double` needs, was wrong two times out of three. WebKit's tests hardly see it. `test/wasm-random.js` makes random programs, with 64-bit values, calls, several results, exceptions, structs, arrays and atomics: of 300, 2.52 gets 55 wrong, and node, a 64-bit WebKit and this one agree on all.

## Speed

Counted ARM instructions, less those of an empty program, so they don't depend on the computer. They aren't milliseconds on a real chip.

Three engines, 82 programs: `bench.js`, SunSpider, V8's suite, JetStream 2 and five WebAssembly programs. "2.52" is Debian's ready-made 2.52.6 for armhf, built with GCC. "2.52, same compiler" is our own build of it, with the same clang and options as this one. The figure is the middle (geometric mean) of each program's instructions divided by 2.52's, so 0.59 means 41 % fewer.

| | against 2.52 | against 2.52, same compiler |
|---|---|---|
| All | **0.59** | **0.63** |
| `bench.js` | 0.52 | 0.52 |
| SunSpider | 0.47 | 0.46 |
| V8's suite | 0.61 | 0.70 |
| JetStream 2 | 0.72 | 0.83 |

Most is won where regular expressions are used: `regexp-dna` needs 0.07 of what it did. The worst against Debian's are `unipoker` (1.07) and `splay` (1.05), and against our own build `calls` in `bench.js` (1.18) and `unipoker` (1.09).

This was measured before patches 0038 to 0043. They are being counted now: 64 programs so far, and none of them more than 6 % above 2.52.

## Regular expressions

WebKit leaves their compiler off on 32-bit (`useRegExpJIT`). Patch 0037 switches it on. Million instructions of `test/regexp-speed.js`:

| | Off | On |
|---|---|---|
| Web addresses | 2.35 | 0.13 |
| Dates with groups | 5.42 | 0.16 |
| E-mail addresses | 10.3 | 0.96 |
| Words | 4.27 | 1.47 |
| Trimming | 11.5 | 3.0 |
| No upper or lower case | 4.70 | 0.17 |
| Groups that repeat | 20.5 | 20.5 |
| Back references | 5.40 | 5.41 |
| A pattern that's used once | 1.50 | 2.12 |

Over the 17 programs of the speed table that use them, it needs 0.56 times the instructions. `test/regexp-random.js` found no fault: 100 seeds with 1500 cases each, compared with the interpreter and with V8, and seeds on a 64-bit WebKit too.

## Not done yet

- The full test sets with all 43 patches, and the failures above.
- Real pages against 2.52, WebGL and video with the complete WPE WebKit.
- Real hardware.

## Please look here first

1. **0017 and 0018**: they keep the "data IC without handlers" way for `USE(JSVALUE32_64)`, as 2.52 had it. Handlers don't exist for 32-bit: in `InlineCacheCompiler.cpp` all of them, and `compileHandler`, are empty outside `CPU(ADDRESS64)`. A 32-bit engine that only uses the new form of the caches never stores one.
2. **0019**: `InPlaceInterpreter32_64.asm` is left out, because 32-bit never interprets WebAssembly. Is anything else relying on it?
3. **0022**: the largest one that isn't a revert. It brings the 32-bit BBQ up to 2.54's shared interface.
4. Changes to the engine between March and December that nobody tried on 32-bit. The tests found some; what have they missed?

## Try it

The scripts in [test](test) need clang-18, lld, ninja, `g++-arm-linux-gnueabihf`, `libc6-dev-armhf-cross` and `qemu-arm`; those that count also QEMU's `qemu-plugin.h` (`test/nocloop/insn.c` says how). `test/env.sh` says which folders they use.

    test/make-sysroot.sh                      # ICU for armhf
    test/build.sh                             # the jsc shell
    test/no-c-loop.sh jsc test/jsc.sh         # is it compiled code? Counts instructions and waits for the compilers
    test/tests.py stress                      # JavaScript; stopped and started again it goes on where it was
    test/tests.py wasm/stress wasm/gc wasm/v8 # WebAssembly
    test/jsc.sh test/wasmops.js               # every numeric instruction
    test/jsc.sh test/wasm-random.js -- 1 300  # random WebAssembly; compare with `node test/wasm-random.js 1 300`
    test/random.sh 1 200                      # random programs, compilers against interpreter
    test/jsc.sh test/regexp-random.js -- 105 1500   # once like this, once with --useRegExpJIT=0 before the file
    test/jsc.sh test/regexp-speed.js
    test/speed.py ours test/jsc.sh            # counts bench.js, SunSpider, V8's suite and JetStream 2; --compare ours other

## Related work

[robin-webos](https://github.com/mihai2mn/robin-webos) brings JavaScript's compilers back on WPE WebKit 2.54.3 for a 32-bit ARM television (`docs/jit-armv7.md` there), and tested it on the real thing. It leaves WebAssembly out. What we took over keeps its authors' names and says where it's from: patches 0032 to 0034 here, and patches 0001 to 0004 in `browser`. Some of it began in [webos-browser-lab](https://github.com/ViieeS/webos-browser-lab) (MIT).

## Licence

The patches are under the licences of the files they change (BSD and LGPL 2.1 or later). The scripts in `test` are under the licence of this repository.
