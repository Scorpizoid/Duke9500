/* midi_epoc.c - Duke9500: the game's music. The DOS game played its MIDI songs on an AdLib or Sound
   Blaster's FM chip, with the instruments in d3dtimbr.tmb. This is that chain in software:

     sequencer    the rules of the audio library's midi.c, EMIDI loops and track selection included
     voices       the rules of its al_midi.c: pitch and volume calculation, voice allocation
     FM synth     two operators per voice like the OPL chip: a sine family, envelopes, feedback,
                  key scaling, one integer-only update per block. Not a chip-exact emulation.

   Everything but loading a song runs in the audio thread, from FM_Mix. The game's calls change
   the state under the audio lock. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"
#include "filesystem.h"
#include "epocaudio.h"
#include "fm_tables.h"

extern void DukeLog(const char *s);

#define MIX_RATE     22050
#define BLOCK        32         /* samples between envelope, LFO and sequencer updates */
#define NUM_VOICES   18         /* OPL3: two chips' worth of 2-op voices, as al_midi.c used them */
#define NUM_CHANNELS 16
#define NUM_TIMBRES  256
#define MAX_TRACKS   64

#define WAVE_BITS    10
#define WAVE_SIZE    (1 << WAVE_BITS)
#define WAVE_MASK    (WAVE_SIZE - 1)
#define PHASE_SHIFT  (32 - WAVE_BITS)

#define ATT_SHIFT    16         /* envelope position: 16.16, in OPL units of 0.1875 dB */
#define ATT_MAX      511
#define ATT_SILENT   (ATT_MAX << ATT_SHIFT)
#define AMP_SILENT   448        /* 84 dB down: nothing left of 12-bit samples */

enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

/* ---- the timbre bank: d3dtimbr.tmb ---- */

typedef struct
{
    uint8_t savek[2];
    uint8_t level[2];
    uint8_t env1[2];
    uint8_t env2[2];
    uint8_t wave[2];
    uint8_t feedback;
    int8_t transpose;
    int8_t velocity;
} fmtimbre;

static fmtimbre timbres[NUM_TIMBRES];

/* ---- synth state ---- */

typedef struct
{
    uint32_t phase;
    uint32_t inc;
    uint32_t baseinc;
    int32_t att;            /* envelope */
    int state;
    uint8_t ar, dr, sl, rr; /* rates as on the chip, sl in envelope units */
    uint8_t am, vib, egsustain, ksr;
    uint8_t mult;           /* halves */
    uint8_t ksl;            /* shift: 8 = none */
    uint16_t tl;            /* total level, envelope units */
    uint16_t kslatt;
    uint8_t attackr, decayr, releaser; /* effective rates for this note */
    const int16_t *wave;
} fmop;

typedef struct
{
    fmop op[2];
    int fbshift;            /* 0: no feedback */
    int additive;
    int prev0, prev1;       /* the modulator's last two outputs */

    int on;                 /* key held: the voice belongs to a channel's note */
    int sounding;
    int channel;
    int key;
    int velocity;
    int timbre;
    uint32_t order;
} fmvoice;

typedef struct
{
    int timbre;
    int pitchbend;
    int keyoffset;
    int keydetune;
    int volume;
    int rpn;
    int bendrange, bendsemi, bendhundred;
} fmchannel;

static int16_t wavetab[4][WAVE_SIZE];
static uint32_t decayinc[64];
static uint32_t attackstep[64];
static fmvoice voices[NUM_VOICES];
static fmchannel channels[NUM_CHANNELS];
static uint32_t noteorder;
static int vibvalue, tremvalue;
static uint32_t lfopos;
static int fm_ready;

/* ---- sequencer state ---- */

typedef struct
{
    const uint8_t *start, *end, *pos;
    int32_t delay;
    int running;
    int active;
    int include;
    int emidiprogram, emidivolume;
    /* EMIDI loop point */
    const uint8_t *loopstart;
    int loopcount;
    int looprunning, loopactive;
    int32_t loopdelay;
    uint32_t looptempo;
} fmtrack;

#define EMIDI_INFINITE (-1)

