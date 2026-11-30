/*
 * "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman
 * Ken Silverman's official web site: "http://www.advsys.net/ken"
 * See the included license file "BUILDLIC.TXT" for license info.
 * This file has been modified from Ken Silverman's original release
 */
/* display_epoc.c - Duke9500: the Build engine's video, key and timer driver on the
   native Symbian layer (epocsys.cpp). Replaces the SDL driver display.c.

   The engine draws into a 320x200 8-bit buffer, and EpocVidBlit pixel-doubles that on the
   640x200 screen. Keys arrive as epocsys codes and go to keyhandler() as DOS scan codes,
   which is what the game's tables are written for. There is no mouse or joystick. */

#include "platform.h"
#include "build.h"
#include "display.h"
#include "fixedPoint_math.h"
#include "engine.h"
#include "network.h"
#include "draw.h"
#include "cache.h"
#include "global.h"
#include "keyboard.h"
#include "epocsys.h"

#define VID_W 320
#define VID_H 200

int32_t xres, yres, bytesperline, imageSize, maxpages;
uint8_t *frameplace;
uint8_t *frameoffset;
uint8_t *screen, vesachecked;
int32_t buffermode, origbuffermode, linearmode;
uint8_t permanentupdate = 0, vgacompatible;

int32_t total_render_time = 1;
int32_t total_rendered_frames = 0;
uint8_t lastPalette[768];

static uint8_t pixels[VID_W * VID_H];
static unsigned int lastkey = 0;
static int32_t last_render_ticks = 0;
static int vid_up = 0;

/* epocsys key code -> DOS scan code; 0xE0xx = extended */
static int ScanForKey(int key)
{
    static const uint8_t letters[26] = {
        0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,
        0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c };

    if (key >= 'a' && key <= 'z') return letters[key - 'a'];
    if (key >= '1' && key <= '9') return 0x02 + key - '1';
    if (key >= EPOC_K_F1 && key <= EPOC_K_F1 + 9) return 0x3b + key - EPOC_K_F1;

    switch (key)
    {
    case '0': return 0x0b;
    case 9: return 0x0f;                /* Tab */
    case 13: return 0x1c;               /* Enter */
    case 27: return 0x01;               /* Esc */
    case ' ': return 0x39;
    case ',': return 0x33;
    case '.': return 0x34;
    case '/': return 0x35;
    case 92: return 0x2b;               /* backslash */
    case ';': return 0x27;
    case 39: return 0x28;               /* single quote */
    case '#': return 0x2b;
    case '[': return 0x1a;
    case ']': return 0x1b;
    case '-': return 0x0c;
    case '=': return 0x0d;
    case '`': return 0x29;              /* console */
    case EPOC_K_BACKSPACE: return 0x0e;
    case EPOC_K_ALT: return 0x46;       /* strafe, as Scroll Lock: game.c gives a held Alt other uses */
    case EPOC_K_CTRL: return 0x1d;      /* fire */
    case EPOC_K_SHIFT: return 0x2a;
    case EPOC_K_F1 + 10: return 0x57;
    case EPOC_K_F1 + 11: return 0x58;
    case EPOC_K_PAUSE: return 0x59;
    case EPOC_K_UP: return 0xe048;
    case EPOC_K_DOWN: return 0xe050;
    case EPOC_K_LEFT: return 0xe04b;
    case EPOC_K_RIGHT: return 0xe04d;
    case EPOC_K_INS: return 0xe052;
    case EPOC_K_DEL: return 0xe053;
    case EPOC_K_HOME: return 0xe047;
    case EPOC_K_END: return 0xe04f;
    case EPOC_K_PGUP: return 0xe049;
    case EPOC_K_PGDN: return 0xe051;
    }
    return 0;
}

/* In a menu or typing (game.c). */
extern int DukeMenuActive(void);

void _handle_events(void)
{
    static int rockerScan = 0;
    int down, key, scan;

    while (EpocVidPollKey(&down, &key))
    {
        if (key == EPOC_K_ROCKER)
        {
            /* the rocker's middle: Enter in menus, fire in the game; its release
               must match what the press sent */
            if (down)
                rockerScan = DukeMenuActive() ? 0x1c : 0x1d;
            scan = rockerScan;
        }
        else
            scan = ScanForKey(key);
        if (!scan)
            continue;
        if (scan & 0xff00)
        {
            lastkey = scan >> 8;
            keyhandler();
        }
        lastkey = scan & 0xff;
        if (!down)
            lastkey += 128;     /* +128 signifies that the key is released in DOS. */
        keyhandler();
    }
}

uint8_t _readlastkeyhit(void)
{
    return lastkey;
}

void _joystick_init(void) {}
void _joystick_deinit(void) {}
int _joystick_update(void) { return 0; }
int _joystick_axis(int axis) { return 0; }
int _joystick_hat(int hat) { return -1; }
int _joystick_button(int button) { return 0; }

void _platform_init(int argc, char **argv, const char *title, const char *iconName)
{
    Setup_UnstableNetworking();
    if (!vid_up)
    {
        if (EpocVidInit() != 0)
            Error(EXIT_FAILURE, "EpocVidInit failed\n");
        vid_up = 1;
    }
}

