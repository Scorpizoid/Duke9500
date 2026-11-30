/* fx_epoc.c - Duke9500: the game's FX_ sound interface on one epocaudio stream. Replaces the DOS
   audio library (fx_man.c, multivoc.c), keeping its voice stealing, pan table, pitch table and
   loop rules.

   A sound is parsed when it starts, in the game thread, into a short list of sample blocks. The
   audio thread only reads samples from those blocks. It never calls the game: a finished voice
   waits for FX_Service, called from sampletimer, which runs the game's callback. */

#include <string.h>
#include "fx_man.h"
#include "epocaudio.h"
#include "fx_pitch.h"

extern void DukeLog(const char *s);
extern int FM_Active(void);
extern void FM_Mix(int32_t *mix, int frames);

#define MIX_RATE    22050
#define MIX_FRAMES  512
#define MAX_VOICES  16
#define MAX_SEGS    8
#define MAX_BLOCKS  64     /* a VOC file with more is broken */
#define MAX_CHUNK   0x7fff /* samples per run of the mix loop, so that position fits in 16.16 */

#define PAN_POSITIONS 32
#define PAN_LEVELS    64

enum { VOICE_FREE, VOICE_PLAYING, VOICE_FINISHED };

typedef struct
{
    const uint8_t *data;
    uint32_t samples;
    uint32_t rate;
    int bits;
} fxseg;

typedef struct
{
    volatile int state;
    int handle;
    int priority;
    uint32_t callbackval;

    fxseg seg[MAX_SEGS];
    int numsegs;
    int cur;

    /* a looped sound plays block 0, then this part of it for ever */
    const uint8_t *loopdata;
    uint32_t loopsamples;

    /* a VOC file's own repeat blocks */
    int repeatfirst, repeatlast, repeatcount;

    const uint8_t *src;
    uint32_t remaining;
    uint32_t pos;
    uint32_t step;
    int bits;
    uint32_t pitchscale;
    int left, right;
} fxvoice;

static fxvoice voices[MAX_VOICES];
static int numvoices;
static int audio_open;
static int nexthandle = 1;
static int totalvolume = 255;
static int reversestereo;
static void (*callback)(int32_t);
static uint8_t pantable[PAN_POSITIONS][PAN_LEVELS][2];
static int32_t mixbuf[MIX_FRAMES * 2];

static uint32_t ReadLE16(const uint8_t *p)
{
    return p[0] | (p[1] << 8);
}

