#!/usr/bin/env python3
"""Check/fix runtime include spelling without changing source bytes elsewhere.

Missing SDK/generated headers are reported separately and do not fail --check.
Only unambiguous on-disk spellings are used; files are never renamed. Default
scope matches the Linux migration audit: both Code trees, excluding Tools.
"""

import argparse
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path
import re


EXTENSIONS = {'.h', '.hpp', '.hxx', '.c', '.cpp', '.cxx', '.inl'}
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include\s*(?P<open>["<])(?P<path>[^"<>\r\n]+)[">]', re.MULTILINE)
DSP_INCLUDE = re.compile(r'/I\s*(?:"([^"]+)"|([^\s]+))')
# Mask comments and literals so apparent directives inside them are ignored.
LEXEME = re.compile(
    r'//(?:\\\r?\n|[^\n])*|/\*.*?\*/|/\*.*\Z'
    r'|(?:u8|u|U|L)?R"(?P<delimiter>[^\s()\\]{0,16})\(.*?\)(?P=delimiter)"'
    r'|"(?:\\[\s\S]|[^"\\])*"|\'(?:\\[\s\S]|[^\'\\])*\'',
    re.DOTALL,
)
ROOTS = (
    'GameEngine/Include', 'GameEngine/Include/Precompiled',
    'GameEngineDevice/Include', 'Libraries/Include', 'Libraries/Source',
    'Libraries/Source/Compression', 'Libraries/Source/WWVegas',
    'Libraries/Source/WPAudio', 'Main',
)


@lru_cache(maxsize=None)
def directory_entries(directory):
    """Index directory entries once, retaining case collisions."""
    entries = defaultdict(list)
    if directory.is_dir():
        for entry in directory.iterdir():
            entries[entry.name.casefold()].append(entry)
    return entries


@lru_cache(maxsize=None)
def spellings(root, name):
    """Return existing paths and their relative, exact on-disk spellings."""
    candidates = [(root, [])]
    for component in name.split('/'):
        following = []
        for directory, parts in candidates:
            if component in ('', '.', '..'):
                following.append((directory / component, parts + [component]))
            else:
                for entry in directory_entries(directory).get(component.casefold(), []):
                    following.append((entry, parts + [entry.name]))
        candidates = following
    return tuple((path, '/'.join(parts)) for path, parts in candidates if path.exists())


def source_files(code, include_tools):
    return sorted(path for path in code.rglob('*')
                  if path.is_file() and path.suffix.lower() in EXTENSIONS
                  and (include_tools or 'Tools' not in path.relative_to(code).parts))


def include_roots(code, include_tools):
    """Combine explicit runtime roots with directories from legacy projects."""
    roots = [code / relative for relative in ROOTS]
    vegas = code / 'Libraries/Source/WWVegas'
    if vegas.is_dir():
        roots.extend(sorted(path for path in vegas.iterdir() if path.is_dir()))
    for project in sorted(code.rglob('*.dsp')):
        if not include_tools and 'Tools' in project.relative_to(code).parts:
            continue
        for match in DSP_INCLUDE.finditer(project.read_bytes().decode('latin-1')):
            name = (match.group(1) or match.group(2)).replace('\\', '/')
            if '$' in name or ':' in name or name.startswith('/'):
                continue  # Machine-specific paths and VC macros are not roots.
            for path, _ in spellings(project.parent, name):
                resolved = path.resolve()
                if resolved.is_dir() and resolved.is_relative_to(code):
                    roots.append(resolved)
    return tuple(dict.fromkeys(path.resolve() for path in roots if path.is_dir()))


@lru_cache(maxsize=None)
def resolve_include(parent, roots, name):
    # The including file's directory has precedence over project include roots.
    for search in ((parent,), roots):
        candidates = [item for root in search for item in spellings(root, name)
                      if item[0].is_file()]
        if any(spelling == name for _, spelling in candidates):
            return name, 'resolved'
        choices = {spelling for _, spelling in candidates}
        if len(choices) == 1:
            return choices.pop(), 'resolved'
        if choices:
            return name, 'ambiguous'
    return name, 'unresolved'


def inspect_file(path, roots, fix, report):
    # Latin-1 is a byte-for-byte mapping, including legacy Windows comments.
    original = path.read_bytes().decode('latin-1')
    masked = LEXEME.sub(lambda m: re.sub(r'[^\r\n]', ' ', m.group()), original)
    edits = []
    counts = Counter(files=1)
    for match in INCLUDE.finditer(original):
        # The directive prefix must be actual code, not a comment or literal.
        prefix_end = match.start('open')
        if masked[match.start():prefix_end] != original[match.start():prefix_end]:
            continue
        name = match.group('path')
        normalized = name.replace('\\', '/')
        counts['includes'] += 1
        backslash = name != normalized
        replacement, status = (resolve_include(path.parent, roots, normalized)
                               if match.group('open') == '"' else (normalized, 'system'))
        case = replacement != normalized
        counts['backslashes'] += backslash
        counts['case_mismatches'] += case
        counts[status] += 1
        if status in ('ambiguous', 'unresolved'):
            report[status][name] += 1
        if backslash or case:
            line = original.count('\n', 0, match.start()) + 1
            print(f'{path}:{line}: {name} -> {replacement}')
            edits.append((match.start('path'), match.end('path'), replacement))
    if edits:
        counts['changed_files'] = 1
        if fix:
            result = original
            for start, end, replacement in reversed(edits):
                result = result[:start] + replacement + result[end:]
            path.write_bytes(result.encode('latin-1'))
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check', action='store_true', help='report issues (default)')
    mode.add_argument('--fix', action='store_true', help='rewrite include paths only')
    parser.add_argument('--include-tools', action='store_true', help='also scan Tools/')
    parser.add_argument('--repo-root', type=Path, default=Path(__file__).resolve().parents[1],
                        help='repository root (defaults to the script parent directory)')
    parser.add_argument('--report-unresolved', action='store_true',
                        help='list every missing/ambiguous header with occurrence counts')
    args = parser.parse_args()
    total = Counter()
    report = defaultdict(Counter)
    for tree in ('GeneralsMD', 'Generals'):
        code = (args.repo_root / tree / 'Code').resolve()
        if not code.is_dir():
            parser.error(f'missing source tree: {code}')
        roots = include_roots(code, args.include_tools)
        counts = Counter()
        for path in source_files(code, args.include_tools):
            counts.update(inspect_file(path, roots, args.fix, report))
        total.update(counts)
        print(f'{tree}: {counts["files"]} files, {len(roots)} include roots; '
              f'{counts["backslashes"]} backslash and '
              f'{counts["case_mismatches"]} case-mismatched includes; '
              f'{counts["changed_files"]} files {"updated" if args.fix else "needing changes"}')
    for status in ('ambiguous', 'unresolved'):
        headers = report[status]
        print(f'{status}: {sum(headers.values())} includes, {len(headers)} unique spellings '
              '(left unchanged; missing SDK/generated headers do not fail the check)')
        if args.report_unresolved or status == 'ambiguous':
            for name, count in sorted(headers.items()):
                print(f'  {name}: {count}')
    issues = total['backslashes'] + total['case_mismatches']
    print(f'{"Fixed" if args.fix else "Remaining"}: {total["backslashes"]} backslash, '
          f'{total["case_mismatches"]} case-mismatched includes')
    return 0 if args.fix or not issues else 1


if __name__ == '__main__':
    raise SystemExit(main())
