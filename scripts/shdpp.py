#!/usr/bin/env python3
"""Portable replacement for legacy Win32 wwshade/shdpp.exe.

Preprocesses a DX8 .vsh/.psh shader file (#include / #define / comments)
and emits a C header declaring a NUL-terminated DWORD array containing the
preprocessed ASCII shader source (expected by ShdHW*Shader::Create).
"""

import os
import re
import struct
import sys
from pathlib import Path


COMMENT_BLOCK_RE = re.compile(r"/\*.*?\*/", re.DOTALL)
COMMENT_LINE_RE = re.compile(r"//[^\r\n]*")
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*"([^"]+)"')
DEFINE_RE = re.compile(r"^\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)(?:\s+(.*))?$")


def strip_comments(text: str) -> str:
    text = COMMENT_BLOCK_RE.sub("", text)
    text = COMMENT_LINE_RE.sub("", text)
    return text


def preprocess(path: Path, include_dir: Path, defines: dict, visited: set) -> list[str]:
    resolved = path.resolve()
    if resolved in visited:
        return []
    visited.add(resolved)

    raw = path.read_bytes().decode("latin-1")
    clean = strip_comments(raw)
    out_lines: list[str] = []

    for line in clean.splitlines():
        m_inc = INCLUDE_RE.match(line)
        if m_inc:
            inc_path = include_dir / m_inc.group(1)
            out_lines.extend(preprocess(inc_path, include_dir, defines, visited))
            continue

        stripped = line.strip()
        if stripped.startswith("#ifndef") or stripped.startswith("#ifdef") or stripped.startswith("#endif") or stripped.startswith("#pragma"):
            continue

        m_def = DEFINE_RE.match(line)
        if m_def:
            name = m_def.group(1)
            value = (m_def.group(2) or "").strip()
            if value:
                defines[name] = value
            continue

        if stripped:
            out_lines.append(line)

    return out_lines


def expand_defines(lines: list[str], defines: dict) -> str:
    if not defines:
        return "\n".join(lines) + "\n"

    # Longest keys first to avoid prefix collisions
    pattern = re.compile(
        r"\b(" + "|".join(re.escape(k) for k in sorted(defines.keys(), key=len, reverse=True)) + r")\b"
    )
    expanded: list[str] = []
    for line in lines:
        prev = None
        curr = line
        for _ in range(8):
            prev = curr
            curr = pattern.sub(lambda m: defines[m.group(1)], curr)
            if curr == prev:
                break
        expanded.append(curr)
    return "\n".join(expanded) + "\n"


def main() -> int:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <input.vsh|.psh> <output_code.h>", file=sys.stderr)
        return 2

    input_path = Path(sys.argv[1])
    output_path = Path(sys.argv[2])

    defines: dict[str, str] = {}
    lines = preprocess(input_path, input_path.parent, defines, set())
    source = expand_defines(lines, defines)

    raw_bytes = source.encode("ascii", errors="replace") + b"\x00"
    while len(raw_bytes) % 4 != 0:
        raw_bytes += b"\x00"

    dwords = struct.unpack(f"<{len(raw_bytes) // 4}I", raw_bytes)
    symbol = input_path.name.replace(".", "_") + "_code"

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="ascii") as out:
        out.write(f"// Auto-generated from {input_path.name} by scripts/shdpp.py\n")
        out.write("#pragma once\n")
        out.write(f"static DWORD {symbol}[] = {{\n")
        for i in range(0, len(dwords), 8):
            chunk = ", ".join(f"0x{w:08x}u" for w in dwords[i : i + 8])
            out.write(f"    {chunk},\n")
        out.write("};\n")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
