# build.py - builds hostduke.exe: the game's own C files for the PC, with hoststub.c in place of
# the phone layer (see hoststub.c). DUKE9500_HOSTCHECK picks the C versions of the ARM multiplies.
# As in Quake9500's hostshot, the link keeps every address below 2 GB, because the old code casts
# pointers to int. -fwrapv: ints wrap, as on the ARM.
#
# GCC 2.9 accepted "static int x" after "extern int x"; a modern GCC refuses. The compile happens
# on a copy in out\src, where this script removes "static" from exactly the lines GCC names, and
# the real source isn't touched.

import os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
SRC = os.path.join(ROOT, 'Duke9500')
GCC = os.path.abspath(os.path.join(ROOT, '..', 'GBA9500', 'tools', 'dl', 'mingw64', 'bin', 'gcc.exe'))
OUT = os.path.join(HERE, 'out')
COPY = os.path.join(OUT, 'src')
OBJ = os.path.join(OUT, 'obj')
FLAGS = ['-std=gnu89', '-O1', '-g0', '-fwrapv', '-fno-strict-aliasing', '-fcommon', '-w', '-fpermissive',
         '-DDUKE9500_HOSTCHECK', '-Darm', '-D__pe__', '-D__SYMBIAN32__', '-D__GCC32__', '-D__EPOC32__',
         '-D__MARM__', '-D__MARM_ARMI__', '-I' + COPY]
LINK = ['-Wl,--image-base=0x400000', '-Wl,--disable-dynamicbase', '-Wl,--disable-high-entropy-va',
        '-Wl,--stack,8388608']
SKIP = {'armrt'}

os.makedirs(OBJ, exist_ok=True)
if os.path.exists(COPY):
    shutil.rmtree(COPY)
shutil.copytree(SRC, COPY, ignore=shutil.ignore_patterns('epoc', '*.exe', '*.EXE'))
shutil.copy(os.path.join(HERE, 'hoststub.c'), os.path.join(COPY, 'hoststub.c'))

# the Duke3D folder is the current one, not E:, C: or D:
p = os.path.join(COPY, 'sys_epoc.c')
s = open(p, encoding='latin-1').read()
assert '{ "E:/Duke3D", "C:/Duke3D", "D:/Duke3D", NULL }' in s
s = s.replace('{ "E:/Duke3D", "C:/Duke3D", "D:/Duke3D", NULL }', '{ ".", NULL }')
open(p, 'w', encoding='latin-1').write(s)

mmp = open(os.path.join(SRC, 'epoc', 'Duke9500.mmp'), encoding='latin-1').read()
files = [m for m in re.findall(r'^SOURCE\s+([A-Za-z_0-9]+)\.c\s*$', mmp, re.M) if m not in SKIP] + ['hoststub']


def compile_one(name):
    src = os.path.join(COPY, name + '.c')
    for attempt in range(60):
        r = subprocess.run([GCC] + FLAGS + ['-c', src, '-o', os.path.join(OBJ, name + '.o')],
                           capture_output=True, text=True, errors='replace')
        if r.returncode == 0:
            return True
        hits = re.findall(r"[\\/]([A-Za-z_0-9]+\.c):(\d+):\d+: error: static declaration of .([A-Za-z_0-9]+).", r.stderr)
        if not hits:
            print(name, r.stderr[:2500])
            return False
        lines = open(src, encoding='latin-1').read().split('\n')
        defines = []
        for fn, ln, sym in hits:
            if fn == name + '.c':
                lines[int(ln) - 1] = lines[int(ln) - 1].replace('static ', '', 1)
                # still private to this file, as it was with GCC 2.9
                defines.append('#define %s %s_%s' % (sym, name, sym))
        open(src, 'w', encoding='latin-1').write('\n'.join(defines + lines))
    return False


ok = True
for f in files:
    ok = compile_one(f) and ok
if not ok:
    sys.exit(1)
r = subprocess.run([GCC] + LINK + ['-o', os.path.join(OUT, 'hostduke.exe')] +
                   [os.path.join(OBJ, f + '.o') for f in files] + ['-lm'],
                   capture_output=True, text=True, errors='replace')
print(r.stderr[:3000])
if r.returncode:
    sys.exit(1)
print('built', os.path.join(OUT, 'hostduke.exe'))