static uint8_t *songdata;
static fmtrack tracks[MAX_TRACKS];
static int numtracks;
static int activetracks;
static int division;
static uint32_t tempo;      /* microseconds per beat */
static uint32_t ticksperblock;
static uint32_t tickfrac;
static int songloop;
static int songactive;
static int songpaused;
static int mainvolume = 255;

static const uint8_t commandlengths[16] =
    { 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 1, 1, 2, 0 };

/* ---- synth ---- */

static void InitTables(void)
{
    int i;
    int r;

    if (fm_ready)
        return;
    for (i = 0; i < WAVE_SIZE; i++)
    {
        int q = i & 255;
        int part = (i >> 8) & 3;
        int s = (part & 1) ? fm_sine[255 - q] : fm_sine[q];
        wavetab[0][i] = (int16_t)(part & 2 ? -s : s);       /* sine */
        wavetab[1][i] = (int16_t)(part & 2 ? 0 : s);        /* half */
        wavetab[2][i] = (int16_t)s;                         /* absolute */
        wavetab[3][i] = (int16_t)(part & 1 ? 0 : s);        /* quarter pulses */
    }
    /* rate r: four steps to each doubling. One block is 1.45 ms. The chip's slowest real decay
       (rate 1) takes 39 s over its 96 dB, the slowest attack about 2.8 s. */
    for (r = 0; r < 64; r++)
    {
        if (r < 4)
        {
            decayinc[r] = 0;
            attackstep[r] = 0;
        }
        else
        {
            int shift = (r >> 2) - 1;
            decayinc[r] = ((1239u * (4 + (r & 3))) >> 2) << shift;
            attackstep[r] = ((208u * (4 + (r & 3))) >> 2) << shift;
            if (attackstep[r] > 65536)
                attackstep[r] = 65536;
        }
    }
    fm_ready = 1;
}

static int EffectiveRate(int rate, int keycode, int ksr)
{
    int r;

    if (rate == 0)
        return 0;
    r = rate * 4 + (ksr ? keycode : keycode >> 2);
    return r > 63 ? 63 : r;
}

static void OpSetPitch(fmop *o, int fnum, int block)
{
    static const uint8_t kslbase[16] =
        { 0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64 };
    int keycode = (block << 1) | ((fnum >> 9) & 1);
    int ksl;
    /* Hz = fnum * 2^block * 49716 / 2^20; increment = Hz * 2^32 / 22050, in halves of mult */
    uint32_t base = ((uint32_t)fnum << block) * 9235u;
    uint32_t top = (base >> 5) * o->mult;

    o->baseinc = top >= (1u << 27) ? 0 : top << 4;      /* past the mix rate: silence */
    o->inc = o->baseinc;

    o->attackr = EffectiveRate(o->ar, keycode, o->ksr);
    o->decayr = EffectiveRate(o->dr, keycode, o->ksr);
    o->releaser = EffectiveRate(o->rr, keycode, o->ksr);

    ksl = (kslbase[fnum >> 6] << 2) - ((8 - block) << 5);
    o->kslatt = ksl > 0 ? ksl >> o->ksl : 0;
}

static void SetVoiceTimbre(fmvoice *v, int patch)
{
    static const uint8_t mults[16] = { 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30 };
    static const uint8_t kslshift[4] = { 8, 1, 2, 0 };
    const fmtimbre *t = &timbres[patch & (NUM_TIMBRES - 1)];
    int i;

    v->timbre = patch;
    for (i = 0; i < 2; i++)
    {
        fmop *o = &v->op[i];
        int sl = t->env2[i] >> 4;

        o->am = t->savek[i] >> 7;
        o->vib = (t->savek[i] >> 6) & 1;
        o->egsustain = (t->savek[i] >> 5) & 1;
        o->ksr = (t->savek[i] >> 4) & 1;
        o->mult = mults[t->savek[i] & 15];
        o->ksl = kslshift[t->level[i] >> 6];
        o->tl = (t->level[i] & 0x3f) << 2;
        o->ar = t->env1[i] >> 4;
        o->dr = t->env1[i] & 15;
        o->sl = sl == 15 ? 255 : sl << 1;       /* in 8 envelope units */
        o->rr = t->env2[i] & 15;
        o->wave = wavetab[t->wave[i] & 3];
    }
    v->fbshift = (t->feedback >> 1) & 7;
    v->additive = t->feedback & 1;
}

