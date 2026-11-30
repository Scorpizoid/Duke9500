// epocsys.cpp - Duke9500 native platform layer: window, framebuffer, keys, clock.
//
// Taken from Doom9500 (confirmed on the 9500) with Quake's key codes; the rocker's
// middle press is plain Enter here (bound to +attack, and Enter selects in menus).
// Doom9500's notes:
// Replaces the 9210 SDL.LIB (Hannu Viitala's EPOC SDL driver, as patched for
// Doomunicator). Only what Doom needs is kept, and the 9210 assumptions are gone:
//  - The framebuffer address, pixel depth, first-pixel offset and line pitch come from
//    the HAL instead of "ScreenInfo + 32 bytes of 12-bit palette". The 9500 screen is
//    16-bit RGB565; the 9210 one is 12-bit 0x0RGB. The palette table is built for
//    whichever the HAL reports, so the blit itself is the same on both.
//  - Everything found at start-up is written to dukelog.txt, so a first run on the
//    phone tells us the real numbers.
// The window-group handling (stay at the very front: a plain EXE is not a registered
// application, and the Series 80 shell otherwise takes the screen back after ~5 s) is
// the fix found for Doomunicator on the 9210.

#include <e32base.h>
#include <e32svr.h>
#include <e32keys.h>
#include <w32std.h>
#include <hal.h>
#include <coedef.h>

#include "epocsys.h"

extern "C" void DukeLog(const char* s);       // sys_epoc.c: appends to dukelog.txt
extern "C" void DukeLogCrashState(void);      // sys_epoc.c: where the game was
extern "C" char* q_where;                      // sys_epoc.c: the part of the frame running

// Quake key codes (keys.h; the K_* names clash with nothing here, but keys.h is C)
const TInt KKeyTab = 9;
const TInt KKeyEnter = 13;
const TInt KKeyEscape = 27;
const TInt KKeyBackspace = 127;
const TInt KKeyUpArrow = 128;
const TInt KKeyDownArrow = 129;
const TInt KKeyLeftArrow = 130;
const TInt KKeyRightArrow = 131;
const TInt KKeyAlt = 132;
const TInt KKeyCtrl = 133;
const TInt KKeyShift = 134;
const TInt KKeyF1 = 135;                     // F1..F12 are consecutive
const TInt KKeyIns = 147;
const TInt KKeyDel = 148;
const TInt KKeyPgDn = 149;
const TInt KKeyPgUp = 150;
const TInt KKeyHome = 151;
const TInt KKeyEnd = 152;
const TInt KKeyPause = 255;
const TInt KKeyRocker = 254;
const TInt KKeyConsole = '`';                // toggleconsole in default.cfg

// 9500 rocker scan codes (measured with KeyTest, see the Rayman 9500 rocker fix)
const TInt KScanRockerUp = 0xac;
const TInt KScanRockerDown = 0xad;
const TInt KScanRockerLeft = 0xaa;
const TInt KScanRockerRight = 0xab;
const TInt KScanRockerMiddle = 0xae;

const TUint32 KWindowHandle = 9500;

static void Log(const char* aFmt, TInt a = 0, TInt b = 0, TInt c = 0, TInt d = 0)
	{
	TBuf8<160> buf;
	buf.Format(TPtrC8((const TUint8*)aFmt), a, b, c, d);
	DukeLog((const char*)buf.PtrZ());
	}

// ---------------------------------------------------------------------------
// State

// Window-server objects live in one heap struct: no global constructors to worry about
struct TEpocWin
	{
	RWsSession iWs;
	CWsScreenDevice* iScreen;
	CWindowGc* iGc;
	RWindowGroup iGroup;
	RWindow iWindow;
	TInt iGroupId;
	TRequestStatus iEventStatus;
#ifdef __WINS__
	CWsBitmap* iBitmap;                        // the emulator has no real framebuffer
#endif
	};
static TEpocWin* gWin;
static TBool gOpen;

static TUint8* gFb;                            // first pixel of the screen
static TInt gPitch;                            // bytes from one line to the next
static TInt gWidth;
static TInt gHeight;
static TInt gBpp;                              // 16 (RGB565) or 12 (0x0RGB)

static TUint16 gPalette[256];                  // 8-bit Quake colour -> screen pixel
static TUint32 gPalette2[256];                 // the same pixel twice (StretchRow8)
static TUint8 gKeyDown[256];                   // Quake key sent for each held scan code

static TBool gHasFocus = ETrue;               // from EEventFocusLost/Gained
static TInt gFocusCheck;                       // frames since the last direct check
static TUint gStartLow, gStartHigh;           // UniversalTime at the first clock call
static TBool gClockStarted;

// ---------------------------------------------------------------------------
// Framebuffer

