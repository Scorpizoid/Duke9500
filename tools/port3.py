# port3.py - one-off: makes null_audio.c and applies the Duke9500 edits to copied files.
# Run once from Duke9500\Duke9500.
import os

def rd(fn):
    return open(fn, encoding='latin-1', newline='').read()

def wr(fn, s):
    open(fn, 'w', encoding='latin-1', newline='').write(s)

def rep(s, a, b):
    if a in s:
        return s.replace(a, b)
    a2, b2 = a.replace('\n', '\r\n'), b.replace('\n', '\r\n')
    if a2 not in s:
        raise SystemExit('not found: ' + a)
    return s.replace(a2, b2)

# Sound stubs: upstream's dummy file with its comment markers taken out
s = rd('../upstream/Game/src/dummy_audiolib.c').replace('\r\n', '\n')
s = rep(s, '/*\nuint8_t  *FX_ErrorString', 'uint8_t  *FX_ErrorString')
s = rep(s, ' */\n\n\n//Dummy music', '\n//Dummy music')
s = rep(s, '/*\nchar  *MUSIC_ErrorString', 'char  *MUSIC_ErrorString')
s = s[:s.rfind('void PlayMusic')] + 'void PlayMusic(char* filename)\n{\n}\n'
s = rep(s, '#include <inttypes.h>\n#include <stdio.h>\n', '#include "platform.h"\n')
s = s.replace('audiolib/', '')
s = rep(s, '#include "fx_man.h"', '#include "duke3d.h"\n#include "fx_man.h"')
wr('null_audio.c', '/* null_audio.c - Duke9500: silent stand-ins until the sound milestone. */\n' + s)

# Native layer: same code as Quake9500, with Duke's names and a code of its own for the rocker
s = rd('epocsys.cpp')
s = rep(s, 'case KScanRockerMiddle: return KQuakeEnter; // keys.c binds Enter to +attack; selects in menus',
        'case KScanRockerMiddle: return KKeyRocker; // fire in the game, Enter in menus (display_epoc.c)')
s = rep(s, 'const TInt KQuakeConsole', 'const TInt KKeyRocker = 254;\nconst TInt KQuakeConsole')
s = s.replace('QuakeLogCrashState', 'DukeLogCrashState').replace('QuakeLog', 'DukeLog').replace('KQuake', 'KKey')
s = s.replace('_L("Quake")', '_L("Duke")').replace('quakelog.txt', 'dukelog.txt').replace('Quake9500', 'Duke9500')
wr('epocsys.cpp', s)

s = rd('epocaudio.cpp')
s = s.replace('QuakeLog', 'DukeLog').replace('Quake9500', 'Duke9500')
wr('epocaudio.cpp', s)

s = rd('epocsys.h').replace('Quake9500', 'Duke9500').replace('quakelog.txt', 'dukelog.txt')
s = rep(s, 'aKey = Quake key code (K_* or lower-case ASCII).', 'aKey = EPOC_K_* below or lower-case ASCII.')
s = rep(s, '/* Opens the window',
        '/* Key codes from EpocVidPollKey that are not ASCII. */\n'
        '#define EPOC_K_BACKSPACE 127\n#define EPOC_K_UP 128\n#define EPOC_K_DOWN 129\n'
        '#define EPOC_K_LEFT 130\n#define EPOC_K_RIGHT 131\n#define EPOC_K_ALT 132\n'
        '#define EPOC_K_CTRL 133\n#define EPOC_K_SHIFT 134\n#define EPOC_K_F1 135\n'
        '#define EPOC_K_INS 147\n#define EPOC_K_DEL 148\n#define EPOC_K_PGDN 149\n'
        '#define EPOC_K_PGUP 150\n#define EPOC_K_HOME 151\n#define EPOC_K_END 152\n'
        '#define EPOC_K_ROCKER 254\n#define EPOC_K_PAUSE 255\n\n/* Opens the window')
wr('epocsys.h', s)

# The art cache must leave room in the heap for the later mallocs
s = rd('tiles.c')
s = rep(s, 'cachesize = max(artsize,1048576);', 'cachesize = min(max(artsize,1048576),DUKE_CACHE_BYTES);')
wr('tiles.c', s)

# ARM reads words from this buffer: it has to be word aligned
s = rd('filesystem.c')
s = rep(s, '    uint8_t         buf[16]                 ;',
        '    int32_t         bufw[4]                 ;\n    uint8_t         *buf = (uint8_t *)bufw  ;')
wr('filesystem.c', s)

s = rd('game.c')
s = rep(s, '#ifdef COMBINED_SDL\n#define main duke3d_main\n#else\n#define main my_main\n#endif\n',
        '/* The rocker: Enter in menus and while typing, fire otherwise (display_epoc.c) */\n'
        'int DukeMenuActive(void)\n{\n    return (ps[myconnectindex].gm & (MODE_MENU|MODE_TYPE)) != 0;\n}\n\n'
        '#define main my_main\n')
s = rep(s, '    extern bool printf_enabled;\n    printf_enabled = false;\n', '')
wr('game.c', s)
