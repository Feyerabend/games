#!/usr/bin/env python3
"""Number the chapters from the list in book.js.

The chapter order lives in one place, the CHAPTERS list in book.js. This
script writes each chapter's number into its kicker ("Chapter 6 · Grind")
into its figure numbers ("Figure 6.1"), and into every link of the
form <a href="file.html">Chapter N</a>, so the
pages read right without scripts too. Run it after changing the order:

    python3 book/renumber.py
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, 'book.js'), encoding='utf-8').read()
files = re.findall(r"\['[^']*', '([a-z]+\.html)', '[^']*'\]", src)
num = {f: i + 1 for i, f in enumerate(files)}

changed = 0
for f in files:
    p = os.path.join(HERE, f)
    s = open(p, encoding='utf-8').read()
    t = re.sub(r'(<p class="kicker">Chapter )\d+', lambda m: m.group(1) + str(num[f]), s, count=1)
    t = re.sub(r'(<a href="([a-z]+\.html)(?:#[^"]*)?">Chapter )\d+(</a>)',
               lambda m: m.group(1) + str(num.get(m.group(2), '?')) + m.group(3), t)
    # figures are numbered within their chapter: Figure 9.2 -> Figure 10.2
    t = re.sub(r'(Figure )\d+(\.\d+)', lambda m: m.group(1) + str(num[f]) + m.group(2), t)
    if t != s:
        open(p, 'w', encoding='utf-8').write(t)
        changed += 1
print(len(files), 'chapters,', changed, 'files changed')
