# port12.py - one-off: at -O2, GCC 2.9 stops in computergetinput (the bot's input) with "insn does
# not satisfy its constraints" on r0 = r0*r0: ARM's mul can't use one register that way. The bot's
# squares, the only ones in the function, now go through a function that isn't inlined at -O2.
P = 'Duke9500/player.c'
s = open(P, encoding='latin-1', newline='').read()

start = s.index('void computergetinput(int32_t snum, input *syn)')
body = s[start:]

for old, new, count in (
    ('(sprite[ps[i].i].x-x1)*(sprite[ps[i].i].x-x1)+(sprite[ps[i].i].y-y1)*(sprite[ps[i].i].y-y1)',
     'botdistsq(sprite[ps[i].i].x-x1,sprite[ps[i].i].y-y1)', 1),
    ('(x3-x1)*(x3-x1)+(y3-y1)*(y3-y1)', 'botdistsq(x3-x1,y3-y1)', 1),
    ('(x2-x1)*(x2-x1)+(y2-y1)*(y2-y1)', 'botdistsq(x2-x1,y2-y1)', 3),
    ('ksqrt(dx*dx+dy*dy)', 'ksqrt(botdistsq(dx,dy))', 2)):
    assert body.count(old) == count, old
    body = body.replace(old, new)

helper = ('/* Duke9500: not inlined. Written out in computergetinput, a square stops GCC 2.9 at -O2 with\r\n'
          '   "insn does not satisfy its constraints". */\r\n'
          'static int32_t botdistsq(int32_t dx, int32_t dy)\r\n{\r\n    return dx*dx+dy*dy;\r\n}\r\n\r\n')
s = s[:start] + helper + body
open(P, 'w', encoding='latin-1', newline='').write(s)
print('ok')
