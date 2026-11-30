# port5.py - one-off: C89 declaration order for GCC 2.9, and small gaps left by Rockbox's headers.
def rd(f): return open(f, encoding='latin-1', newline='').read()
def wr(f, s): open(f, 'w', encoding='latin-1', newline='').write(s)

def rep(f, a, b):
    s = rd(f)
    if a not in s:
        a, b = a.replace('\n', '\r\n'), b.replace('\n', '\r\n')
    if a not in s:
        raise SystemExit(f + ': not found: ' + a)
    wr(f, s.replace(a, b, 1))

rep('epoc_compat.h', '#include <stdarg.h>\n', '#include <stdarg.h>\n#include <assert.h>\n')
rep('epoc_compat.h', '#define __int64 int64_t\n',
    '#define __int64 int64_t\n\n'
    '/* Rockbox has this in its headers: a 16-bit little-endian read at any address */\n'
    'static __inline uint16_t readLE16(void *p)\n'
    '{\n'
    '    uint8_t *b = (uint8_t *)p;\n'
    '    return (uint16_t)(b[0] | (b[1] << 8));\n'
    '}\n')

rep('global.c', '   SDL_Quit();\n', '   _uninitengine();\n')

rep('game.c', 'void getpackets(void)', 'void duke_tics(short offx, short offy, short color);\n\nvoid getpackets(void)')
rep('game.c', "    DIR* dir =  opendir(directoryToScan);\n", "    dir = opendir(directoryToScan);\n")
rep('game.c', '    struct dirent* dirEntry ;\n', '    struct dirent* dirEntry ;\n    DIR* dir;\n')

rep('animlib.c', '        ppointer += 4;\n        uint16_t val = readLE16(ppointer + 2);\n',
    '        uint16_t val;\n        ppointer += 4;\n        val = readLE16(ppointer + 2);\n')

rep('config.c', '       printf("CONFIG_ReadKeys\\n");\n   int32 i;\n', '   int32 i;\n')

rep('draw.c', '\n    if (!RENDER_DRAW_WALL_INSIDE)\n        return ;\n\n    int i;\n    uint32_t temp;\n\n'
    '    uintptr_t index = (framebuffer + ylookup[columnIndex]);\n',
    '    int i;\n    uint32_t temp;\n\n    uintptr_t index = (framebuffer + ylookup[columnIndex]);\n')

rep('gamedef.c', '    LOGF("loadefs %s", filenam);\n    int32_t fs,fp;\n', '    int32_t fs,fp;\n')
rep('scriplib.c', '    LOGF("Script_Save(%s)", filename);\n\tFILE *fp;\n', '\tFILE *fp;\n')

rep('menues.c', '    int32_t bv;\n\n    fn[4] = spot+\'0\';\n\n    char fullfn[256];\n',
    '    int32_t bv;\n    char fullfn[256];\n\n    fn[4] = spot+\'0\';\n\n')
rep('menues.c', "        fn[4] = spot + '0';\n    }\n\n    char fullfn[256];\n", "        fn[4] = spot + '0';\n    }\n\n")
