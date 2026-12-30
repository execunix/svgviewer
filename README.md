# svgviewer

[English](README.en.md) · [사용 설명서와 화면 예시](docs/README.md)

Linux X11에서 SVG와 SVGZ 파일을 탐색하고 탭으로 열어 보는 EXTK 앱입니다.
왼쪽 탐색기는 `/`부터 폴더를 표시하고 실행한 작업 디렉터리를 펼쳐 선택합니다.
상단 탭 표시줄에서 휠을 돌리면 열린 문서와 배율을 유지하면서 탭이 좌우로 이동합니다.

![실행 디렉터리와 예제 SVG를 표시한 메인 윈도우](docs/img/overview.png)

## 저장소 준비

처음 설치할 때는 Linux에서 두 저장소를 둘 상위 디렉터리로 이동합니다.
[extk](https://github.com/execunix/extk)를 먼저 받고 같은 위치에서 `svgviewer`를 받습니다.
아래 명령은 GitHub에 공개할 때의 주소를 기준으로 합니다.

```sh
git clone https://github.com/execunix/extk.git
git clone https://github.com/execunix/svgviewer.git
```

```text
work/
├── extk/
│   └── extk-1.2/
│       ├── appcommon/
│       ├── appdemo/
│       ├── libex2/
│       └── mkcore/
└── svgviewer/
    ├── .vscode/
    ├── Makefile
    ├── docs/
    └── appsvgviewer/
        ├── Makefile
        ├── res/
        ├── src/
        └── tests/
```

이미 두 저장소가 있으면 같은 상위 디렉터리에서 다음 순서로 갱신합니다.

```sh
git -C extk pull --ff-only
git -C svgviewer pull --ff-only
```

## 빌드와 실행

Ubuntu 24.04의 터미널에서 빌드 도구와 개발 패키지를 설치합니다.
SVG를 그리려면 librsvg 2.52 이상이 필요합니다.

```sh
sudo apt install build-essential pkg-config gdb libx11-dev librsvg2-dev libpango1.0-dev \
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

## 조작

탐색기는 폴더를 펼칠 때 하위 폴더와 SVG, SVGZ 파일을 읽습니다.
탐색기 상단의 세 버튼은 왼쪽부터 실행 디렉터리로 이동, 새로고침, 모두 접기입니다.
이미 열린 파일을 선택하면 기존 탭으로 이동합니다.
각 탭은 배율과 문서의 표시 위치를 기억합니다.

| 영역 | 조작 | 동작 |
| --- | --- | --- |
| 탐색기 | 휠, 방향키, Enter | 세로 스크롤, 폴더 이동, 선택 항목 열기 |
| 탐색기 | F5, Ctrl+B | 새로고침, 탐색기 표시 전환 |
| 세로 구분선 | 좌우 드래그, 더블클릭 | 탐색기 폭 조절, 기본 폭 복원 |
| 탭 표시줄 | 휠 위·아래, 좌우 버튼 | 왼쪽·오른쪽으로 스크롤 |
| 탭 표시줄 | Ctrl+Tab, Ctrl+Shift+Tab | 다음 탭, 이전 탭 선택 |
| 탭 표시줄 | ×, Ctrl+W | 지정한 탭, 현재 탭 닫기 |
| 문서 | 휠, +, - | 포인터 또는 화면 가운데를 기준으로 확대·축소 |
| 문서 | 드래그, 방향키 | 문서 이동 |
| 문서 | F 또는 0, 1 | 화면 맞춤, 원본 크기 |
| 문서 | R, B | 파일 다시 읽기, 흰색·격자·어두운 배경 전환 |
| 파일 선택기 | Ctrl+O, Ctrl+L, Enter | 선택기 열기, 경로 입력, 열기 |
| 메인 윈도우 | Q, Esc | 종료. Esc는 열린 대화상자나 오류를 먼저 닫습니다. |

## VS Code

Linux x86-64에서 C/C++ 확장을 설치하고 `svgviewer/`를 엽니다.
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