static uint32_t ReadLE32(const uint8_t *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void CalcPanTable(void)
{
    int distance, angle, level, ramp;
    int half = PAN_POSITIONS / 2;
    int maxlevel = PAN_LEVELS - 1;

    for (distance = 0; distance <= maxlevel; distance++)
    {
        level = (255 * (maxlevel - distance)) / maxlevel;
        for (angle = 0; angle <= half / 2; angle++)
        {
            ramp = level - ((level * angle) / (PAN_POSITIONS / 4));

            pantable[angle][distance][0] = ramp;
            pantable[half - angle][distance][0] = ramp;
            pantable[half + angle][distance][0] = level;
            pantable[PAN_POSITIONS - 1 - angle][distance][0] = level;

            pantable[angle][distance][1] = level;
            pantable[half - angle][distance][1] = level;
            pantable[half + angle][distance][1] = ramp;
            pantable[PAN_POSITIONS - 1 - angle][distance][1] = ramp;
        }
    }
}

static void Pan3DVolumes(int angle, int distance, int *left, int *right)
{
    int level;

    if (distance < 0)
    {
        distance = -distance;
        angle += PAN_POSITIONS / 2;
    }
    level = distance > 255 ? 255 : distance;
    level = (level * PAN_LEVELS) >> 8;
    angle &= PAN_POSITIONS - 1;
    *left = pantable[angle][level][0];
    *right = pantable[angle][level][1];
}

static void StartSeg(fxvoice *v, const fxseg *s)
{
    v->src = s->data;
    v->remaining = s->samples;
    v->bits = s->bits;
    v->pos = 0;
    /* rate up to 44100 and scale up to 16x fit in 32 bits with four bits off the scale */
    v->step = ((s->rate * (v->pitchscale >> 4)) / MIX_RATE) << 4;
    if (v->step == 0)
        v->step = 1;
}

/* Audio thread: the current block has run out. Returns 0 when the sound has ended. */
static int NextSeg(fxvoice *v)
{
    for (;;)
    {
        if (v->loopdata)
        {
            if (v->loopsamples == 0)
                return 0;
            v->src = v->loopdata;
            v->remaining = v->loopsamples;
            v->pos = 0;
            return 1;
        }
        if (v->cur == v->repeatlast && v->repeatcount > 0)
        {
            v->cur = v->repeatfirst;
            if (v->repeatcount < 0xffff)
                v->repeatcount--;
        }
        else
            v->cur++;
        if (v->cur >= v->numsegs)
            return 0;
        StartSeg(v, &v->seg[v->cur]);
        if (v->remaining > 0)
            return 1;
    }
}

/* Audio thread */
static void MixVoice(fxvoice *v, int32_t *out, int frames)
{
    int lv = (v->left * totalvolume) >> 8;
    int rv = (v->right * totalvolume) >> 8;
    uint32_t pos, step, chunk, used;
    int n;

    if (reversestereo)
    {
        n = lv;
        lv = rv;
        rv = n;
    }
    step = v->step;
    while (frames > 0)
    {
        if (v->remaining == 0)
        {
            if (!NextSeg(v))
            {
                v->state = VOICE_FINISHED;
                return;
            }
            step = v->step;
        }

        chunk = v->remaining > MAX_CHUNK ? MAX_CHUNK : v->remaining;
        pos = v->pos;
        n = (int)(((chunk << 16) - pos + step - 1) / step);
        if (n > frames)
            n = frames;
        frames -= n;

        if (v->bits == 16)
        {
            const uint8_t *p = v->src;
            do
            {
                const uint8_t *q = p + ((pos >> 16) << 1);
                int s = (int)(int8_t)q[1] << 8 | q[0];
                s >>= 8;
                out[0] += s * lv;
                out[1] += s * rv;
                out += 2;
                pos += step;
            } while (--n);
            used = pos >> 16;
            v->src = p + (used << 1);
        }
        else
        {
            const uint8_t *p = v->src;
            do
            {
                int s = (int)p[pos >> 16] - 128;
                out[0] += s * lv;
                out[1] += s * rv;
                out += 2;
                pos += step;
            } while (--n);
            used = pos >> 16;
            v->src = p + used;
        }
        v->pos = pos & 0xffff;
        v->remaining = used >= v->remaining ? 0 : v->remaining - used;
    }
}

/* Audio thread */
static void MixStream(void *user, unsigned char *stream, int len)
{
    int16_t *dst = (int16_t *)stream;
    int left = len / 4;

    while (left > 0)
    {
        int frames = left > MIX_FRAMES ? MIX_FRAMES : left;
        int active = FM_Active();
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
        if (active)
        {
            const int32_t *m = mixbuf;
            int n = frames * 2;
            do
            {
                int s = *m++;
                if (s > 32767)
                    s = 32767;
                else if (s < -32768)
                    s = -32768;
                *dst++ = (int16_t)s;
            } while (--n);
        }
        else
            dst += frames * 2;      /* epocaudio has zeroed the stream */
        left -= frames;
    }
}

/* Game thread: runs the callbacks of the voices that have finished. */
void FX_Service(void)
{
    int i;

    for (i = 0; i < numvoices; i++)
    {
        if (voices[i].state == VOICE_FINISHED)
        {
            uint32_t val = voices[i].callbackval;
            voices[i].state = VOICE_FREE;
            if (callback)
                callback((int32_t)val);
        }
    }
}

static fxvoice *FindVoice(int handle)
{
    int i;

    for (i = 0; i < numvoices; i++)
        if (voices[i].handle == handle && voices[i].state != VOICE_FREE)
            return &voices[i];
    return NULL;
}

static void KillVoice(fxvoice *v)
{
    uint32_t val = v->callbackval;

    EpocAudioLock();
    v->state = VOICE_FREE;
    EpocAudioUnlock();
    if (callback)
        callback((int32_t)val);
}

/* The voice is not playing yet when this returns, so the caller can fill it in. */
static fxvoice *AllocVoice(int priority)
{
    fxvoice *low = NULL;
    fxvoice *v;
    int i;

    if (!audio_open)
        return NULL;
    FX_Service();
    for (i = 0; i < numvoices; i++)
    {
        v = &voices[i];
        if (v->state == VOICE_FREE)
            goto found;
        if (!low || v->priority < low->priority)
            low = v;
    }
    if (!low || priority < low->priority)
        return NULL;
    v = low;
    KillVoice(v);

found:
    memset((void *)v, 0, sizeof(*v));
    do
    {
        if (++nexthandle < 1)
            nexthandle = 1;
    } while (FindVoice(nexthandle));
    v->handle = nexthandle;
    v->priority = priority;
    v->repeatlast = -1;
    return v;
}

static int StartVoice(fxvoice *v, int left, int right)
{
    v->left = left;
    v->right = right;
    v->cur = 0;
    StartSeg(v, &v->seg[0]);

    EpocAudioLock();
    v->state = VOICE_PLAYING;
    EpocAudioUnlock();
    return v->handle;
}

/* Walks a VOC file's blocks into the voice's list. loopstart < 0: not looped. */
static int ParseVOC(fxvoice *v, const uint8_t *file, int32_t loopstart, int32_t loopend)
{
    const uint8_t *ptr = file + ReadLE16(file + 0x14);
    uint32_t rate = 11025;
    int bits = 8;
    unsigned tc = 0;
    int packtype = 0, voicemode = 0, lastblocktype = 0;
    int blocks;
    int looped = loopstart >= 0;
    int repeatopen = 0;

    for (blocks = 0; blocks < MAX_BLOCKS; blocks++)
    {
        int blocktype = *ptr;
        uint32_t blocklength = ReadLE32(ptr + 1) & 0x00ffffff;
        const uint8_t *data = NULL;

        ptr += 4;
        switch (blocktype)
        {
        case 0:
            return v->numsegs > 0;

        case 1:     /* sound data */
            bits = 8;
            if (lastblocktype != 8)
            {
                tc = (unsigned)ptr[0] << 8;
                packtype = ptr[1];
            }
            ptr += 2;
            blocklength -= 2;
            rate = 256000000L / (65536 - tc);
            if (packtype == 0 && voicemode == 0)
                data = ptr;
            voicemode = 0;
            break;

        case 2:     /* continuation */
            data = ptr;
            break;

        case 6:     /* repeat begin */
            if (!looped)
            {
                v->repeatcount = ReadLE16(ptr);
                v->repeatfirst = v->numsegs;
                repeatopen = 1;
            }
            break;

        case 7:     /* repeat end */
            if (repeatopen)
            {
                if (lastblocktype == 6 || v->numsegs == v->repeatfirst)
                    v->repeatcount = 0;
                else
                    v->repeatlast = v->numsegs - 1;
                repeatopen = 0;
            }
            break;

        case 8:     /* extended */
            bits = 8;
            tc = ReadLE16(ptr);
            packtype = ptr[2];
            voicemode = ptr[3];
            break;

        case 9:     /* new sound data */
            {
                unsigned sbits = ptr[4];
                unsigned channels = ptr[5];
                unsigned format = ReadLE16(ptr + 6);

                if (channels == 1 && ((sbits == 8 && format == 0) || (sbits == 16 && format == 4)))
                {
                    rate = ReadLE32(ptr);
                    bits = sbits;
                    ptr += 12;
                    blocklength -= 12;
                    data = ptr;
                }
            }
            break;

        case 3:     /* silence: not implemented in the original either */
        case 4:     /* marker */
        case 5:     /* text */
            break;

        default:
            return v->numsegs > 0;
        }

        if (data && blocklength > 0 && v->numsegs < MAX_SEGS)
        {
            fxseg *s = &v->seg[v->numsegs++];

            s->data = data;
            s->rate = rate;
            s->bits = bits;
            s->samples = bits == 16 ? blocklength / 2 : blocklength;

            if (looped)
            {
                /* the original: the first block only, and the loop is relative to its start */
                uint32_t end = (uint32_t)loopend > blocklength ? blocklength : (uint32_t)loopend;

                s->samples = bits == 16 ? end / 2 : end;
                if ((uint32_t)loopstart < end)
                {
                    v->loopdata = data + loopstart;
                    v->loopsamples = end - loopstart;
                    if (bits == 16)
                        v->loopsamples /= 2;
                }
                return 1;
            }
        }
        lastblocktype = blocktype;
        ptr += blocklength;
    }
    return v->numsegs > 0;
}

/* WAV: loopstart and loopend count samples, as in the original. */
static int ParseWAV(fxvoice *v, const uint8_t *file, int32_t loopstart, int32_t loopend)
{
    const uint8_t *format, *chunk, *data;
    uint32_t size, length;
    int bits;
    fxseg *s = &v->seg[0];

    if (memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4) || memcmp(file + 12, "fmt ", 4))
        return 0;
    format = file + 20;
    chunk = format + ReadLE32(file + 16);
    bits = ReadLE16(format + 14);
    if (ReadLE16(format) != 1 || ReadLE16(format + 2) != 1 || (bits != 8 && bits != 16))
        return 0;
    if (memcmp(chunk, "data", 4))
        return 0;
    data = chunk + 8;
    size = ReadLE32(chunk + 4);
    length = bits == 16 ? size / 2 : size;

    s->data = data;
    s->rate = ReadLE32(format + 4);
    s->bits = bits;
    s->samples = length;
    v->numsegs = 1;

    if (loopstart >= 0 && (uint32_t)loopstart < length)
    {
        uint32_t end = (uint32_t)loopend > length ? length : (uint32_t)loopend;

        s->samples = end;
        v->loopdata = data + (bits == 16 ? loopstart * 2 : loopstart);
        v->loopsamples = end > (uint32_t)loopstart ? end - loopstart : 0;
    }
    return length > 0;
}

