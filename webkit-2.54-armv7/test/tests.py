#!/usr/bin/env python3
"""tests.py --jsc CMD --name NAME [--mode default,eager,nocjit] [--every N] [--match REGEX] [-j N] DIR-OR-FILE ...
Runs tests of JSTests the way run-jsc-stress-tests does, but on a pretend ARM: options out of the //@ lines,
one line per test and mode into $WORK/log/t-NAME.txt (ok, FAIL, TIMEOUT), the end of what failed into log/t-NAME.err."""
import argparse, concurrent.futures as cf, os, re, subprocess, sys, time, signal
H = os.path.dirname(os.path.abspath(__file__)); B = os.path.abspath(os.environ.get('WORK', H + '/../work'))
T = os.path.abspath(os.environ.get('WEBKIT_SRC', H + '/../webkit')) + '/JSTests'
for f in ('log', 'tmp'): os.makedirs(B + '/' + f, exist_ok=True)
BASE = ['--validateOptions=true', '--useFunctionDotArguments=true', '--validateExceptionChecks=true', '--useDollarVM=true', '--maxPerThreadStackUsage=1572864']
MODES = {
    'default': [],
    'nocjit': ['--useConcurrentJIT=false', '--thresholdForJITAfterWarmUp=100', '--scribbleFreeCells=true'],
    'eager': ['--thresholdForJITAfterWarmUp=10', '--thresholdForJITSoon=10', '--thresholdForOptimizeAfterWarmUp=20', '--thresholdForOptimizeAfterLongWarmUp=20',
              '--thresholdForOptimizeSoon=20', '--maximumEvalCacheableSourceLength=150000', '--useEagerCodeBlockJettisonTiming=true', '--repatchBufferingCountdown=0',
              '--useConcurrentJIT=false'],
    'baseline': ['--useDFGJIT=false', '--thresholdForJITAfterWarmUp=10', '--thresholdForJITSoon=10'],
    'llint': ['--useJIT=false'],
}
ap = argparse.ArgumentParser(); a = ap.add_argument
a('--jsc', default=H + '/jsc.sh'); a('--name', default='a7'); a('--mode', default='default,eager'); a('--every', type=int, default=1); a('--offset', type=int, default=0)
a('--match', default=''); a('-j', type=int, default=2); a('--timeout', type=int, default=240); a('--extra', default=''); a('--list', default=''); a('--repeat', type=int, default=1); a('what', nargs='*')
o = ap.parse_args()

def directives(text):
    """(run it?, options) of the //@ lines at the top"""
    opts = []; skip = False
    for l in text.splitlines()[:40]:
        if not l.startswith('//@'): continue
        l = l[3:].strip()
        env = {'$architecture': 'arm', '$hostOS': 'linux', '$buildType': 'release', '$model': 'none'}
        m = re.match(r'skip\b(.*?)(#.*)?$', l)
        if m:
            c = m.group(1).strip()
            if not c: skip = True
            else:
                neg = c.startswith('unless'); c = re.sub(r'^(if|unless)\s*', '', c)
                py = c.replace('$jitTests', 'True').replace('$memoryLimited', 'True').replace('$addressBits', '32').replace('$isFTLPlatform', 'False').replace('$isSIMDPlatform', 'False').replace('$isWasmPlatform', 'True').replace('$isOMGPlatform', 'False').replace('$useCompressedHeap', 'False')
                for k, v in env.items(): py = py.replace(k, repr(v))
                py = py.replace('||', ' or ').replace('&&', ' and '); py = re.sub(r'!(?!=)', ' not ', py)
                py = re.sub(r'\[([^\]]*)\]\.include\?\((.*?)\)', r'(\2 in [\1])', py)
                try: v = bool(eval(py, {}))
                except Exception: v = 'arm' in c
                skip = skip or (v != neg)
        if re.search(r'memoryHog!|runFTL|runNoisyTest|exclusive!', l) or 'then runFTL' in l: skip = True
        if 'isFTLEnabled' in l: skip = True
        opts += re.findall(r'"(--[^"]+)"', l)
    return not skip, [x for x in opts if not re.search(r'FTL|OMG|timeoutMultiplier|exception-ok|--watchdog', x)] if not any('watchdog' in x for x in opts) else None

def cmd(path, mode):
    text = open(path, errors='replace').read(); go, opts = directives(text)
    if not go or opts is None: return None
    args = [o.jsc] + BASE + MODES[mode] + (o.extra.split() if o.extra else []); d = os.path.dirname(path); name = os.path.basename(path)
    if '/wasm/' in path:
        if '/v8/' in path: # the test and its resources side by side, as run-jsc-stress-tests puts them
            v = B + '/tmp/v8'; os.makedirs(v, exist_ok=True)
            for f in [path] + [T + '/wasm/v8/resources/' + r for r in os.listdir(T + '/wasm/v8/resources')]:
                try: os.symlink(f, v + '/' + os.path.basename(f))
                except FileExistsError: pass
            d = v; args += opts + ['mjsunit.js', name]
        else: args += opts + ['-m', name]
    elif '/es6/' in path: args += opts + [name]
    else: args += opts + [name]
    if '.mjs' in name or 'module' in d: pass
    return d, args

def run(job):
    path, mode = job; c = cmd(path, mode)
    if c is None: return None
    d, args = c; t = time.time()
    p = subprocess.Popen(args, cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True, env={**os.environ, 'TZ': 'America/Los_Angeles', 'TMPDIR': B + '/tmp'})
    try: out, _ = p.communicate(timeout=o.timeout); r = p.returncode
    except subprocess.TimeoutExpired:
        os.killpg(p.pid, signal.SIGKILL); out, _ = p.communicate(); r = 'TIMEOUT'
    return path, mode, r, time.time() - t, out.decode(errors='replace'), args

def jobs():
    if o.list: files = [T + '/' + l.split()[0] for l in open(o.list) if l.strip()]
    else:
        files = []
        for w in o.what:
            w = w if os.path.isabs(w) else T + '/' + w
            if os.path.isdir(w): files += sorted(os.path.join(w, f) for f in os.listdir(w) if f.endswith(('.js', '.mjs')) and not f.startswith('_'))
            else: files.append(w)
        files = [f for f in files if re.search(o.match, f)][o.offset::o.every]
    return [(f, m) for f in files for m in o.mode.split(',')] * o.repeat

if __name__ == '__main__':
    J = jobs(); n = [0, 0, 0]; t0 = time.time()
    with open(f'{B}/log/t-{o.name}.txt', 'w') as L, open(f'{B}/log/t-{o.name}.err', 'w') as E, cf.ThreadPoolExecutor(o.j) as X:
        for r in X.map(run, J):
            if r is None: n[2] += 1; continue
            path, mode, code, sec, out, args = r; ok = code == 0; n[0 if ok else 1] += 1
            L.write(f"{'ok' if ok else 'TIMEOUT' if code == 'TIMEOUT' else 'FAIL'} {os.path.relpath(path, T)} {mode} {code} {sec:.1f}\n"); L.flush()
            if not ok: E.write(f"=== {os.path.relpath(path, T)} {mode} {code}\n{' '.join(args)}\n{out[-1500:]}\n"); E.flush()
        L.write(f'# {n[0]} ok, {n[1]} failed, {n[2]} left out, {time.time()-t0:.0f} s\n')
    print(f'{o.name}: {n[0]} ok, {n[1]} failed, {n[2]} left out, {time.time()-t0:.0f} s')
