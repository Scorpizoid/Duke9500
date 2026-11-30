# port16.py - one-off: default keys as in Doom9500. Rockbox's table bound the D-pad for its own
# players (Up also opened, Down jumped, Enter fired). Alt, the strafe key, now reaches the game as
# Scroll Lock: Duke treats a held Alt as "macro keys", which with Chr's strafe toggle on would turn
# F-keys into chat macros, Chr+R (F4) into quit, and block the screen size keys.
import re

KEYS = [
    ('Move_Forward', 'Up', ''), ('Move_Backward', 'Down', ''),
    ('Turn_Left', 'Left', ''), ('Turn_Right', 'Right', ''),
    ('Strafe', 'ScrLck', ''), ('Fire', 'LCtrl', ''), ('Open', 'Space', ''),
    ('Run', 'LShift', ''), ('AutoRun', 'CapLck', ''),
    ('Jump', 'A', ''), ('Crouch', 'Z', ''),
    ('Look_Up', 'PgUp', ''), ('Look_Down', 'PgDn', ''),
    ('Look_Left', 'Insert', ''), ('Look_Right', 'Delete', ''),
    ('Strafe_Left', ',', ''), ('Strafe_Right', '.', ''),
    ('Aim_Up', 'Home', ''), ('Aim_Down', 'End', ''),
    ('Weapon_1', '1', ''), ('Weapon_2', '2', ''), ('Weapon_3', '3', ''),
    ('Weapon_4', '4', ''), ('Weapon_5', '5', ''), ('Weapon_6', '6', ''),
    ('Weapon_7', '7', ''), ('Weapon_8', '8', ''), ('Weapon_9', '9', ''),
    ('Weapon_10', '0', ''),
    ('Inventory', 'Enter', ''), ('Inventory_Left', '[', ''), ('Inventory_Right', ']', ''),
    ('Holo_Duke', 'H', ''), ('Jetpack', 'J', ''), ('NightVision', 'N', ''), ('MedKit', 'M', ''),
    ('TurnAround', '/', 'BakSpc'), ('SendMessage', 'T', ''), ('Map', 'Tab', ''),
    ('Shrink_Screen', '-', ''), ('Enlarge_Screen', '=', ''),
    ('Center_View', 'C', ''), ('Holster_Weapon', 'X', ''),
    ('Show_Opponents_Weapon', 'W', ''), ('Map_Follow_Mode', 'F', ''), ('See_Coop_View', 'K', ''),
    ('Mouse_Aiming', 'U', ''), ('Toggle_Crosshair', 'I', ''), ('Steroids', 'R', ''),
    ('Quick_Kick', 'Q', ''), ('Next_Weapon', "'", ''), ('Previous_Weapon', ';', ''),
    ('Hide_Weapon', 'S', ''), ('Auto_Aim', 'V', ''), ('Console', '`', ''),
]


def load(p):
    return open(p, encoding='latin-1', newline='').read()


def save(p, s):
    open(p, 'w', encoding='latin-1', newline='').write(s)


# every key name must be in keyboard.c's table, or it silently binds nothing
names = set(re.findall(r'\{\s*"([^"]+)",\s*sc_', load('Duke9500/keyboard.c')))
for _, a, b in KEYS:
    for k in (a, b):
        assert k == '' or k in names, k
used = [k for _, a, b in KEYS for k in (a, b) if k]
assert len(used) == len(set(used)), sorted(k for k in used if used.count(k) > 1)

P = 'Duke9500/_functio.h'
s = load(P)
m = re.search(r'(struct keyEntry\s+keydefaults\[\] = \{\r?\n)(.*?)(\s*\};)', s, re.S)
functions = re.findall(r'\{\s*"(\w+)"', m.group(2))
assert functions == [k[0] for k in KEYS], 'function list differs'
rows = ''.join('        {  %-24s %-9s %s  },\r\n' % ('"%s",' % f, '"%s",' % a, '"%s"' % b)
               for f, a, b in KEYS)
s = s[:m.start(2)] + rows.rstrip('\r\n') + s[m.end(2):]
save(P, s)

P = 'Duke9500/config.c'
s = load(P)
assert s.count('ud.auto_run = 1;') == 1
s = s.replace('ud.auto_run = 1;', 'ud.auto_run = 0;')
save(P, s)

P = 'Duke9500/display_epoc.c'
s = load(P)
old = 'case EPOC_K_ALT: return 0x38;       /* strafe */'
assert s.count(old) == 1
s = s.replace(old, 'case EPOC_K_ALT: return 0x46;       /* strafe, as Scroll Lock: game.c gives a held Alt other uses */')
save(P, s)
print('ok', len(KEYS))
