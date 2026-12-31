#!/usr/bin/env python3
"""Renders data/icons/svg/**/*.svg to 96x96 PNG files next to it with Inkscape: render_icons.py [name...]
Black becomes the text colour of the current theme (see src/util/ThemedIconEngine.cpp), other colours stay."""
import os, shutil, subprocess, sys
from pathlib import Path

icons = Path(__file__).resolve().parent
inkscape = os.environ.get('INKSCAPE') or shutil.which('inkscape') or r'C:\Program Files\Inkscape\bin\inkscape.exe'
files = [f for f in sorted((icons / 'svg').rglob('*.svg')) if len(sys.argv) < 2 or f.stem in sys.argv[1:]]

commands = []
for svg in files:
    png = icons / svg.relative_to(icons / 'svg').with_suffix('.png')
    png.parent.mkdir(parents=True, exist_ok=True)
    commands.append(f'file-open:{svg.as_posix()}; export-filename:{png.as_posix()}; export-width:96; export-height:96; export-do; file-close')

result = subprocess.run([inkscape, '--shell'], input='\n'.join(commands) + '\nquit\n', text=True, capture_output=True)
missing = [f.stem for f in files if not (icons / f.relative_to(icons / 'svg').with_suffix('.png')).is_file()]
print(f'{len(files)} icons, exit {result.returncode}' + (f', missing: {missing}' if missing else ''))
sys.exit(bool(result.returncode or missing))