/* al_midi.c's AL_SetVoiceVolume, including its t1 where t2 looks meant: this is how it sounded */
static void SetVoiceVolume(fmvoice *v)
{
    const fmtimbre *t = &timbres[v->timbre & (NUM_TIMBRES - 1)];
    int velocity = v->velocity + t->velocity;
    int level = 63 - (t->level[1] & 0x3f);
    uint32_t t1;

    if (velocity > 127)
        velocity = 127;
    t1 = (uint32_t)(level * (velocity + 0x80));
    t1 = (channels[v->channel].volume * t1) >> 15;
    v->op[1].tl = (uint16_t)((t1 ^ 63) << 2);
    if (v->additive)
    {
        uint32_t t2 = (channels[v->channel].volume * t1) >> 15;
        v->op[0].tl = (uint16_t)((t2 ^ 63) << 2);
    }
}

/* al_midi.c's AL_SetVoicePitch */
static void SetVoicePitch(fmvoice *v)
{
    const fmchannel *c = &channels[v->channel];
    int note, patch, fnum, block;

    if (v->channel == 9)
    {
        patch = v->key + 128;
        note = timbres[patch & (NUM_TIMBRES - 1)].transpose;
    }
    else
    {
        patch = c->timbre;
        note = v->key + timbres[patch & (NUM_TIMBRES - 1)].transpose;
    }
    note += c->keyoffset - 12;
    if (note > 95)
        note = 95;
    if (note < 0)
        note = 0;
    fnum = fm_notepitch[c->keydetune][note % 12];
    block = note / 12;
    OpSetPitch(&v->op[0], fnum, block);
    OpSetPitch(&v->op[1], fnum, block);
}

static void ResetChannels(void)
{
    int i;

    for (i = 0; i < NUM_CHANNELS; i++)
    {
        fmchannel *c = &channels[i];
        c->timbre = 0;
        c->pitchbend = 0;
        c->keyoffset = 0;
        c->keydetune = 0;
        c->volume = 90;
        c->rpn = 0;
        c->bendrange = 200;
        c->bendsemi = 2;
        c->bendhundred = 0;
    }
}

static int blockleft;

static void SilenceVoices(void)
{
    memset(voices, 0, sizeof(voices));
    blockleft = 0;
}

/* the longest released voice first, as al_midi.c's pool works */
static fmvoice *AllocVoice(void)
{
    fmvoice *best = NULL;
    int i;

    for (i = 0; i < NUM_VOICES; i++)
    {
        fmvoice *v = &voices[i];
        if (v->on)
            continue;
        if (!v->sounding)
            return v;
        if (!best || v->order < best->order)
            best = v;
    }
    return best;
}

static fmvoice *FindVoice(int channel, int key)
{
    fmvoice *best = NULL;
    int i;

    for (i = 0; i < NUM_VOICES; i++)
    {
        fmvoice *v = &voices[i];
        if (v->on && v->channel == channel && v->key == key && (!best || v->order < best->order))
            best = v;
    }
    return best;
}

static void NoteOff(int channel, int key)
{
    fmvoice *v = FindVoice(channel, key);

    if (v)
    {
        v->on = 0;
        v->order = ++noteorder;
        v->op[0].state = ENV_RELEASE;
        v->op[1].state = ENV_RELEASE;
    }
}

static void NoteOn(int channel, int key, int velocity)
{
    fmvoice *v;
    int i;

    if (velocity == 0)
    {
        NoteOff(channel, key);
        return;
    }
    v = AllocVoice();
    if (!v)
    {
        /* al_midi.c: out of voices, a drum gives way */
        fmvoice *drum = NULL;
        for (i = 0; i < NUM_VOICES; i++)
            if (voices[i].channel == 9 && voices[i].on && (!drum || voices[i].order < drum->order))
                drum = &voices[i];
        if (!drum)
            return;
        NoteOff(9, drum->key);
        v = AllocVoice();
        if (!v)
            return;
    }

    v->channel = channel;
    v->key = key;
    v->velocity = velocity;
    v->on = 1;
    v->sounding = 1;
    v->order = ++noteorder;
    v->prev0 = v->prev1 = 0;
    SetVoiceTimbre(v, channel == 9 ? key + 128 : channels[channel].timbre);
    SetVoiceVolume(v);
    SetVoicePitch(v);
    for (i = 0; i < 2; i++)
    {
        fmop *o = &v->op[i];
        o->phase = 0;
        o->state = ENV_ATTACK;
        if (o->attackr >= 60)
        {
            o->att = 0;
            o->state = ENV_DECAY;
        }
        else if (o->state == ENV_ATTACK && o->att == 0 && o->attackr == 0)
            o->att = ATT_SILENT;
    }
}

