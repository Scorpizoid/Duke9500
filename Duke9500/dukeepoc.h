/* dukeepoc.h - leftovers of the game's per-platform header. */
#ifndef Duke3D_dukeepoc_h
#define Duke3D_dukeepoc_h

#define cdecl
#define __far
#define __interrupt

#define STUBBED(x)

#define PATH_SEP_CHAR '/'
#define PATH_SEP_STR  "/"
#define ROOTDIR       "/"
#define CURDIR        "/"

#define printchrasm(x,y,ch) printf("%c", (uint8_t) (ch & 0xFF))

#define GCC_PACK1_EXT __attribute__((packed,aligned(1)))

#define getch getchar

#endif
