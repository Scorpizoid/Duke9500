/* epoc_compat.h - what the game expects from its platform, on Symbian's estlib.
   Everything printed goes to dukelog.txt: estlib's printf would open a console window. */
#ifndef __EPOC_COMPAT_H__
#define __EPOC_COMPAT_H__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <assert.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "epoc_types.h"

#define kmalloc(x) malloc(x)
#define kkmalloc(x) malloc(x)
#define kfree(x) free(x)
#define kkfree(x) free(x)

/* Watcom-era code keeps pointers in 32-bit ints. Fine on the phone. */
#ifdef DUKE9500_HOSTCHECK
#define FP_OFF(x) ((int32_t)(intptr_t)(x))
#else
#define FP_OFF(x) ((int32_t)(x))
#endif

#ifndef max
#define max(x, y)  (((x) > (y)) ? (x) : (y))
#endif
#ifndef min
#define min(x, y)  (((x) < (y)) ? (x) : (y))
#endif

#define __int64 int64_t

/* Rockbox has this in its headers: a 16-bit little-endian read at any address */
static __inline uint16_t readLE16(void *p)
{
    uint8_t *b = (uint8_t *)p;
    return (uint16_t)(b[0] | (b[1] << 8));
}

#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifndef S_IREAD
#define S_IREAD S_IRUSR
#endif

#undef BYTE_ORDER
#undef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#define BYTE_ORDER LITTLE_ENDIAN

/* estlib: mkdir(path, mode) */
#ifdef DUKE9500_HOSTCHECK
#define duke_mkdir(p) mkdir(p)
#else
#define duke_mkdir(p) mkdir((p), 0777)
#endif

#define USER_DUMMY_NETWORK 1
#define STUB_NETWORKING 1

/* estlib has no strcasecmp family */
int duke_stricmp(const char *a, const char *b);
int duke_strnicmp(const char *a, const char *b, int n);
#undef stricmp
#undef strcmpi
#undef strcasecmp
#undef strncasecmp
#define stricmp duke_stricmp
#define strcmpi duke_stricmp
#define strcasecmp duke_stricmp
#define strncasecmp duke_strnicmp

int duke_file_exists(const char *path);
int duke_dir_exists(const char *path);

void DukeLog(const char *s);
int  duke_printf(const char *fmt, ...);
int  duke_puts(const char *s);
#undef printf
#undef puts
#define printf duke_printf
#define puts duke_puts

#define LOGF duke_printf
#define Z_AvailHeap() (DUKE_CACHE_BYTES)
#define DUKE_CACHE_BYTES (12 * 1024 * 1024)

#endif