static void AllNotesOff(int channel)
{
    int i;

    for (i = 0; i < NUM_VOICES; i++)
        if (voices[i].on && voices[i].channel == channel)
            NoteOff(channel, voices[i].key);
}

static void SetChannelVolume(int channel, int volume)
{
    int i;

    channels[channel].volume = volume < 0 ? 0 : volume > 127 ? 127 : volume;
    for (i = 0; i < NUM_VOICES; i++)
        if (voices[i].on && voices[i].channel == channel)
            SetVoiceVolume(&voices[i]);
}

/* al_midi.c's AL_SetPitchBend: note its msb << 8 goes with a centre of 0x4000 */
static void SetPitchBend(int channel, int lsb, int msb)
{
    fmchannel *c = &channels[channel];
    uint32_t bend = (uint32_t)(lsb + (msb << 8)) * c->bendrange;
    int i;

    bend /= 1638400 / 32;
    c->keyoffset = (int)(bend / 32) - c->bendsemi;
    c->keydetune = (int)(bend % 32);
    for (i = 0; i < NUM_VOICES; i++)
        if (voices[i].on && voices[i].channel == channel)
            SetVoicePitch(&voices[i]);
}

static void UpdateEnvelope(fmop *o)
{
    switch (o->state)
    {
    case ENV_ATTACK:
        {
            int32_t units = o->att >> ATT_SHIFT;
            uint32_t step = attackstep[o->attackr];

            o->att -= (int32_t)((uint32_t)units * step);
            if (units == 0 || o->att <= 0 || step >= 65536)
            {
                o->att = 0;
                o->state = ENV_DECAY;
            }
        }
        break;
    case ENV_DECAY:
        o->att += decayinc[o->decayr];
        if (o->att >= (int32_t)(o->sl * 8) << ATT_SHIFT)
        {
            o->att = (int32_t)(o->sl * 8) << ATT_SHIFT;
            if (o->att > ATT_SILENT)
                o->att = ATT_SILENT;
            /* with no sustain bit the note fades at its release rate, key held or not */
            o->state = o->egsustain ? ENV_SUSTAIN : ENV_RELEASE;
        }
        break;
    case ENV_RELEASE:
        o->att += decayinc[o->releaser];
        if (o->att >= ATT_SILENT)
        {
            o->att = ATT_SILENT;
            o->state = ENV_OFF;
        }
        break;
    }
}

static int OpAmplitude(const fmop *o)
{
    int a = (o->att >> ATT_SHIFT) + o->tl + o->kslatt;

    if (o->am)
        a += tremvalue;
    if (a >= AMP_SILENT)
        return 0;
    return fm_exp[a & 31] >> (a >> 5);
}

