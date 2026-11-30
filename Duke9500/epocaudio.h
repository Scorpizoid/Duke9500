/* epocaudio.h - Quake9500 sound output (from Doom9500): one CMdaAudioOutputStream fed by our own mixer.

   The 9500 has the streaming audio DLL the 9210 lacked, so all sound is mixed in
   software (Quake: snd_epoc.c copies from its DMA ring) and played as one 16-bit stream.
   No more one-voice limit, start-up lag per effect, or chaingun special-casing.

   A thread of our own runs the stream (the game's main loop has no active scheduler). It calls
   the mix function whenever the stream needs data, holding the audio lock, so the game
   only has to take the same lock while it changes channel state.
   Plain C interface for the game code. */

#ifndef __EPOCAUDIO_H__
#define __EPOCAUDIO_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Fills aLen bytes of interleaved signed 16-bit samples. The buffer is zeroed first, so
   the function may mix (add) into it. Called from the audio thread. */
typedef void (*EpocMixFn)(void* aUser, unsigned char* aStream, int aLen);

/* Starts the audio thread: aRate Hz (8000, 11025, 16000, 22050 or 44100), aChannels 1 or 2,
   aFrames samples per mix call. Returns 0 on success. Playback starts once the stream is
   open (a fraction of a second later). */
int  EpocAudioOpen(int aRate, int aChannels, int aFrames, EpocMixFn aMix, void* aUser);
void EpocAudioClose(void);

void EpocAudioLock(void);
void EpocAudioUnlock(void);

#ifdef __cplusplus
}
#endif

#endif
