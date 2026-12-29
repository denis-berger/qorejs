#!/usr/bin/env python3
"""Did a change touch comments only? Compares the code without comments and spacing.

    scripts/comment-only.py [base] [file...]     base: HEAD, files: all that differ from it

Exit 1 and the changed lines of code if there are any. For .js .mjs .qml .cpp .h.
"""
import difflib
import re
import subprocess
import sys


def strip(src, js):
    """The lines of `src` without comments, blank lines and extra spaces."""
    out = []
    i, n = 0, len(src)

    def regex_ok():     # is a `/` here the start of a regular expression?
        t = ''.join(out[-400:]).rstrip()[-12:]
        if not t or re.search(r'(^|[^\w$.])(return|typeof|case|in|of|delete|void|throw|new)$', t):
            return True
        return t[-1] in '(,=:[!&|?{};+-*%~^<>'

    while i < n:
        c = src[i]
        if src.startswith('//', i):
            j = src.find('\n', i)
            i = n if j < 0 else j
            continue
        if src.startswith('/*', i):
            j = src.find('*/', i + 2)
            i = n if j < 0 else j + 2
            out.append(' ')
            continue
        j = i + 1
        if not js and src.startswith('R"', i):
            m = re.compile(r'R"([^(]*)\(').match(src, i)
            j = src.index(')' + m[1] + '"', i) + len(m[1]) + 2
        elif c == "'" and not js and re.search(r"(?<![\w'])[0-9][\w']*$", ''.join(out[-40:])):
            pass        # 10'000
        elif c in '"\'' or (js and c == '`'):
            while j < n and src[j] != c:
                j += 2 if src[j] == '\\' else 1
            j += 1
        elif js and c == '/' and regex_ok():
            in_class = False
            while j < n and (in_class or src[j] != '/') and src[j] != '\n':
                if src[j] == '\\':
                    j += 1
                elif src[j] in '[]':
                    in_class = src[j] == '['
                j += 1
            j += 1
        out.append(src[i:j])
        i = j
    lines = (' '.join(line.split()) for line in ''.join(out).split('\n'))
    return [line for line in lines if line]


def main():
    base = sys.argv[1] if len(sys.argv) > 1 else 'HEAD'
    files = sys.argv[2:] or subprocess.check_output(
        ['git', 'diff', '--name-only', '--diff-filter=M', '--relative', base], text=True).splitlines()
    changed = False
    for f in files:
        if not re.search(r'\.(js|mjs|qml|cpp|h)$', f):
            print('not checked', f)
            continue
        js = not re.search(r'\.(cpp|h)$', f)
        old = strip(subprocess.check_output(['git', 'show', f'{base}:./{f}'], text=True), js)
        with open(f) as new_file:
            new = strip(new_file.read(), js)
        diff = [d for d in difflib.unified_diff(old, new, lineterm='', n=0)
                if not d.startswith(('--- ', '+++ ', '@@'))]
        print('CODE' if diff else 'same', f)
        for d in diff:
            print('   ', d)
        changed = changed or bool(diff)
    return changed


if __name__ == '__main__':
    sys.exit(main())
