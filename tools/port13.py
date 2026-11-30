# port13.py - one-off: Rockbox's getGameDir ignored setGameDir and gave /.rockbox/duke3d, so the
# GRP scan's opendir failed and readdir(NULL) faulted (QUAKE-EXC 12 at start-up on the phone).
def patch(path, pairs):
    s = open(path, encoding='latin-1', newline='').read()
    for old, new in pairs:
        if old not in s:
            old = old.replace('\n', '\r\n')
            new = new.replace('\n', '\r\n')
        assert s.count(old) == 1, old
        s = s.replace(old, new)
    open(path, 'w', encoding='latin-1', newline='').write(s)

patch('Duke9500/filesystem.c', [(
    '    //return game_dir;\n    return "/.rockbox/duke3d";\n',
    '    return game_dir;\n')])
patch('Duke9500/game.c', [(
    '    dir = opendir(directoryToScan);\n\n    while ((dirEntry = readdir(dir)) != NULL)\n',
    '    dir = opendir(directoryToScan);\n    if (dir == NULL)\n    {\n'
    '        printf("Could not open that directory.\\n");\n        return;\n    }\n\n'
    '    while ((dirEntry = readdir(dir)) != NULL)\n'),
   ('                sprintf(groupfilefullpath,"%s%s",directoryToScan,dirEntry->d_name);\n                return;\n            }\n\n    }\n}\n',
    '                sprintf(groupfilefullpath,"%s%s",directoryToScan,dirEntry->d_name);\n                closedir(dir);\n                return;\n            }\n\n    }\n    closedir(dir);\n}\n')])
print('ok')
