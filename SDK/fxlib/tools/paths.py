"""Where the tools that record VariOS-8's effect routines find things."""
import os
import subprocess

LIB = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))       # SDK/fxlib
SDK = os.path.dirname(LIB)
ROOT = os.path.dirname(SDK)
HOME = os.environ.get('VARIOS_HOME') or os.path.expanduser('~/.varios')
IMAGE = os.path.join(HOME, 'vpd01.bin')                 # VariOS-8 1.20, unpacked (Tools/setup-varios)
PARAMS = os.path.join(HOME, 'fxsweep')                  # the sweeps: Roland-derived, kept outside the project
WORK = os.path.join(SDK, 'build', 'fxsweep')
VEMU = os.path.join(ROOT, 'Vemu', 'build', 'vemu')
PROBE = os.path.join(SDK, 'build', 'hle', 'fxprobe.elf')


def ready():
    """build the probe; stop if the emulator or the unit's files are missing"""
    for path in (VEMU, IMAGE, os.path.join(HOME, 'dumps', 'RAM.BIN')):
        if not os.path.isfile(path):
            raise SystemExit('%s is missing: build Vemu and run Tools/setup-varios' % path)
    subprocess.run(['make', '-s', '--no-print-directory', '-C', SDK, 'build/hle/fxprobe.elf'], check=True)
    os.makedirs(PARAMS, exist_ok=True)
