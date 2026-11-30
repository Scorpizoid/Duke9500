# port4.py - one-off: GRP without the whole-file CRC, Rockbox leftovers in the menus and config.
import re
def rd(f): return open(f,encoding='latin-1',newline='').read()
def wr(f,s): open(f,'w',encoding='latin-1',newline='').write(s)

s=rd('filesystem.c')
# The CRC read 11-44 MB off the card at every start, to identify a known GRP. The file size says the same.
m=re.search(r'    //i = 1000000;.*?(    // The game layer seems to absolutely need)', s, re.S)
if not m:
    m=re.search(r'    //Load the full GRP in RAM\..*?(    // The game layer seems to absolutely need)', s, re.S)
assert m
s=s[:m.start()]+'''    /* Duke9500: the GRP stays on the card, and the size identifies it. Upstream read the whole
       file for a CRC at every start, which is 11-44 MB through the card reader. */
    archive->cached = 0;
    archive->data = 0;
    {
        int32_t total = lseek(archive->fileDescriptor, 0, SEEK_END);
        for (i = 0; i < MAX_KNOWN_GRP; i++)
            if (crc32lookup[i].size == total)
                archive->crc32 = crc32lookup[i].crc32;
        printf("GRP is %d KB\n", total / 1024);
    }

'''+m.group(1)+s[m.end():]
s=s.replace('#include "global.h"','#include "global.h"\n#include "duke3d.h"',1)
wr('filesystem.c',s)

s=rd('config.c')
s=s.replace('MixRate = RB_SAMPR;','MixRate = 11025;')
wr('config.c',s)

s=rd('menues.c')
s=s.replace('extern SDL_Surface *surface;','')
s=re.sub(r'if \(SDL_WM_GrabInput\(SDL_GRAB_QUERY\)==SDL_GRAB_ON\)\s*\{.*?\}\s*else\s*\{.*?\}', '/* no mouse */', s, count=1, flags=re.S)
s=re.sub(r'if\(SDL_WM_GrabInput\(SDL_GRAB_QUERY\)==SDL_GRAB_ON\)\s*menutext\([^\n]*\n\s*else\s*menutext\([^\n]*\n', '', s, count=1)
s=re.sub(r'[ \t]*SDL_QuitSubSystem\(SDL_INIT_VIDEO\);\r?\n[ \t]*_platform_init\(0, NULL, "Duke Nukem 3D", "Duke3D"\);\r?\n', '', s, count=1)
wr('menues.c',s)

s=rd('game.c')
s=re.sub(r'[ \t]*extern int rbaud_underruns, fp_calls\[4\];\r?\n[ \t]*sprintf\(fps," %d %d %d %d %d %d", savedFps, rbaud_underruns, fp_calls\[0\],\r?\n[ \t]*fp_calls\[1\], fp_calls\[2\], fp_calls\[3\]\);', '    sprintf(fps," %d", savedFps);', s)
wr('game.c',s)

s=rd('null_audio.c')
s=s.replace('uint8_t  *FX_ErrorString( int ErrorNumber ){\n   static uint8_t  nope','char  *FX_ErrorString( int ErrorNumber ){\n   static char  nope')
s=s.replace('void ( *function )( uint32_t )','void ( *function )( int32_t )')
s=s.replace('int FX_PlayVOC( char  *ptr','int FX_PlayVOC( uint8_t  *ptr')
s=s.replace('uint8_t  *loopstart,\n                     uint8_t  *loopend','char  *loopstart,\n                     char  *loopend')
s=s.replace('int FX_StartDemandFeedPlayback( void ( *function )( uint8_t  **ptr','int32_t FX_StartDemandFeedPlayback( void ( *function )( char  **ptr')
s=s.replace('int MUSIC_PlaySong(uint8_t  *song','int MUSIC_PlaySong(char  *song')
wr('null_audio.c',s)
