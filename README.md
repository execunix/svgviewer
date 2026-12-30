# svgviewer

[English](README.en.md) · [사용 설명서와 화면 예시](docs/README.md)

Linux X11과 Windows에서 SVG와 SVGZ 파일을 탐색하고 탭으로 열어 보는 EXTK 앱입니다.
왼쪽 탐색기는 Linux에서 `/`, Windows에서 **This PC**부터 시작합니다.
실행한 작업 디렉터리를 펼쳐 선택합니다.
상단 탭 표시줄에서 휠을 돌리면 열린 문서와 배율을 유지하면서 탭이 좌우로 이동합니다.

![실행 디렉터리와 예제 SVG를 표시한 메인 윈도우](docs/img/overview.png)

## 저장소 준비

Git을 설치한 뒤 Linux 터미널이나 Windows의 PowerShell 또는 MSYS2 UCRT64 셸에서
두 저장소의 상위 디렉터리로 이동합니다.
[extk](https://github.com/execunix/extk)를 먼저 받고 같은 위치에서 `svgviewer`를 받습니다.
아래 명령은 GitHub에 공개할 때의 주소를 기준으로 합니다.

```sh
git clone https://github.com/execunix/extk.git
git clone https://github.com/execunix/svgviewer.git
```

아래 구조에서 `gtk/`는 Visual Studio로 빌드할 때 사용하는 SDK 디렉터리입니다.

```text
work/
├── extk/
│   └── extk-1.2/
│       ├── appcommon/
│       ├── appdemo/
│       ├── build-vs2022/
│       ├── build-vs2026/
│       ├── libex2/
│       └── mkcore/
├── gtk/
│   ├── bin/
│   ├── include/
│   └── lib/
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

## Linux 빌드와 실행

Ubuntu 24.04의 터미널에서 빌드 도구와 개발 패키지를 설치합니다.
SVG를 그리려면 librsvg 2.52 이상이 필요합니다.

```sh
sudo apt install build-essential pkg-config gdb libx11-dev libxcb1-dev librsvg2-dev libpango1.0-dev \
    libcairo2-dev libpixman-1-dev libfreetype-dev libfontconfig1-dev libpng-dev \
    libjpeg-dev zlib1g-dev libharfbuzz-dev libicu-dev
```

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

기본 빌드는 `svgviewer/`에서 본 상대 경로 `../extk/extk-1.2/`를 사용합니다.
다른 EXTK를 사용하려면 `local.mk`에서 `EXTK_DIR`을 `extk-1.2/`의 경로로 지정합니다.
`local.mk`, `out/`, `pkg/`와 로컬 링크는 Git에서 제외합니다.
실행 파일을 옮길 때는 같은 디렉터리의 `res/`도 함께 옮깁니다.

## Windows 빌드와 실행

### Visual Studio 2022와 2026

Visual Studio에서 **C++를 사용한 데스크톱 개발** 워크로드와 Windows SDK를 설치합니다.
[Gvsbuild 2026.12.0](https://github.com/wingtk/gvsbuild/releases/tag/2026.12.0)에서
`GTK3_Gvsbuild_2026.12.0_x64.zip`을 받아 `svgviewer/`와 나란히 둔 `gtk/`에 풉니다.
다른 곳에 풀었다면 Visual Studio를 시작하기 전에 `SVGVIEWER_GTK` 환경 변수를
`bin/`, `include/`, `lib/`가 있는 SDK 디렉터리로 지정합니다.

설치한 버전의 솔루션을 열고 **x64**와 **Debug** 또는 **Release**를 선택합니다.
F5를 누르면 EXTK와 앱을 빌드하고 SDK의 `bin/`에서 DLL을 찾아 실행합니다.

| 버전 | 솔루션 | 실행 파일과 `res/` 위치 |
| --- | --- | --- |
| Visual Studio 2022 | [svgviewer-x64.sln](build-vs2022/svgviewer-x64.sln) | `build-vs2022/appsvgviewer/x64/Debug/` 또는 `Release/` |
| Visual Studio 2026 | [svgviewer-vs2026.sln](build-vs2026/svgviewer-vs2026.sln) | `build-vs2026/appsvgviewer/x64/Debug/` 또는 `Release/` |

명령줄에서는 설치한 버전의 Developer PowerShell을 열고 `svgviewer/`에서
아래 명령 중 하나를 실행합니다.

```powershell
# Visual Studio 2022
msbuild .\build-vs2022\svgviewer-x64.sln /m /p:Configuration=Debug /p:Platform=x64

# Visual Studio 2026
msbuild .\build-vs2026\svgviewer-vs2026.sln /m /p:Configuration=Release /p:Platform=x64
```

Visual Studio 밖에서 실행할 때는 SDK의 `bin/`을 `PATH` 앞에 추가합니다.
아래 예제는 같은 PowerShell에서 2022의 Debug 빌드를 실행합니다.

```powershell
if (-not $env:SVGVIEWER_GTK) { $env:SVGVIEWER_GTK = (Resolve-Path ..\gtk).Path }
$env:Path = "$env:SVGVIEWER_GTK\bin;$env:Path"
.\build-vs2022\appsvgviewer\x64\Debug\appsvgviewer.exe
```

### MSYS2 UCRT64

Windows x64에서 MSYS2의 **UCRT64** 셸을 열고 아래 패키지를 설치합니다.
두 저장소를 처음 받는 경우에는 Git을 설치한 뒤 위의 저장소 준비 절차를 따릅니다.

```sh
pacman -S --needed git make mingw-w64-ucrt-x86_64-{gcc,gdb,pkgconf,cairo,freetype,libjpeg-turbo,libpng,harfbuzz,icu,librsvg,pango}
```

`svgviewer/`에서 [Windows 빌드 규칙](appsvgviewer/win32.mk)으로 빌드합니다.
`test`는 예제 화면을 PNG로 저장하고 파일이 생성됐는지 확인합니다.

```sh
make -j4 win32
./out/dbg/appsvgviewer_win32_x64_a.exe
make -j4 win32 test
make -j4 win32 release
./out/rel/appsvgviewer_win32_x64_a.exe
```

실행할 때는 UCRT64의 DLL을 찾을 수 있도록 같은 셸을 사용합니다.
실행 파일 옆에는 `res/` 디렉터리가 필요합니다.

## 조작

탐색기는 폴더를 펼칠 때 하위 폴더와 SVG, SVGZ 파일을 읽습니다.
탐색기 상단의 세 버튼은 왼쪽부터 실행 디렉터리로 이동, 새로고침, 모두 접기입니다.
이미 열린 파일을 선택하면 기존 탭으로 이동합니다.
각 탭은 배율과 문서의 표시 위치를 기억합니다.

| 영역 | 조작 | 동작 |
| --- | --- | --- |
| 탐색기 | 휠, 방향키, Enter | 세로 스크롤, 폴더 이동, 선택 항목 열기 |
| 탐색기 | 하단 스크롤바 드래그, Shift+휠 | 긴 파일명 좌우 스크롤 |
| 탐색기 | F5, Ctrl+B | 새로고침, 탐색기 표시 전환 |
| 세로 구분선 | 좌우 드래그, 더블클릭 | 탐색기 폭 조절, 기본 폭 복원 |
| 탭 표시줄 | 휠 위·아래, 좌우 버튼 | 왼쪽·오른쪽으로 스크롤 |
| 탭 표시줄 | Ctrl+Tab, Ctrl+Shift+Tab | 다음 탭, 이전 탭 선택 |
| 탭 표시줄 | ×, Ctrl+W | 지정한 탭, 현재 탭 닫기 |
| 도구 모음 | A−, 현재 크기, A+ | UI 글자 크기를 9, 11, 13, 15, 17픽셀 중에서 선택하거나 기본값인 13픽셀로 복원 |
| 문서 | Copy 또는 Ctrl+C | 현재 탭의 SVG 전체를 클립보드에 복사 |
| 문서 | 휠, +, - | 포인터 또는 화면 가운데를 기준으로 확대·축소 |
| 문서 | 드래그, 방향키 | 문서 이동 |
| 문서 | F 또는 0, 1 | 화면 맞춤, 원본 크기 |
| 문서 | R, B | 파일 다시 읽기, 흰색·격자·어두운 배경 전환 |
| 파일 선택기 | Ctrl+O, Ctrl+L, Enter | 선택기 열기, 경로 입력, 열기 |
| 메인 윈도우 | Q, Esc | 종료. Esc는 열린 대화상자나 오류를 먼저 닫습니다. |

## VS Code

Linux x86-64 또는 Windows x64에서 C/C++ 확장을 설치하고 `svgviewer/`를 엽니다.
Windows에서는 UCRT64 셸에서 `code .`로 실행해 빌드 도구와 DLL 경로를 전달합니다.
C/C++ 확장의 IntelliSense 구성은 Linux에서 **Linux X11**, Windows에서 **Win32**를 선택합니다.
Ctrl+Shift+B로 디버그 빌드를 실행합니다.
F5로 예제 또는 현재 편집 중인 SVG를 GDB에서 실행합니다.
[디버그 설정](.vscode/launch.json)의 작업 디렉터리는 `appsvgviewer/`입니다.

## 테스트와 화면 캡처

Linux에서 `svgviewer/`를 작업 디렉터리로 사용합니다.
테스트는 파일 트리, SVG 처리, 탭과 화면 입력을 확인합니다.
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
