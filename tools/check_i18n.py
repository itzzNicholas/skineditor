#!/usr/bin/env python3
"""Lists UI strings that have no Italian translation.

Collects every English UI string used with tr("...") / trId("...", "id"), plus the string tables
(tool names, help texts, tutorial / welcome pages), and checks them against src/core/i18n_it.cpp.
Usage: tools/check_i18n.py [--list]    (exit code 1 when something is missing)
"""
import re, sys, glob, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STR = r'"((?:[^"\\]|\\.)*)"'

def unescape(s):
    return bytes(s, "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")

def collect():
    found = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "src", "ui", "*.cpp")) + glob.glob(os.path.join(ROOT, "src", "core", "*.cpp"))):
        if path.endswith("i18n_it.cpp"):
            continue
        txt = open(path, encoding="utf-8").read()
        for m in re.finditer(r'\btr(?:Id)?\(\s*' + STR, txt):
            found.setdefault(unescape(m.group(1)), path)
        # string tables: lines of the form  {"anchor", "Title", "Text"},  or  {"Title", "Text"},
        for m in re.finditer(r'^\s*\{\s*"[^"]*"\s*,\s*"[^"]*"(?:\s*,\s*"[^"]*")?\s*\}\s*,?\s*$', txt, re.M):
            for s in re.findall(STR, m.group(0)):
                if len(s) > 1 and re.search(r"[A-Za-z]{3}", s) and not re.fullmatch(r"[a-z0-9_]+", s):
                    found.setdefault(unescape(s), path)
        # plain arrays of names / help texts: `const char* names[] = {...};`, `kToolHelp[kToolCount] = {...};`
        for m in re.finditer(r'(?:const char\*\s*\w+|k\w+)\[[^\]]*\]\s*=\s*\{(.*?)\};', txt, re.S):
            for s2 in re.findall(STR, m.group(1)):
                if re.search(r"[A-Za-z]{3}", s2) and not re.fullmatch(r"[a-z0-9_]+", s2) and s2 not in ("English", "Italiano"):
                    found.setdefault(unescape(s2), path)
        # {index, "label"} rows and enum-name returns in the model tables
        for m in re.finditer(r'\{\s*\d+\s*,\s*' + STR + r'\s*\}', txt):
            found.setdefault(unescape(m.group(1)), path)
        if path.endswith("skin_layout.cpp") or path.endswith("document.cpp"):
            for m in re.finditer(r'(?:set\(\d+,\s*|return\s+)' + STR, txt):
                if re.fullmatch(r"[A-Z][A-Za-z ]+", m.group(1)):
                    found.setdefault(unescape(m.group(1)), path)
    return found

def italian():
    txt = open(os.path.join(ROOT, "src", "core", "i18n_it.cpp"), encoding="utf-8").read()
    keys = set()
    for m in re.finditer(r'\{\s*' + STR + r'\s*,\s*' + STR + r'\s*\}', txt):
        keys.add(unescape(m.group(1)))
    return keys

if __name__ == "__main__":
    found = collect()
    have = italian()
    found = {k: v for k, v in found.items() if not (k.startswith("/") or ":\\" in k or k.endswith(".ttf"))}
    missing = sorted(k for k in found if k not in have)
    if "--list" in sys.argv:
        for k, p in sorted(found.items()):
            print(repr(k), os.path.basename(p))
    print("%d UI strings, %d translated, %d missing" % (len(found), len(found) - len(missing), len(missing)))
    for k in missing:
        print("  MISSING:", k)
    sys.exit(1 if missing else 0)
