"""Build using Python 3.10+ and WinLibs MinGW i686, --bin or MINGW32_BIN."""
from pathlib import Path as P
from build_core import toolchain
import sys,os,subprocess,concurrent.futures,argparse
os.chdir(P(__file__).resolve().parent)
a=argparse.ArgumentParser()
a.add_argument('--bin')
a.add_argument('--only-app',action='store_true')
a.add_argument('--prepare',action='store_true')
args=a.parse_args()
tools,env=toolchain(args.bin)
def run(cmd):
 subprocess.run(cmd,env=env,check=True)
if not args.only_app and not args.prepare:
 subprocess.run([sys.executable,'build_core.py','--bin',str(tools)],check=True)
for d in ('obj','out'):P(d).mkdir(exist_ok=True)
sources=['src/shader.cpp','src/slang.cpp']
if not args.prepare:sources.append('src/main.cpp')
sources+=['engine/core/cd_hw/libchdr/deps/zlib-1.3.1/'+n+'.c'for n in ('inflate','inffast','inftrees','adler32','crc32','zutil')]
def cc(src):
 p=P(src);o=P('obj')/(p.stem+'.o');cpp=p.suffix=='.cpp'
 deps=[p,P('build.py')]
 if cpp:deps+=list(P('src').glob('*.h')) if p.stem=='main'else[P('src/shader.h'),P('src/slang.h')]
 if not o.exists()or max(t.stat().st_mtime for t in deps)>o.stat().st_mtime:
  run([tools/('g++.exe' if cpp else'gcc.exe'),'-std=c++17'if cpp else'-std=gnu11','-O2','-pipe','-march=i686','-DNOMINMAX','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0601','-Iengine/libretro/libretro-common/include','-c',p,'-o',o])
 return o
with concurrent.futures.ThreadPoolExecutor(4)as pool:objs=list(pool.map(cc,sources))
if not args.prepare:
 if P('src/app.rc').exists():
  run([tools/'windres.exe','--codepage=65001','-Isrc','src/app.rc','-O','coff','-o','obj/app.o']);objs.append('obj/app.o')
 run([tools/'g++.exe','-mwindows','-municode','-static','-s','-Wl,--nxcompat,--dynamicbase,--no-insert-timestamp',*objs,'-lwindowscodecs','-lole32','-luuid','-lopengl32','-lgdi32','-luser32','-lcomdlg32','-lcomctl32','-lshell32','-lwinmm','-o','out/GenesisPlusGX-KO.exe'])
 print('BUILT', P('out/GenesisPlusGX-KO.exe').stat().st_size)
