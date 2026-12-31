r"""Rebuild the 32-bit Genesis Plus GX core with the stock Makefile.libretro.

    python -B build_core.py
    python -B build_core.py --bin C:\mingw32\bin --jobs 6

Requires an i686-w64-mingw32 compiler with mingw32-make and objdump.
The source archive may omit .git. The version tag identifies the upstream
source snapshot bundled with this project. No git, Bash or network needed.
"""
from pathlib import Path
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
ENGINE = ROOT / 'engine'
DLL = 'genesis_plus_gx_libretro.dll'
COMMIT = '6f6d34f43e4bb691588361f99f0733b78424c698'
EXPORTS = set('''api_version cheat_reset cheat_set deinit get_memory_data get_memory_size
get_region get_system_av_info get_system_info init load_game load_game_special reset
run serialize serialize_size set_audio_sample set_audio_sample_batch
set_controller_port_device set_environment set_input_poll set_input_state
set_video_refresh unload_game unserialize'''.split())


def toolchain(override):
    if override:
        choices = [Path(override)]
    else:
        choices = []
        if os.environ.get('MINGW32_BIN'):
            choices.append(Path(os.environ['MINGW32_BIN']))
        choices.append(ROOT / 'mingw32/bin')
        installed = shutil.which('mingw32-make.exe')
        if installed:
            choices.append(Path(installed).parent)
    for p in choices:
        if not all((p / tool).is_file() for tool in ('gcc.exe', 'mingw32-make.exe', 'objdump.exe')):
            continue
        p = p.resolve()
        env = os.environ.copy()
        # Keep MSYS sh out of native mingw32-make. Use relative source names
        # from the Makefile so a Korean workspace or spaces in the path work.
        win = Path(env['SYSTEMROOT'])
        env['PATH'] = os.pathsep.join(map(str, (p, win / 'System32', win)))
        for key in ('MAKEFLAGS', 'MFLAGS', 'SHELL', 'CC', 'CFLAGS', 'LDFLAGS', 'LIBRARY_PATH'):
            env.pop(key, None)
        target = subprocess.check_output([p / 'gcc.exe', '-dumpmachine'], env=env, text=True)
        if target.strip() == 'i686-w64-mingw32':
            return p, env
    raise SystemExit('Install an i686-w64-mingw32 toolchain or supply --bin <mingw32/bin>.')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--bin', help='folder containing i686 gcc.exe, mingw32-make.exe and objdump.exe')
    ap.add_argument('--jobs', type=int, default=min(6, os.cpu_count() or 1))
    args = ap.parse_args()
    if args.jobs < 1:
        ap.error('--jobs must be positive')
    if not (ENGINE / 'Makefile.libretro').is_file():
        ap.error('Missing engine/Makefile.libretro')
    tools, env = toolchain(args.bin)
    print('Toolchain:', tools, flush=True)
    print('Source:', COMMIT, flush=True)
    # Force all objects to be rebuilt. The upstream Makefile does not track
    # headers or command line changes. Link the compiler support statically.
    cmd = [tools / 'mingw32-make.exe', '-j' + str(args.jobs), '-B', '-s',
           '-f', 'Makefile.libretro', 'platform=win', 'HAVE_CHD=1',
           'FRONTEND_SUPPORTS_RGB565=1', 'GIT_VERSION=' + COMMIT[:12],
           'CPPFLAGS=-std=gnu11 -fno-strict-aliasing -march=i686 -ffp-contract=off',
           'LDFLAGS=-static -s -Wl,--no-insert-timestamp', 'SHELL=cmd.exe']
    subprocess.run(cmd, cwd=ENGINE, env=env, check=True)
    details = subprocess.check_output([tools / 'objdump.exe', '-p', DLL],
                                      cwd=ENGINE, env=env, text=True, errors='replace')
    if 'file format pei-i386' not in details:
        raise SystemExit('Expected a PE32 i386 core')
    missing = EXPORTS - set(re.findall(r'\bretro_(\w+)\b', details))
    if missing:
        raise SystemExit('Missing core exports: ' + ', '.join(sorted(missing)))
    imports = set(re.findall(r'DLL Name:\s*(\S+)', details.lower(), flags=re.I))
    if not imports or imports - {'kernel32.dll', 'msvcrt.dll'}:
        raise SystemExit('Check runtime dependencies: ' + ', '.join(sorted(imports)))
    print('Checked PE32, 25 libretro exports and imports:', ', '.join(sorted(imports)))
    source = ENGINE / DLL
    target = ROOT / 'out' / DLL
    target.parent.mkdir(exist_ok=True)
    data = source.read_bytes()
    if not target.is_file() or target.read_bytes() != data:
        try:
            with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as stage:
                stage.write(data)
            Path(stage.name).replace(target)
        except PermissionError:
            raise SystemExit('Close the emulator before replacing its core DLL.')
        finally:
            if 'stage' in locals():
                Path(stage.name).unlink(missing_ok=True)
    if target.read_bytes() != data:
        raise SystemExit('DLL copy failed verification')
    print('Output:', target)
    print('SHA256:', hashlib.sha256(data).hexdigest())


if __name__ == '__main__':
    main()