static int PlaySound(uint8_t *ptr, int wav, int32_t loopstart, int32_t loopend, int pitchoffset,
                     int left, int right, int priority, uint32_t callbackval)
{
    fxvoice *v = AllocVoice(priority);
    int ok;

    if (!v)
        return FX_Warning;
    v->callbackval = callbackval;
    v->pitchscale = PITCH_GetScale(pitchoffset);
    if (wav)
        ok = ParseWAV(v, ptr, loopstart, loopend);
    else
        ok = !memcmp(ptr, "Creative Voice File", 19) && ParseVOC(v, ptr, loopstart, loopend);
    if (!ok)
        return FX_Warning;  /* nothing started, so no callback: xyzsound undoes its lock */
    return StartVoice(v, left, right);
}

/* ---- the interface ---- */

char *FX_ErrorString(int ErrorNumber)
{
    return "Sound error";
}

int FX_Init(int SoundCard, int numvoices_, int numchannels, int samplebits, unsigned mixrate)
{
    if (audio_open)
        return FX_Ok;
    numvoices = numvoices_ > MAX_VOICES ? MAX_VOICES : numvoices_;
    if (numvoices < 1)
        numvoices = 1;
    CalcPanTable();
    /* no stream only means silence, so the game goes on */
    if (EpocAudioOpen(MIX_RATE, 2, MIX_FRAMES, MixStream, NULL) != 0)
    {
        DukeLog("FX_Init: no audio stream\n");
        return FX_Ok;
    }
    audio_open = 1;
    return FX_Ok;
}

