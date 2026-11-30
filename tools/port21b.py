# port21b.py - one-off: sampletimer has no prototype in a header; game.c declares its own too.
P = 'Duke9500/premap.c'
s = open(P, encoding='latin-1', newline='').read()
i = s.index('#include')
s = s[:i] + 'void sampletimer(void);   /* Duke9500: display_epoc.c */\r\n\r\n' + s[i:]
open(P, 'w', encoding='latin-1', newline='').write(s)
