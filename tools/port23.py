# port23.py - one-off: the launcher app, made from Quake9500's, and the package that installs it.
import os
import re

SRC = '../Quake9500/Launcher/'
DST = 'Launcher/'


def load(p):
    return open(p, encoding='latin-1', newline='').read()


def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)


def duke(s):
    s = s.replace('QuakeLaunch', 'DukeLaunch').replace('QUAKELAUNCH', 'DUKELAUNCH')
    s = s.replace('quakelaunch', 'dukelaunch')
    s = s.replace('Quake9500', 'Duke9500').replace('quake9500', 'duke9500')
    s = s.replace('0x01000A1C', '0x01000A23').replace('QKLN', 'DKLN')
    s = s.replace('Q logo', "Duke's face").replace('Quake has its own', 'Duke has its own').replace("or Quake's data", "or Duke's data")
    return s


for src, dst in (('Quake9500.mmp', 'Duke9500.mmp'), ('Quake9500.rss', 'Duke9500.rss'),
                 ('Quake9500Aif.rss', 'Duke9500Aif.rss'), ('QuakeLaunch.hrh', 'DukeLaunch.hrh'),
                 ('QuakeLaunch.cpp', 'DukeLaunch.cpp'), ('bld.inf', 'bld.inf')):
    save(DST + dst, duke(load(SRC + src)))

P = DST + 'DukeLaunch.cpp'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'


def rep(old, new):
    global s
    old = old.replace('\n', nl)
    new = new.replace('\n', nl)
    assert s.count(old) == 1, old
    s = s.replace(old, new)


rep('''    aPath.Copy(_L("E:\\\\Quake\\\\duke9500.exe"));
    if (Exists(aPath))
        return ETrue;
    aPath.Copy(_L("C:\\\\Quake\\\\duke9500.exe"));
    return Exists(aPath);
''', '''    aPath.Copy(_L("E:\\\\Duke3D\\\\duke9500.exe"));
    if (Exists(aPath))
        return ETrue;
    aPath.Copy(_L("C:\\\\Duke3D\\\\duke9500.exe"));
    return Exists(aPath);
''')
rep('''// Quake's data, in the folders the game itself searches (sys_epoc.c: E:, C:, D:).
// Without it the game can only stop with an error.
TBool CDukeLaunchAppUi::FindData()
    {
    return Exists(_L("E:\\\\Quake\\\\id1\\\\pak0.pak"))
        || Exists(_L("C:\\\\Quake\\\\id1\\\\pak0.pak"))
        || Exists(_L("D:\\\\Quake\\\\id1\\\\pak0.pak"));
    }
''', '''// Duke's data, as the game itself looks for it (sys_epoc.c): the first of E:, C: and D: with a
// Duke3D folder is the only one it uses, and that folder must hold a duke3d*.grp. Without it the
// game can only stop with an error.
TBool CDukeLaunchAppUi::FindData()
    {
    static const TText* const KFolders[] =
        { _S("E:\\\\Duke3D"), _S("C:\\\\Duke3D"), _S("D:\\\\Duke3D") };
    for (TInt i = 0; i < 3; i++)
        {
        const TPtrC folder(KFolders[i]);
        if (!Exists(folder))
            continue;
        TFileName pattern(folder);
        pattern.Append(_L("\\\\duke3d*.grp"));
        CDir* list = NULL;
        const TInt err = iCoeEnv->FsSession().GetDir(pattern, KEntryAttNormal, ESortNone, list);
        const TBool found = err == KErrNone && list && list->Count() > 0;
        delete list;
        return found;
        }
    return EFalse;
    }
''')
rep('''        iEikonEnv->AlertWin(_L("Quake's data not found: copy pak0.pak"),
            _L("to \\\\Quake\\\\id1\\\\ on the memory card or C:"));
''', '''        iEikonEnv->AlertWin(_L("Duke's data not found: copy duke3d.grp"),
            _L("to \\\\Duke3D\\\\ on the memory card or C:"));
''')
rep('''        // the user asked: start even without the data in the usual places
        // (quakeargs.txt may give the game a -basedir)
''', '''        // the user asked: start even if the check above found no GRP
''')
assert 'uake' not in s.replace('Quake9500', ''), 'left over'
save(P, s)

for name in ('Duke9500.mmp', 'Duke9500.rss', 'Duke9500Aif.rss', 'DukeLaunch.hrh', 'bld.inf'):
    t = load(DST + name)
    assert 'uake' not in t and 'UAKE' not in t, name

# ---- the package
P = 'Duke9500/epoc/Duke9500.pkg.txt'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'
head = (('; Duke9500.pkg - SIS package for the Nokia 9500 / 9300 (Series 80 v2.0)\n'
         '; Installs the launcher app (caption "Duke9500", Duke\'s face on the Desk) and the game\n'
         '; (duke9500.exe, next to the launcher, which looks there first and starts it).\n'
         ';\n'
         '; Build both projects first (on the VM):\n'
         ';   \\Duke9500\\Duke9500\\epoc:  bldmake bldfiles, abld build armi urel duke9500  (o2, then again)\n'
         ';   \\Duke9500\\Launcher:        bldmake bldfiles, abld build armi urel\n'
         '; then, from this folder:  makesis Duke9500.pkg\n').replace('\n', nl))
i = s.index('; This .txt is the editable master.')
s = head + ';' + nl + s[i:]
line = next(l for l in s.split(nl) if 'duke9500.exe" - ' in l)
base = '"\\Symbian\\7.0s\\S80_DP2_0_SDK\\epoc32\\'
inst = '"!:\\System\\Apps\\Duke9500\\'
launcher = nl.join(['; Launcher application',
                    base + 'release\\armi\\urel\\Duke9500.app" - ' + inst + 'Duke9500.app"',
                    base + 'data\\z\\system\\apps\\Duke9500\\Duke9500.rsc" - ' + inst + 'Duke9500.rsc"',
                    base + 'data\\z\\system\\apps\\Duke9500\\Duke9500.aif" - ' + inst + 'Duke9500.aif"',
                    ';', '; The game', line])
s = s.replace(line, launcher)
save(P, s)
# the real .pkg: UTF-16LE with a BOM and CRLF, like the other projects
text = re.sub(r'\r*\n', '\r\n', s)
open('Duke9500/epoc/Duke9500.pkg', 'wb').write(b'\xff\xfe' + text.encode('utf-16-le'))

P = 'readme.txt'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'
old = (('memory card, or C:\\Duke3D\\. Install duke9500.SIS. There is no launcher yet, so start\n'
        '  \\System\\Apps\\Duke9500\\duke9500.exe from a file manager.\n').replace('\n', nl))
assert s.count(old) == 1
s = s.replace(old, ('memory card, C:\\Duke3D\\ or D:\\Duke3D\\ (the first of these folders to exist is the one used).\n'
                    '  Install duke9500.SIS and start Duke9500 from the Desk.\n').replace('\n', nl))
old = 'on a software FM synth (midi_epoc.c). No launcher yet.'
assert s.count(old) == 1
s = s.replace(old, ('on a software FM synth (midi_epoc.c). The launcher is in Launcher\\: Duke9500.app, the Desk icon.\n'
                    'It starts duke9500.exe and quits; if the game or a GRP can\'t be found it says so, with Start and\n'
                    'Exit. Its icons come from make_icons.py, from the GRP\'s own art.').replace('\n', nl))
save(P, s)
print('ok')