int FX_Shutdown(void)
{
    if (audio_open)
    {
        audio_open = 0;
        EpocAudioClose();
    }
    return FX_Ok;
}

int FX_SetCallBack(void (*function)(int32_t))
{
    callback = function;
    return FX_Ok;
}

void FX_SetVolume(int volume)
{
    totalvolume = volume < 0 ? 0 : volume > 255 ? 255 : volume;
}

int FX_GetVolume(void)
{
    return totalvolume;
}

void FX_SetReverseStereo(int setting)
{
    reversestereo = setting;
}

int FX_GetReverseStereo(void)
{
    return reversestereo;
}

int FX_VoiceAvailable(int priority)
{
    int i, low = 0x7fffffff;

    if (!audio_open)
        return 0;
    for (i = 0; i < numvoices; i++)
    {
        if (voices[i].state != VOICE_PLAYING)
            return 1;
        if (voices[i].priority < low)
            low = voices[i].priority;
    }
    return priority >= low;
}

int FX_EndLooping(int handle)
{
    fxvoice *v = FindVoice(handle);

    if (!v)
        return FX_Warning;
    EpocAudioLock();
    v->loopdata = NULL;
    v->repeatcount = 0;
    EpocAudioUnlock();
    return FX_Ok;
}

int FX_SetPan(int handle, int vol, int left, int right)
{
    fxvoice *v = FindVoice(handle);

    if (!v)
        return FX_Warning;
    v->left = left;
    v->right = right;
    return FX_Ok;
}

int FX_SetPitch(int handle, int pitchoffset)
{
    fxvoice *v = FindVoice(handle);

    if (!v)
        return FX_Warning;
    EpocAudioLock();
    v->pitchscale = PITCH_GetScale(pitchoffset);
    v->step = ((v->seg[v->cur < v->numsegs ? v->cur : 0].rate * (v->pitchscale >> 4)) / MIX_RATE) << 4;
    if (v->step == 0)
        v->step = 1;
    EpocAudioUnlock();
    return FX_Ok;
}

