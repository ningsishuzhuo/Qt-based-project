#!/usr/bin/env python3
"""Verify the copied original assets against the source commit's SHA-256 list."""

import hashlib
import json
from pathlib import Path
import sys


def main():
    root = Path(__file__).resolve().parents[1]
    manifest = json.loads((root / 'docs/asset-baseline.json').read_text(encoding='utf-8'))
    failures = []
    for name, expected in manifest['files'].items():
        path = root / 'assets' / name
        if not path.is_file():
            failures.append(f'Missing: {name}')
        elif hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            failures.append(f'Changed: {name}')
    if failures:
        print('\n'.join(failures), file=sys.stderr)
        return 1
    print(f"Verified {len(manifest['files'])} original assets from {manifest['source_commit']}")
    return 0


if __name__ == '__main__':
    sys.exit(main())
