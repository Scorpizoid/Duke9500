// epocaudio.cpp - Duke9500 sound output (Doom9500's, unchanged but for names): our own thread
// runs one CMdaAudioOutputStream and pulls 16-bit audio from the game's mix function.
//
// Built from RayAudio (Rayman's sound on the 9500, confirmed working), keeping what it
// taught us about the 9500's media framework:
//  - CMdaAudioOutputStream needs an active scheduler and a cleanup stack, so it lives in
//    a thread of its own.
//  - MaoscBufferCopied fires as soon as the framework has copied a buffer, not when it
//    has been heard. Counting those would let us run ahead and pile up latency, so how
//    much has been played is worked out from the clock instead (elapsed time x rate since
//    the queue last ran dry, capped at what has been queued), and new audio is mixed
//    only while we are less than KAheadFrames in front of that.
//  - A CPeriodic of 20 ms runs at about 31 ms on the 9500 (rounded to its tick), so each
//    tick may mix more than one chunk.
// The mix function runs here, in the audio thread, holding the audio lock.

#include <e32base.h>
#include <mdaaudiooutputstream.h>
#include <mda/common/audio.h>

#include "epocaudio.h"

extern "C" void DukeLog(const char* s);       // sys_epoc.c (main thread only)

const TInt KSlots = 6;
const TInt KTickMicroSeconds = 20000;
_LIT(KAudioThreadName, "QuakeAudio");

// Shared between the game thread and the audio thread. Allocated on the game thread's
// heap; the audio thread only reads and writes fields.
struct TAudioShared
	{
	RCriticalSection iLock;
	RThread iThread;                           // game thread's handle to the audio thread
	EpocMixFn iMix;
	void* iUser;
	TInt iRate;
	TInt iChannels;
	TInt iFrames;                              // frames per mix call
	volatile TBool iQuit;                      // game thread: please stop
	// written by the audio thread, logged by the game thread at close
	volatile TInt iOpenError;                  // 1 = not opened yet
	volatile TInt iChunks;
	volatile TInt iUnderflows;
	volatile TInt iWriteErrors;
	};

static TAudioShared* gAudio;

// ---------------------------------------------------------------------------
// Audio thread side

class CQuakePlayer : public CBase, public MMdaAudioOutputStreamCallback
	{
public:
	static CQuakePlayer* NewLC(TAudioShared& aShared);
	~CQuakePlayer();
private:
	CQuakePlayer(TAudioShared& aShared);
	void ConstructL();
	static TInt TickCallBack(TAny* aSelf);
	void Tick();
	void Feed();
	TInt Played();
	// from MMdaAudioOutputStreamCallback
	void MaoscOpenComplete(TInt aError);
	void MaoscBufferCopied(TInt aError, const TDesC8& aBuffer);
	void MaoscPlayComplete(TInt aError);
private:
	TAudioShared& iShared;
	CMdaAudioOutputStream* iStream;
	CPeriodic* iTimer;
	TMdaAudioDataSettings iSettings;
	TInt iRateFlag;
	TInt iChannelFlag;
	TBool iReady;
	TInt iBytesPerFrame;
	TInt iAheadFrames;
	HBufC8* iSlot[KSlots];
	TBool iBusy[KSlots];
	// pacing: frames queued so far, and the clock they are measured against
	TInt iQueued;
	TTime iClockStart;
	TInt iClockFrames;
	};

CQuakePlayer* CQuakePlayer::NewLC(TAudioShared& aShared)
	{
	CQuakePlayer* self = new (ELeave) CQuakePlayer(aShared);
	CleanupStack::PushL(self);
	self->ConstructL();
	return self;
	}

CQuakePlayer::CQuakePlayer(TAudioShared& aShared)
	: iShared(aShared)
	{
	}