/* adds BLOCK samples of a voice to out */
static void RenderVoice(fmvoice *v, int32_t *out)
{
    const int16_t *wave0 = v->op[0].wave;
    const int16_t *wave1 = v->op[1].wave;
    fmop *o0 = &v->op[0];
    fmop *o1 = &v->op[1];
    uint32_t ph0, ph1, inc0, inc1;
    int amp0, amp1, prev0, prev1, n;
    int fb = v->fbshift;
    int shift = 9 - fb;

    UpdateEnvelope(o0);
    UpdateEnvelope(o1);

    /* the carrier decides when the voice has ended; additive voices end with both */
    if (o1->state == ENV_OFF && (!v->additive || o0->state == ENV_OFF))
    {
        v->sounding = 0;
        return;
    }

    amp0 = OpAmplitude(o0);
    amp1 = OpAmplitude(o1);
    if (o0->vib)
        o0->inc = o0->baseinc + (o0->baseinc >> 10) * vibvalue;
    if (o1->vib)
        o1->inc = o1->baseinc + (o1->baseinc >> 10) * vibvalue;

    ph0 = o0->phase;
    ph1 = o1->phase;
    inc0 = o0->inc;
    inc1 = o1->inc;
    prev0 = v->prev0;
    prev1 = v->prev1;
    n = BLOCK;

    if (v->additive)
    {
        do
        {
            int mod = fb ? (prev0 + prev1) >> shift : 0;
            int s0 = (wave0[((ph0 >> PHASE_SHIFT) + mod) & WAVE_MASK] * amp0) >> 12;
            int s1 = (wave1[ph1 >> PHASE_SHIFT] * amp1) >> 12;
            prev0 = prev1;
            prev1 = s0;
            ph0 += inc0;
            ph1 += inc1;
            *out++ += s0 + s1;
        } while (--n);
    }
    else
    {
        do
        {
            int mod = fb ? (prev0 + prev1) >> shift : 0;
            int s0 = (wave0[((ph0 >> PHASE_SHIFT) + mod) & WAVE_MASK] * amp0) >> 12;
            prev0 = prev1;
            prev1 = s0;
            ph0 += inc0;
            *out++ += (wave1[((ph1 >> PHASE_SHIFT) + s0) & WAVE_MASK] * amp1) >> 12;
            ph1 += inc1;
        } while (--n);
    }
    o0->phase = ph0;
    o1->phase = ph1;
    v->prev0 = prev0;
    v->prev1 = prev1;
}

/* ---- sequencer ---- */

static uint32_t ReadBE(const uint8_t *p, int n)
{
    uint32_t v = 0;

    while (n-- > 0)
        v = (v << 8) | *p++;
    return v;
}

static int32_t ReadVarLen(fmtrack *t)
{
    int32_t v = 0;
    int i;

    for (i = 0; i < 4 && t->pos < t->end; i++)
    {
        int b = *t->pos++;
        v = (v << 7) | (b & 0x7f);
        if (!(b & 0x80))
            break;
    }
    return v;
}

static void SetTempo(uint32_t microseconds)
{
    uint64_t t;

    if (microseconds == 0)
        return;
    tempo = microseconds;
    /* ticks per block in 16.16: division / tempo * 1000000 * BLOCK / MIX_RATE */
    t = (uint64_t)division * 1000000u * BLOCK;
    t = (t << 16) / ((uint64_t)microseconds * MIX_RATE);
    ticksperblock = (uint32_t)t;
}

static void ResetTracks(void)
{
    int i;

    activetracks = 0;
    for (i = 0; i < numtracks; i++)
    {
        fmtrack *t = &tracks[i];

        t->pos = t->start;
        t->running = 0;
        t->loopstart = NULL;
        t->loopcount = 0;
        t->active = t->include && t->start < t->end;
        t->delay = ReadVarLen(t);
        if (t->active)
            activetracks++;
    }
}

static void EndTrack(fmtrack *t)
{
    if (t->active)
        activetracks--;
    t->active = 0;
}

static void MetaEvent(fmtrack *t)
{
    int command;
    int32_t length;

    if (t->pos >= t->end)
    {
        EndTrack(t);
        return;
    }
    command = *t->pos++;
    length = ReadVarLen(t);
    if (command == 0x2f)
    {
        EndTrack(t);
        return;
    }
    if (command == 0x51 && length == 3 && t->pos + 3 <= t->end)
        SetTempo(ReadBE(t->pos, 3));
    t->pos += length;
}

