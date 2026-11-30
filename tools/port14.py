# port14.py - one-off: with game_dir set, CON includes got the folder twice, and a file asked for
# from the GRP alone got the folder at all, which the GRP's bare names never match. Also LOGF lines
# end in a newline now, and FixFilePath no longer calls drive-letter paths "not absolute".
import re
BS = chr(92)
NL = BS + 'n'

def load(p):
    return open(p, encoding='latin-1', newline='').read()

def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)

s = load('Duke9500/filesystem.c')
old = re.compile(r'(    else\r?\n    \{\r?\n)        sprintf\(fullfilename, "%s/%s", game_dir, filename\);')
s, n = old.subn(lambda m: m.group(1) + '        strcpy(fullfilename, filename);', s)
assert n == 1
s, n = re.subn(r'LOGF\("([^"]*)"', lambda m: 'LOGF("' + m.group(1) + NL + '"', s)
print('filesystem LOGF', n)
save('Duke9500/filesystem.c', s)

s = load('Duke9500/gamedef.c')
old = 'sprintf(includedconfile, "%s/%s", getGameDir(), tempbuf);'
assert s.count(old) == 1
s = s.replace(old, 'strcpy(includedconfile, (char *)tempbuf);')
s, n = re.subn(r'LOGF\("([^"]*)"', lambda m: 'LOGF("' + m.group(1) + NL + '"', s)
print('gamedef LOGF', n)
save('Duke9500/gamedef.c', s)

s = load('Duke9500/global.c')
s, n = re.subn(r'    if\(filename\[0\] != \'/\'\)\r?\n        LOGF\("%s is not absolute", filename\);\r?\n', '', s)
assert n == 1
save('Duke9500/global.c', s)
print('ok')
