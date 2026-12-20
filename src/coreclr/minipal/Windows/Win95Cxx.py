# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

"""Copy the installed x86 CRT handler object and rename its public entry point.

Never modifies the installed CRT. All other symbols and the handler's code,
debugging and mitigation metadata remain those of the installed MSVC toolchain.
"""
import argparse
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('archive', type=Path)
p.add_argument('output', type=Path)
p.add_argument('tools', type=Path)
args = p.parse_args()
listing = subprocess.check_output([str(args.tools / 'llvm-ar.exe'), 't', str(args.archive)], text=True)
members = [name for name in listing.splitlines() if name.replace('\\', '/').endswith('/trnsctrl.obj')]
assert len(members) == 1, 'Unrecognized MSVC CRT layout; inspect its x86 C++ frame-handler ABI'
data = subprocess.check_output([str(args.tools / 'llvm-ar.exe'), 'p', str(args.archive), members[0]])
original = args.output.with_suffix('.original.obj')
original.write_bytes(data)
subprocess.run([str(args.tools / 'llvm-objcopy.exe'), '--redefine-sym',
                '___CxxFrameHandler3=___Win95RealCxxFrameHandler3', str(original), str(args.output)], check=True)
symbols = subprocess.check_output([str(args.tools / 'llvm-nm.exe'), '--defined-only', str(args.output)], text=True)
assert ' T ___Win95RealCxxFrameHandler3' in symbols
assert not any(line.endswith(' T ___CxxFrameHandler3') for line in symbols.splitlines())
