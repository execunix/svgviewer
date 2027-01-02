# svgviewer

[English](README.en.md) · [사용 설명서](docs/README.md) · [Windows 빌드](#windows-빌드와-실행) · [실행 오류 해결](#visual-studio-문제-해결)

Linux X11과 Windows에서 SVG와 SVGZ 파일을 탐색하고 탭에서 열어 편집하는 EXTK 앱입니다.
**Edit** 또는 **E**로 [객체 편집 모드](docs/README.md#객체-편집하기)를 열고, Ctrl+S로 SVG 사본을 저장합니다.
왼쪽 탐색기는 Linux에서 `/`, Windows에서 **This PC**부터 시작합니다.
실행한 작업 디렉터리를 펼쳐 선택합니다.
상단 탭 표시줄에서 휠을 돌리면 열린 문서와 배율을 유지하면서 탭이 좌우로 이동합니다.
슬라이드에서 글자와 도형을 편집하려면 [Ctrl+Shift+C로 도형만 복사](docs/README.md#svg를-다른-앱으로-복사하기)합니다.

![실행 디렉터리와 예제 SVG를 표시한 메인 윈도우](docs/img/overview.png)

## 저장소 준비

Git을 설치한 뒤 Linux 터미널이나 Windows의 PowerShell 또는 MSYS2 UCRT64 셸에서
두 저장소의 상위 디렉터리로 이동합니다.
[extk](https://github.com/execunix/extk)를 먼저 받고 같은 위치에서 `svgviewer`를 받습니다.

```sh
git clone https://github.com/execunix/extk.git
git clone https://github.com/execunix/svgviewer.git
```

두 저장소를 같은 폴더에 둡니다. 빌드에 필요한 EXTK 소스와 글꼴은 `extk-1.2/`에 있습니다.

```text
work/
├── extk/
│   └── extk-1.2/
│       ├── appdemo/
│       ├── build-vs2022/
│       ├── build-vs2026/
│       ├── freetype-2.10.1/
│       ├── jpeg-7/
│       ├── libex2/
│       ├── libpng-1.6.37/
│       ├── mkcore/
│       └── zlib-1.3.1/
└── svgviewer/
    ├── .vscode/
    ├── Makefile
    ├── build-vs2022/
    ├── build-vs2026/
    ├── docs/
    └── appsvgviewer/
        ├── Makefile
        ├── win32.mk
        ├── viewer.mk
        ├── support.mk
        ├── resources.mk
        ├── visual-studio.props
        ├── res/
        ├── src/
        └── tests/
```

이미 두 저장소가 있으면 같은 상위 디렉터리에서 다음 순서로 갱신합니다.

```sh
git -C extk pull --ff-only
git -C svgviewer pull --ff-only
```

### EXTK와 빌드 의존성

뷰어는 내장 XML·SVG 파서로 문서를 읽고 기본 설정(`CONF_CAIRO=n`)에서 EXGL로 문서와 UI를 그립니다.
`CONF_CAIRO=y`로 빌드하면 뷰어의 Draw 콜백은 Cairo로 화면과 편집 도구를 그립니다.
SVG 문서 렌더링과 EXTK 공용 위젯은 두 설정 모두 EXGL을 사용합니다.
별도의 SVG 렌더링 SDK는 필요하지 않습니다.
`libex2/exgl/exgl.h`, `ExCanvas::gc()`와 `libexux`를 제공하는 EXTK 버전을 사용합니다.
EXTK를 갱신하면 뷰어와 두 라이브러리를 함께 다시 빌드합니다.

[WgtSvg](appsvgviewer/src/view/wgtsvg.cpp)는 활성 문서의 표시 영역을 그리는 캔버스를 재사용합니다.
각 그리기 콜백은 대상 캔버스의 `ExglCtx` 또는 `AppGl`을 빌려 전달받은 사각형 안에만 그리고
호출자의 경로와 그리기 상태를 복원합니다.
화면을 저장할 때는 `ExCanvas::fbo`에서 픽셀을 읽습니다.

[지원하는 SVG 요소와 표시 제한](docs/README.md#svg-표시-범위)을 참고하세요.

| 빌드 환경 | 시스템에서 사용하는 라이브러리 | EXTK에 포함된 소스로 빌드하는 라이브러리 |
| --- | --- | --- |
| Linux | ICU, X11·XCB(X11 빌드) | libex2, libexux, FreeType, libpng, zlib |
| Visual Studio x64 | Windows API, Windows SDK의 `icu.lib` | libex2, libexux, FreeType, libpng, libjpeg, zlib |
| MSYS2 UCRT64 | Windows API, UCRT64의 ICU | libex2, libexux, FreeType, libpng, zlib |

위 표는 기본 빌드 기준입니다. Cairo를 선택하면 앱에서 EXTK의 `appcommon/appgl.cpp`를
함께 컴파일합니다. GNU Make는 `pkg-config`의 `cairo-ft` 설정으로 Cairo와 FreeType을 연결합니다.
Visual Studio는 EXTK에 포함된 Cairo와 Pixman을 사용합니다.

모든 빌드에서 실행 파일 옆의 `res/`에 예제 `Alpine.svg`와
`font/NanumGothic.ttf`, `font/NanumGothicBold.ttf`를 복사합니다.
실행 파일을 옮길 때는 `res/`도 함께 옮깁니다.

## Linux 빌드와 실행

Ubuntu 24.04에서 기본 X11 빌드에 필요한 도구와 개발 패키지를 설치합니다.

```sh
sudo apt install build-essential libicu-dev libx11-dev libxcb1-dev
```

화면 캡처와 테스트만 필요하면 `CONF_X11=n`으로 빌드합니다.
이 구성에서는 `libx11-dev`와 `libxcb1-dev`를 생략할 수 있습니다.

상위 디렉터리에서 `svgviewer/`로 이동한 뒤 X11용 앱을 빌드하고 실행합니다.
[앱 Makefile](appsvgviewer/Makefile)이 EXTK 라이브러리도 함께 빌드합니다.

```sh
cd svgviewer
make -j4
./out/dbg/appsvgviewer_x11_x64_a.bin
```

실행 파일 이름은 x86-64 기준입니다.
인수를 생략하면 [Alpine.svg](appsvgviewer/res/Alpine.svg)를 엽니다.
여러 파일을 지정하면 각 파일을 탭으로 열고 마지막으로 연 탭을 표시합니다.

```sh
./out/dbg/appsvgviewer_x11_x64_a.bin appsvgviewer/res/Alpine.svg
make -j4 release
./out/rel/appsvgviewer_x11_x64_a.bin
```

Cairo를 사용하려면 개발 패키지를 추가로 설치합니다.
GNU Make는 Cairo용 오브젝트 디렉터리와 실행 파일 이름에 `_cairo`를 붙입니다.

```sh
sudo apt install pkg-config libcairo2-dev
make -j4 CONF_CAIRO=y test
make -j4 CONF_CAIRO=y CONF_X11=n test
make -j4 CONF_CAIRO=y release
./out/rel/appsvgviewer_x11_x64_cairo_a.bin
```

GNU Make는 기본적으로 `svgviewer/`에서 본 상대 경로 `../extk/extk-1.2/`를 사용합니다.
다른 EXTK를 사용하려면 `local.mk`에서 `EXTK_DIR`을 `extk-1.2/`의 경로로 지정합니다.
`local.mk`, `out/`, `pkg/`와 로컬 링크는 Git에서 제외합니다.

## Windows 빌드와 실행

두 솔루션은 EXTK 저장소에서 Visual Studio 버전에 맞는 `libexux`와 `libex2` 프로젝트를
직접 참조합니다.
[MSYS2 빌드 규칙](appsvgviewer/win32.mk)도 같은 `libex2/exux/` 위젯 소스를 컴파일합니다.

| Windows 빌드 | x64 Debug 정적 라이브러리 예시 |
| --- | --- |
| Visual Studio 2022 | `../extk/extk-1.2/build-vs2022/libexux/x64/Debug/libexux.lib` |
| Visual Studio 2026 | `../extk/extk-1.2/build-vs2026/libexux/x64/Debug/libexux.lib` |
| MSYS2 UCRT64 | `out/dbg/appsvgviewer_win32_x64/libexux.a` |

### Visual Studio 2022와 2026

Visual Studio에서 **C++를 사용한 데스크톱 개발** 워크로드와 Windows SDK를 설치합니다.
위와 같이 두 저장소를 배치하면 별도의 SDK 경로 지정이나 환경 변수 설정, 외부 DLL 복사가 필요 없습니다.
[공통 빌드 설정](appsvgviewer/visual-studio.props)은 EXTK의 `libft.lib`, `libpng.lib`,
`libjpeg.lib`, `libz.lib`를 정적으로 연결하고 Windows SDK의 `icu.lib`를 사용합니다.

설치한 버전의 솔루션을 열고 **x64**와 **Debug** 또는 **Release**를 선택합니다.
F5를 누르면 EXTK와 앱을 빌드한 뒤 `appsvgviewer/`를 작업 디렉터리로 사용해 실행합니다.

| 버전 | 솔루션 | 실행 파일과 `res/` 위치 |
| --- | --- | --- |
| Visual Studio 2022 | [svgviewer-x64.sln](build-vs2022/svgviewer-x64.sln) | `build-vs2022/appsvgviewer/x64/Debug/` 또는 `Release/` |
| Visual Studio 2026 | [svgviewer-vs2026.sln](build-vs2026/svgviewer-vs2026.sln) | `build-vs2026/appsvgviewer/x64/Debug/` 또는 `Release/` |

명령줄에서는 설치한 버전의 Developer PowerShell을 열고 `svgviewer/`에서
아래 명령 중 하나를 실행합니다. 릴리스 빌드는 `Debug`를 `Release`로 바꿉니다.

```powershell
# Visual Studio 2022
msbuild .\build-vs2022\svgviewer-x64.sln /m /p:Configuration=Debug /p:Platform=x64

# Visual Studio 2026
msbuild .\build-vs2026\svgviewer-vs2026.sln /m /p:Configuration=Debug /p:Platform=x64
```

Cairo를 사용하려면 앱 프로젝트에 `/p:CONF_CAIRO=y`를 지정합니다.
아래 예제는 실행 파일과 리소스를 `x64/Debug/cairo/`에 둡니다.
Visual Studio 2022에서는 경로의 `build-vs2026`을 `build-vs2022`로 바꿉니다.

```powershell
msbuild .\build-vs2026\appsvgviewer\appsvgviewer.vcxproj /m /p:Configuration=Debug /p:Platform=x64 /p:CONF_CAIRO=y
```

#### Visual Studio 문제 해결

| 증상 | 확인할 사항 |
| --- | --- |
| EXTK 프로젝트나 속성 파일을 찾지 못함 | 두 저장소의 상위 폴더가 같은지, `../extk/extk-1.2/`에 해당 버전의 `build-vs2022/` 또는 `build-vs2026/`와 `mkcore/`가 있는지 확인합니다. |
| 예제나 글꼴을 찾지 못함 | `appsvgviewer.exe` 옆의 `res/`에 `Alpine.svg`와 `font/`의 나눔고딕 두 파일이 있는지 확인합니다. |
| Samba 공유에서 실행 직후 `0xc0000022`로 종료 | [접근 거부](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-erref/596a1078-e883-4972-9bbc-49e60bebca55)입니다. 실행 계정에 공유 폴더와 `appsvgviewer.exe`에 대한 읽기·실행 권한이 있는지 확인합니다. |

### MSYS2 UCRT64

Windows x64에서 MSYS2의 **UCRT64** 셸을 열고 다음 패키지를 설치합니다.
저장소를 처음 받을 때는 Git도 설치합니다.

```sh
pacman -S --needed make mingw-w64-ucrt-x86_64-{gcc,pkgconf,icu}
```

`svgviewer/`에서 [Windows 빌드 규칙](appsvgviewer/win32.mk)으로 빌드합니다.
FreeType, libpng, zlib는 EXTK에 포함된 소스에서 `libexgl-support.a`로 빌드해 정적으로 연결합니다.
`make -j4 win32 test`는 SVG 처리, 객체 편집과 도형 변환을 테스트하고 예제 화면을
`out/dbg/appsvgviewer_win32_x64/sample.png`로 저장합니다.

```sh
make -j4 win32
./out/dbg/appsvgviewer_win32_x64_a.exe
make -j4 win32 test
make -j4 win32 release
./out/rel/appsvgviewer_win32_x64_a.exe
```

Cairo를 사용하는 경우 다음과 같이 빌드하고 실행합니다.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-cairo
make -j4 win32 CONF_CAIRO=y test
./out/dbg/appsvgviewer_win32_x64_cairo_a.exe
```

실행할 때는 UCRT64의 DLL을 찾을 수 있도록 같은 셸을 사용합니다.
실행 파일 옆에는 `res/` 디렉터리가 필요합니다.

## 조작

탐색기는 폴더를 펼칠 때 하위 폴더와 SVG, SVGZ 파일을 읽습니다.
탐색기 상단의 세 버튼은 왼쪽부터 실행 디렉터리로 이동, 새로고침, 모두 접기입니다.
이미 열린 파일을 선택하면 기존 탭으로 이동합니다.
각 탭은 배율, 표시 위치, 편집 모드와 실행 취소 기록을 따로 기억합니다.

UI 글자 크기를 바꿔도 파일 트리의 각 행은 글자와 아이콘 위아래에 2픽셀씩 여백을 둡니다.
도구 모음의 버튼 안팎과 탭 표시줄, 상태 표시줄의 위아래 여백은 각각 4픽셀입니다.

| 영역 | 조작 | 동작 |
| --- | --- | --- |
| 탐색기 | 휠, 방향키, Enter | 세로 스크롤, 폴더 이동, 선택 항목 열기 |
| 탐색기 | 하단 스크롤바 드래그, Shift+휠 | 긴 파일명 좌우 스크롤 |
| 탐색기 | F5, Ctrl+B | 탐색기에 포커스가 있을 때 새로고침, 탐색기 표시 전환 |
| 세로 구분선 | 좌우 드래그, 더블클릭 | 탐색기 폭 조절, 기본 폭 복원 |
| 탭 표시줄 | 휠 위·아래, 좌우 버튼 | 왼쪽·오른쪽으로 스크롤 |
| 탭 표시줄 | Ctrl+Tab, Ctrl+Shift+Tab | 다음 탭, 이전 탭 선택 |
| 탭 표시줄 | ×, Ctrl+W | 지정한 탭, 현재 탭 닫기 |
| 도구 모음 | A−, 현재 크기, A+ | UI 글자 크기를 9, 11, 13, 15, 17픽셀 중에서 선택하거나 기본값인 13픽셀로 복원 |
| 도구 모음 | Edit 또는 View, E | 현재 탭의 편집 모드 전환 |
| 편집 | V, N, M, O, L, T, P | 선택, 노드 편집, 사각형, 타원, 선, 텍스트, 베지어 곡선 |
| 편집 | Shift+클릭, Ctrl+클릭 | 그룹 또는 그룹 내부의 개별 객체를 다중 선택 |
| 편집 | 드래그, 방향키, Shift+방향키 | 선택 객체를 자유롭게 또는 1픽셀, 10픽셀씩 이동 |
| 편집 | Ctrl+D, Delete, Ctrl+G, Ctrl+Shift+G | 복제, 삭제, 그룹화, 그룹 해제 |
| 편집 | Ctrl+Z, Ctrl+Y 또는 Ctrl+Shift+Z | 실행 취소, 다시 실행 |
| 문서 | Ctrl+S, Ctrl+Shift+S | 현재 탭을 다른 이름의 SVG로 저장 |
| 문서 | Copy 또는 Ctrl+C | 현재 SVG 또는 편집 중인 선택 항목 복사. 변환에 성공하면 편집용 도형도 포함 |
| 문서 | Ctrl+Shift+C | 편집용 도형만 복사 |
| 문서 | 휠, +, - | 포인터 또는 화면 가운데를 기준으로 확대·축소 |
| 문서 | 보기 모드에서 드래그 또는 방향키, 편집 모드에서 Space+드래그 | 문서 이동 |
| 문서 | F 또는 0, 1 | 화면 맞춤, 원본 크기 |
| 문서 | R, B | 파일 다시 읽기, 흰색·격자·어두운 배경 전환 |
| 파일 선택기 | Ctrl+O, Ctrl+L, Enter | 선택기 열기, 경로 입력, 열기 |
| 메인 윈도우 | Q, Esc | Q로 종료합니다. Esc는 대화상자, 오류, 편집 작업을 먼저 닫고 보기 모드에서 종료합니다. |

복사 직후 상태 표시줄에 **Copied shapes**가 나타나면 클립보드에 편집용 도형이 있습니다.
**Copied SVG only**가 표시되면 현재 SVG만 복사된 상태입니다.
[도형 복사 예제와 지원 범위](docs/README.md#svg를-다른-앱으로-복사하기)를 참고하세요.

## VS Code

Linux x86-64 또는 Windows x64에서 C/C++ 확장을 설치하고 `svgviewer/`를 엽니다.
Windows에서는 UCRT64 셸에서 `code .`로 실행해 빌드 도구와 DLL 경로를 전달합니다.
C/C++ 확장의 IntelliSense 구성은 Linux에서 **Linux X11**, Windows에서 **Win32**를 선택합니다.
Ctrl+Shift+B로 디버그 빌드를 실행합니다.
F5로 예제 또는 현재 편집 중인 SVG를 디버깅하려면 GDB를 설치합니다.
Ubuntu에서는 `sudo apt install gdb`, UCRT64에서는 `pacman -S --needed mingw-w64-ucrt-x86_64-gdb`를 실행합니다.
[디버그 설정](.vscode/launch.json)의 작업 디렉터리는 `appsvgviewer/`입니다.

## 테스트와 화면 캡처

Linux에서 `svgviewer/`를 작업 디렉터리로 사용합니다.
테스트는 파일 트리, SVG 처리, 객체 편집과 저장, 도형 변환, 탭과 화면 입력을 확인합니다.
`--snapshot`은 X 서버 없이 탐색기와 탭을 포함한 화면을 PNG로 저장합니다.
`CONF_X11=n`은 메모리 캔버스에서 테스트와 화면 캡처를 지원합니다.

```sh
make -j4 test
make -j4 CONF_X11=n test
./out/dbg/appsvgviewer_x11_x64_a.bin --snapshot out/dbg/preview.png
```

## 라이선스

앱에는 [MIT 라이선스](LICENSE)를 적용합니다.
EXTK와 글꼴 등 외부 구성 요소의 고지는 [NOTICE](NOTICE)에서 확인하면 됩니다.
