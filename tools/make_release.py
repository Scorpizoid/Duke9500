# make_release.py - packs a Duke9500 release into ..\release\:
#   Duke9500-<version>-src.zip    the source (GPL: it goes out with the SIS)
#   Duke9500-<version>.zip        Duke9500.sis + readme.txt + COPYING + BUILDLIC.TXT, for players
#   readme.txt, COPYING, BUILDLIC.TXT   loose copies, to put next to the SIS
# Duke9500.sis itself is built on the VM (makesis, see readme.txt); copy it into
# release\ first, or only the source zip is made. The game's data and test files are left out.
#
#   py tools/make_release.py [version]      (default 1.0)
#   py tools/make_release.py --list         only print what would go in

import os, shutil, sys, zipfile

listonly = '--list' in sys.argv
args = [a for a in sys.argv[1:] if a != '--list']
version = args[0] if args else '1.0'
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
out = os.path.join(root, 'release')

TREES = ['Duke9500', 'Launcher', 'tools']
FILES = ['readme.txt', 'COPYING', 'BUILDLIC.TXT']
SKIP_DIRS = {'__pycache__', 'dl', 'out'}
SKIP_EXT = {'.pyc', '.sis', '.exe', '.grp', '.wav', '.raw', '.pal', '.o', '.map'}

name = 'Duke9500-%s-src' % version
members = [(os.path.join(root, f), f) for f in FILES]
for t in TREES:
    for d, dirs, files in os.walk(os.path.join(root, t)):
        dirs[:] = sorted(x for x in dirs if x not in SKIP_DIRS)
        for f in sorted(files):
            if os.path.splitext(f)[1].lower() in SKIP_EXT:
                continue
            p = os.path.join(d, f)
            members.append((p, os.path.relpath(p, root).replace(os.sep, '/')))

if listonly:
    for p, arc in members:
        print(arc, os.path.getsize(p) if os.path.exists(p) else 'MISSING')
    sys.exit(0)

# no release without the licences
for f in FILES:
    if not os.path.exists(os.path.join(root, f)):
        sys.exit('%s is missing: the release must carry it' % f)

os.makedirs(out, exist_ok=True)
zpath = os.path.join(out, name + '.zip')
with zipfile.ZipFile(zpath, 'w', zipfile.ZIP_DEFLATED) as z:
    for p, arc in members:
        z.write(p, name + '/' + arc)
for f in FILES:
    shutil.copyfile(os.path.join(root, f), os.path.join(out, f))
print('%s: %d files, %d KB' % (zpath, len(members), os.path.getsize(zpath) // 1024))

# makesis names it after the .pkg, in whatever case
sis = [f for f in os.listdir(out) if f.lower() == 'duke9500.sis']
if not sis:
    print('No Duke9500.sis in %s yet: build it on the VM, copy it there and run this again.' % out)
    sys.exit(1)
sis = os.path.join(out, sis[0])
bname = 'Duke9500-%s' % version
bpath = os.path.join(out, bname + '.zip')
with zipfile.ZipFile(bpath, 'w', zipfile.ZIP_DEFLATED) as z:
    z.write(sis, bname + '/Duke9500.sis')
    for f in FILES:
        z.write(os.path.join(root, f), bname + '/' + f)
print('%s: Duke9500.sis (%d KB) + %s, %d KB' % (bpath, os.path.getsize(sis) // 1024, ', '.join(FILES), os.path.getsize(bpath) // 1024))