#ifndef __WINS__
static TInt HalGet(HALData::TAttribute aAttr, TInt aIn)
	{
	TInt v = aIn;                              // display attributes take the mode number in
	if (HAL::Get(aAttr, v) != KErrNone)
		return -1;
	return v;
	}

static TBool FindFramebuffer()
	{
	const TInt mode = HalGet(HALData::EDisplayMode, 0);
	const TInt addr = HalGet(HALData::EDisplayMemoryAddress, mode);
	const TInt bpp = HalGet(HALData::EDisplayBitsPerPixel, mode);
	const TInt first = HalGet(HALData::EDisplayOffsetToFirstPixel, mode);
	const TInt pitch = HalGet(HALData::EDisplayOffsetBetweenLines, mode);
	const TInt w = HalGet(HALData::EDisplayXPixels, 0);
	const TInt h = HalGet(HALData::EDisplayYPixels, 0);
	Log("HAL display: mode %d, %dx%d, %d bpp\n", mode, w, h, bpp);
	Log("HAL display: memory 0x%08x, first pixel +%d, line %d bytes\n", addr, first, pitch);

	TScreenInfoV01 info;
	TPckg<TScreenInfoV01> infoPckg(info);
	UserSvr::ScreenInfo(infoPckg);
	Log("ScreenInfo: address 0x%08x (valid %d), %dx%d\n",
		(TInt)info.iScreenAddress, info.iScreenAddressValid, info.iScreenSize.iWidth, info.iScreenSize.iHeight);

	if (addr > 0 && (bpp == 16 || bpp == 12) && w > 0 && h > 0 && pitch >= w * 2)
		{
		gFb = (TUint8*)addr + (first > 0 ? first : 0);
		gPitch = pitch;
		gWidth = w;
		gHeight = h;
		gBpp = bpp;
		return ETrue;
		}
	if (info.iScreenAddressValid)
		{
		// the 9210 way: the 12-bit screen starts with a 16-entry palette
		gWidth = info.iScreenSize.iWidth;
		gHeight = info.iScreenSize.iHeight;
		gBpp = (bpp == 16) ? 16 : 12;
		gFb = (TUint8*)info.iScreenAddress + (gBpp == 12 ? 32 : 0);
		gPitch = gWidth * 2;
		return ETrue;
		}
	return EFalse;
	}
#endif

static void BuildWindowL()
	{
	TEpocWin& w = *gWin;
	User::LeaveIfError(w.iWs.Connect());
	w.iScreen = new (ELeave) CWsScreenDevice(w.iWs);
	User::LeaveIfError(w.iScreen->Construct());
	User::LeaveIfError(w.iScreen->CreateContext(w.iGc));

	w.iGroup = RWindowGroup(w.iWs);
	User::LeaveIfError(w.iGroup.Construct(KWindowHandle));
	w.iGroup.SetOrdinalPosition(0, ECoeWinPriorityAlwaysAtFront);
	w.iGroup.EnableReceiptOfFocus(ETrue);
	TBuf<32> name;                             // uid, caption, document name
	name.Append(0);
	name.Append(0);
	name.Append(0);
	name.Append(0);
	name.Append(_L("Duke"));
	name.Append(0);
	name.Append(0);
	w.iGroup.SetName(name);

	w.iWindow = RWindow(w.iWs);
	User::LeaveIfError(w.iWindow.Construct(w.iGroup, KWindowHandle));
	w.iWindow.SetBackgroundColor(KRgbBlack);
	w.iWindow.Activate();
	w.iWindow.SetSize(w.iScreen->SizeInPixels());
	w.iWindow.SetVisible(ETrue);
	w.iGroupId = w.iGroup.Identifier();

	const TDisplayMode dm = w.iScreen->DisplayMode();
	Log("Window server: %dx%d, display mode %d\n",
		w.iScreen->SizeInPixels().iWidth, w.iScreen->SizeInPixels().iHeight, dm);

#ifdef __WINS__
	gWidth = w.iScreen->SizeInPixels().iWidth;
	gHeight = w.iScreen->SizeInPixels().iHeight;
	gBpp = (dm == EColor4K) ? 12 : 16;
	w.iBitmap = new (ELeave) CWsBitmap(w.iWs);
	User::LeaveIfError(w.iBitmap->Create(TSize(gWidth, gHeight), gBpp == 12 ? EColor4K : EColor64K));
	gPitch = CFbsBitmap::ScanLineLength(gWidth, gBpp == 12 ? EColor4K : EColor64K);
#else
	if (!FindFramebuffer())
		User::Leave(KErrNotSupported);
#endif

	w.iEventStatus = KRequestPending;
	w.iWs.EventReady(&w.iEventStatus);
	}

