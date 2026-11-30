# port24.py - one-off: what Ken Silverman's BUILDLIC.TXT asks of a release. Modified engine files
# carry its notice (comments only, so the code is unchanged), the readme carries the notice and the
# terms, and the SIS installs the readme and both licences, in case it is passed on alone.
import re

NOTICE = ('/*\n'
          ' * "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman\n'
          ' * Ken Silverman\'s official web site: "http://www.advsys.net/ken"\n'
          ' * See the included license file "BUILDLIC.TXT" for license info.\n'
          ' * This file has been modified from Ken Silverman\'s original release\n'
          ' */\n')
MODIFIED = '/* This file has been modified from Ken Silverman\'s original release */\n'


def load(p):
    return open(p, encoding='latin-1', newline='').read()


def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)


def top(p, text):
    s = load(p)
    assert 'modified from Ken Silverman' not in s, p
    nl = '\r\n' if '\r\n' in s else '\n'
    save(p, text.replace('\n', nl) + s)


for name in ('filesystem.c', 'tiles.c', 'platform.h', 'display_epoc.c'):
    top('Duke9500/' + name, NOTICE)
top('Duke9500/draw.h', MODIFIED)

# ---- the readme
s = load('readme.txt')
old = s[s.index('  The game code is free software'):s.index('  The game\'s data (duke3d.grp)')]
s = s.replace(old, '''  The game code is free software under the GNU General Public License, version 2 (see
  COPYING). The Build engine has Ken Silverman's own licence (see BUILDLIC.TXT):

  // "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman
  // Ken Silverman's official web site: "http://www.advsys.net/ken"
  // See the included license file "BUILDLIC.TXT" for license info.

  Under that licence Duke9500 may be passed on only over the internet and completely free of
  charge, with both licence files. If you pass the SIS on, pass this source on with it.
''')
save('readme.txt', s)

# ---- the package: same exe, three more files
P = 'Duke9500/epoc/Duke9500.pkg.txt'
s = load(P)
nl = '\r\n' if '\r\n' in s else '\n'
assert 'BUILDLIC' not in s
s = s.rstrip('\r\n') + nl + nl.join([
    ';',
    '; The readme and the licences, which must go with every copy',
    '"..\\..\\readme.txt" - "!:\\System\\Apps\\Duke9500\\readme.txt"',
    '"..\\..\\COPYING" - "!:\\System\\Apps\\Duke9500\\COPYING"',
    '"..\\..\\BUILDLIC.TXT" - "!:\\System\\Apps\\Duke9500\\BUILDLIC.TXT"',
]) + nl
save(P, s)
# the real .pkg: UTF-16LE with a BOM and CRLF, like the other projects
text = re.sub(r'\r*\n', '\r\n', s)
open('Duke9500/epoc/Duke9500.pkg', 'wb').write(b'\xff\xfe' + text.encode('utf-16-le'))
print('ok')
