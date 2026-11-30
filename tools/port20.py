# port20.py - one-off: petran "bad relocation". GCC folded &EpocCatchFloatErrors - KCodeRange in
# LogStack into one address, outside the image. Read through a volatile, it stays a sum at run time.
P = 'Duke9500/epocsys.cpp'
s = open(P, encoding='latin-1', newline='').read()
old = 'const TUint32 ref = (TUint32)&EpocCatchFloatErrors;'
assert s.count(old) == 1
s = s.replace(old, 'volatile TUint32 codeRef = (TUint32)&EpocCatchFloatErrors;  // or GCC folds ref - KCodeRange into a bad relocation\n\tconst TUint32 ref = codeRef;')
open(P, 'w', encoding='latin-1', newline='').write(s)
print('ok')