extern "C" int EpocVidInit(void)
	{
	if (gOpen)
		return 0;
	EpocTimeMs();                              // start the clock
	gWin = new TEpocWin;
	if (!gWin)
		return KErrNoMemory;
	Mem::FillZ(gWin, sizeof(TEpocWin));
	TRAPD(err, BuildWindowL());
	if (err != KErrNone)
		{
		Log("EpocVidInit: failed %d\n", err);
		return err;
		}
	Log("EpocVidInit: %dx%d, %d bpp, pitch %d\n", gWidth, gHeight, gBpp, gPitch);
	gOpen = ETrue;
	return 0;
	}

extern "C" void EpocVidShutdown(void)
	{
	if (!gOpen)
		return;
	gOpen = EFalse;
	TEpocWin& w = *gWin;
	if (w.iEventStatus == KRequestPending)
		w.iWs.EventReadyCancel();
#ifdef __WINS__
	delete w.iBitmap;
	w.iBitmap = NULL;
#endif
	w.iWindow.Close();
	w.iGroup.Close();
	delete w.iGc;
	w.iGc = NULL;
	delete w.iScreen;
	w.iScreen = NULL;
	w.iWs.Close();
	delete gWin;
	gWin = NULL;
	}

extern "C" int EpocVidWidth(void)
	{
	return gWidth;
	}

extern "C" int EpocVidHeight(void)
	{
	return gHeight;
	}