static void init_new_res_vars(int32_t davidoption)
{
    int i, j;

    xdim = xres = VID_W;
    ydim = yres = VID_H;
    bytesperline = VID_W;
    vesachecked = 1;
    vgacompatible = 1;
    linearmode = 1;
    qsetmode = VID_H;
    activepage = visualpage = 0;
    frameoffset = frameplace = pixels;

    j = ydim * 4 * sizeof(int32_t);     /* Leave room for horizlookup&horizlookup2 */
    if (horizlookup) free(horizlookup);
    if (horizlookup2) free(horizlookup2);
    horizlookup = (int32_t *)malloc(j);
    horizlookup2 = (int32_t *)malloc(j);

    j = 0;
    for (i = 0; i <= ydim; i++)
    {
        ylookup[i] = j;
        j += bytesperline;
    }

    horizycent = (ydim * 4) >> 1;

    /* Force drawrooms to call dosetaspect & recalculate stuff */
    oxyaspect = oxdimen = oviewingrange = -1;

    setBytesPerLine(bytesperline);
    setview(0L, 0L, xdim - 1, ydim - 1);
    setbrightness(curbrightness, palette);

    if (searchx < 0)
    {
        searchx = halfxdimen;
        searchy = ydimen >> 1;
    }
}

int32_t _setgamemode(uint8_t davidoption, int32_t daxdim, int32_t daydim)
{
    getvalidvesamodes();
    init_new_res_vars(davidoption);
    qsetmode = 200;
    last_render_ticks = getticks();
    return 0;
}

void getvalidvesamodes(void)
{
    validmodecnt = 1;
    vidoption = 1;
    validmode[0] = 0;
    validmodexdim[0] = VID_W;
    validmodeydim[0] = VID_H;
}

void setvmode(int mode) {}

int VBE_setPalette(uint8_t *palettebuffer)
{
    /* Ken's format: 4 bytes per entry, blue, green, red (0-63), unused */
    static uint8_t rgb[768];
    uint8_t *p = palettebuffer, *d = rgb;
    int i;

    for (i = 0; i < 256; i++)
    {
        d[2] = (uint8_t)((p[0] << 2) | (p[0] >> 4));
        d[1] = (uint8_t)((p[1] << 2) | (p[1] >> 4));
        d[0] = (uint8_t)((p[2] << 2) | (p[2] >> 4));
        d += 3;
        p += 4;
    }
    EpocVidSetPalette(rgb);
    return 1;
}

int VBE_getPalette(int32_t start, int32_t num, uint8_t *palettebuffer)
{
    return 0;
}

void _uninitengine(void)
{
    if (vid_up)
    {
        EpocVidShutdown();
        vid_up = 0;
    }
}

int setupmouse(void)
{
    moustat = 0;
    return 0;
}

void readmousexy(short *x, short *y)
{
    if (x) *x = 0;
    if (y) *y = 0;
}

void readmousebstatus(short *bstatus)
{
    if (bstatus) *bstatus = 0;
}

void _updateScreenRect(int32_t x, int32_t y, int32_t w, int32_t h)
{
    EpocVidBlit(pixels, VID_W, VID_H);
}

void _nextpage(void)
{
    uint32_t ticks;

    _handle_events();
    EpocVidBlit(pixels, VID_W, VID_H);

    ticks = getticks();
    total_render_time = ticks - last_render_ticks;
    if (total_render_time > 1000)
    {
        total_rendered_frames = 0;
        total_render_time = 1;
        last_render_ticks = ticks;
    }
    total_rendered_frames++;
}

uint8_t readpixel(uint8_t *offset) { return *offset; }
void drawpixel(uint8_t *location, uint8_t pixel) { *location = pixel; }

/* The Build editor's 2D mode; the game itself never gets here. */
void setcolor16(uint8_t col) {}
void drawpixel16(int32_t offset) {}
void fillscreen16(int32_t offset, int32_t color, int32_t blocksize) {}
void drawline16(int32_t XStart, int32_t YStart, int32_t XEnd, int32_t YEnd, uint8_t Color) {}
void clear2dscreen(void) {}
void WriteLastPaletteToFile(void) {}
void WriteTranslucToFile(void) {}

int screencapture(char *filename, uint8_t inverseit)
{
    return 0;
}

void _idle(void)
{
    if (vid_up)
        _handle_events();
    EpocSleepMs(1);
}

void *_getVideoBase(void)
{
    return pixels;
}

/* Timer. Milliseconds to ticks in 32 bits: 64-bit divides are slow on the phone, and
   this runs many times a frame. */
static int timerticspersec = 0;
static uint32_t timerlastsample = 0;
static void (*usertimercallback)(void) = NULL;

static uint32_t TicksNow(void)
{
    uint32_t ms = (uint32_t)EpocTimeMs();
    return (ms / 1000) * timerticspersec + (ms % 1000) * timerticspersec / 1000;
}

void (*installusertimercallback(void (*callback)(void)))(void)
{
    void (*old)(void) = usertimercallback;
    usertimercallback = callback;
    return old;
}

int inittimer(int tickspersecond)
{
    if (timerticspersec)
        return 0;
    timerticspersec = tickspersecond;
    timerlastsample = TicksNow();
    usertimercallback = NULL;
    return 0;
}

void uninittimer(void)
{
    timerticspersec = 0;
}

extern void FX_Service(void);

void sampletimer(void)
{
    int32_t n;

    FX_Service();

    if (!timerticspersec)
        return;
    n = (int32_t)(TicksNow() - timerlastsample);
    if (n > 0)
    {
        totalclock += n;
        timerlastsample += n;
    }
    if (usertimercallback)
        for (; n > 0; n--)
            usertimercallback();
}

uint32_t getticks(void)
{
    return (uint32_t)EpocTimeMs();
}

int gettimerfreq(void)
{
    return timerticspersec;
}

void initkeys(void) {}
void uninitkeys(void) {}

int TIMER_GetPlatformTicksInOneSecond(int64_t *t)
{
    *t = 1000;
    return 1;
}

void TIMER_GetPlatformTicks(int64_t *t)
{
    *t = EpocTimeMs();
}
