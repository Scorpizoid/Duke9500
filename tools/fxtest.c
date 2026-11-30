/* fxtest.c - host test for fx_epoc.c: VOC and WAV parsing, resampling, panning, loops, voice
   stealing and callbacks, with the audio thread's mix function called by hand.

   gcc -O1 -DDUKE9500_HOSTCHECK -I..\Duke9500 fxtest.c ..\Duke9500\fx_epoc.c -o fxtest.exe && fxtest */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fx_man.h"
#include "epocaudio.h"

extern void FX_Service(void);

static EpocMixFn mix;
static void *mixuser;
static int fails;

int EpocAudioOpen(int r, int c, int f, EpocMixFn m, void *u) { mix = m; mixuser = u; return 0; }
void EpocAudioClose(void) { mix = NULL; }
void EpocAudioLock(void) {}
void EpocAudioUnlock(void) {}
void DukeLog(const char *s) { printf("%s", s); }
int FM_Active(void) { return 0; }   /* midi_epoc.c has its own test */
void FM_Mix(int32_t *mix, int frames) {}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static int callbacks[64];
static int ncallbacks;
static void cb(int32_t v) { if (ncallbacks < 64) callbacks[ncallbacks] = v; ncallbacks++; }

static short out[1 << 20];

/* runs the mixer for frames frames, in the stream's own sizes, into out */
static void run(int frames)
{
    int done = 0;
    memset(out, 0, frames * 4);
    while (done < frames)
    {
        int n = frames - done > 512 ? 512 : frames - done;
        mix(mixuser, (unsigned char *)(out + done * 2), n * 4);
        done += n;
    }
}

/* last frame with sound on the left */
static int lastsound(int frames)
{
    int i;
    for (i = frames - 1; i >= 0; i--)
        if (out[i * 2] || out[i * 2 + 1])
            return i;
    return -1;
}

static uint8_t *put32(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; return p + 4; }
static uint8_t *put16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; return p + 2; }

static uint8_t *vochead(uint8_t *p)
{
    memset(p, 0, 26);
    memcpy(p, "Creative Voice File\x1a", 20);
    p[0x14] = 26;
    return p + 26;
}

/* block 1 at 11025 Hz: tc = 256 - 1000000/11025 = 165 */
static uint8_t *vocdata(uint8_t *p, int samples, int value)
{
    *p++ = 1;
    p[0] = samples + 2; p[1] = (samples + 2) >> 8; p[2] = (samples + 2) >> 16; p += 3;
    *p++ = 165;
    *p++ = 0;
    memset(p, value, samples);
    return p + samples;
}

static uint8_t *wav(uint8_t *p, int rate, int bits, int samples, int value)
{
    int bytes = samples * bits / 8, i;
    memcpy(p, "RIFF", 4); p += 4;
    p = put32(p, 36 + bytes);
    memcpy(p, "WAVEfmt ", 8); p += 8;
    p = put32(p, 16);
    p = put16(p, 1);
    p = put16(p, 1);
    p = put32(p, rate);
    p = put32(p, rate * bits / 8);
    p = put16(p, bits / 8);
    p = put16(p, bits);
    memcpy(p, "data", 4); p += 4;
    p = put32(p, bytes);
    for (i = 0; i < samples; i++)
    {
        if (bits == 16) p = put16(p, value);
        else *p++ = value;
    }
    return p;
}

static uint8_t file[300000];