extern "C" void EpocVidSetPalette(const unsigned char* aRgb)
	{
	for (TInt i = 0; i < 256; i++, aRgb += 3)
		{
		const TUint r = aRgb[0], g = aRgb[1], b = aRgb[2];
		if (gBpp == 16)
			gPalette[i] = TUint16(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
		else
			gPalette[i] = TUint16(((r & 0xf0) << 4) | (g & 0xf0) | (b >> 4));
		gPalette2[i] = gPalette[i] | (TUint32(gPalette[i]) << 16);
		}
	}

// ---------------------------------------------------------------------------
// Blit. The two row loops are Doomunicator's ARM routines; they copy 16-bit table
// entries without looking at them, so they serve RGB565 as they served 12-bit.

#ifndef __WINS__
// One row pixel-doubled: n4 = number of 4-pixel source words. Per source word four
// palette lookups (index pre-doubled by masking with 0x1fe), each colour written twice.
static void StretchRow(const TUint32* src, TUint32* dst, TInt n4, const TUint16* tab)
	{
	__asm__ __volatile__ (
		"mov r7, #0xff\n\t"
		"mov r7, r7, lsl #1\n\t"
		"1:\n\t"
		"ldr r4, [%0], #4\n\t"
		"and r12, r7, r4, lsl #1\n\t"
		"ldrh r5, [%3, r12]\n\t"
		"orr r5, r5, r5, lsl #16\n\t"
		"and r12, r7, r4, lsr #7\n\t"
		"ldrh r6, [%3, r12]\n\t"
		"orr r6, r6, r6, lsl #16\n\t"
		"stmia %1!, {r5, r6}\n\t"
		"and r12, r7, r4, lsr #15\n\t"
		"ldrh r5, [%3, r12]\n\t"
		"orr r5, r5, r5, lsl #16\n\t"
		"and r12, r7, r4, lsr #23\n\t"
		"ldrh r6, [%3, r12]\n\t"
		"orr r6, r6, r6, lsl #16\n\t"
		"stmia %1!, {r5, r6}\n\t"
		"subs %2, %2, #1\n\t"
		"bne 1b\n\t"
		: "+r" (src), "+r" (dst), "+r" (n4)
		: "r" (tab)
		: "r4", "r5", "r6", "r7", "r12", "cc", "memory");
	}

// Duke9500: StretchRow with gPalette2, whose entries already hold the pixel
// twice: per source pixel an AND and a load with a scaled index (no ORR), and
// 16-byte stores. n8 = number of 8-pixel groups.
static void StretchRow8(const TUint32* src, TUint32* dst, TInt n8, const TUint32* tab)
	{
	__asm__ __volatile__ (
		"1:\n\t"
		"ldr r7, [%0], #4\n\t"
		"and r4, r7, #0xff\n\t"
		"ldr r4, [%3, r4, lsl #2]\n\t"
		"and r5, r7, #0xff00\n\t"
		"ldr r5, [%3, r5, lsr #6]\n\t"
		"and r6, r7, #0xff0000\n\t"
		"ldr r6, [%3, r6, lsr #14]\n\t"
		"mov r7, r7, lsr #24\n\t"
		"ldr r7, [%3, r7, lsl #2]\n\t"
		"stmia %1!, {r4, r5, r6, r7}\n\t"
		"ldr r7, [%0], #4\n\t"
		"and r4, r7, #0xff\n\t"
		"ldr r4, [%3, r4, lsl #2]\n\t"
		"and r5, r7, #0xff00\n\t"
		"ldr r5, [%3, r5, lsr #6]\n\t"
		"and r6, r7, #0xff0000\n\t"
		"ldr r6, [%3, r6, lsr #14]\n\t"
		"mov r7, r7, lsr #24\n\t"
		"ldr r7, [%3, r7, lsl #2]\n\t"
		"stmia %1!, {r4, r5, r6, r7}\n\t"
		"subs %2, %2, #1\n\t"
		"bne 1b\n\t"
		: "+r" (src), "+r" (dst), "+r" (n8)
		: "r" (tab)
		: "r4", "r5", "r6", "r7", "cc", "memory");
	}

// One row 1:1, 8 pixels per pass: n8 = number of 8-pixel groups.
static void ConvertRow8(const TUint32* src, TUint32* dst, TInt n8, const TUint16* tab)
	{
	__asm__ __volatile__ (
		"mov r8, #0xff\n\t"
		"mov r8, r8, lsl #1\n\t"
		"1:\n\t"
		"ldmia %0!, {r4, r5}\n\t"
		"and r12, r8, r4, lsl #1\n\t"
		"ldrh r6, [%3, r12]\n\t"
		"and r12, r8, r4, lsr #7\n\t"
		"ldrh r12, [%3, r12]\n\t"
		"orr r6, r6, r12, lsl #16\n\t"
		"and r12, r8, r4, lsr #15\n\t"
		"ldrh r7, [%3, r12]\n\t"
		"and r12, r8, r4, lsr #23\n\t"
		"ldrh r12, [%3, r12]\n\t"
		"orr r7, r7, r12, lsl #16\n\t"
		"stmia %1!, {r6, r7}\n\t"
		"and r12, r8, r5, lsl #1\n\t"
		"ldrh r6, [%3, r12]\n\t"
		"and r12, r8, r5, lsr #7\n\t"
		"ldrh r12, [%3, r12]\n\t"
		"orr r6, r6, r12, lsl #16\n\t"
		"and r12, r8, r5, lsr #15\n\t"
		"ldrh r7, [%3, r12]\n\t"
		"and r12, r8, r5, lsr #23\n\t"
		"ldrh r12, [%3, r12]\n\t"
		"orr r7, r7, r12, lsl #16\n\t"
		"stmia %1!, {r6, r7}\n\t"
		"subs %2, %2, #1\n\t"
		"bne 1b\n\t"
		: "+r" (src), "+r" (dst), "+r" (n8)
		: "r" (tab)
		: "r4", "r5", "r6", "r7", "r8", "r12", "cc", "memory");
	}
#endif

static void ClearScreen(TUint8* aFb)
	{
	for (TInt y = 0; y < gHeight; y++)
		Mem::FillZ(aFb + y * gPitch, gWidth * 2);
	}

// Not in front (a call, an alarm, the task switcher): wait until we are, then clear
// whatever the other window left behind.
static void WaitForFocus()
	{
	TEpocWin& w = *gWin;
	Log("Lost the screen to window group %d\n", w.iWs.GetFocusWindowGroup());
	while (w.iWs.GetFocusWindowGroup() != w.iGroupId)
		{
		w.iGroup.SetOrdinalPosition(0, ECoeWinPriorityAlwaysAtFront);
		w.iWs.Flush();
		User::After(500000);
		}
	Log("Got the screen back\n");
#ifndef __WINS__
	ClearScreen(gFb);
#endif
	}

extern "C" void EpocVidBlit(const unsigned char* aSrc, int aW, int aH)
	{
	if (!gOpen)
		return;
	TEpocWin& win = *gWin;
	// Focus comes from the window server's focus events (EpocVidPollKey); asking it
	// directly is a round trip to another process, so that is only done every 32
	// frames as a safety net, or when an event said we lost the screen.
	if (!gHasFocus || ++gFocusCheck >= 32)
		{
		gFocusCheck = 0;
		q_where = (char*)"blit: focus check";
		if (win.iWs.GetFocusWindowGroup() != win.iGroupId)
			WaitForFocus();
		gHasFocus = ETrue;
		}
	q_where = (char*)"blit: pixels";

#ifdef __WINS__
	win.iBitmap->LockHeap();
	TUint8* fb = (TUint8*)win.iBitmap->DataAddress();
#else
	TUint8* fb = gFb;
#endif
	const TBool stretch = (aW * 2 == gWidth);
	const TInt h = aH < gHeight ? aH : gHeight;
	const TInt w = stretch ? aW : (aW < gWidth ? aW : gWidth);
	TUint8* line = fb + (stretch ? 0 : ((gWidth - w) / 2) * 2);
	const TUint16* tab = gPalette;

	for (TInt y = 0; y < h; y++, aSrc += aW, line += gPitch)
		{
#ifndef __WINS__
		if ((((TUint32)aSrc | (TUint32)line) & 3) == 0)
			{
			if (stretch && (w & 7) == 0)
				{
				StretchRow8((const TUint32*)aSrc, (TUint32*)line, w >> 3, gPalette2);
				continue;
				}
			if (stretch && (w & 3) == 0)
				{
				StretchRow((const TUint32*)aSrc, (TUint32*)line, w >> 2, tab);
				continue;
				}
			if (!stretch && (w & 7) == 0)
				{
				ConvertRow8((const TUint32*)aSrc, (TUint32*)line, w >> 3, tab);
				continue;
				}
			}
#endif
		TUint16* dp = (TUint16*)line;
		if (stretch)
			{
			for (TInt x = 0; x < w; x++)
				{
				const TUint16 c = tab[aSrc[x]];
				*dp++ = c;
				*dp++ = c;
				}
			}
		else
			{
			for (TInt x = 0; x < w; x++)
				*dp++ = tab[aSrc[x]];
			}
		}

#ifdef __WINS__
	win.iBitmap->UnlockHeap();
	const TRect rect(win.iWindow.Size());
	win.iGc->Activate(win.iWindow);
	win.iWindow.Invalidate(rect);
	win.iWindow.BeginRedraw(rect);
	win.iGc->BitBlt(TPoint(), win.iBitmap);
	win.iWindow.EndRedraw();
	win.iGc->Deactivate();
	win.iWs.Flush();
#endif
	}

// ---------------------------------------------------------------------------
// Keys

static TInt TranslateKey(TInt aScan, TUint aModifiers)
	{
	// Chr + top-row letters = F1..F12, as in Hannu's CDoom
	if (aModifiers & EModifierFunc)
		{
		switch (aScan)
			{
		case 'Q': return KKeyF1;
		case 'W': return KKeyF1 + 1;
		case 'E': return KKeyF1 + 2;
		case 'R': return KKeyF1 + 3;
		case 'T': return KKeyF1 + 4;
		case 'Y': return KKeyF1 + 5;
		case 'U': return KKeyF1 + 6;
		case 'I': return KKeyF1 + 7;
		case 'A': return KKeyF1 + 8;
		case 'S': return KKeyF1 + 9;
		case 'D': return KKeyF1 + 10;
		case 'F': return KKeyF1 + 11;
		case 'Z': return KKeyConsole;        // the 9500 has no ` key
		default: break;
			}
		}
	if (aScan >= 'A' && aScan <= 'Z')
		return aScan - 'A' + 'a';
	if (aScan >= '0' && aScan <= '9')
		return aScan;
	switch (aScan)
		{
	case EStdKeyLeftArrow: return KKeyLeftArrow;
	case EStdKeyRightArrow: return KKeyRightArrow;
	case EStdKeyUpArrow: return KKeyUpArrow;
	case EStdKeyDownArrow: return KKeyDownArrow;
	case EStdKeyEscape: return KKeyEscape;
	case EStdKeyEnter: return KKeyEnter;
	case EStdKeyNkpEnter: return KKeyEnter;
	case EStdKeyTab: return KKeyTab;
	case EStdKeyBackspace: return KKeyBackspace;
	case EStdKeyDelete: return KKeyDel;
	case EStdKeyInsert: return KKeyIns;
	case EStdKeyHome: return KKeyHome;
	case EStdKeyEnd: return KKeyEnd;
	case EStdKeyPageUp: return KKeyPgUp;
	case EStdKeyPageDown: return KKeyPgDn;
	case EStdKeyPause: return KKeyPause;
	case EStdKeySpace: return ' ';
	case EStdKeyLeftShift:
	case EStdKeyRightShift: return KKeyShift;
	case EStdKeyLeftCtrl:
	case EStdKeyRightCtrl: return KKeyCtrl;
	case EStdKeyLeftAlt:
	case EStdKeyRightAlt: return KKeyAlt;
	case EStdKeyComma: return ',';
	case EStdKeyFullStop: return '.';
	case EStdKeyForwardSlash: return '/';
	case EStdKeyBackSlash: return '\\';
	case EStdKeySemiColon: return ';';
	case EStdKeySingleQuote: return '\'';
	case EStdKeyHash: return '#';
	case EStdKeySquareBracketLeft: return '[';
	case EStdKeySquareBracketRight: return ']';
	case EStdKeyMinus: return '-';
	case EStdKeyEquals: return '=';
	case EStdKeyF1: return KKeyF1;
	case EStdKeyF2: return KKeyF1 + 1;
	case EStdKeyF3: return KKeyF1 + 2;
	case EStdKeyF4: return KKeyF1 + 3;
	case EStdKeyF5: return KKeyF1 + 4;
	case EStdKeyF6: return KKeyF1 + 5;
	case EStdKeyF7: return KKeyF1 + 6;
	case EStdKeyF8: return KKeyF1 + 7;
	case EStdKeyF9: return KKeyF1 + 8;
	case EStdKeyF10: return KKeyF1 + 9;
	case EStdKeyF11: return KKeyF1 + 10;
	case EStdKeyF12: return KKeyF1 + 11;
	// the 9500 rocker (measured with KeyTest): its own scan codes, arrow key codes
	case KScanRockerUp: return KKeyUpArrow;
	case KScanRockerDown: return KKeyDownArrow;
	case KScanRockerLeft: return KKeyLeftArrow;
	case KScanRockerRight: return KKeyRightArrow;
	case KScanRockerMiddle: return KKeyRocker; // fire in the game, Enter in menus (display_epoc.c)
	default: return 0;
		}
	}

// Chr toggles strafe: each tap sends Quake a press or a release of its strafe key (Alt).
// Chr + letter (F1..F12) must not flip it, so if another key went down while Chr was
// held, the release of Chr flips it back.
static TBool gStrafeOn;
static TBool gChrHeld;
static TBool gChrCombo;
static TInt gUnmappedLogged;

static TBool IsChr(TInt aScan)
	{
	return aScan == EStdKeyLeftFunc || aScan == EStdKeyRightFunc;
	}

static TInt ToggleStrafe(int* aDown, int* aKey)
	{
	gStrafeOn = !gStrafeOn;
	*aDown = gStrafeOn;
	*aKey = KKeyAlt;
	return 1;
	}

extern "C" int EpocVidPollKey(int* aDown, int* aKey)
	{
	if (!gOpen)
		return 0;
	TEpocWin& w = *gWin;
	while (w.iEventStatus != KRequestPending)
		{
		// take the completed request's signal too: left on the thread's semaphore,
		// they pile up and every later wait (User::After included) spins through them
		User::WaitForRequest(w.iEventStatus);
		TWsEvent event;
		w.iWs.GetEvent(event);
		w.iEventStatus = KRequestPending;
		w.iWs.EventReady(&w.iEventStatus);

		const TInt type = event.Type();
		if (type == EEventFocusLost)
			gHasFocus = EFalse;
		else if (type == EEventFocusGained)
			gHasFocus = ETrue;
		if (type != EEventKeyDown && type != EEventKeyUp)
			continue;
		const TInt scan = event.Key()->iScanCode & 0xff;
		if (IsChr(event.Key()->iScanCode))
			{
			if (type == EEventKeyDown)
				{
				gChrHeld = ETrue;
				gChrCombo = EFalse;
				return ToggleStrafe(aDown, aKey);
				}
			gChrHeld = EFalse;
			if (gChrCombo)
				return ToggleStrafe(aDown, aKey);   // it was Chr + letter: undo
			continue;
			}
		TInt key;
		if (type == EEventKeyDown)
			{
			if (gChrHeld)
				gChrCombo = ETrue;
			key = TranslateKey(event.Key()->iScanCode, event.Key()->iModifiers);
			gKeyDown[scan] = TUint8(key);
			if (!key && gUnmappedLogged < 32)
				{
				gUnmappedLogged++;
				Log("Key not mapped: scan code 0x%x, modifiers 0x%x\n",
					event.Key()->iScanCode, event.Key()->iModifiers);
				}
			}
		else
			{
			// release whatever the press sent, even if Chr was let go in between
			key = gKeyDown[scan];
			gKeyDown[scan] = 0;
			}
		if (!key)
			continue;
		*aDown = (type == EEventKeyDown);
		*aKey = key;
		return 1;
		}
	return 0;
	}

// ---------------------------------------------------------------------------
// Clock and memory

extern "C" unsigned long EpocTimeMs(void)
	{
	TTime now;
	now.UniversalTime();
	const TInt64 us = now.Int64();
	if (!gClockStarted)
		{
		gStartLow = us.Low();
		gStartHigh = us.High();
		gClockStarted = ETrue;
		}
	return (unsigned long)I64INT((us - TInt64(gStartHigh, gStartLow)) / TInt64(1000));
	}

extern "C" unsigned long EpocTimeUs(void)
	{
	TTime now;
	now.UniversalTime();
	return (unsigned long)now.Int64().Low();
	}

extern "C" void EpocSleepMs(int aMs)
	{
	User::After(aMs > 0 ? aMs * 1000 : 0);
	}

extern "C" int Debug_AvailMem(void)
	{
	TInt free = 0;
	HAL::Get(HALData::EMemoryRAMFree, free);
	return free;
	}

// ---------------------------------------------------------------------------
// Floating point errors
//
// The 9500 has no FPU: GCC's float helpers do the work in software, and they raise an
// exception for division by zero, overflow or an invalid operation (0/0) instead of
// quietly giving inf or NaN as a PC does. Unhandled, that kills the thread. Quake
// counts on the PC behaviour now and then, so the game thread takes these exceptions
// here and carries on with whatever result the helper produced.

static volatile TInt gFloatErrors;
static volatile TInt gFirstFloatError = -1;
static const char* gFirstFloatWhere;           // q_where at the first one
extern "C" char* q_where;                      // sys_epoc.c: the part of the frame running

// Duke9500: the crash report's stack. The handler runs on the game thread's stack, so the words
// above it include the return addresses of the calls that led to the fault. The first part is
// raw, and the rest is the words near the code: subtract "code ref" from one, add
// EpocCatchFloatErrors's address in duke9500.exe.map, and it says which function it is in.
static const TUint32* gStackStart;
const TInt KStackBytes = 0x14000;              // EPOCSTACKSIZE in the .mmp
const TUint32 KCodeRange = 0x200000;
const TInt KRawWords = 64;
const TInt KMaxCodeWords = 48;

static void LogStack()
	{
	TUint32 here = 0;
	const TUint32* p = &here;
	volatile TUint32 codeRef = (TUint32)&EpocCatchFloatErrors;  // or GCC folds ref - KCodeRange into a bad relocation
	const TUint32 ref = codeRef;
	Log("Stack: sp %x, top %x, code ref %x\n", (TInt)p, (TInt)gStackStart, (TInt)ref);
	if (!gStackStart || p >= gStackStart || (TInt)((TUint32)gStackStart - (TUint32)p) > KStackBytes)
		{
		Log("Stack: sp is outside the thread's stack\n");
		return;
		}
	const TUint32* q = p;
	TInt i;
	for (i = 0; i < KRawWords && q + 3 < gStackStart; i += 4, q += 4)
		Log("raw %x %x %x %x\n", q[0], q[1], q[2], q[3]);
	TUint32 found[4];
	TInt n = 0;
	TInt total = 0;
	for (q = p; q < gStackStart && total < KMaxCodeWords; q++)
		{
		const TUint32 v = *q;
		if ((v & 3) != 0 || v < ref - KCodeRange || v >= ref + KCodeRange)
			continue;
		found[n++] = v;
		total++;
		if (n == 4)
			{
			Log("code %x %x %x %x\n", found[0], found[1], found[2], found[3]);
			n = 0;
			}
		}
	for (i = 0; i < n; i++)
		Log("code %x\n", found[i]);
	}

// The same handler also sees memory faults and integer division by zero. Those can't
// be carried on from (the instruction would just fault again), so their type is
// written to the log and the thread panics DUKE-EXC <type> (TExcType in e32std.h:
// 1 integer divide by zero, 8 stack fault, 9 access violation, 11 alignment,
// 23 data abort, 24 code abort).
static void FloatErrorHandler(TExcType aType)
	{
	if (aType >= EExcFloatDenormal && aType <= EExcFloatUnderflow)
		{
		if (gFirstFloatError < 0)
			{
			gFirstFloatError = aType;
			gFirstFloatWhere = q_where;
			}
		gFloatErrors++;
		return;
		}
	Log("Exception %d in the game thread\n", aType);
	DukeLogCrashState();
	LogStack();
	User::Panic(_L("DUKE-EXC"), aType);
	}

extern "C" void EpocCatchFloatErrors(void)
	{
	TUint32 mark = 0;
	gStackStart = &mark;
	RThread thisThread;                        // EKA1: the handler belongs to an RThread
	const TInt err = thisThread.SetExceptionHandler(FloatErrorHandler,
		KExceptionFpe | KExceptionFault | KExceptionInteger);
	Log("EpocCatchFloatErrors: handler set (%d)\n", err);
	}

extern "C" void EpocLogFloatErrors(const char* aWhen)
	{
	DukeLog("Float errors ");
	DukeLog(aWhen);                           // Format's %s wants a descriptor, not char*
	Log(": %d (first type %d", gFloatErrors, gFirstFloatError);
	if (gFirstFloatWhere)
		{
		DukeLog(", in ");
		DukeLog(gFirstFloatWhere);
		}
	DukeLog(")\n");
	}

// ---------------------------------------------------------------------------
// Sampling profiler (-profile)
//
// A thread of higher priority wakes up every system tick and notes q_where, the
// part of the frame the game thread is in (WHERE() markers in the game code). Each
// distinct marker is a bucket; the report gives each bucket's share of the samples.
// It costs the game thread nothing but the marker stores, and works with the
// phone's coarse clock because it counts samples instead of timing things.

const TInt KMaxSpots = 64;
struct TProfileSpot
	{
	const char* iName;
	TInt iCount;
	};
static TProfileSpot gSpots[KMaxSpots];
static volatile TInt gSpotCount;
static volatile TInt gSamples;
static volatile TBool gProfileQuit;
static TBool gProfileOn;
static RThread gProfileThread;
static TUint gProfileStartMs;

static TInt ProfileThread(TAny*)
	{
	while (!gProfileQuit)
		{
		User::After(1);                        // until the next tick
		const char* where = q_where;
		TInt i;
		for (i = 0; i < gSpotCount; i++)
			{
			if (gSpots[i].iName == where)
				{
				gSpots[i].iCount++;
				break;
				}
			}
		if (i == gSpotCount && gSpotCount < KMaxSpots)
			{
			gSpots[i].iName = where;
			gSpots[i].iCount = 1;
			gSpotCount++;
			}
		gSamples++;
		}
	return 0;
	}

extern "C" void EpocProfileStart(void)
	{
	if (gProfileOn)
		return;
	gProfileQuit = EFalse;
	gSpotCount = 0;
	gSamples = 0;
	gProfileStartMs = EpocTimeMs();
	// no heap of its own needed: it allocates nothing
	if (gProfileThread.Create(_L("QuakeProfile"), ProfileThread, 0x1000, 0x1000, 0x1000, NULL) != KErrNone)
		{
		Log("Profiler: thread not created\n");
		return;
		}
	gProfileThread.SetPriority(EPriorityMuchMore);
	gProfileThread.Resume();
	gProfileOn = ETrue;
	Log("Profiler: on\n");
	}

// Writes the buckets, largest first, and starts counting again from zero.
extern "C" void EpocProfileReport(const char* aTitle)
	{
	if (!gProfileOn)
		return;
	const TInt samples = gSamples;
	const TInt ms = EpocTimeMs() - gProfileStartMs;
	DukeLog("Profile: ");
	DukeLog(aTitle);
	Log(": %d samples in %d ms\n", samples, ms);
	if (samples > 0)
		{
		// copy, then sort the copy (the thread keeps counting into gSpots)
		TProfileSpot spots[KMaxSpots];
		const TInt n = gSpotCount;
		TInt i, j;
		for (i = 0; i < n; i++)
			spots[i] = gSpots[i];
		for (i = 0; i < n; i++)
			for (j = i + 1; j < n; j++)
				if (spots[j].iCount > spots[i].iCount)
					{
					const TProfileSpot t = spots[i];
					spots[i] = spots[j];
					spots[j] = t;
					}
		for (i = 0; i < n; i++)
			{
			const TInt tenths = spots[i].iCount * 1000 / samples;
			Log("%3d.%d%%  ", tenths / 10, tenths % 10);
			DukeLog(spots[i].iName ? spots[i].iName : "(none)");
			DukeLog("\n");
			}
		}
	// start again
	for (TInt k = 0; k < gSpotCount; k++)
		gSpots[k].iCount = 0;
	gSamples = 0;
	gProfileStartMs = EpocTimeMs();
	}

extern "C" void EpocProfileStop(void)
	{
	if (!gProfileOn)
		return;
	gProfileQuit = ETrue;
	for (TInt i = 0; i < 20 && gProfileThread.ExitType() == EExitPending; i++)
		User::After(20000);
	if (gProfileThread.ExitType() == EExitPending)
		gProfileThread.Kill(0);
	gProfileThread.Close();
	gProfileOn = EFalse;
	}

// ---------------------------------------------------------------------------
// Priority (-highprio speed test)

extern "C" void EpocRaisePriority(void)
	{
	RProcess().SetPriority(EPriorityHigh);
	Log("Process priority raised to high (%d)\n", RProcess().Priority());
	}

// ---------------------------------------------------------------------------
// Directories (Quake makes its game folder for saves and config.cfg)

extern "C" int EpocMkDir(const char* aPath)
	{
	TFileName name;
	for (const char* p = aPath; *p && name.Length() < name.MaxLength() - 1; p++)
		name.Append(TChar(*p == '/' ? '\\' : (TUint8)*p));
	if (name.Length() && name[name.Length() - 1] != '\\')
		name.Append('\\');                     // MkDirAll wants a trailing backslash
	RFs fs;
	TInt err = fs.Connect();
	if (err != KErrNone)
		return err;
	err = fs.MkDirAll(name);
	fs.Close();
	return (err == KErrAlreadyExists) ? 0 : err;
	}
