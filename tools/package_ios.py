#!/usr/bin/env python3
"""Builds release/MetalGuy-<ver>-ipad-xcode.zip: the Xcode project plus the engine source it includes (src/)."""
import os, subprocess, sys, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VER = '2.2.0'
subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'gen_ios.py')])
subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'gen_xcodeproj.py')])
out = os.path.join(ROOT, 'release'); os.makedirs(out, exist_ok=True)
zp = os.path.join(out, f'MetalGuy-{VER}-ipad-xcode.zip')
top = 'MetalGuy-iPad'
with zipfile.ZipFile(zp, 'w', zipfile.ZIP_DEFLATED) as z:
    for sub in ('ios', 'src'):
        for d, _, fs in os.walk(os.path.join(ROOT, sub)):
            for f in sorted(fs):
                full = os.path.join(d, f)
                if f == '.DS_Store' or f.endswith('.pyc'): continue
                z.write(full, os.path.join(top, os.path.relpath(full, ROOT)))
    z.write(os.path.join(ROOT, 'LICENSE'), os.path.join(top, 'LICENSE'))
    z.write(os.path.join(ROOT, 'docs', 'IPAD.md'), os.path.join(top, 'README-IPAD.md'))
print(zp, os.path.getsize(zp))