void CQuakePlayer::ConstructL()
	{
	iBytesPerFrame = 2 * iShared.iChannels;
	// keep about three mix calls queued: enough to ride out a 31 ms tick, little latency
	iAheadFrames = 3 * iShared.iFrames;
	for (TInt i = 0; i < KSlots; i++)
		iSlot[i] = HBufC8::NewL(iShared.iFrames * iBytesPerFrame);

	switch (iShared.iRate)
		{
	case 8000:  iRateFlag = TMdaAudioDataSettings::ESampleRate8000Hz; break;
	case 16000: iRateFlag = TMdaAudioDataSettings::ESampleRate16000Hz; break;
	case 22050: iRateFlag = TMdaAudioDataSettings::ESampleRate22050Hz; break;
	case 44100: iRateFlag = TMdaAudioDataSettings::ESampleRate44100Hz; break;
	default:    iRateFlag = TMdaAudioDataSettings::ESampleRate11025Hz; break;
		}
	iChannelFlag = iShared.iChannels == 2 ? TMdaAudioDataSettings::EChannelsStereo : TMdaAudioDataSettings::EChannelsMono;
	iSettings.iSampleRate = iRateFlag;
	iSettings.iChannels = iChannelFlag;
	iSettings.iFlags = TMdaAudioDataSettings::ENoNetworkRouting;
	iSettings.iVolume = 0;

	iStream = CMdaAudioOutputStream::NewL(*this);
	iStream->Open(&iSettings);
	iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
	iTimer->Start(KTickMicroSeconds, KTickMicroSeconds, TCallBack(TickCallBack, this));
	}

CQuakePlayer::~CQuakePlayer()
	{
	delete iTimer;
	if (iStream)
		{
		iStream->Stop();
		delete iStream;
		}
	for (TInt i = 0; i < KSlots; i++)
		delete iSlot[i];
	}

TInt CQuakePlayer::TickCallBack(TAny* aSelf)
	{
	static_cast<CQuakePlayer*>(aSelf)->Tick();
	return ETrue;
	}

void CQuakePlayer::Tick()
	{
	if (iShared.iQuit)
		{
		CActiveScheduler::Stop();
		return;
		}
	if (iReady)
		Feed();
	}

// Frames heard so far by the clock, never more than queued
TInt CQuakePlayer::Played()
	{
	TTime now;
	now.UniversalTime();
	const TInt64 us = now.MicroSecondsFrom(iClockStart).Int64();
	const TInt64 heard = us * TInt64(iShared.iRate) / TInt64(1000000);
	const TInt played = iClockFrames + I64INT(heard);
	return played < iQueued ? played : iQueued;
	}

void CQuakePlayer::MaoscOpenComplete(TInt aError)
	{
	if (aError == KErrNone)
		{
		TRAP(aError, iStream->SetAudioPropertiesL(iRateFlag, iChannelFlag));
		}
	iShared.iOpenError = aError;
	if (aError != KErrNone)
		return;
	iStream->SetVolume(iStream->MaxVolume());
	iStream->SetPriority(EPriorityNormal, EMdaPriorityPreferenceTime);
	iReady = ETrue;
	iClockStart.UniversalTime();
	Feed();
	}

void CQuakePlayer::Feed()
	{
	for (TInt slot = 0; slot < KSlots; slot++)
		{
		if (iBusy[slot])
			continue;
		const TInt played = Played();
		if (played >= iQueued)
			{
			// the queue has run dry (or this is the start): restart the clock here
			if (iQueued)
				iShared.iUnderflows++;
			iClockStart.UniversalTime();
			iClockFrames = iQueued;
			}
		else if (iQueued - played >= iAheadFrames)
			return;

		TPtr8 out = iSlot[slot]->Des();
		out.SetLength(iShared.iFrames * iBytesPerFrame);
		out.FillZ();
		iShared.iLock.Wait();
		iShared.iMix(iShared.iUser, (unsigned char*)out.Ptr(), out.Length());
		iShared.iLock.Signal();

		TRAPD(err, iStream->WriteL(*iSlot[slot]));
		iQueued += iShared.iFrames;
		iShared.iChunks++;
		if (err != KErrNone)
			{
			// lost: don't let it hold up the clock
			iClockFrames += iShared.iFrames;
			iShared.iWriteErrors++;
			return;
			}
		iBusy[slot] = ETrue;
		}
	}

