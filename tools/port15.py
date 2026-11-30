# port15.py - one-off: a crash in play only said "blit: pixels", the last marker set. Stages of the
# game loop now set q_where, and the crash handler writes the stack to dukelog.txt: raw words first,
# then the words that look like code addresses, to look up in duke9500.exe.map.
import re


def load(p):
    return open(p, encoding='latin-1', newline='').read()


def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)


def sub1(s, pattern, repl):
    s, n = re.subn(pattern, repl, s, flags=re.M)
    assert n == 1, pattern
    return s


# ---- game.c: markers
P = 'Duke9500/game.c'
s = load(P)

first = s.index('#include "types.h"')
s = s[:first] + ('extern char *q_where;   /* Duke9500: where a crash report says the game was */\n'
                 '#define WHERE(t) (q_where = (t))\n\n') + s[first:]

s = sub1(s, r'^        drawrooms\(cposx,cposy,cposz,cang,choriz,sect\);(\r?\n)'
            r'        animatesprites\(cposx,cposy,cang,smoothratio\);\r?\n'
            r'        drawmasks\(\);',
         lambda m: ('        WHERE("drawrooms");' + m.group(1) +
                    '        drawrooms(cposx,cposy,cposz,cang,choriz,sect);' + m.group(1) +
                    '        WHERE("animatesprites");' + m.group(1) +
                    '        animatesprites(cposx,cposy,cang,smoothratio);' + m.group(1) +
                    '        WHERE("drawmasks");' + m.group(1) +
                    '        drawmasks();' + m.group(1) +
                    '        WHERE("after drawmasks");'))

s = sub1(s, r'^            displayrest\(j\);',
         lambda m: '            WHERE("displayrest");\n            displayrest(j);')

for name in ('movefta', 'moveweapons', 'movetransports', 'moveplayers', 'movefallers',
             'moveexplosions', 'moveactors', 'moveeffectors', 'movestandables',
             'doanimations', 'movefx'):
    s = sub1(s, r'^        ' + name + r'\(\);',
             lambda m, name=name: '        WHERE("' + name + '");\n        ' + name + '();')

s = sub1(s, r'^            processinput\(i\);(\r?\n)            checksectors\(i\);',
         lambda m: ('            WHERE("processinput");' + m.group(1) +
                    '            processinput(i);' + m.group(1) +
                    '            WHERE("checksectors");' + m.group(1) +
                    '            checksectors(i);'))

s = sub1(s, r'^        cheatkeys\(i\);',
         lambda m: '        WHERE("cheatkeys");\n        cheatkeys(i);')

s = sub1(s, r'^    fakedomovethingscorrect\(\);(\r?\n)(\r?\n)    if\( \(everyothertime&1\) == 0\)',
         lambda m: ('    WHERE("end of domovethings");' + m.group(1) +
                    '    fakedomovethingscorrect();' + m.group(1) + m.group(2) +
                    '    if( (everyothertime&1) == 0)'))
save(P, s)

# ---- tiles.c: a tile being loaded
P = 'Duke9500/tiles.c'
s = load(P)
s = sub1(s, r'^void loadtile\(short tilenume\)(\r?\n)\{(\r?\n)    uint8_t  \*ptr;(\r?\n)    int32_t i, tileFilesize;',
         lambda m: ('extern char *q_where;' + m.group(1) + m.group(1) +
                    'void loadtile(short tilenume)' + m.group(1) + '{' + m.group(2) +
                    '    uint8_t  *ptr;' + m.group(3) +
                    '    int32_t i, tileFilesize;' + m.group(3) +
                    '    char *where = q_where;'))
s = sub1(s, r'^    tileFilesize = tiles\[tilenume\]\.dim\.width \* tiles\[tilenume\]\.dim\.height;(\r?\n)(\s*\r?\n)    if \(tileFilesize <= 0\)(\r?\n)        return;',
         lambda m: ('    tileFilesize = tiles[tilenume].dim.width * tiles[tilenume].dim.height;' + m.group(1) +
                    m.group(2) +
                    '    if (tileFilesize <= 0)' + m.group(3) +
                    '        return;' + m.group(3) + m.group(3) +
                    '    q_where = "loadtile";'))
s = sub1(s, r'^    artfilplc = tilefileoffs\[tilenume\]\+tileFilesize;',
         lambda m: '    artfilplc = tilefileoffs[tilenume]+tileFilesize;\r\n    q_where = where;')
save(P, s)

# ---- epocsys.cpp: the stack in the crash report
P = 'Duke9500/epocsys.cpp'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'

dump = r'''// Duke9500: the crash report's stack. The handler runs on the game thread's stack, so the words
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
	const TUint32 ref = (TUint32)&EpocCatchFloatErrors;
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

'''.replace('\n', nl)

anchor = '// The same handler also sees memory faults and integer division by zero.'
assert s.count(anchor) == 1
s = s.replace(anchor, dump + anchor)

old = '	DukeLogCrashState();' + nl + '	User::Panic(_L("QUAKE-EXC"), aType);'
assert s.count(old) == 1
s = s.replace(old, '	DukeLogCrashState();' + nl + '	LogStack();' + nl + '	User::Panic(_L("DUKE-EXC"), aType);')
assert s.count('thread panics QUAKE-EXC') == 1
s = s.replace('thread panics QUAKE-EXC', 'thread panics DUKE-EXC')

old = '	RThread thisThread;                        // EKA1: the handler belongs to an RThread' + nl
assert s.count(old) == 1
s = s.replace(old, '	TUint32 mark = 0;' + nl + '	gStackStart = &mark;' + nl + old)
save(P, s)
print('ok')
