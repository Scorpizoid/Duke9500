# port18.py - one-off: Quit left a black screen. A Plutonium GRP shows the TEN advert at exit and
# waits for a key, but it was invisible: the screen is 16-bit, so a palette change shows nothing
# until the next blit, and the fade's last blit is at full black. palto now blits, which shows
# every fade, and Plutonium skips the advert at exit.
P = 'Duke9500/menues.c'
s = open(P, encoding='latin-1', newline='').read()
old = 'setbrightness(ud.brightness>>2,temparray);'
assert s.count(old) == 1
s = s.replace(old, old + '\r\n    _updateScreenRect(0,0,xdim,ydim); /* Duke9500: the palette shows only in a blit */')
open(P, 'w', encoding='latin-1', newline='').write(s)

P = 'Duke9500/game.c'
s = open(P, encoding='latin-1', newline='').read()
old = "if( *t != 0 && *(t+1) != 'V' && *(t+1) != 'Y' && true)"
assert s.count(old) == 1
s = s.replace(old, "if( *t != 0 && *(t+1) != 'V' && *(t+1) != 'Y' && !PLUTOPAK) /* Duke9500: no TEN advert at exit */")
open(P, 'w', encoding='latin-1', newline='').write(s)
print('ok')
