# svgviewer

[한국어](README.md) · [User guide](docs/README.en.md) · [Windows builds](#build-and-run-on-windows) · [Troubleshooting](#troubleshoot-visual-studio)

svgviewer is an EXTK app for browsing and editing SVG and SVGZ files in tabs on Linux with X11 and on Windows.
Use **Edit** or **E** to [edit objects](docs/README.en.md#edit-objects) and Ctrl+S to save an SVG copy.
The explorer on the left starts at `/` on Linux and **This PC** on Windows.
It expands and selects the working directory where you launched the app.
Scrolling the wheel over the tab bar moves the tabs horizontally while keeping the active document
and its zoom level unchanged.
To edit text and shapes on a slide, [copy shapes only with Ctrl+Shift+C](docs/README.en.md#copy-an-svg-to-another-app).

![Main window showing the launch directory and sample SVG](docs/img/overview.png)

## Set up the repositories

Install Git and open a Linux terminal, PowerShell on Windows, or an MSYS2 UCRT64 shell.
Start in the parent directory where you want to keep both repositories.
Clone [extk](https://github.com/execunix/extk) first, then clone `svgviewer` in the same directory.

```sh
git clone https://github.com/execunix/extk.git
git clone https://github.com/execunix/svgviewer.git
```

Keep both repositories in the same parent directory. The build uses the EXTK sources and fonts in `extk-1.2/`.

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

If you already have both repositories, update them in this order from their parent directory.

```sh
git -C extk pull --ff-only
git -C svgviewer pull --ff-only
```

### EXTK and build dependencies

The viewer parses XML and SVG internally and uses EXGL for the document and UI by default (`CONF_CAIRO=n`).
With `CONF_CAIRO=y`, the viewer's draw callbacks use Cairo to display the viewport and draw the UI and editing tools.
Both builds use EXGL to render SVG documents and draw standard EXTK widgets.
No separate SVG rendering SDK is required.
Use an EXTK revision that provides `libex2/exgl/exgl.h`, `ExCanvas::gc()`, and `libexux`.
Rebuild the viewer and both libraries together after updating EXTK.

[WgtSvg](appsvgviewer/src/view/wgtsvg.cpp) renders the active document to a reusable viewport canvas.
Each draw callback borrows the destination canvas's `ExglCtx` or `AppGl`, clips to the supplied rectangles,
and restores the caller's path and drawing state.
Snapshots read the pixels from `ExCanvas::fbo`.

See [SVG support and limitations](docs/README.en.md#svg-support-and-limitations).

| Build | System libraries | Libraries built from the EXTK checkout |
| --- | --- | --- |
| Linux | ICU, X11 and XCB for X11 builds | libex2, libexux, FreeType, libpng, zlib |
| Visual Studio x64 | Windows APIs and `icu.lib` from the Windows SDK | libex2, libexux, FreeType, libpng, libjpeg, zlib |
| MSYS2 UCRT64 | Windows APIs and ICU from UCRT64 | libex2, libexux, FreeType, libpng, zlib |

The table lists the default build dependencies. When Cairo is enabled, the app also compiles
`appcommon/appgl.cpp` from EXTK. GNU Make links Cairo and FreeType using the `cairo-ft` settings
from `pkg-config`. Visual Studio uses Cairo and Pixman from the EXTK checkout.

All builds copy the sample `Alpine.svg` and the fonts `font/NanumGothic.ttf` and
`font/NanumGothicBold.ttf` into `res/` next to the executable.
When moving the executable, take the entire `res/` directory with it.

## Build and run on Linux

On Ubuntu 24.04, install the tools and development packages for the default X11 build.

```sh
sudo apt install build-essential libicu-dev libx11-dev libxcb1-dev
```

If you need only screenshots and tests, build with `CONF_X11=n`.
You can omit `libx11-dev` and `libxcb1-dev` for this configuration.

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

For Cairo, install the additional development packages. GNU Make adds `_cairo` to the
object directory and executable names so both builds can coexist.

```sh
sudo apt install pkg-config libcairo2-dev
make -j4 CONF_CAIRO=y test
make -j4 CONF_CAIRO=y CONF_X11=n test
make -j4 CONF_CAIRO=y release
./out/rel/appsvgviewer_x11_x64_cairo_a.bin
```

By default, GNU Make uses `../extk/extk-1.2/` relative to `svgviewer/`.
To use a different EXTK checkout, set `EXTK_DIR` in `local.mk` to the path to `extk-1.2/`.
Git ignores `local.mk`, `out/`, `pkg/`, and local links.

## Build and run on Windows

Both solutions reference the matching Visual Studio projects for `libexux` and `libex2`
in the EXTK checkout.
The [MSYS2 build rules](appsvgviewer/win32.mk) compile the same widget sources in `libex2/exux/`.

| Windows build | Example x64 Debug static library |
| --- | --- |
| Visual Studio 2022 | `../extk/extk-1.2/build-vs2022/libexux/x64/Debug/libexux.lib` |
| Visual Studio 2026 | `../extk/extk-1.2/build-vs2026/libexux/x64/Debug/libexux.lib` |
| MSYS2 UCRT64 | `out/dbg/appsvgviewer_win32_x64/libexux.a` |

### Visual Studio 2022 and 2026

Install the **Desktop development with C++** workload and the Windows SDK in Visual Studio.
With the two repositories laid out as shown above, you can build and run the app without
configuring an additional SDK, setting environment variables, or copying third-party DLLs.
The [shared build settings](appsvgviewer/visual-studio.props) statically link EXTK's
`libft.lib`, `libpng.lib`, `libjpeg.lib`, and `libz.lib` and use `icu.lib` from the Windows SDK.

Open the solution for your version and select **x64** and either **Debug** or **Release**.
Press F5 to build EXTK and the app and run it with `appsvgviewer/` as the working directory.

| Version | Solution | Directory for the executable and `res/` |
| --- | --- | --- |
| Visual Studio 2022 | [svgviewer-x64.sln](build-vs2022/svgviewer-x64.sln) | `build-vs2022/appsvgviewer/x64/Debug/` or `Release/` |
| Visual Studio 2026 | [svgviewer-vs2026.sln](build-vs2026/svgviewer-vs2026.sln) | `build-vs2026/appsvgviewer/x64/Debug/` or `Release/` |

For a command-line build, open Developer PowerShell for your version of Visual Studio.
Run the matching command from `svgviewer/`. For a release build, replace `Debug` with `Release`.

```powershell
# Visual Studio 2022
msbuild .\build-vs2022\svgviewer-x64.sln /m /p:Configuration=Debug /p:Platform=x64

# Visual Studio 2026
msbuild .\build-vs2026\svgviewer-vs2026.sln /m /p:Configuration=Debug /p:Platform=x64
```

For Cairo, build the app project with `/p:CONF_CAIRO=y`. This example places the executable
and resources in `x64/Debug/cairo/`. For Visual Studio 2022, replace `build-vs2026` with `build-vs2022`.

```powershell
msbuild .\build-vs2026\appsvgviewer\appsvgviewer.vcxproj /m /p:Configuration=Debug /p:Platform=x64 /p:CONF_CAIRO=y
```

#### Troubleshoot Visual Studio

| Symptom | What to check |
| --- | --- |
| Missing EXTK project or property sheet | Verify that both repositories share a parent directory. Check for `mkcore/` and the matching `build-vs2022/` or `build-vs2026/` under `../extk/extk-1.2/`. |
| Missing sample or fonts | Check for `Alpine.svg` and the two NanumGothic files under `font/` in the `res/` directory beside `appsvgviewer.exe`. |
| The app exits with `0xc0000022` at startup on a Samba share | This means [access denied](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-erref/596a1078-e883-4972-9bbc-49e60bebca55). Check the running account's read and execute permissions on the shared directory and `appsvgviewer.exe`. |

### MSYS2 UCRT64

On Windows x64, open an MSYS2 **UCRT64** shell and install these packages.
Install Git as well if you still need to clone the repositories.

```sh
pacman -S --needed make mingw-w64-ucrt-x86_64-{gcc,pkgconf,icu}
```

From `svgviewer/`, build with the [Windows build rules](appsvgviewer/win32.mk).
The build compiles FreeType, libpng, and zlib from the EXTK checkout into
`libexgl-support.a` and links them statically.
`make -j4 win32 test` tests SVG handling, editing, and shape conversion, then saves the sample view
to `out/dbg/appsvgviewer_win32_x64/sample.png`.

```sh
make -j4 win32
./out/dbg/appsvgviewer_win32_x64_a.exe
make -j4 win32 test
make -j4 win32 release
./out/rel/appsvgviewer_win32_x64_a.exe
```

To build and run the Cairo version, use these commands.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-cairo
make -j4 win32 CONF_CAIRO=y test
./out/dbg/appsvgviewer_win32_x64_cairo_a.exe
```

Run the executable from the same shell so it can find the UCRT64 DLLs.
Keep the `res/` directory next to the executable.

## Controls

When you expand a folder, the explorer reads its subfolders, SVG files, and SVGZ files.
From left to right, the three buttons at the top of the explorer go to the launch directory,
refresh the tree, and collapse all folders.
Selecting an open file switches to its existing tab.
Each tab remembers its zoom, position, editing mode, and undo history.

At every UI font size, the file tree leaves two pixels above and below each label and icon.
The toolbar leaves four pixels above and below each button. The buttons, tab bar,
and status bar also leave four pixels above and below their text and icons.

| Area | Control | Action |
| --- | --- | --- |
| Explorer | Wheel, arrow keys, Enter | Scroll vertically, navigate folders, or open the selected item |
| Explorer | Drag the bottom scrollbar, Shift+wheel | Scroll long file names horizontally |
| Explorer | F5, Ctrl+B | Refresh the tree when it has focus or toggle the explorer |
| Vertical divider | Drag left or right, double-click | Resize the explorer or restore its default width |
| Tab bar | Wheel up or down, left and right buttons | Scroll left or right |
| Tab bar | Ctrl+Tab, Ctrl+Shift+Tab | Select the next or previous tab |
| Tab bar | ×, Ctrl+W | Close a specific tab or the active tab |
| Toolbar | A−, current size, A+ | Choose a UI font size of 9, 11, 13, 15, or 17 pixels or reset it to the default of 13 pixels |
| Toolbar | Edit or View, E | Toggle edit mode in the active tab |
| Edit | V, N, M, O, L, T, P | Select, edit nodes, or add rectangles, ellipses, lines, text, and Bezier curves |
| Edit | Shift+click, Ctrl+click | Toggle groups or individual objects inside groups |
| Edit | Drag, arrows, Shift+arrows | Move the selection freely or by 1 or 10 pixels |
| Edit | Ctrl+D, Delete, Ctrl+G, Ctrl+Shift+G | Duplicate, delete, group, or ungroup |
| Edit | Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | Undo or redo |
| Document | Ctrl+S, Ctrl+Shift+S | Save the current tab as an SVG file |
| Document | Copy or Ctrl+C | Copy the current SVG or edit selection with editable shapes when supported |
| Document | Ctrl+Shift+C | Copy editable shapes only |
| Document | Wheel, +, - | Zoom around the pointer or the center of the view |
| Document | Drag or use arrows in View, Space+drag in Edit | Pan the document |
| Document | F or 0, 1 | Fit the document to the view or show it at actual size |
| Document | R, B | Reload the file or cycle through white, checkerboard, and dark backgrounds |
| File picker | Ctrl+O, Ctrl+L, Enter | Open the picker, enter a path, or open the file |
| Main window | Q, Esc | Q quits. Esc dismisses dialogs or errors and exits editing before it quits from View. |

**Copied shapes** means the clipboard contains editable objects.
**Copied SVG only** means the clipboard contains just the current SVG.
See the [slide example and supported elements](docs/README.en.md#copy-an-svg-to-another-app).

## VS Code

On Linux x86-64 or Windows x64, install the C/C++ extension and open `svgviewer/`.
On Windows, launch VS Code with `code .` in the UCRT64 shell to inherit the tool and DLL paths.
For IntelliSense, select **Linux X11** on Linux or **Win32** on Windows in the C/C++ extension.
Press Ctrl+Shift+B to build the debug version.
To debug the sample SVG or the SVG you are editing with F5, install GDB.
Run `sudo apt install gdb` on Ubuntu or `pacman -S --needed mingw-w64-ucrt-x86_64-gdb` in UCRT64.
The [debug configuration](.vscode/launch.json) uses `appsvgviewer/` as the working directory.

## Tests and screenshots

Run these commands from `svgviewer/` on Linux.
The tests check the file tree, SVG handling, object editing and saving, shape conversion, tabs, and user input.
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
