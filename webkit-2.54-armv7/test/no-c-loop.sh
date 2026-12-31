#!/bin/bash
# Proves that JavaScript and WebAssembly run as compiled code, not in an interpreter and least of all in the C loop.
#
#   no-c-loop.sh file LIBRARY         what is built into a library or program, also a stripped one (looks at the file only)
#   no-c-loop.sh lib LIBRARY          the same, then runs loops in it with jscrun (RUN='qemu-arm ... -L ROOT' to run it elsewhere)
#   no-c-loop.sh jsc COMMAND ...      runs the loops in a jsc shell
#   no-c-loop.sh browser PID [LOG]    a running web process: is its executable memory filled? With LOG, the output of a browser
#                                     started with JSC_reportCompileTimes=1 JSC_dumpBBQDisassembly=1: did all compilers work?
#
# Ends with 0 if everything holds, 1 if anything fails, 2 if it could not be tested.
H=$(cd "$(dirname "$0")" && pwd)/nocloop; bad=0; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
ok() { echo "ok    $*"; }; no() { echo "FAIL  $*"; bad=1; }
want() { local t=$1; shift; if "$@"; then ok "$t"; else no "$t"; fi; }
stop() { echo "CAN'T TEST: $*"; exit 2; }

file_() {
    [ -r "$1" ] || stop "no file $1"
    LC_ALL=C grep -aoE 'ArithIMul|CheckStructureOrEmpty|MultiPutByOffset|PhantomNewObject|BBQ|OMG|[Bb]aseline|WebAssembly to (JavaScript|WebAssembly)' "$1" | sort | uniq -c > "$T/s"
    n() { awk -v w="$1" '$2 ~ w {s += $1} END {print s + 0}' "$T/s"; }
    want "the optimising compiler (DFG) is built in: its node names are there ($(n '^(ArithIMul|CheckStructureOrEmpty|MultiPutByOffset|PhantomNewObject)$') found)" [ "$(n '^(ArithIMul|CheckStructureOrEmpty|MultiPutByOffset|PhantomNewObject)$')" -ge 4 ]
    want "the WebAssembly compiler (BBQ) is built in ($(n '^BBQ$') mentions, more than 25 wanted)" [ "$(n '^BBQ$')" -gt 25 ]
    # the interpreter's own entry in machine code; the C loop has none
    want "the interpreter is the one in machine code (entry found $(python3 "$H/asm.py" "$1") times)" [ "$(python3 "$H/asm.py" "$1")" -ge 1 ]
}
num() { python3 -c 'import json,sys
d=json.loads([l for l in open(sys.argv[1]) if l.startswith("{")][-1]); v=d.get(sys.argv[2]); print(v if isinstance(v,(int,float)) else -1)' "$1" "$2" 2>/dev/null || echo -1; }
less() { awk -v a="$1" -v f="$2" -v b="$3" 'BEGIN {exit !(a >= 0 && a * f < b)}'; } # less A FACTOR B: A is there and A times FACTOR is under B
run_() { # run_ NAME [VAR=VALUE ...]: the loops with these engine options, into $T/NAME.out and .err
    local n=$1; shift
    if ! ( [ $# = 0 ] || export "$@"; "${CMD[@]}" "$H/loops.js" ) > "$T/$n.out" 2> "$T/$n.err"; then cat "$T/$n.err" | tail -3; return 1; fi
    cat "$T/$n.err" >> "$T/$n.out"
}
best() { for i in 1 2 3; do num "$T/$1$i.out" props; done | sort -g | head -1; }
loops() {
    run_ on || stop "the loops don't run: ${CMD[*]}"
    run_ off JSC_useJIT=0 || stop "doesn't run without compilers"
    run_ count JSC_reportCompileTimes=1 JSC_dumpBBQDisassembly=1
    for i in 1 2 3; do # three times, and the best of each: other programs only ever make it slower
        run_ cache$i JSC_useDFGJIT=0
        run_ nocache$i JSC_useDFGJIT=0 JSC_forceICFailure=1
    done
    local a b c
    a=$(num "$T/on.out" plain); b=$(num "$T/off.out" plain); echo "      one turn of a plain loop: $a ns, with the compilers off $b ns"
    want "a plain loop is at least 4 times faster than without compilers" less "$a" 4 "$b"
    c=$(num "$T/on.out" wasm); echo "      the same loop in WebAssembly: $c ns"
    want "WebAssembly is there and at least 4 times faster than plain JavaScript in the interpreter" less "$c" 4 "$b"
    want "JavaScript and WebAssembly work out the same" [ "$(num "$T/on.out" plain_is)" = "$(num "$T/on.out" wasm_is)" -a "$(num "$T/on.out" plain_is)" = "$(num "$T/off.out" plain_is)" ]
    a=$(best cache); b=$(best nocache); echo "      reading and writing properties, simple compiler only: $a ns, with the property caches made to fail $b ns"
    want "property caches work (at least twice as fast as with JSC_forceICFailure=1)" less "$a" 2 "$b"
    compiled "$T/count.out"
}
compiled() { # counts in the output of JSC_reportCompileTimes
    local b d w
    b=$(grep -ac 'using Baseline' "$1"); d=$(grep -ac 'using DFG' "$1"); w=$(grep -ac "Generated BBQ" "$1")
    echo "      functions compiled: $b simple (Baseline), $d optimised (DFG), $w WebAssembly (BBQ)"
    want "the simple compiler worked" [ "$b" -ge 1 ]; want "the optimising compiler worked" [ "$d" -ge 1 ]
    [ "$2" = nowasm ] || want "the WebAssembly compiler worked" [ "$w" -ge 1 ]
}
browser_() {
    local s=/proc/$1/smaps kb
    [ -r "$s" ] || stop "can't read $s (no such process, or not allowed: run it as the browser's user or root)"
    # memory that is executable, private and belongs to no file: only a compiler fills that
    kb=$(awk '/^[0-9a-f]+-[0-9a-f]+ /{x = ($2 ~ /x/ && ($6 == "" || $6 ~ /^\[anon/ || $6 ~ /JSJITCode|memfd|deleted/)) } /^Rss:/{if (x) s += $2} END {print s + 0}' "$s")
    want "process $1 has filled $kb kB of executable memory of its own (64 kB wanted)" [ "$kb" -ge 64 ]
    [ -z "$2" ] || compiled "$2" nowasm
}
m=$1; shift
case $m in
    file) file_ "$1" ;;
    lib) file_ "$1"; CMD=($RUN "${JSCRUN:-$H/jscrun}" "${INSIDE:-$1}"); loops ;;
    jsc) CMD=("$@"); loops ;;
    browser) browser_ "$@" ;;
    *) sed -n '2,12p' "$0"; exit 2 ;;
esac
[ $bad = 0 ] && echo "PASS: compiled code" || echo "FAILED: this build is not (all) compiled code"
exit $bad
