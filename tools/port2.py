# port2.py - one-off: repairs port1's splash replacement and applies the structural edits.
import re
def edit(fn, f):
    s = open(fn, encoding='latin-1', newline='').read()
    n = f(s)
    if n == s: print('no change:', fn)
    open(fn, 'w', encoding='latin-1', newline='').write(n)
for fn in 'animlib game menues scriplib sounds'.split():
    edit(fn + '.c', lambda s: re.sub(r'printf\("%s\r?\n", "splash"\); printf\(', 'printf(', s))
# Natural layout equals the on-disk layout for these, and without pack(1) the compiler
# can use word loads instead of byte-by-byte access. Sizes are checked at compile time.
edit('build.h', lambda s: s.replace('#pragma pack(1)', '').replace('#pragma pack()',
  'typedef char check_sectortype_size[sizeof(sectortype) == 40 ? 1 : -1];\n'
  'typedef char check_walltype_size[sizeof(walltype) == 32 ? 1 : -1];\n'
  'typedef char check_spritetype_size[sizeof(spritetype) == 44 ? 1 : -1];\n'))
edit('duke3d.h', lambda s: s.replace('#pragma pack(push)','').replace('#pragma pack(1)','').replace('#pragma pack(pop)',
  'typedef char check_input_size[sizeof(input) == 10 || sizeof(input) == 12 ? 1 : -1];\n')
  .replace('#ifdef ROCKBOX\n#define PLATFORM_ROCKBOX 1\n#endif\n','').replace('#ifdef ROCKBOX\r\n#define PLATFORM_ROCKBOX 1\r\n#endif\r\n','')
  .replace('#if PLATFORM_ROCKBOX','#if 1').replace('dukerockbox.h','dukeepoc.h'))
edit('global.h', lambda s: s.replace('#define open rb->open','').replace('#ifdef ROCKBOX\n#undef BYTE_ORDER','#if 0\n#undef BYTE_ORDER').replace('#ifdef ROCKBOX\r\n#undef BYTE_ORDER','#if 0\r\n#undef BYTE_ORDER'))
edit('filesystem.c', lambda s: s.replace('} __attribute__((packed)) grpArchive_t;','} grpArchive_t;').replace('} __attribute__((packed)) grpSet_t;','} grpSet_t;'))
edit('cache.c', lambda s: s.replace('"/.rockbox/duke3d"','""'))
edit('config.c', lambda s: s.replace('"/.rockbox/duke3d/duke3d.cfg"','""').replace('LCD_WIDTH','320').replace('LCD_HEIGHT','200').replace('FXDevice = SoundScape;\n   MusicDevice = -1;','FXDevice = NumSoundCards;\n   MusicDevice = -1;').replace('FXDevice = SoundScape;\r\n   MusicDevice = -1;','FXDevice = NumSoundCards;\r\n   MusicDevice = -1;').replace('    if (FXDevice != NumSoundCards)','    /* no sound output yet */\n    FXDevice = NumSoundCards;\n    if (FXDevice != NumSoundCards)'))
