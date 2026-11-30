# port21.py - one-off: the freeze after choosing a skill. premap.c spins until the skill sound's
# lock drops, which on DOS an interrupt did. Here finished voices wait for FX_Service, so the loop
# has to run it: sampletimer does.
P = 'Duke9500/premap.c'
s = open(P, encoding='latin-1', newline='').read()
old = 'while(Sound[globalskillsound].lock>=200) ;'
assert s.count(old) == 1
s = s.replace(old, 'while(Sound[globalskillsound].lock>=200) sampletimer(); /* Duke9500: fx_epoc.c needs it */')
open(P, 'w', encoding='latin-1', newline='').write(s)
print('ok')
