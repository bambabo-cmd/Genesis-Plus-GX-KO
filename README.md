# Genesis Plus GX KO

한국어 메뉴로 메가드라이브, 게임기어, 마스터 시스템, 메가 CD 게임을 실행하는 Windows 32비트 독립 실행판입니다. [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX)를 사용하며 RetroArch를 설치할 필요가 없습니다. 원 프로젝트와 별도로 만든 비공식 프론트엔드입니다.

**[Windows 32비트판 및 전체 소스 받기](https://github.com/bambabo-cmd/Genesis-Plus-GX-KO/releases/latest)** · [한글패치 선반](https://bambabo-cmd.github.io/retro-korean-patches/) · [오류 제보](https://github.com/bambabo-cmd/Genesis-Plus-GX-KO/issues)

## 처음 실행하기

1. 릴리스에서 이름이 **Windows-x86.zip**으로 끝나는 파일을 받습니다. 쓰기 가능한 폴더에 압축을 모두 풀고 **GenesisPlusGX-KO.exe**를 실행하세요. 설정과 세이브가 같은 폴더 아래에 생깁니다.
2. 게임 파일을 창에 끌어다 놓거나 **Ctrl+O**를 누릅니다. MD, BIN, GEN, SMD, GG, SMS, SG와 카트리지 한 개가 든 ZIP을 지원합니다. ZIP은 64MiB, 내부 롬은 32MiB까지 읽습니다.
3. 메가 CD는 **파일 → BIOS 폴더 열기**로 이동해 본인이 보유한 지역별 BIOS를 넣으세요. 표준 이름은 일본판 bios_CD_J.bin, 북미판 bios_CD_U.bin, 유럽판 bios_CD_E.bin입니다. 지원하는 원본 BIOS는 파일 내용에 따라 표준 이름의 사본을 만듭니다. 게임은 CUE 또는 CHD를 열고, CUE가 가리키는 트랙 파일은 그대로 유지하세요.

게임, BIOS, 외부 음악, 세이브는 포함하지 않습니다. CD 음원 재생과 MD의 확장 음악은 코어의 자동 인식에 따릅니다. 모든 음악 팩의 호환성을 보장하지 않습니다.

## 화면

기본 효과는 **웜 글라스 · 베젤**입니다. **셰이더 → 원본 픽셀**에서 곡률과 테두리를 끌 수 있습니다. **F4**로 효과를 조절합니다. 웜 글라스에는 밝기, 곡률, 형광체, 테두리 등 63개 항목이 있습니다. 선택한 효과와 값은 GXKO.ini에 저장합니다.

- GLSL과 Slang의 프리셋 및 단일 셰이더를 열 수 있습니다. shaders 폴더에 프리셋을 추가했다면 **목록 새로 고침**을 누르세요. 원본 폴더 구조를 유지해야 합니다.
- 기본 베젤, 베젤 없는 웜 글라스, 가벼운 Slang 주사선 효과를 제공합니다. GPU 지원 범위와 사용한 셰이더의 사양에 따라 결과가 달라집니다.
- 셰이더가 느리거나 동작하지 않으면 원본 픽셀을 사용하세요. OpenGL 드라이버를 쓸 수 없는 경우 기본 화면으로 실행합니다.

## 기본 조작

|동작|키보드|XInput 게임패드|
|---|---|---|
|이동|방향키|십자키 또는 왼쪽 스틱|
|MD A · B · C|C · X · Z|X · A · B|
|MD X · Y · Z|D · S · A|LB · Y · RB|
|Start · Mode|V · F|Start · Back|
|GG 1 · 2|X · Z|A · B|

키보드는 **입력 → 키보드 설정**에서 수정합니다. XInput 게임패드는 2개까지 지원하며 버튼 배치는 고정입니다.

|기능|단축키|
|---|---|
|일시 정지 / 한 프레임 진행|Space / N|
|3배속 / 배속 고정 / 반속|Tab 길게 / F2 / F3|
|되감기|Backspace 길게|
|상태 저장 / 불러오기|F5 / F8, 슬롯 0~9|
|다시 시작 / 게임 닫기|Ctrl+R / Ctrl+W|
|음소거|M|
|전체 화면 / 창으로 복귀|F11 / Esc|
|화면 캡처|F12|

게임 내 저장은 saves 폴더, 상태 저장은 states 폴더, 화면 캡처는 screenshots 폴더에 둡니다. 파일 이름이 같으면 같은 세이브를 사용하므로 판별로 이름을 구분하세요. 다른 에뮬레이터의 상태 저장은 호환되지 않을 수 있습니다. 되감기 이력은 메모리에 최대 64MiB까지 유지합니다.

## 1.0.0 확인 범위

Windows x86 빌드에서 MD 카트리지, GG, 메가 CD BIN·CUE 및 CHD를 무음으로 부팅했습니다. 한글 경로와 ZIP 읽기, 게임 상태 저장 및 복원, 되감기, 64KiB SRAM 재실행, GLSL 및 Slang 출력도 확인했습니다. 실물 패드와 실제 음원 출력, 모든 게임의 전체 진행은 확인하지 않았습니다.

## 소스 및 빌드

릴리스의 **Source.zip**에는 이 버전의 프론트엔드와 실제 사용한 코어, 셰이더, 라이브러리 소스 및 고지를 함께 담았습니다. 실행판에도 같은 소스 ZIP을 넣었습니다. GitHub가 자동 생성하는 저장소 스냅샷에는 일부 의존성이 빠져 있으므로 전체 빌드에는 릴리스의 Source.zip을 사용하세요.

- Python 3.10 이상과 Windows i686 MinGW-w64 GCC, mingw32-make, windres, objdump를 준비합니다. 빌드에 사용한 도구는 WinLibs GCC 16.2.0 POSIX DWARF, MSVCRT, i686입니다.
- 소스 압축을 푼 위치에서 `python build.py --bin C:\mingw32\bin`을 실행합니다. out에 Windows 실행 파일과 코어 DLL이 생성됩니다. 코어는 [6f6d34f43e4b](https://github.com/ekeeke/Genesis-Plus-GX/commit/6f6d34f43e4bb691588361f99f0733b78424c698) 기준입니다.
- Slang용 librashader.dll은 실행판의 32비트 DLL을 사용하거나 deps/librashader/README_KO.txt의 별도 Rust 빌드 안내를 따르세요. 이 DLL은 기존 OpenGL용 빌드를 사용했습니다.
- 무음 검수는 `GenesisPlusGX-KO.exe --verify "game.md" "새 검수 폴더" idle default`로 실행합니다. 검수 전용 빈 폴더를 사용하세요. 해당 폴더에 로그와 캡처, 테스트용 저장을 기록합니다.

## 이용 조건

비상업적 사용과 재배포를 위한 프로그램입니다. 원본 저작권 고지, 이용 조건 및 면책 조항은 [LICENSE.txt](LICENSE.txt)와 동봉된 각 구성요소 고지를 참조하세요. 수정 배포 시 해당 구성요소의 전체 소스와 고지를 함께 제공해야 합니다.

- Genesis Plus GX © Charles MacDonald, Eke-Eke 및 각 기여자
- Real CRT Phosphor © 건군(gunkun) · Warm Glass 수정 프리셋 포함. 원작자와 원본 이름, 두 라이선스 파일을 유지하세요.
- librashader © Ronny Chan 및 기여자 · MPL-2.0, C 헤더 MIT