static void Controller(fmtrack *track, int channel, int c1, int c2)
{
    fmchannel *c = &channels[channel];
    fmtrack *t;
    int n;

    switch (c1)
    {
    case 7:     /* volume */
        if (!track->emidivolume)
            SetChannelVolume(channel, c2);
        break;
    case 113:   /* EMIDI volume */
        if (track->emidivolume)
            SetChannelVolume(channel, c2);
        break;
    case 112:   /* EMIDI program */
        if (track->emidiprogram)
            c->timbre = c2 & 0x7f;
        break;
    case 0x7e:  /* mono mode has one more byte */
        track->pos++;
        break;
    case 0x7b:
        AllNotesOff(channel);
        break;
    case 0x79:  /* reset all controllers: al_midi.c resets every channel's state here */
        ResetChannels();
        break;
    case 100:
        c->rpn = (c->rpn & 0x00ff) | (c2 << 8);
        break;
    case 101:
        c->rpn = (c->rpn & 0xff00) | c2;
        break;
    case 6:
        if (c->rpn == 0)
        {
            c->bendsemi = c2;
            c->bendrange = c->bendsemi * 100 + c->bendhundred;
        }
        break;
    case 38:
        if (c->rpn == 0)
        {
            c->bendhundred = c2;
            c->bendrange = c->bendsemi * 100 + c->bendhundred;
        }
        break;
    case 116:   /* loop start: this track */
    case 118:   /* song loop start: every track */
        t = c1 == 118 ? tracks : track;
        n = c1 == 118 ? numtracks : 1;
        for (; n > 0; n--, t++)
        {
            t->loopstart = t->pos;
            t->loopcount = c2 == 0 ? EMIDI_INFINITE : c2;
            t->looprunning = t->running;
            t->loopactive = t->active;
            t->loopdelay = t->delay;
            t->looptempo = tempo;
        }
        break;
    case 117:   /* loop end */
    case 119:   /* song loop end */
        if (c2 != 127 || track->loopstart == NULL || track->loopcount == 0)
            break;
        t = c1 == 119 ? tracks : track;
        n = c1 == 119 ? numtracks : 1;
        if (c1 == 119)
            activetracks = 0;
        else
            activetracks--;
        for (; n > 0; n--, t++)
        {
            if (t->loopcount != EMIDI_INFINITE)
                t->loopcount--;
            t->pos = t->loopstart ? t->loopstart : t->pos;
            t->running = t->looprunning;
            t->delay = t->loopdelay;
            t->active = t->loopactive;
            if (t->active)
                activetracks++;
        }
        SetTempo(track->looptempo);
        break;
    }
}

static void TrackEvents(fmtrack *t)
{
    int guard = 4096;       /* a bad song must not hang the audio thread */

    while (t->active && t->delay == 0 && --guard)
    {
        int event, channel, command;
        int c1 = 0, c2 = 0;

        if (t->pos >= t->end)
        {
            EndTrack(t);
            return;
        }
        event = *t->pos++;

        if ((event >> 4) == 0xf)
        {
            if (event == 0xff)
                MetaEvent(t);
            else if (event == 0xf0 || event == 0xf7)
            {
                int32_t length = ReadVarLen(t);
                t->pos += length;
            }
            if (t->active)
                t->delay = ReadVarLen(t);
            continue;
        }

        if (event & 0x80)
            t->running = event;
        else
        {
            event = t->running;
            t->pos--;
        }
        channel = event & 15;
        command = (event >> 4) & 15;
        if (commandlengths[command] > 0 && t->pos < t->end)
        {
            c1 = *t->pos++;
            if (commandlengths[command] > 1 && t->pos < t->end)
                c2 = *t->pos++;
        }

        switch (command)
        {
        case 0x8:
            NoteOff(channel, c1);
            break;
        case 0x9:
            NoteOn(channel, c1, c2);
            break;
        case 0xb:
            Controller(t, channel, c1, c2);
            break;
        case 0xc:
            if (!t->emidiprogram)
                channels[channel].timbre = c1 & 0x7f;
            break;
        case 0xe:
            SetPitchBend(channel, c1, c2);
            break;
        }
        t->delay = ReadVarLen(t);
    }
}

/* one MIDI tick, as midi.c's service routine */
static void SequencerTick(void)
{
    int i;

    for (i = 0; i < numtracks; i++)
    {
        fmtrack *t = &tracks[i];

        TrackEvents(t);
        t->delay--;
        if (activetracks <= 0)
        {
            ResetTracks();
            if (!songloop || activetracks <= 0)
            {
                songactive = 0;
                return;
            }
            i = -1;     /* midi.c starts over with the first track in the same tick */
        }
    }
}

/* Reads a whole song once, in the game thread, for which tracks EMIDI wants and which use EMIDI's
   own program and volume controllers. Sound Blaster and AdLib are the cards this stands in for. */
