/* fmtest.c - host test for midi_epoc.c, and a renderer for listening on the PC.

   gcc -O1 -DDUKE9500_HOSTCHECK -I..\Duke9500 fmtest.c ..\Duke9500\midi_epoc.c -o fmtest.exe
   fmtest                              the tests, with synthetic songs and instruments
   fmtest duke3d.grp grabbag.mid out.wav [seconds]   renders one song from a GRP, with its own bank */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "music.h"
#include "epocaudio.h"

#undef printf
#undef strncasecmp
#define strncasecmp _strnicmp

extern int FM_Active(void);
extern void FM_Mix(int32_t *mix, int frames);

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

void EpocAudioLock(void) {}
void EpocAudioUnlock(void) {}
void DukeLog(const char *s) { printf("%s", s); }

/* ---- stand-ins for the GRP: a file is a buffer ---- */
static const uint8_t *hostfile;
static int32_t hostsize;
static int32_t hostpos;

int32_t TCkopen4load(const char *filename, int32_t readfromGRP) { hostpos = 0; return hostfile ? 1 : -1; }
int32_t kfilelength(int32_t h) { return hostsize; }
int32_t kread(int32_t h, void *b, int32_t n) { memcpy(b, hostfile + hostpos, n); hostpos += n; return n; }
void kclose(int32_t h) {}

static int32_t mix[1 << 22];

static void render(int frames)
{
    memset(mix, 0, frames * 8);
    FM_Mix(mix, frames);
}

/* peak level of the left channel */
static int peak(int from, int to)
{
    int i, p = 0;
    for (i = from; i < to; i++)
    {
        int s = mix[i * 2];
        if (s < 0) s = -s;
        if (s > p) p = s;
    }
    return p;
}

/* rising zero crossings, as a frequency */
static double frequency(int from, int to)
{
    int i, n = 0, first = -1, last = 0;
    for (i = from + 1; i < to; i++)
    {
        if (mix[(i - 1) * 2] <= 0 && mix[i * 2] > 0)
        {
            if (first < 0) first = i;
            last = i;
            n++;
        }
    }
    return n > 1 ? (double)(n - 1) * 22050.0 / (last - first) : 0;
}

/* ---- building songs ---- */
static uint8_t song[65536];
static uint8_t *w;

static void be32(uint32_t v) { *w++ = v >> 24; *w++ = v >> 16; *w++ = v >> 8; *w++ = v; }
static void be16(uint32_t v) { *w++ = v >> 8; *w++ = v; }
static void vlq(uint32_t v)
{
    if (v >= 0x4000) *w++ = 0x80 | ((v >> 14) & 0x7f);
    if (v >= 0x80) *w++ = 0x80 | ((v >> 7) & 0x7f);
    *w++ = v & 0x7f;
}
static void header(int tracks, int div)
{
    w = song;
    memcpy(w, "MThd", 4); w += 4;
    be32(6); be16(1); be16(tracks); be16(div);
}
static uint8_t *lenpos;
static void trackstart(void) { memcpy(w, "MTrk", 4); w += 4; lenpos = w; w += 4; }
static void trackend(void)
{
    uint8_t *e = w;
    vlq(0); *w++ = 0xff; *w++ = 0x2f; *w++ = 0;
    e = w;
    w = lenpos;
    be32((uint32_t)(e - lenpos - 4));
    w = e;
}
static void ev2(uint32_t d, int a, int b) { vlq(d); *w++ = a; *w++ = b; }
static void ev3(uint32_t d, int a, int b, int c) { vlq(d); *w++ = a; *w++ = b; *w++ = c; }

static void play(void)
{
    hostfile = song;
    hostsize = (int32_t)(w - song);
    PlayMusic("x");
}

/* an instrument: a plain sine on the carrier, a silent modulator, sustained */
static uint8_t bank[256 * 13];
static void setsine(int i, int mult, int ar, int rr)
{
    uint8_t *t = bank + i * 13;
    memset(t, 0, 13);
    t[0] = 0x20 | 1;            /* modulator */
    t[1] = 0x20 | mult;         /* carrier: sustain on */
    t[2] = 63;                  /* modulator silent */
    t[3] = 0;
    t[4] = (ar << 4);
    t[5] = (ar << 4);
    t[6] = 0x00 | rr;
    t[7] = 0x00 | rr;
    t[10] = 0;
}