int FX_Pan3D(int handle, int angle, int distance)
{
    int left, right;

    Pan3DVolumes(angle, distance, &left, &right);
    return FX_SetPan(handle, 0, left, right);
}

int FX_PlayVOC(uint8_t *ptr, int pitchoffset, int vol, int left, int right,
               int priority, uint32_t callbackval)
{
    return PlaySound(ptr, 0, -1, -1, pitchoffset, left, right, priority, callbackval);
}

int FX_PlayLoopedVOC(uint8_t *ptr, int32_t loopstart, int32_t loopend, int pitchoffset, int vol,
                     int left, int right, int priority, uint32_t callbackval)
{
    return PlaySound(ptr, 0, loopstart, loopend, pitchoffset, left, right, priority, callbackval);
}

int FX_PlayWAV(uint8_t *ptr, int pitchoffset, int vol, int left, int right,
               int priority, uint32_t callbackval)
{
    return PlaySound(ptr, 1, -1, -1, pitchoffset, left, right, priority, callbackval);
}

int FX_PlayLoopedWAV(uint8_t *ptr, int32_t loopstart, int32_t loopend, int pitchoffset, int vol,
                     int left, int right, int priority, uint32_t callbackval)
{
    return PlaySound(ptr, 1, loopstart, loopend, pitchoffset, left, right, priority, callbackval);
}

int FX_PlayVOC3D(uint8_t *ptr, int pitchoffset, int angle, int distance,
                 int priority, uint32_t callbackval)
{
    int left, right;

    Pan3DVolumes(angle, distance, &left, &right);
    return PlaySound(ptr, 0, -1, -1, pitchoffset, left, right, priority, callbackval);
}

int FX_PlayWAV3D(uint8_t *ptr, int pitchoffset, int angle, int distance,
                 int priority, uint32_t callbackval)
{
    int left, right;

    Pan3DVolumes(angle, distance, &left, &right);
    return PlaySound(ptr, 1, -1, -1, pitchoffset, left, right, priority, callbackval);
}

int FX_SoundActive(int handle)
{
    fxvoice *v = FindVoice(handle);

    return v && v->state == VOICE_PLAYING;
}

int FX_SoundsPlaying(void)
{
    int i, n = 0;

    for (i = 0; i < numvoices; i++)
        if (voices[i].state == VOICE_PLAYING)
            n++;
    return n;
}

int FX_StopSound(int handle)
{
    fxvoice *v = FindVoice(handle);

    if (!v)
        return FX_Warning;
    KillVoice(v);
    return FX_Ok;
}

int FX_StopAllSounds(void)
{
    int i;

    for (i = 0; i < numvoices; i++)
        if (voices[i].state != VOICE_FREE)
            KillVoice(&voices[i]);
    return FX_Ok;
}

/* ---- what the game never uses here ---- */

int FX_SetupCard(int SoundCard, fx_device *device) { return FX_Ok; }
int FX_GetBlasterSettings(fx_blaster_config *blaster) { return FX_Ok; }
int FX_SetupSoundBlaster(fx_blaster_config blaster, int *MaxVoices, int *MaxSampleBits, int *MaxChannels) { return FX_Ok; }
void FX_SetReverb(int reverb) {}
void FX_SetFastReverb(int reverb) {}
int FX_GetMaxReverbDelay(void) { return 0; }
int FX_GetReverbDelay(void) { return 0; }
void FX_SetReverbDelay(int delay) {}
int FX_SetFrequency(int handle, int frequency) { return FX_Ok; }
int FX_PlayRaw(uint8_t *ptr, uint32_t length, unsigned rate, int pitchoffset, int vol, int left,
               int right, int priority, uint32_t callbackval) { return FX_Warning; }
int FX_PlayLoopedRaw(uint8_t *ptr, uint32_t length, char *loopstart, char *loopend, unsigned rate,
                     int pitchoffset, int vol, int left, int right, int priority,
                     uint32_t callbackval) { return FX_Warning; }
int32_t FX_StartDemandFeedPlayback(void (*function)(char **ptr, uint32_t *length), int rate,
                                   int pitchoffset, int vol, int left, int right, int priority,
                                   uint32_t callbackval) { return FX_Warning; }
int FX_StartRecording(int MixRate, void (*function)(char *ptr, int length)) { return FX_Warning; }
void FX_StopRecord(void) {}
