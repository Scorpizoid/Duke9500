/* epocsys.h - Duke9500 native platform layer (Doom9500's, with Quake's key codes).

   Window, direct framebuffer, key events, clock and free RAM for the Nokia 9500
   (Series 80 v2.0), written in epocsys.cpp. The framebuffer format is read from the
   HAL at start-up, so the same code draws on a 16-bit (9500) or 12-bit (9210) screen:
   the palette table holds whatever the screen wants, the blit only copies 16-bit words.
   Plain C interface for the game code. */

#ifndef __EPOCSYS_H__
#define __EPOCSYS_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Key codes from EpocVidPollKey that are not ASCII. */
#define EPOC_K_BACKSPACE 127
#define EPOC_K_UP 128
#define EPOC_K_DOWN 129
#define EPOC_K_LEFT 130
#define EPOC_K_RIGHT 131
#define EPOC_K_ALT 132
#define EPOC_K_CTRL 133
#define EPOC_K_SHIFT 134
#define EPOC_K_F1 135
#define EPOC_K_INS 147
#define EPOC_K_DEL 148
#define EPOC_K_PGDN 149
#define EPOC_K_PGUP 150
#define EPOC_K_HOME 151
#define EPOC_K_END 152
#define EPOC_K_ROCKER 254
#define EPOC_K_PAUSE 255

/* Opens the window and finds the framebuffer. Returns 0 on success. */
int  EpocVidInit(void);
void EpocVidShutdown(void);

/* Screen size in pixels (640x200 on the 9500). */
int  EpocVidWidth(void);
int  EpocVidHeight(void);

/* Sets the 256-colour palette from 8-bit RGB triplets (gamma already applied). */
void EpocVidSetPalette(const unsigned char* aRgb);

/* Draws an 8-bit w x h game buffer (pitch = w) on the screen. A buffer half the screen
   width is pixel-doubled; a narrower one is centred. Waits here while the game is not
   in front. */
void EpocVidBlit(const unsigned char* aSrc, int aW, int aH);

/* Keyboard. Fills one key event and returns 1, or returns 0 when there are none.
   aDown = 1 for press, 0 for release; aKey = EPOC_K_* below or lower-case ASCII.
   Chr toggles K_ALT (strafe), Chr + Q..F = F1..F12, Chr + Z = ` (console). */
int  EpocVidPollKey(int* aDown, int* aKey);

/* Milliseconds since start (UniversalTime based, not the 1/64 s tick). */
unsigned long EpocTimeMs(void);
/* Microseconds, the low 32 bits (wraps every 71 minutes; for differences). Cheap: no
   64-bit division. Used by Sys_Stage / Sys_Part timing. */
unsigned long EpocTimeUs(void);
void EpocSleepMs(int aMs);

/* Free RAM in bytes. */
int  Debug_AvailMem(void);

/* Catches the software floating point's exceptions (division by zero, overflow, 0/0)
   on the calling thread, so they give a result instead of killing it; counts them. */
void EpocCatchFloatErrors(void);
void EpocLogFloatErrors(const char* aWhen);

/* Sampling profiler: counts which WHERE() marker the game thread is at, every
   system tick. Report writes the shares to dukelog.txt and starts again. */
void EpocProfileStart(void);
void EpocProfileReport(const char* aTitle);
void EpocProfileStop(void);

/* Raises the process priority above normal applications (-highprio speed test). */
void EpocRaisePriority(void);

/* Creates a directory and any missing parents ('/' or '\' separators). 0 on success. */
int  EpocMkDir(const char* aPath);

#ifdef __cplusplus
}
#endif

#endif