static int runtests(void)
{
    double f;
    int p, p2;
    int i;

    MUSIC_Init(0, 0);
    for (i = 0; i < 256; i++)
        setsine(i, 1, 15, 15);
    setsine(1, 2, 15, 15);      /* program 1: an octave up */
    setsine(2, 1, 15, 3);       /* program 2: a long release */
    MUSIC_RegisterTimbreBank(bank);
    MUSIC_SetVolume(255);

    /* A note plays at the right pitch. MIDI 69 is A, 440 Hz, with al_midi.c's minus 12 and block */
    header(1, 96);
    trackstart();
    ev3(0, 0x90, 69, 127);
    ev3(480, 0x80, 69, 0);
    ev3(480, 0x90, 20, 0);
    trackend();
    play();
    CHECK(FM_Active());
    CHECK(MUSIC_SongPlaying());
    render(11025);
    f = frequency(2000, 11000);
    p = peak(2000, 11000);
    printf("note 69: %.1f Hz, peak %d\n", f, p);
    CHECK(f > 430 && f < 450);
    CHECK(p > 1000);

    /* The note ends after 480 ticks at 96 per beat, 120 bpm: 2.5 seconds. The song ends at 5. */
    render(22050);              /* to 1.5 s */
    CHECK(peak(22000, 22050) > 1000);
    render(22050 * 2);          /* to 3.5 s */
    CHECK(peak(23000, 44100) == 0);
    render(22050 * 2);          /* to 5.5 s: it has looped, the note is back */
    CHECK(peak(33000, 44100) > 1000);
    printf("looped: %s\n", MUSIC_SongPlaying() ? "yes" : "no");
    CHECK(MUSIC_SongPlaying());
    MUSIC_StopSong();
    CHECK(!FM_Active());
    render(100);
    CHECK(peak(0, 100) == 0);

    /* Tempo: at 60 bpm the same ticks take twice as long */
    header(1, 96);
    trackstart();
    vlq(0); *w++ = 0xff; *w++ = 0x51; *w++ = 3; *w++ = 0x0f; *w++ = 0x42; *w++ = 0x40;
    ev3(0, 0x90, 69, 127);
    ev3(96, 0x80, 69, 0);       /* one beat: one second */
    trackend();
    play();
    MUSIC_SetLoopFlag(0);
    render(22050 / 2);
    CHECK(peak(11000, 11025) > 1000);
    render(22050 / 4);
    CHECK(peak(5400, 5500) > 1000);
    render(22050 / 2);
    CHECK(peak(11000, 11025) == 0);
    MUSIC_StopSong();

    /* Program change: an octave up */
    header(1, 96);
    trackstart();
    ev2(0, 0xc0, 1);
    ev3(0, 0x90, 69, 127);
    ev3(960, 0x80, 69, 0);
    trackend();
    play();
    render(11025);
    f = frequency(2000, 11000);
    printf("program 1: %.1f Hz\n", f);
    CHECK(f > 860 && f < 900);
    MUSIC_StopSong();

    /* Pitch bend: full up with the default range is two semitones */
    header(1, 96);
    trackstart();
    ev3(0, 0x90, 69, 127);
    ev3(0, 0xe0, 0, 0x7f);
    ev3(960, 0x80, 69, 0);
    trackend();
    play();
    render(11025);
    f = frequency(2000, 11000);
    printf("bend up: %.1f Hz (a B is 494)\n", f);
    CHECK(f > 480 && f < 510);
    MUSIC_StopSong();

    /* Channel volume makes it quieter, velocity too */
    header(1, 96);
    trackstart();
    ev3(0, 0xb0, 7, 127);
    ev3(0, 0x90, 69, 127);
    ev3(960, 0x80, 69, 0);
    trackend();
    play();
    render(5000);
    p = peak(2000, 5000);
    MUSIC_StopSong();
    header(1, 96);
    trackstart();
    ev3(0, 0xb0, 7, 40);
    ev3(0, 0x90, 69, 127);
    ev3(960, 0x80, 69, 0);
    trackend();
    play();
    render(5000);
    p2 = peak(2000, 5000);
    printf("volume 127: %d, volume 40: %d\n", p, p2);
    CHECK(p2 < p / 2);
    MUSIC_StopSong();

    /* Total volume */
    header(1, 96);
    trackstart();
    ev3(0, 0x90, 69, 127);
    ev3(960, 0x80, 69, 0);
    trackend();
    play();
    render(5000);
    p = peak(2000, 5000);
    MUSIC_SetVolume(64);
    render(5000);
    p2 = peak(2000, 5000);
    CHECK(p2 > p / 5 && p2 < p / 3);
    MUSIC_SetVolume(255);
    MUSIC_StopSong();

    /* A long release keeps sounding after the note ends and then ends */
    header(1, 96);
    trackstart();
    ev2(0, 0xc0, 2);
    ev3(0, 0x90, 69, 127);
    ev3(12, 0x80, 69, 0);
    ev3(9000, 0x90, 20, 0);     /* a long gap */
    trackend();
    play();
    render(22050);
    p = peak(22000, 22050);
    CHECK(p > 0);
    MUSIC_SetLoopFlag(0);
    render(22050 * 40);
    CHECK(peak(22050 * 39, 22050 * 40) == 0);
    MUSIC_StopSong();

    /* EMIDI: a track for another card stays out, one for ours or all cards stays in */
    header(3, 96);
    trackstart();           /* for General MIDI only: out */
    ev3(0, 0xb0, 110, 0);
    ev2(0, 0xc0, 1);
    ev3(0, 0x90, 80, 127);
    ev3(960, 0x80, 80, 0);
    trackend();
    trackstart();           /* for Sound Blaster: in */
    ev3(0, 0xb0, 110, 4);
    ev3(0, 0x90, 69, 127);
    ev3(960, 0x80, 69, 0);
    trackend();
    trackstart();           /* all but Sound Blaster: out */
    ev3(0, 0xb0, 111, 4);
    ev3(0, 0x90, 40, 127);
    ev3(960, 0x80, 40, 0);
    trackend();
    play();
    render(11025);
    f = frequency(2000, 11000);
    printf("EMIDI: %.1f Hz\n", f);
    CHECK(f > 430 && f < 450);
    MUSIC_StopSong();

    /* EMIDI song loop: never reaches the second note after the loop end */
    header(1, 96);
    trackstart();
    ev3(0, 0xb0, 118, 0);   /* start, for ever */
    ev3(0, 0x90, 69, 127);
    ev3(96, 0x80, 69, 0);
    ev3(0, 0xb0, 119, 127); /* end */
    ev3(0, 0x90, 81, 127);  /* an octave up: must not sound */
    ev3(960, 0x80, 81, 0);
    trackend();
    play();
    MUSIC_SetLoopFlag(0);
    for (i = 0; i < 5; i++)
    {
        render(22050);
        f = frequency(2000, 11000);
        CHECK(f > 430 && f < 450);
    }
    CHECK(MUSIC_SongPlaying());
    MUSIC_StopSong();

    /* A counted EMIDI loop runs out and the song goes on past it */
    header(1, 96);
    trackstart();
    ev3(0, 0xb0, 116, 2);
    ev3(0, 0x90, 69, 127);
    ev3(48, 0x80, 69, 0);
    ev3(0, 0xb0, 117, 127);
    ev3(0, 0x90, 81, 127);
    ev3(960, 0x80, 81, 0);
    trackend();
    play();
    render(22050 * 5);
    f = frequency(22050 * 3, 22050 * 4);
    printf("after a counted loop: %.1f Hz\n", f);
    CHECK(f > 860 && f < 900);
    MUSIC_StopSong();

    /* More notes than voices: nothing breaks, and pause silences */
    header(1, 96);
    trackstart();
    for (i = 0; i < 30; i++)
        ev3(0, 0x90, 40 + i, 127);
    ev3(960, 0x80, 40, 0);
    trackend();
    play();
    render(5000);
    CHECK(peak(1000, 5000) > 0);
    MUSIC_Pause();
    render(22050);
    CHECK(peak(11000, 22050) == 0);
    MUSIC_Continue();
    CHECK(MUSIC_SongPlaying());
    MUSIC_StopSong();

    /* Broken files: refused or survived */
    hostfile = (const uint8_t *)"not a midi file at all";
    hostsize = 20;
    PlayMusic("x");
    CHECK(!MUSIC_SongPlaying());
    header(1, 96);
    trackstart();
    ev3(0, 0x90, 69, 127);
    *w++ = 0xff; *w++ = 0x7f; *w++ = 0x70;  /* a meta event running off the end */
    trackend();
    w -= 4;
    play();
    render(22050);
    MUSIC_StopSong();
    for (i = 0; i < 2000; i++)
    {
        int j;
        header(1, 96);
        trackstart();
        srand(i);
        for (j = 0; j < 200; j++)
            *w++ = (uint8_t)rand();
        trackend();
        play();
        render(2000);
        MUSIC_StopSong();
    }

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

/* ---- rendering a song from a GRP ---- */

static uint8_t *grpfile(FILE *f, const char *name, int32_t *size)
{
    uint8_t head[16];
    int32_t n, i, off;
    uint8_t *table, *data;

    fseek(f, 0, SEEK_SET);
    fread(head, 1, 16, f);
    n = head[12] | (head[13] << 8) | (head[14] << 16) | (head[15] << 24);
    table = malloc(n * 16);
    fread(table, 16, n, f);
    off = 16 + n * 16;
    for (i = 0; i < n; i++)
    {
        uint8_t *e = table + i * 16;
        int32_t len = e[12] | (e[13] << 8) | (e[14] << 16) | (e[15] << 24);
        if (!strncasecmp((char *)e, name, 12))
        {
            data = malloc(len);
            fseek(f, off, SEEK_SET);
            fread(data, 1, len, f);
            *size = len;
            free(table);
            return data;
        }
        off += len;
    }
    free(table);
    return NULL;
}

static void put32le(FILE *f, uint32_t v) { fputc(v, f); fputc(v >> 8, f); fputc(v >> 16, f); fputc(v >> 24, f); }
static void put16le(FILE *f, uint32_t v) { fputc(v, f); fputc(v >> 8, f); }

static int renderfile(const char *grp, const char *name, const char *out, int seconds)
{
    FILE *f = fopen(grp, "rb");
    FILE *o;
    uint8_t *tmb, *mid;
    int32_t size;
    int frames = seconds * 22050, i;
    int clipped = 0;

    if (!f) { printf("no %s\n", grp); return 1; }
    tmb = grpfile(f, "d3dtimbr.tmb", &size);
    mid = grpfile(f, name, &size);
    if (!tmb || !mid) { printf("not in the GRP\n"); return 1; }
    MUSIC_Init(0, 0);
    MUSIC_RegisterTimbreBank(tmb);
    MUSIC_SetVolume(200);
    hostfile = mid;
    hostsize = size;
    PlayMusic((char *)name);

    o = fopen(out, "wb");
    fwrite("RIFF", 1, 4, o); put32le(o, 36 + frames * 2);
    fwrite("WAVEfmt ", 1, 8, o); put32le(o, 16); put16le(o, 1); put16le(o, 1);
    put32le(o, 22050); put32le(o, 44100); put16le(o, 2); put16le(o, 16);
    fwrite("data", 1, 4, o); put32le(o, frames * 2);
    for (i = 0; i < frames; i += 512)
    {
        int j;
        render(512);
        for (j = 0; j < 512; j++)
        {
            int s = mix[j * 2];
            if (s > 32767) { s = 32767; clipped++; }
            if (s < -32768) { s = -32768; clipped++; }
            put16le(o, (uint32_t)s & 0xffff);
        }
    }
    fclose(o);
    printf("%s: %d seconds, %d samples clipped\n", out, seconds, clipped);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4)
        return renderfile(argv[1], argv[2], argv[3], argc > 4 ? atoi(argv[4]) : 60);
    return runtests();
}
