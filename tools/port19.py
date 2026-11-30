# port19.py - one-off: sound. fx_epoc.c replaces the FX_ half of null_audio.c, fx_pitch.h is the
# original pitch table, and the game now turns sound on. The per-sound log lines go: each one
# opens, appends to and closes dukelog.txt in the middle of play.
import re


def load(p):
    return open(p, encoding='latin-1', newline='').read()


def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)


# ---- fx_pitch.h from the original pitch.c
s = load('upstream/Game/src/audiolib/pitch.c')
table = s[s.index('#define MAXDETUNE 25'):s.index('//static int PITCH_Installed')] if '//static int PITCH_Installed' in s else None
assert table
func = s[s.index('uint32_t PITCH_GetScale'):]
func = func[:func.index('return( scale );')] + 'return( scale );\r\n   }\r\n'
func = func.replace('uint32_t PITCH_GetScale', 'static uint32_t PITCH_GetScale', 1)
out = ('/* fx_pitch.h - Duke9500: the audio library\'s pitch table, from pitch.c by James R. Dose. */\r\n'
       '#ifndef FX_PITCH_H\r\n#define FX_PITCH_H\r\n\r\n#include "epoc_types.h"\r\n\r\n'
       + table.rstrip() + '\r\n\r\n' + func + '\r\n#endif\r\n')
save('Duke9500/fx_pitch.h', out)

# ---- fx_epoc.c: no leftovers
P = 'Duke9500/fx_epoc.c'
s = load(P)
s = s.replace('int FX_PlayVOC3D_unused;\n', '').replace('int FX_PlayVOC3D_unused;\r\n', '')
save(P, s)

# ---- null_audio.c: music only
P = 'Duke9500/null_audio.c'
s = load(P)
a = s.index('//Dummy sound system for when a system has no sound system yet.')
b = s.index('//Dummy music for when a system has no music system yet.')
s = s[:a] + s[b:]
s = s.replace('silent stand-ins until the sound milestone', 'silent music, until the music milestone')
save(P, s)

# ---- config.c: sound on, whatever duke3d.cfg says
P = 'Duke9500/config.c'
s = load(P)
s, n = re.subn(r'    /\* no sound output yet \*/(\r?\n)    FXDevice = NumSoundCards;\r?\n    if \(FXDevice != NumSoundCards\)\r?\n        FXDevice = SoundScape;',
               lambda m: '    /* Duke9500: one output, fx_epoc.c */' + m.group(1) + '    FXDevice = SoundScape;', s)
assert n == 1
save(P, s)

# ---- sounds.c: no log line per sound
P = 'Duke9500/sounds.c'
s = load(P)
s, n = re.subn(r'    printf\("sound %s \(%d\)[^\r\n]*\r?\n', '', s)
assert n == 1
save(P, s)

# ---- filesystem.c: no log line per file from the GRP
P = 'Duke9500/filesystem.c'
s = load(P)
s, n = re.subn(r'                LOGF\("found GRP %s[^\r\n]*\r?\n', '', s)
assert n == 1
save(P, s)

# ---- display_epoc.c: the game thread takes finished voices here
P = 'Duke9500/display_epoc.c'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'
old = 'void sampletimer(void)' + nl + '{' + nl + '    int32_t n;' + nl + nl
assert s.count(old) == 1
s = s.replace(old, 'extern void FX_Service(void);' + nl + nl + old + '    FX_Service();' + nl + nl)
save(P, s)

# ---- build files
P = 'Duke9500/epoc/Duke9500.mmp'
s = load(P)
assert s.count('SOURCE null_audio.c') == 1
s = s.replace('SOURCE null_audio.c', 'SOURCE fx_epoc.c' + ('\r\n' if '\r\n' in s else '\n') + 'SOURCE null_audio.c')
save(P, s)

P = 'Duke9500/epoc/o2.bat'
s = load(P)
assert s.count('set G_DRAW=cache tiles fixedPoint_math filesystem') == 1
s = s.replace('set G_DRAW=cache tiles fixedPoint_math filesystem', 'set G_DRAW=cache tiles fixedPoint_math filesystem fx_epoc')
save(P, s)

P = 'readme.txt'
s = load(P)
assert s.count('No sound or music yet (null_audio.c), no launcher yet.') == 1
s = s.replace('No sound or music yet (null_audio.c), no launcher yet.', 'Sound effects are in (fx_epoc.c). No music yet (null_audio.c), no launcher yet.')
save(P, s)
print('ok')
