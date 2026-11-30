# port22.py - one-off: music. midi_epoc.c is the sequencer and FM synth; this makes its tables, cuts
# what it now provides out of null_audio.c, mixes it into fx_epoc.c's stream and adds the build lines.
import math
import re


def load(p):
    return open(p, encoding='latin-1', newline='').read()


def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)


# ---- fm_tables.h
s = load('upstream/Game/src/audiolib/al_midi.c')
a = s.index('static unsigned NotePitch[ FINETUNE_MAX + 1 ][ 12 ] =\r\n   {\r\n      { 0x157')
b = s.index('};', a)
pitch = s[a:b + 2].replace('static unsigned NotePitch[ FINETUNE_MAX + 1 ][ 12 ]',
                           'static const uint16_t fm_notepitch[32][12]')
sine = [int(round(math.sin((i + 0.5) * math.pi / 512) * 4095)) for i in range(256)]
exp = [int(round(4095 * 2 ** (-i / 32.0))) for i in range(32)]


def rows(values, per):
    return ',\r\n'.join('   ' + ', '.join(str(v) for v in values[i:i + per])
                        for i in range(0, len(values), per))


out = ('/* fm_tables.h - Duke9500: tables for midi_epoc.c. A quarter of a sine, one octave of the\r\n'
       '   exponential curve, and the audio library\'s F-numbers from al_midi.c by James R. Dose. */\r\n'
       '#ifndef FM_TABLES_H\r\n#define FM_TABLES_H\r\n\r\n#include "epoc_types.h"\r\n\r\n'
       'static const int16_t fm_sine[256] =\r\n{\r\n' + rows(sine, 12) + '\r\n};\r\n\r\n'
       'static const int16_t fm_exp[32] =\r\n{\r\n' + rows(exp, 12) + '\r\n};\r\n\r\n'
       + pitch + '\r\n\r\n#endif\r\n')
save('Duke9500/fm_tables.h', out)

# ---- null_audio.c: only what the game doesn't really use
P = 'Duke9500/null_audio.c'
s = load(P)
for name in ('MUSIC_ErrorString', 'MUSIC_Init', 'MUSIC_Shutdown', 'MUSIC_SetVolume', 'MUSIC_GetVolume',
             'MUSIC_SetLoopFlag', 'MUSIC_SongPlaying', 'MUSIC_Continue', 'MUSIC_Pause', 'MUSIC_StopSong',
             'MUSIC_PlaySong', 'MUSIC_RegisterTimbreBank', 'PlayMusic'):
    s, n = re.subn(r'^[a-z_A-Z0-9 *]*\b' + name + r'\([^)]*\)\s*\{[^}]*\}[ \t]*\r?\n', '', s, flags=re.M)
    assert n == 1, name
s = s.replace('silent music, until the music milestone', 'the music calls midi_epoc.c has no use for')
save(P, s)

# ---- fx_epoc.c: music in the mix
P = 'Duke9500/fx_epoc.c'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'


def rep(old, new):
    global s
    old = old.replace('\n', nl)
    new = new.replace('\n', nl)
    assert s.count(old) == 1, old
    s = s.replace(old, new)


rep('extern void DukeLog(const char *s);\n',
    'extern void DukeLog(const char *s);\nextern int FM_Active(void);\nextern void FM_Mix(int32_t *mix, int frames);\n')
rep('''        int active = 0;
        int i;

        for (i = 0; i < numvoices; i++)
        {
            if (voices[i].state == VOICE_PLAYING)
            {
                if (!active)
                    memset(mixbuf, 0, frames * 2 * sizeof(int32_t));
                active = 1;
                MixVoice(&voices[i], mixbuf, frames);
            }
        }
''', '''        int active = FM_Active();
        int i;

        if (active)
        {
            memset(mixbuf, 0, frames * 2 * sizeof(int32_t));
            FM_Mix(mixbuf, frames);
        }
        for (i = 0; i < numvoices; i++)
        {
            if (voices[i].state == VOICE_PLAYING)
            {
                if (!active)
                    memset(mixbuf, 0, frames * 2 * sizeof(int32_t));
                active = 1;
                MixVoice(&voices[i], mixbuf, frames);
            }
        }
''')
save(P, s)

# ---- config.c: music on, whatever duke3d.cfg says
P = 'Duke9500/config.c'
s = load(P)
m = re.search(r'( *SCRIPT_GetNumber\( scripthandle, "Sound Setup", "MusicDevice",&MusicDevice\);)(\r?\n)', s)
assert m
s = s[:m.end(1)] + m.group(2) + '   MusicDevice = Adlib;   /* Duke9500: one output, midi_epoc.c */' + s[m.end(1):]
save(P, s)

# ---- build files
P = 'Duke9500/epoc/Duke9500.mmp'
s = load(P)
assert s.count('SOURCE fx_epoc.c') == 1
s = s.replace('SOURCE fx_epoc.c', 'SOURCE fx_epoc.c' + ('\r\n' if '\r\n' in s else '\n') + 'SOURCE midi_epoc.c')
save(P, s)

P = 'Duke9500/epoc/o2.bat'
s = load(P)
assert s.count('filesystem fx_epoc') == 1
s = s.replace('filesystem fx_epoc', 'filesystem fx_epoc midi_epoc')
save(P, s)

P = 'readme.txt'
s = load(P)
old = 'Sound effects are in (fx_epoc.c). No music yet (null_audio.c), no launcher yet.'
assert s.count(old) == 1
s = s.replace(old, 'Sound effects are in (fx_epoc.c) and so is the music, on a software FM synth (midi_epoc.c). No launcher yet.')
save(P, s)
print('ok')