void CQuakePlayer::MaoscBufferCopied(TInt /*aError*/, const TDesC8& aBuffer)
	{
	// also called with an error for buffers flushed by Stop()
	for (TInt i = 0; i < KSlots; i++)
		{
		if (iBusy[i] && iSlot[i]->Ptr() == aBuffer.Ptr())
			{
			iBusy[i] = EFalse;
			break;
			}
		}
	if (iReady && !iShared.iQuit)
		Feed();
	}

void CQuakePlayer::MaoscPlayComplete(TInt aError)
	{
	// KErrUnderflow: we fell behind, the next WriteL restarts playback. Anything else
	// (e.g. a call took the audio): release what is still queued and carry on.
	if (aError != KErrUnderflow)
		{
		for (TInt i = 0; i < KSlots; i++)
			iBusy[i] = EFalse;
		}
	}

static void RunPlayerL(TAudioShared& aShared)
	{
	CQuakePlayer* player = CQuakePlayer::NewLC(aShared);
	CActiveScheduler::Start();
	CleanupStack::PopAndDestroy(player);
	}

static TInt AudioThread(TAny* aShared)
	{
	CTrapCleanup* cleanup = CTrapCleanup::New();
	CActiveScheduler* scheduler = new CActiveScheduler;
	if (!cleanup || !scheduler)
		{
		delete scheduler;
		delete cleanup;
		return KErrNoMemory;
		}
	CActiveScheduler::Install(scheduler);
	TAudioShared& shared = *static_cast<TAudioShared*>(aShared);
	TRAPD(err, RunPlayerL(shared));
	if (err != KErrNone && shared.iOpenError == 1)
		shared.iOpenError = err;
	delete scheduler;
	delete cleanup;
	return err;
	}

// ---------------------------------------------------------------------------
// Game thread side

extern "C" int EpocAudioOpen(int aRate, int aChannels, int aFrames, EpocMixFn aMix, void* aUser)
	{
	if (gAudio)
		return 0;
	TAudioShared* shared = new TAudioShared;
	if (!shared)
		return KErrNoMemory;
	Mem::FillZ(shared, sizeof(TAudioShared));
	shared->iMix = aMix;
	shared->iUser = aUser;
	shared->iRate = aRate;
	shared->iChannels = aChannels == 1 ? 1 : 2;
	shared->iFrames = aFrames;
	shared->iOpenError = 1;
	TInt err = shared->iLock.CreateLocal();
	if (err != KErrNone)
		{
		delete shared;
		return err;
		}
	// own heap for the media framework's allocations: the game's heap isn't shared.
	// 32KB stack: the mix call runs libmad, whose Layer III decoder keeps ~5KB on the stack.
	err = shared->iThread.Create(KAudioThreadName, AudioThread, 0x8000, 0x10000, 0x100000, shared);
	if (err != KErrNone)
		{
		shared->iLock.Close();
		delete shared;
		return err;
		}
	DukeLog("EpocAudioOpen: thread created\n");
	gAudio = shared;
	gAudio->iThread.SetPriority(EPriorityMore);
	gAudio->iThread.Resume();
	DukeLog("EpocAudioOpen: thread running\n");
	return 0;
	}

extern "C" void EpocAudioClose(void)
	{
	if (!gAudio)
		return;
	gAudio->iQuit = ETrue;
	for (TInt i = 0; i < 50 && gAudio->iThread.ExitType() == EExitPending; i++)
		User::After(20000);
	TBuf8<160> buf;
	buf.Format(_L8("EpocAudio: open result %d, %d chunks mixed, %d underflows, %d write errors\n"),
		gAudio->iOpenError, gAudio->iChunks, gAudio->iUnderflows, gAudio->iWriteErrors);
	DukeLog((const char*)buf.PtrZ());
	if (gAudio->iThread.ExitType() == EExitPending)
		gAudio->iThread.Kill(0);
	gAudio->iThread.Close();
	gAudio->iLock.Close();
	delete gAudio;
	gAudio = NULL;
	}

extern "C" void EpocAudioLock(void)
	{
	if (gAudio)
		gAudio->iLock.Wait();
	}

extern "C" void EpocAudioUnlock(void)
	{
	if (gAudio)
		gAudio->iLock.Signal();
	}
