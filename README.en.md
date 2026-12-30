# svgviewer

[한국어](README.md) · [User guide and screenshots](docs/README.en.md)

svgviewer is an EXTK app for browsing SVG and SVGZ files in tabs on Linux with X11 and on Windows.
The explorer on the left starts at `/` on Linux and **This PC** on Windows.
It expands and selects the working directory where you launched the app.
Scrolling the wheel over the tab bar moves the tabs horizontally while keeping the active document
and its zoom level unchanged.

![Main window showing the launch directory and sample SVG](docs/img/overview.png)

## Set up the repositories

Install Git and open a Linux terminal, PowerShell on Windows, or an MSYS2 UCRT64 shell.
Start in the parent directory where you want to keep both repositories.
Clone [extk](https://github.com/execunix/extk) first, then clone `svgviewer` in the same directory.
The commands below use the URLs planned for the public GitHub repositories.

```sh
git clone https://github.com/execunix/extk.git
git clone https://github.com/execunix/svgviewer.git
```

In the layout below, `gtk/` is the SDK directory for Visual Studio builds.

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

If you already have both repositories, update them in this order from their parent directory.

```sh
git -C extk pull --ff-only
git -C svgviewer pull --ff-only
```

## Build and run on Linux

Install the build tools and development packages in a terminal on Ubuntu 24.04.
Rendering SVG files requires librsvg 2.52 or later.

```sh
sudo apt install build-essential pkg-config gdb libx11-dev libxcb1-dev librsvg2-dev libpango1.0-dev \
    libcairo2-dev libpixman-1-dev libfreetype-dev libfontconfig1-dev libpng-dev \
    libjpeg-dev zlib1g-dev libharfbuzz-dev libicu-dev
```

From the parent directory, change to `svgviewer/`, build the X11 app, and run it.
The [app Makefile](appsvgviewer/Makefile) also builds the EXTK libraries.

```sh
cd svgviewer
make -j4
./out/dbg/appsvgviewer_x11_x64_a.bin
```

The executable names shown here are for x86-64.
Without arguments, the app opens [Alpine.svg](appsvgviewer/res/Alpine.svg).
If you specify multiple files, the app opens each one in a tab and displays the last tab.

```sh
./out/dbg/appsvgviewer_x11_x64_a.bin appsvgviewer/res/Alpine.svg
make -j4 release
./out/rel/appsvgviewer_x11_x64_a.bin
```

By default, the build uses `../extk/extk-1.2/` relative to `svgviewer/`.
To use a different EXTK checkout, set `EXTK_DIR` in `local.mk` to the path to `extk-1.2/`.
Git ignores `local.mk`, `out/`, `pkg/`, and local links.
When moving the executable, also move the `res/` directory next to it.

## Build and run on Windows

### Visual Studio 2022 and 2026

Install the **Desktop development with C++** workload and the Windows SDK in Visual Studio.
Download `GTK3_Gvsbuild_2026.12.0_x64.zip` from
[Gvsbuild 2026.12.0](https://github.com/wingtk/gvsbuild/releases/tag/2026.12.0).
Extract the archive into `gtk/` next to `svgviewer/`.
If you use another location, set the `SVGVIEWER_GTK` environment variable to the SDK directory
containing `bin/`, `include/`, and `lib/` before starting Visual Studio.

Open the solution for your version and select **x64** and either **Debug** or **Release**.
Press F5 to build EXTK and the app and run it with the DLLs from the SDK's `bin/` directory.

| Version | Solution | Directory for the executable and `res/` |
| --- | --- | --- |
| Visual Studio 2022 | [svgviewer-x64.sln](build-vs2022/svgviewer-x64.sln) | `build-vs2022/appsvgviewer/x64/Debug/` or `Release/` |
| Visual Studio 2026 | [svgviewer-vs2026.sln](build-vs2026/svgviewer-vs2026.sln) | `build-vs2026/appsvgviewer/x64/Debug/` or `Release/` |

For a command-line build, open Developer PowerShell for your version of Visual Studio.
Run the matching command from `svgviewer/`.

```powershell
# Visual Studio 2022
msbuild .\build-vs2022\svgviewer-x64.sln /m /p:Configuration=Debug /p:Platform=x64

# Visual Studio 2026
msbuild .\build-vs2026\svgviewer-vs2026.sln /m /p:Configuration=Release /p:Platform=x64
```

To run the app outside Visual Studio, prepend the SDK's `bin/` directory to `PATH`.
This example runs the 2022 Debug build in the same PowerShell session.

```powershell
if (-not $env:SVGVIEWER_GTK) { $env:SVGVIEWER_GTK = (Resolve-Path ..\gtk).Path }
$env:Path = "$env:SVGVIEWER_GTK\bin;$env:Path"
.\build-vs2022\appsvgviewer\x64\Debug\appsvgviewer.exe
```

### MSYS2 UCRT64

On Windows x64, open an MSYS2 **UCRT64** shell and install these packages.
If you are cloning the repositories for the first time, install Git before following the setup
steps above.

```sh
pacman -S --needed git make mingw-w64-ucrt-x86_64-{gcc,gdb,pkgconf,cairo,freetype,libjpeg-turbo,libpng,harfbuzz,icu,librsvg,pango}
```

From `svgviewer/`, build with the [Windows build rules](appsvgviewer/win32.mk).
The `test` target saves the sample view as a PNG and checks that the file exists.

```sh
make -j4 win32
./out/dbg/appsvgviewer_win32_x64_a.exe
make -j4 win32 test
make -j4 win32 release
./out/rel/appsvgviewer_win32_x64_a.exe
```

Run the executable from the same shell so it can find the UCRT64 DLLs.
Keep the `res/` directory next to the executable.

## Controls

When you expand a folder, the explorer reads its subfolders, SVG files, and SVGZ files.
From left to right, the three buttons at the top of the explorer go to the launch directory,
refresh the tree, and collapse all folders.
Selecting an open file switches to its existing tab.
Each tab remembers its zoom level and position in the document.

| Area | Control | Action |
| --- | --- | --- |
| Explorer | Wheel, arrow keys, Enter | Scroll vertically, navigate folders, or open the selected item |
| Explorer | Drag the bottom scrollbar, Shift+wheel | Scroll long file names horizontally |
| Explorer | F5, Ctrl+B | Refresh the tree or toggle the explorer |
| Vertical divider | Drag left or right, double-click | Resize the explorer or restore its default width |
| Tab bar | Wheel up or down, left and right buttons | Scroll left or right |
| Tab bar | Ctrl+Tab, Ctrl+Shift+Tab | Select the next or previous tab |
| Tab bar | ×, Ctrl+W | Close a specific tab or the active tab |
| Toolbar | A−, current size, A+ | Choose a UI font size of 9, 11, 13, 15, or 17 pixels or reset it to the default of 13 pixels |
| Document | Copy or Ctrl+C | Copy the entire SVG in the active tab to the clipboard |
| Document | Wheel, +, - | Zoom around the pointer or the center of the view |
| Document | Drag, arrow keys | Pan the document |
| Document | F or 0, 1 | Fit the document to the view or show it at actual size |
| Document | R, B | Reload the file or cycle through white, checkerboard, and dark backgrounds |
| File picker | Ctrl+O, Ctrl+L, Enter | Open the picker, enter a path, or open the file |
| Main window | Q, Esc | Quit. Esc dismisses an open dialog or error first. |

## VS Code

On Linux x86-64 or Windows x64, install the C/C++ extension and open `svgviewer/`.
On Windows, launch VS Code with `code .` in the UCRT64 shell to inherit the tool and DLL paths.
For IntelliSense, select **Linux X11** on Linux or **Win32** on Windows in the C/C++ extension.
Press Ctrl+Shift+B to build the debug version.
Press F5 to run the app under GDB with the sample SVG or the SVG you are editing.
The [debug configuration](.vscode/launch.json) uses `appsvgviewer/` as the working directory.

## Tests and screenshots

Run these commands from `svgviewer/` on Linux.
The tests check the file tree, SVG handling, tabs, and user input.
`--snapshot` saves the screen, including the explorer and tabs, as a PNG without an X server.
With `CONF_X11=n`, tests and screenshots use an in-memory canvas.

```sh
make -j4 test
make -j4 CONF_X11=n test
./out/dbg/appsvgviewer_x11_x64_a.bin --snapshot out/dbg/preview.png
```

## License

The app uses the [MIT License](LICENSE).
See [NOTICE](NOTICE) for notices covering EXTK, fonts, and other external components.
