# port1.py - one-off: first mechanical pass over the flattened Rockbox Duke3D tree.
# Flattens include paths, drops SDL/Rockbox includes and calls. Run once from Duke9500\Duke9500.
import re, glob
SKIP = {'epocsys.cpp','epocaudio.cpp','epocsys.h','epocaudio.h','armrt.c','display.c'}
for fn in glob.glob('*.c') + glob.glob('*.h'):
    if fn in SKIP: continue
    s = open(fn, encoding='latin-1', newline='').read()
    o = s
    s = re.sub(r'#include\s+"(?:\.\./)*(?:Engine/src/|Game/src/|audiolib/)([^"/]+)"', r'#include "\1"', s)
    s = re.sub(r'#include\s+"\.\./([^"/]+)"', r'#include "\1"', s)
    s = re.sub(r'[ \t]*#include\s+[<"]SDL(_mixer)?\.h[>"][ \t]*\r?\n', '', s)
    s = s.replace('#include <inttypes.h>', '#include "epoc_types.h"')
    s = re.sub(r'^[ \t]*rb->splashf\(0, "point \d+"\);[ \t]*\r?\n', '', s, flags=re.M)
    s = re.sub(r'\brb->yield\(\);', ';', s)
    s = s.replace('rb->open(', 'open(')
    s = s.replace('rb->file_exists(', 'duke_file_exists(')
    s = s.replace('rb->dir_exists(', 'duke_dir_exists(')
    s = re.sub(r'rb->splashf?\(HZ( \* 3)?, ', 'printf("%s\n", "splash"); printf(', s)
    s = re.sub(r'^.*rb->kbd_input.*\r?\n', '', s, flags=re.M)
    if s != o:
        open(fn, 'w', encoding='latin-1', newline='').write(s)
