"""Heuristic C89 checker: reports declarations that follow statements in a block,
and C99 'for (int ...' loops. Usage: c89check.py dir file1.c file2.c ..."""
import re, sys, os

TYPEKW = {'int','char','float','double','void','unsigned','signed','short','long',
          'struct','union','enum','const','static','register','volatile','extern','typedef','auto'}
CTRL = {'if','for','while','switch','do','else','return','break','continue','goto','case','default'}

def strip(src):
    out = []
    i = 0; n = len(src)
    while i < n:
        c = src[i]
        if src.startswith('/*', i):
            j = src.find('*/', i + 2); j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', src[i:j])); i = j
        elif src.startswith('//', i):
            j = src.find('\n', i); j = n if j < 0 else j
            out.append(' ' * (j - i)); i = j
        elif c in '"\'':
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == '\\' else 1
            out.append(c + 'x' * 0 + ' ' * (j - i - 1) + c); i = j + 1
        else:
            out.append(c); i += 1
    s = ''.join(out)
    # drop preprocessor lines and the branches that are not compiled (keep line count)
    lines = s.split('\n')
    cont = False
    stack = []          # (active_before, this_branch_active)
    def cond(d):
        d = d.strip()
        m = re.match(r'#\s*(ifdef|ifndef|if)\s+(.*)', d)
        kw, e = m.group(1), m.group(2).strip()
        false_names = {'QUAKE2', 'GLQUAKE', 'SDL', '_WIN32', 'PARANOID', 'USE_PQ_OPT3', 'GLTEST', 'PASSAGES', '__sun__', 'WINS', '__WINS__', '_MSC_VER'}
        if kw == 'ifdef': return e.split()[0] not in false_names
        if kw == 'ifndef': return e.split()[0] not in {'USE_PQ_OPT', 'USE_PQ_OPT1', 'USE_PQ_OPT2', 'USE_PQ_OPT4', 'USE_PQ_OPT5', 'FIXEDPOINT_OPT', 'QUAKE_GAME', '__SYMBIAN32__', 'M_PI'}
        if e in ('0', 'id386'): return False
        if e in ('1', '!id386'): return True
        return True
    for k, l in enumerate(lines):
        st = l.strip()
        active = all(a for _, a in stack)
        if cont or st.startswith('#'):
            if not cont:
                if re.match(r'#\s*if', st):
                    stack.append((active, cond(st)))
                elif re.match(r'#\s*(else|elif)', st) and stack:
                    stack[-1] = (stack[-1][0], not stack[-1][1])
                elif re.match(r'#\s*endif', st) and stack:
                    stack.pop()
            cont = l.rstrip().endswith('\\')
            lines[k] = ''
        elif not active:
            lines[k] = ''
    return '\n'.join(lines)

def tokens(s):
    for m in re.finditer(r'[A-Za-z_]\w*|\d[\w.]*|"[^"]*"|\'[^\']*\'|->|\+\+|--|[{}();,=*\[\]:?]|\S', s):
        yield m.group(0), s.count('\n', 0, m.start()) + 1

def typedefs(dirpath):
    names = set()
    for f in os.listdir(dirpath):
        if f.endswith(('.h', '.c')):
            s = strip(open(os.path.join(dirpath, f), errors='replace').read())
            for m in re.finditer(r'\btypedef\b[^;{]*?(\{)?', s):
                # find end of typedef statement
                i = m.start(); depth = 0; j = i
                while j < len(s):
                    if s[j] == '{': depth += 1
                    elif s[j] == '}': depth -= 1
                    elif s[j] == ';' and depth == 0: break
                    j += 1
                stmt = s[i:j]
                tail = re.sub(r'\{.*\}', ' ', stmt, flags=re.S)
                ids = re.findall(r'[A-Za-z_]\w*', tail)
                fp = re.search(r'\(\s*\*\s*([A-Za-z_]\w*)\s*\)', tail)
                if fp: names.add(fp.group(1))
                elif ids: names.add(ids[-1] if not re.search(r'\[', tail) else re.findall(r'([A-Za-z_]\w*)\s*\[', tail)[-1])
    names |= {'size_t','FILE','va_list','jmp_buf','byte','qboolean','vec3_t','vec_t','fixed16_t','fixed8_t','int16_t','int32_t','uint8_t','uint16_t','uint32_t','TInt','TUint'}
    return names

def check(path, tnames):
    s = strip(open(path, errors='replace').read())
    toks = list(tokens(s))
    probs = []
    stack = []  # per block: stmt_seen
    i = 0; n = len(toks)
    item_start = True
    paren = 0
    def is_decl(k):
        t = toks[k][0]
        if t in TYPEKW: return True
        if t in tnames and k + 1 < n:
            nt = toks[k + 1][0]
            return nt == '*' or re.match(r'[A-Za-z_]', nt) is not None
        return False
    while i < n:
        t, line = toks[i]
        if not stack:
            if t == '{':
                stack.append(False); item_start = True
            i += 1; continue
        if item_start and paren == 0:
            if t == '}':
                stack.pop(); i += 1; item_start = True; continue
            if t == '{':
                stack[-1] = True; stack.append(False); i += 1; continue
            if t == ';':
                i += 1; continue
            # label?
            if re.match(r'[A-Za-z_]\w*$', t) and i + 1 < n and toks[i + 1][0] == ':' and t not in CTRL:
                i += 2; continue
            if t not in CTRL and is_decl(i):
                if stack[-1]:
                    probs.append((line, 'declaration after statement'))
                # skip to ';' at depth, jumping over initializer braces
                d = 0
                while i < n:
                    tt = toks[i][0]
                    if tt in '({[': d += 1
                    elif tt in ')}]': d -= 1
                    elif tt == ';' and d == 0: break
                    i += 1
                i += 1; continue
            stack[-1] = True
            item_start = False
            if t == 'for' and i + 2 < n and toks[i + 1][0] == '(' and is_decl(i + 2):
                probs.append((line, 'declaration in for()'))
        # inside a statement
        if t == '(': paren += 1
        elif t == ')': paren -= 1
        elif paren == 0:
            if t == ';': item_start = True
            elif t == '{':
                stack.append(False); item_start = True
            elif t == '}':
                stack.pop(); item_start = True
            elif t in ('else', 'do') or (t == ':' and False):
                pass
            if t == ')' : pass
        # after a control header's closing paren, a new sub-statement may start
        if t == ')' and paren == 0:
            # look back: was this paren group a control header?
            pass
        i += 1
        # control header handling: after 'if(...)', 'while(...)', 'for(...)', 'switch(...)', 'else', 'do'
        if not item_start and paren == 0 and i < n:
            prev = toks[i - 1][0]
            if prev in ('else', 'do'):
                item_start = True
            elif prev == ')':
                # find the matching '(' and the keyword before it
                d = 0; k = i - 1
                while k >= 0:
                    if toks[k][0] == ')': d += 1
                    elif toks[k][0] == '(':
                        d -= 1
                        if d == 0: break
                    k -= 1
                if k > 0 and toks[k - 1][0] in ('if', 'while', 'for', 'switch'):
                    # 'while' after do {...} is followed by ';' which is fine either way
                    item_start = True
    return probs

if __name__ == '__main__':
    d = sys.argv[1]
    tn = typedefs(d)
    total = 0
    for f in sys.argv[2:]:
        for line, msg in check(os.path.join(d, f), tn):
            print(f'{f}:{line}: {msg}'); total += 1
    print('total', total)
