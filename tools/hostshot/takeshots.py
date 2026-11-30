# takeshots.py path\to\duke3d.grp - the blog's game pictures, from out\hostduke.exe (build.py):
# one run into the first level with shots_game.txt, one from the start with shots_title.txt.
import os, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.path.join(HERE, 'out', 'base')
BLOG = os.path.abspath(os.path.join(HERE, '..', '..', 'blog'))
os.makedirs(BASE, exist_ok=True)
os.makedirs(BLOG, exist_ok=True)
grp = os.path.join(BASE, 'duke3d.grp')
if not os.path.exists(grp):
    shutil.copy(sys.argv[1], grp)
for script, args, names in (('shots_game.txt', '/v1 /l1 /s2\n', ['lead', 'alien', 'fight']),
                            ('shots_title.txt', None, ['title', 'menu'])):
    shutil.copy(os.path.join(HERE, script), os.path.join(BASE, 'shots.txt'))
    argfile = os.path.join(BASE, 'dukeargs.txt')
    if args:
        open(argfile, 'w').write(args)
    elif os.path.exists(argfile):
        os.remove(argfile)
    subprocess.run([os.path.join(HERE, 'out', 'hostduke.exe')], cwd=BASE, timeout=200, capture_output=True)
    for n in names:
        subprocess.run([sys.executable, os.path.join(HERE, 'topng.py'), os.path.join(BASE, n), os.path.join(BLOG, n + '.png')], check=True)
os.remove(grp)
print('done')
