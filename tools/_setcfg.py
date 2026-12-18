import re, sys

TARGETS = [
    r"\\DESKTOP-C42COKG\Users\merli\AppData\Local\HK\rr\soloaim.json",
    r"\\DESKTOP-C42COKG\Users\merli\AppData\Local\HK\rr\default.json",
]
NEW = {"DeadzonePx": "2.5", "HardwareGain": "1.0", "Smoothness": "18"}


def aim_span(text):
    m = re.search(r'"Aim"\s*:\s*\{', text)
    if not m:
        raise SystemExit("no Aim section")
    start = m.end() - 1
    depth = 0
    for i in range(start, len(text)):
        if text[i] == '{':
            depth += 1
        elif text[i] == '}':
            depth -= 1
            if depth == 0:
                return start, i
    raise SystemExit("unbalanced Aim section")


for path in TARGETS:
    with open(path, "r", encoding="utf-8", newline="") as fh:
        text = fh.read()
    a, b = aim_span(text)
    head, body, tail = text[:a], text[a:b], text[b:]
    for key, value in NEW.items():
        body, n = re.subn(r'("%s"\s*:\s*)-?[\d.eE+]+' % key, r"\g<1>" + value, body)
        if n != 1:
            raise SystemExit("%s: %d replacements in %s" % (key, n, path))
    with open(path, "w", encoding="utf-8", newline="") as fh:
        fh.write(head + body + tail)
    print("updated", path)