int main(void)
{
    uint8_t *p;
    int h, h2, i, last;
    int rate11 = 1000000 / (256 - 165);

    FX_Init(0, 8, 2, 16, 11025);
    FX_SetCallBack(cb);
    FX_SetVolume(255);

    /* a plain VOC: right length after resampling to 22050, right level, callback only via service */
    p = vochead(file);
    p = vocdata(p, 1000, 228);
    *p = 0;
    h = FX_PlayVOC3D(file, 0, 0, 0, 1, 77);
    CHECK(h > 0);
    CHECK(FX_SoundActive(h));
    run(4000);
    last = lastsound(4000);
    i = (int)(1000.0 * 22050 / rate11);
    printf("VOC rate %d: last frame %d, expected about %d\n", rate11, last, i);
    CHECK(abs(last - i) <= 4);
    /* sample 228 is +100; volume 255 total 255 gives 100*254 */
    CHECK(out[0] == 100 * 254);
    CHECK(out[1] == 100 * 254);
    CHECK(ncallbacks == 0);
    CHECK(!FX_SoundActive(h));
    FX_Service();
    CHECK(ncallbacks == 1 && callbacks[0] == 77);
    FX_Service();
    CHECK(ncallbacks == 1);
    CHECK(FX_StopSound(h) != FX_Ok);    /* finished and collected: an old handle does nothing */
    CHECK(ncallbacks == 1);

    /* two data blocks in a row play one after the other */
    ncallbacks = 0;
    p = vochead(file);
    p = vocdata(p, 500, 228);
    p = vocdata(p, 500, 28);
    *p = 0;
    h = FX_PlayVOC3D(file, 0, 0, 0, 1, 1);
    run(4000);
    last = lastsound(4000);
    CHECK(abs(last - (int)(1000.0 * 22050 / rate11)) <= 8);
    CHECK(out[0] > 0);
    CHECK(out[last * 2] < 0);
    FX_Service();

    /* repeat blocks: 200 samples, 3 repeats means 4 plays */
    ncallbacks = 0;
    p = vochead(file);
    *p++ = 6; *p++ = 2; *p++ = 0; *p++ = 0; p = put16(p, 3);
    p = vocdata(p, 200, 228);
    *p++ = 7; *p++ = 0; *p++ = 0; *p++ = 0;
    *p = 0;
    h = FX_PlayVOC3D(file, 0, 0, 0, 1, 2);
    run(6000);
    last = lastsound(6000);
    printf("repeat: last frame %d, expected about %d\n", last, (int)(800.0 * 22050 / rate11));
    CHECK(abs(last - (int)(800.0 * 22050 / rate11)) <= 8);
    FX_Service();
    CHECK(ncallbacks == 1);

    /* a looped VOC as xyzsound asks for it: never ends, until stopped; the callback comes at once */
    ncallbacks = 0;
    p = vochead(file);
    p = vocdata(p, 1000, 228);
    *p = 0;
    h = FX_PlayLoopedVOC(file, 26, 26 + 1040, 0, 255, 255, 255, 1, 5);
    run(40000);
    CHECK(lastsound(40000) == 39999);
    CHECK(FX_SoundActive(h));
    FX_Service();
    CHECK(ncallbacks == 0);
    FX_Pan3D(h, 8, 0);      /* a quarter turn: full one side, silent the other */
    run(100);
    CHECK(out[0] == 0);
    CHECK(out[1] == 100 * 254);
    FX_Pan3D(h, 24, 0);
    run(100);
    CHECK(out[0] == 100 * 254);
    CHECK(out[1] == 0);
    FX_Pan3D(h, 0, 255);    /* far away: nothing */
    run(100);
    CHECK(lastsound(100) == -1);
    CHECK(FX_StopSound(h) == FX_Ok);
    CHECK(ncallbacks == 1 && callbacks[0] == 5);
    run(100);
    CHECK(lastsound(100) == -1);

    /* a looped sound told to stop looping ends by itself */
    ncallbacks = 0;
    h = FX_PlayLoopedVOC(file, 26, 26 + 1040, 0, 255, 255, 255, 1, 6);
    run(100);
    FX_EndLooping(h);
    run(8000);
    CHECK(!FX_SoundActive(h));
    FX_Service();
    CHECK(ncallbacks == 1);

    /* pitch: one octave up halves the length, one down doubles it */
    ncallbacks = 0;
    p = vochead(file);
    p = vocdata(p, 1000, 228);
    *p = 0;
    h = FX_PlayVOC3D(file, 1200, 0, 0, 1, 7);
    run(4000);
    last = lastsound(4000);
    CHECK(abs(last - (int)(500.0 * 22050 / rate11)) <= 4);
    FX_Service();
    h = FX_PlayVOC3D(file, -1200, 0, 0, 1, 8);
    run(8000);
    last = lastsound(8000);
    CHECK(abs(last - (int)(2000.0 * 22050 / rate11)) <= 8);
    FX_Service();

    /* a long sound, over the 32767 sample chunk */
    ncallbacks = 0;
    p = vochead(file);
    p = vocdata(p, 100000, 228);
    *p = 0;
    h = FX_PlayVOC3D(file, 0, 0, 0, 1, 9);
    run(300000);
    last = lastsound(300000);
    i = (int)(100000.0 * 22050 / rate11);
    printf("long: last frame %d, expected about %d\n", last, i);
    CHECK(abs(last - i) <= i / 3000);   /* the step keeps 12 bits of fraction: 0.01% off at most, no one hears it */
    FX_Service();

    /* WAV, 8 and 16 bits */
    ncallbacks = 0;
    wav(file, 11025, 8, 1000, 228);
    h = FX_PlayWAV3D(file, 0, 0, 0, 1, 10);
    CHECK(h > 0);
    run(4000);
    CHECK(abs(lastsound(4000) - 2000) <= 4);
    CHECK(out[0] == 100 * 254);
    FX_Service();

    wav(file, 22050, 16, 1000, 25600);
    h = FX_PlayWAV3D(file, 0, 0, 0, 1, 11);
    run(4000);
    CHECK(abs(lastsound(4000) - 1000) <= 4);
    CHECK(out[0] == 100 * 254);
    FX_Service();
    wav(file, 22050, 16, 1000, (unsigned)(-25600) & 0xffff);
    h = FX_PlayWAV3D(file, 0, 0, 0, 1, 12);
    run(10);
    CHECK(out[0] == -100 * 254);
    FX_StopSound(h);

    /* a looped WAV */
    ncallbacks = 0;
    wav(file, 22050, 8, 1000, 228);
    h = FX_PlayLoopedWAV(file, 26, 26 + 2000, 0, 255, 255, 255, 1, 13);
    run(50000);
    CHECK(lastsound(50000) == 49999);
    FX_StopSound(h);

    /* not a sound file: no voice, no callback */
    ncallbacks = 0;
    memset(file, 0, 100);
    CHECK(FX_PlayVOC3D(file, 0, 0, 0, 1, 14) <= 0);
    CHECK(FX_PlayWAV3D(file, 0, 0, 0, 1, 15) <= 0);
    FX_Service();
    CHECK(ncallbacks == 0);

    /* voice stealing: eight playing, a higher priority takes the lowest, a lower one gets nothing */
    ncallbacks = 0;
    p = vochead(file);
    p = vocdata(p, 1000, 148);
    *p = 0;
    for (i = 0; i < 8; i++)
        CHECK(FX_PlayLoopedVOC(file, 26, 1066, 0, 255, 255, 255, 5 + (i == 3 ? -2 : 0), 100 + i) > 0);
    CHECK(FX_SoundsPlaying() == 8);
    CHECK(FX_VoiceAvailable(5));
    CHECK(FX_VoiceAvailable(3));
    CHECK(!FX_VoiceAvailable(2));
    CHECK(FX_PlayVOC3D(file, 0, 0, 0, 2, 200) <= 0);
    CHECK(ncallbacks == 0);
    h = FX_PlayVOC3D(file, 0, 0, 0, 4, 201);
    CHECK(h > 0);
    CHECK(ncallbacks == 1 && callbacks[0] == 103);
    /* many voices together clip instead of wrapping */
    run(100);
    CHECK(out[0] > 0);
    ncallbacks = 0;
    FX_StopAllSounds();
    CHECK(ncallbacks == 8);
    CHECK(FX_SoundsPlaying() == 0);

    p = vochead(file);
    p = vocdata(p, 1000, 255);
    *p = 0;
    for (i = 0; i < 8; i++)
        FX_PlayLoopedVOC(file, 26, 1066, 0, 255, 255, 255, 5, i);
    run(100);
    CHECK(out[0] == 32767);
    FX_StopAllSounds();

    /* total volume and reversed stereo */
    p = vochead(file);
    p = vocdata(p, 1000, 228);
    *p = 0;
    FX_SetVolume(128);
    h = FX_PlayVOC3D(file, 0, 8, 0, 1, 1);
    run(10);
    CHECK(out[0] == 0 && out[1] == 100 * ((255 * 128) >> 8));
    FX_SetReverseStereo(1);
    run(10);
    CHECK(out[1] == 0 && out[0] == 100 * ((255 * 128) >> 8));
    FX_SetReverseStereo(0);
    FX_StopSound(h);

    /* handles are never reused while playing, and stay positive */
    for (i = 0; i < 100000; i++)
    {
        h = FX_PlayVOC3D(file, 0, 0, 0, 1, 1);
        if (h <= 0)
        {
            CHECK(h > 0);
            break;
        }
        FX_StopSound(h);
    }

    FX_Shutdown();
    CHECK(FX_VoiceAvailable(255) == 0);
    CHECK(FX_PlayVOC3D(file, 0, 0, 0, 255, 1) <= 0);

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
