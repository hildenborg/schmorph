#!/usr/bin/env python3
"""Runs the benchmark (build/SCHROUTE.PRG) in Hatari with its profiler and
shows what the time went to. `make profile` calls it:

    profile.py [--nm NM] [--tos TOS] [--hatari H] PROGRAM OBJECTS...

PROGRAM is the ELF file, with PROGRAM.PRG next to it. Every address that was
executed has its cycles in Hatari's profile; the function it is in and the
object file that is from say what the work was. A blit is a part of the
instruction that starts it. The panel's own polygons and fills are found by
their callers and count as the panel's."""
import argparse, bisect, os, re, shutil, subprocess, sys, tempfile

ap = argparse.ArgumentParser()
ap.add_argument('--nm', default='m68k-atari-elf-nm')
ap.add_argument('--tos', required=True)
ap.add_argument('--hatari', default='hatari')
ap.add_argument('--top', type=int, default=16, help='functions to list')
ap.add_argument('program')
ap.add_argument('objects', nargs='+')
arg = ap.parse_args()

def nm(path):
    out = subprocess.run([arg.nm, '--defined-only', '-n', path], check=True,
                         capture_output=True, text=True).stdout
    for l in out.splitlines():
        f = l.split()
        if len(f) == 3 and f[1] in 'tT' and not re.match(r'\.?L', f[2]):
            yield int(f[0], 16), f[2]

POLY, THREED, UI, SKY, GAME, IRQ, WAIT, REST = (
    'Drawing polygons', '3D: transforming, culling, order', 'UI: the panel',
    'Sky and level ground (fills)', 'Game logic', 'Sound, interrupts, TOS',
    'Waiting for the VBL', 'Other')
KINDS = (POLY, THREED, UI, SKY, GAME, IRQ, WAIT, REST)
by_file = {'xope': POLY, 'xcblit': POLY, 'render': THREED, 'view': THREED, 'hud': UI,
           'game': GAME, 'world': GAME, 'math': GAME, 'models': GAME, 'sound': IRQ,
           'route': GAME}
by_name = {'poly_out': POLY, 'hw_fill_rows': SKY, 'hw_flip': WAIT, 'vbl_irq': IRQ,
           'acia_irq': IRQ, 'poly_panel': UI}
kind_of = {}
for o in arg.objects:
    k = by_file.get(os.path.basename(o).split('.')[0], REST)
    for _, name in nm(o):
        kind_of[name] = k
kind_of.update(by_name)

work = tempfile.mkdtemp(prefix='schprof')
try:
    prg = os.path.basename(arg.program) + '.PRG'
    os.mkdir(work + '/disk')
    shutil.copy(arg.program + '.PRG', work + '/disk/' + prg)
    syms = list(nm(arg.program))
    with open(work + '/syms', 'w') as f:
        f.writelines('%08x T %s\n' % s for s in syms)
    # at the program's first instruction the debugger knows where TEXT is
    with open(work + '/init.ini', 'w') as f:
        f.write('b pc = TEXT && pc < $e00000 :once\n')
    cmds = ('symbols %s/syms TEXT\nb pc = route_run :once\nb pc = route_end :once\n'
            'b pc = route_shown :once\nc\nprofile on\nc\nprofile save %s/prof\n'
            'profile off\nc\nquit 0\n' % (work, work))
    run = subprocess.run(
        [arg.hatari, '--confirm-quit', 'no', '--machine', 'ste', '--memsize', '1',
         '--tos', arg.tos, '--fast-forward', 'on', '--sound', 'off', '--conout', '2',
         '--harddrive', work + '/disk', '--auto', 'C:\\' + prg,
         '--parse', work + '/init.ini', '--run-vbls', '12000'],
        input=cmds, capture_output=True, text=True, errors='replace', timeout=170,
        env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy'))
    said = re.search(r'(\d+) frames in (\d+) VBLs at (\d+) Hz:\s+([\d.]+) a second', run.stdout)
    if not said or not os.path.exists(work + '/prof'):
        sys.exit('the benchmark did not finish in Hatari:\n' + (run.stdout + run.stderr)[-2000:])
    prof = open(work + '/prof', errors='replace').read().splitlines()
finally:
    shutil.rmtree(work)

frames = int(said[1])
hertz = text = None
cycles, calls = {}, []
for l in prof:
    if l.startswith('Cycles/second:'):
        hertz = int(l.split()[-1])
    elif l.startswith('PROGRAM_TEXT:'):
        text, end = (int(x, 16) for x in l.split()[-1].split('-'))
    elif m := re.match(r'\$?([0-9a-f]+) .*% \((\d+), (\d+)', l):
        cycles[int(m[1], 16)] = int(m[3])
    elif m := re.match(r'0x([0-9a-f]+): (.*), (\S+)$', l):
        calls.append((m[3], m[2]))

starts = [a for a, _ in syms]
def function(a):
    if not text <= a < end:
        return None
    i = bisect.bisect_right(starts, a - text) - 1
    return syms[i][1] if i >= 0 else None

funcs, kinds = {}, dict.fromkeys(KINDS, 0)
for a, c in cycles.items():
    f = function(a)
    funcs[f or '(TOS)'] = funcs.get(f or '(TOS)', 0) + c
    kinds[kind_of.get(f, REST) if f else IRQ] += c
# what the panel had drawn for it
for callee, who in calls:
    if callee in ('xc_draw', 'hw_fill_rows'):
        for m in re.finditer(r'0x([0-9a-f]+) = \d+ \w+ \d+/\d+/(\d+)', who):
            f = function(int(m[1], 16))
            if kind_of.get(f) == UI:
                kinds[kind_of[callee]] -= int(m[2])
                kinds[UI] += int(m[2])

total = sum(cycles.values())
print(' '.join(said[0].split()))
print('\n%-34s %7s %9s %7s' % ('', 'seconds', 'ms/frame', ''))
for k in KINDS:
    print('%-34s %7.2f %9.2f %6.1f%%' % (k, kinds[k] / hertz, 1000 * kinds[k] / hertz / frames,
                                         100 * kinds[k] / total))
print('%-34s %7.2f %9.2f' % ('Total', total / hertz, 1000 * total / hertz / frames))
print('\nThe functions that take the most (without what they call):')
for f, c in sorted(funcs.items(), key=lambda x: -x[1])[:arg.top]:
    print('  %-20s %9.2f ms/frame %6.1f%%   %s' % (
        f, 1000 * c / hertz / frames, 100 * c / total,
        kind_of.get(f, REST) if f != '(TOS)' else IRQ))
