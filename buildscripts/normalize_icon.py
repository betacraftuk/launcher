#!/usr/bin/env python3
import re
import sys

TOKEN = re.compile(r"[MmLlHhVvCcSsQqTtZz]|-?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
PARAMS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "Z": 0}


def path_points(d):
    tokens = TOKEN.findall(d)
    points = []
    x = y = start_x = start_y = 0.0
    command = None
    i = 0
    while i < len(tokens):
        if tokens[i].isalpha():
            command = tokens[i]
            i += 1
            if command in "Zz":
                x, y = start_x, start_y
                continue

        upper, relative = command.upper(), command.islower()
        if upper not in PARAMS:
            raise ValueError(f"unsupported path command {command}")
        args = [float(v) for v in tokens[i:i + PARAMS[upper]]]
        i += PARAMS[upper]

        if upper == "H":
            x = args[0] + (x if relative else 0)
            points.append((x, y))
            continue
        if upper == "V":
            y = args[0] + (y if relative else 0)
            points.append((x, y))
            continue

        offset_x, offset_y = (x, y) if relative else (0.0, 0.0)
        pairs = [(args[j] + offset_x, args[j + 1] + offset_y) for j in range(0, len(args), 2)]
        points += pairs
        x, y = pairs[-1]
        if upper == "M":
            start_x, start_y = x, y
            command = "l" if relative else "L"
    return points


def number(value):
    text = f"{value:.1f}"
    return text[:-2] if text.endswith(".0") else text


def normalize(svg):
    points = [p for d in re.findall(r'\sd="([^"]+)"', svg) for p in path_points(d)]
    min_x, max_x = min(p[0] for p in points), max(p[0] for p in points)
    min_y, max_y = min(p[1] for p in points), max(p[1] for p in points)
    view_box = " ".join(number(v) for v in (min_x, min_y, max_x - min_x, max_y - min_y))
    svg = re.sub(r'viewBox="[^"]*"', f'viewBox="{view_box}"', svg, count=1)
    svg = re.sub(r"<path(?![^>]*\sfill=)", '<path fill="currentColor"', svg)
    return svg, view_box


def main(args):
    check = "--check" in args
    for path in (a for a in args if a != "--check"):
        with open(path, encoding="utf-8") as f:
            original = f.read()
        normalized, view_box = normalize(original)
        if check:
            current = re.search(r'viewBox="([^"]*)"', original).group(1)
            print(f"{'ok  ' if current == view_box else 'DIFF'} {path}: {current} -> {view_box}")
        elif normalized != original:
            with open(path, "w", encoding="utf-8") as f:
                f.write(normalized)
            print(f"{path}: viewBox {view_box}")


if __name__ == "__main__":
    main(sys.argv[1:])