static void ScanEMIDI(void)
{
    int i;

    for (i = 0; i < numtracks; i++)
    {
        fmtrack *t = &tracks[i];
        const uint8_t *p = t->start;
        int running = 0;
        int includefound = 0;

        t->include = 1;
        t->emidiprogram = t->emidivolume = 0;
        /* the original stops looking only at the track's end */
        while (p < t->end)
        {
            int event, command;

            while (p < t->end && (*p & 0x80))
                p++;
            p++;        /* delta time */
            if (p >= t->end)
                break;
            event = *p++;
            if ((event >> 4) == 0xf)
            {
                uint32_t len = 0;
                int n;

                if (event == 0xff)
                {
                    int meta = *p++;
                    for (n = 0; n < 4 && p < t->end; n++)
                    {
                        int b = *p++;
                        len = (len << 7) | (b & 0x7f);
                        if (!(b & 0x80))
                            break;
                    }
                    if (meta == 0x2f)
                        break;
                }
                else
                {
                    for (n = 0; n < 4 && p < t->end; n++)
                    {
                        int b = *p++;
                        len = (len << 7) | (b & 0x7f);
                        if (!(b & 0x80))
                            break;
                    }
                }
                p += len;
                continue;
            }
            if (event & 0x80)
                running = event;
            else
            {
                event = running;
                p--;
            }
            command = (event >> 4) & 15;
            if (command == 0xb && p + 2 <= t->end)
            {
                int c1 = p[0], c2 = p[1];
                int ours = c2 == 127 || c2 == 4 || c2 == 7;

                if (c1 == 110)
                {
                    if (ours)
                    {
                        includefound = 1;
                        t->include = 1;
                    }
                    else if (!includefound)
                    {
                        includefound = 1;
                        t->include = 0;
                    }
                }
                else if (c1 == 111 && ours)
                    t->include = 0;
                else if (c1 == 112)
                    t->emidiprogram = 1;
                else if (c1 == 113)
                    t->emidivolume = 1;
                if (c1 == 0x7e)
                    p++;
            }
            p += commandlengths[command];
        }
    }
}

/* ---- called from the audio thread (fx_epoc.c), with the audio lock held ---- */

int FM_Active(void)
{
    int i;

    if (songactive && !songpaused)
        return 1;
    for (i = 0; i < NUM_VOICES; i++)
        if (voices[i].sounding)
            return 1;
    return 0;
}

static int32_t blockbuf[BLOCK];

static void RenderBlock(void)
{
    int i;

    if (songactive && !songpaused)
    {
        tickfrac += ticksperblock;
        while (tickfrac >= 0x10000 && songactive)
        {
            tickfrac -= 0x10000;
            SequencerTick();
        }
    }

    /* LFOs: 6.1 Hz vibrato of 7 cents, 3.7 Hz tremolo of 1 dB, as the chip without its deep bits */
    lfopos++;
    {
        int p = (lfopos & 127) - 64;
        int q = ((lfopos >> 1) & 127) - 64;

        vibvalue = (p < 0 ? -p : p) - 32;
        vibvalue /= 8;
        tremvalue = (q < 0 ? -q : q) / 12;
    }

    memset(blockbuf, 0, sizeof(blockbuf));
    for (i = 0; i < NUM_VOICES; i++)
        if (voices[i].sounding)
            RenderVoice(&voices[i], blockbuf);
    blockleft = BLOCK;
}

/* adds frames frames of music to a stereo buffer: the OPL3's two outputs got the same signal */
void FM_Mix(int32_t *mix, int frames)
{
    int gain = mainvolume;

    while (frames > 0)
    {
        const int32_t *src;
        int n;

        if (blockleft == 0)
            RenderBlock();
        n = blockleft < frames ? blockleft : frames;
        src = blockbuf + BLOCK - blockleft;
        blockleft -= n;
        frames -= n;
        do
        {
            int s = (*src++ * gain) >> 7;    /* twice the chip's level, to sit with the effects */
            mix[0] += s;
            mix[1] += s;
            mix += 2;
        } while (--n);
    }
}

/* ---- the MUSIC_ interface ---- */

char *MUSIC_ErrorString(int ErrorNumber)
{
    return "";
}

int MUSIC_Init(int SoundCard, int Address)
{
    InitTables();
    ResetChannels();
    return MUSIC_Ok;
}

int MUSIC_Shutdown(void)
{
    MUSIC_StopSong();
    return MUSIC_Ok;
}

