// DukeLaunch.cpp
// Launcher for Duke9500 on the Nokia 9500 / 9300 (Series 80 v2.0), after the NES9500
// and Doom9500 launchers. duke9500.exe is a plain .exe, not an application, so it
// can't sit on the Desk; this small application (caption "Duke9500", Duke's face icon)
// starts it at once and quits. Duke has its own menu, so there is no launcher screen.
// It stays, with Start and Exit, only if the game or its data can't be found, or the
// game can't be started.

#include <e32base.h>
#include <coecntrl.h>
#include <coemain.h>
#include <eikenv.h>
#include <eikappui.h>
#include <eikapp.h>
#include <eikdoc.h>
#include <eikon.hrh>
#include <f32file.h>

#include <Duke9500.rsg>
#include "DukeLaunch.hrh"

const TUid KUidDukeLaunchApp = { 0x01000A23 };   // must match UID3 in Duke9500.mmp

// ===========================================================================
// A black screen behind the alert, if there is one

class CDukeLaunchView : public CCoeControl
    {
public:
    void ConstructL(const TRect& aRect)
        {
        CreateWindowL();
        SetRect(aRect);
        ActivateL();
        }
private:
    void Draw(const TRect& /*aRect*/) const
        {
        CWindowGc& gc = SystemGc();
        gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
        gc.SetBrushColor(KRgbBlack);
        gc.Clear(Rect());
        }
    };

// ===========================================================================

class CDukeLaunchAppUi : public CEikAppUi
    {
public:
    void ConstructL();
    ~CDukeLaunchAppUi();
private:
    void HandleCommandL(TInt aCommand);
    static TInt StartCallBack(TAny* aSelf);
    TBool Exists(const TDesC& aPath);
    TBool FindGame(TFileName& aPath);
    TBool FindData();
    void LaunchGame(TBool aCheckData);
private:
    CDukeLaunchView* iView;
    CIdle* iIdle;
    };

void CDukeLaunchAppUi::ConstructL()
    {
    BaseConstructL();
    iView = new(ELeave) CDukeLaunchView;
    iView->ConstructL(ClientRect());
    AddToStackL(iView);
    // start the game once the application is fully up (exiting inside ConstructL
    // isn't allowed)
    iIdle = CIdle::NewL(CActive::EPriorityIdle);
    iIdle->Start(TCallBack(StartCallBack, this));
    }

CDukeLaunchAppUi::~CDukeLaunchAppUi()
    {
    delete iIdle;
    if (iView)
        {
        RemoveFromStack(iView);
        delete iView;
        }
    }

TInt CDukeLaunchAppUi::StartCallBack(TAny* aSelf)
    {
    ((CDukeLaunchAppUi*)aSelf)->LaunchGame(ETrue);
    return EFalse;   // once
    }

void CDukeLaunchAppUi::HandleCommandL(TInt aCommand)
    {
    switch (aCommand)
        {
    case EDukeLaunchCmdStart:
        // the user asked: start even if the check above found no GRP
        LaunchGame(EFalse);
        break;
    case EEikCmdExit:
        Exit();
        break;
    default:
        break;
        }
    }

TBool CDukeLaunchAppUi::Exists(const TDesC& aPath)
    {
    TEntry entry;
    return iCoeEnv->FsSession().Entry(aPath, entry) == KErrNone;
    }

// duke9500.exe: next to this application (where the .SIS installs it), then the
// usual places on the memory card and the phone
TBool CDukeLaunchAppUi::FindGame(TFileName& aPath)
    {
    TParsePtrC parse(Application()->AppFullName());

    aPath = parse.DriveAndPath();
    aPath.Append(_L("duke9500.exe"));
    if (Exists(aPath))
        return ETrue;
    aPath.Copy(_L("E:\\System\\Apps\\Duke9500\\duke9500.exe"));
    if (Exists(aPath))
        return ETrue;
    aPath.Copy(_L("C:\\System\\Apps\\Duke9500\\duke9500.exe"));
    if (Exists(aPath))
        return ETrue;
    aPath.Copy(_L("E:\\Duke3D\\duke9500.exe"));
    if (Exists(aPath))
        return ETrue;
    aPath.Copy(_L("C:\\Duke3D\\duke9500.exe"));
    return Exists(aPath);
    }

// Duke's data, as the game itself looks for it (sys_epoc.c): the first of E:, C: and D: with a
// Duke3D folder is the only one it uses, and that folder must hold a duke3d*.grp. Without it the
// game can only stop with an error.
TBool CDukeLaunchAppUi::FindData()
    {
    static const TText* const KFolders[] =
        { _S("E:\\Duke3D"), _S("C:\\Duke3D"), _S("D:\\Duke3D") };
    for (TInt i = 0; i < 3; i++)
        {
        const TPtrC folder(KFolders[i]);
        if (!Exists(folder))
            continue;
        TFileName pattern(folder);
        pattern.Append(_L("\\duke3d*.grp"));
        CDir* list = NULL;
        const TInt err = iCoeEnv->FsSession().GetDir(pattern, KEntryAttNormal, ESortNone, list);
        const TBool found = err == KErrNone && list && list->Count() > 0;
        delete list;
        return found;
        }
    return EFalse;
    }

void CDukeLaunchAppUi::LaunchGame(TBool aCheckData)
    {
    TFileName path;
    if (!FindGame(path))
        {
        iEikonEnv->AlertWin(_L("duke9500.exe not found"), _L("Reinstall Duke9500"));
        iView->DrawNow();
        return;
        }
    if (aCheckData && !FindData())
        {
        iEikonEnv->AlertWin(_L("Duke's data not found: copy duke3d.grp"),
            _L("to \\Duke3D\\ on the memory card or C:"));
        iView->DrawNow();
        return;
        }

    RProcess proc;
    const TInt err = proc.Create(path, KNullDesC);
    if (err == KErrNone)
        {
        proc.Resume();
        proc.Close();
        Exit();   // free the RAM; the game's window takes the screen
        return;
        }

    TBuf<64> msg;
    msg.Format(_L("Cannot start (error %d)"), err);
    iEikonEnv->AlertWin(msg, path);
    iView->DrawNow();
    }

// ===========================================================================

class CDukeLaunchDocument : public CEikDocument
    {
public:
    CDukeLaunchDocument(CEikApplication& aApp) : CEikDocument(aApp) {}
private:
    CEikAppUi* CreateAppUiL() { return new(ELeave) CDukeLaunchAppUi; }
    };

class CDukeLaunchApplication : public CEikApplication
    {
private:
    CApaDocument* CreateDocumentL() { return new(ELeave) CDukeLaunchDocument(*this); }
    TUid AppDllUid() const { return KUidDukeLaunchApp; }
    };

// ===========================================================================
// Polymorphic DLL entry points

EXPORT_C CApaApplication* NewApplication()
    {
    return new CDukeLaunchApplication;
    }

GLDEF_C TInt E32Dll(TDllReason /*aReason*/)
    {
    return KErrNone;
    }