void MUSIC_RegisterTimbreBank(uint8_t *data)
{
    int i;

    for (i = 0; i < NUM_TIMBRES; i++)
    {
        fmtimbre *t = &timbres[i];

        t->savek[0] = *data++;
        t->savek[1] = *data++;
        t->level[0] = *data++;
        t->level[1] = *data++;
        t->env1[0] = *data++;
        t->env1[1] = *data++;
        t->env2[0] = *data++;
        t->env2[1] = *data++;
        t->wave[0] = *data++;
        t->wave[1] = *data++;
        t->feedback = *data++;
        t->transpose = (int8_t)*data++;
        t->velocity = (int8_t)*data++;
    }
}

void MUSIC_SetVolume(int volume)
{
    mainvolume = volume < 0 ? 0 : volume > 255 ? 255 : volume;
}

int MUSIC_GetVolume(void)
{
    return mainvolume;
}

void MUSIC_SetLoopFlag(int loopflag)
{
    songloop = loopflag;
}

int MUSIC_SongPlaying(void)
{
    return songactive;
}

void MUSIC_Continue(void)
{
    songpaused = 0;
}

void MUSIC_Pause(void)
{
    int i;

    EpocAudioLock();
    songpaused = 1;
    for (i = 0; i < NUM_CHANNELS; i++)
        AllNotesOff(i);
    EpocAudioUnlock();
}

int MUSIC_StopSong(void)
{
    uint8_t *old;

    EpocAudioLock();
    songactive = 0;
    songpaused = 0;
    numtracks = 0;
    SilenceVoices();
    old = songdata;
    songdata = NULL;
    EpocAudioUnlock();
    free(old);
    return MUSIC_Ok;
}

/* song: a whole MIDI file in memory the music now owns, from malloc */
static int StartSong(uint8_t *song, int32_t size, int loopflag)
{
    const uint8_t *p = song;
    const uint8_t *end = song + size;
    uint32_t headersize;
    int format, count, i;

    if (size < 14 || memcmp(p, "MThd", 4))
        return MUSIC_Warning;
    headersize = ReadBE(p + 4, 4);
    format = (int)ReadBE(p + 8, 2);
    count = (int)ReadBE(p + 10, 2);
    i = (int)ReadBE(p + 12, 2);
    if (i >= 0x8000 || i == 0)
        i = 96;
    if (format > 1 || count == 0)
        return MUSIC_Warning;
    if (count > MAX_TRACKS)
        count = MAX_TRACKS;

    MUSIC_StopSong();

    division = i;
    p += 8 + headersize;
    numtracks = 0;
    for (i = 0; i < count && p + 8 <= end; i++)
    {
        uint32_t len = ReadBE(p + 4, 4);

        if (memcmp(p, "MTrk", 4))
            break;
        p += 8;
        if (len > (uint32_t)(end - p))
            len = (uint32_t)(end - p);
        tracks[numtracks].start = p;
        tracks[numtracks].end = p + len;
        numtracks++;
        p += len;
    }
    if (numtracks == 0)
        return MUSIC_Warning;
    ScanEMIDI();

    EpocAudioLock();
    songdata = song;
    songloop = loopflag;
    tickfrac = 0;
    ResetChannels();
    SilenceVoices();
    SetTempo(500000);
    ResetTracks();
    songactive = activetracks > 0;
    songpaused = 0;
    EpocAudioUnlock();
    return MUSIC_Ok;
}

int MUSIC_PlaySong(char *song, int loopflag)
{
    /* as the original: song is the file's contents. The game only uses PlayMusic. */
    return MUSIC_Warning;
}

void PlayMusic(char *filename)
{
    int32_t fil, size;
    uint8_t *song;

    fil = TCkopen4load(filename, 0);
    if (fil == -1)
    {
        DukeLog("Music: file not found\n");
        return;
    }
    size = kfilelength(fil);
    song = (uint8_t *)malloc(size);
    if (!song)
    {
        kclose(fil);
        DukeLog("Music: no memory\n");
        return;
    }
    kread(fil, song, size);
    kclose(fil);
    InitTables();
    if (StartSong(song, size, 1) != MUSIC_Ok)
    {
        DukeLog("Music: not a MIDI file\n");
        free(song);
    }
}
