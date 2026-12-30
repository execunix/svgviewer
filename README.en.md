# svgviewer

[한국어](README.md) · [User guide and screenshots](docs/README.en.md)

svgviewer is an EXTK app for browsing SVG and SVGZ files and opening them in tabs on Linux with X11.
The explorer on the left shows folders starting at `/`.
It expands and selects the working directory where you launched the app.
Scrolling the wheel over the tab bar moves the tabs horizontally while keeping the active document
and its zoom level unchanged.

![Main window showing the launch directory and sample SVG](docs/img/overview.png)

## Set up the repositories

On Linux, start in the parent directory where you want to keep both repositories.
Clone [extk](https://github.com/execunix/extk) first, then clone `svgviewer` in the same directory.
The commands below use the URLs planned for the public GitHub repositories.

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

If you already have both repositories, update them in this order from their parent directory.

```sh
git -C extk pull --ff-only
git -C svgviewer pull --ff-only
```

## Build and run

Install the build tools and development packages in a terminal on Ubuntu 24.04.
Rendering SVG files requires librsvg 2.52 or later.

```sh
sudo apt install build-essential pkg-config gdb libx11-dev librsvg2-dev libpango1.0-dev \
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

## Controls

When you expand a folder, the explorer reads its subfolders, SVG files, and SVGZ files.
From left to right, the three buttons at the top of the explorer go to the launch directory,
refresh the tree, and collapse all folders.
Selecting an open file switches to its existing tab.
Each tab remembers its zoom level and position in the document.

| Area | Control | Action |
| --- | --- | --- |
| Explorer | Wheel, arrow keys, Enter | Scroll vertically, navigate folders, or open the selected item |
| Explorer | F5, Ctrl+B | Refresh the tree or toggle the explorer |
| Vertical divider | Drag left or right, double-click | Resize the explorer or restore its default width |
| Tab bar | Wheel up or down, left and right buttons | Scroll left or right |
| Tab bar | Ctrl+Tab, Ctrl+Shift+Tab | Select the next or previous tab |
| Tab bar | ×, Ctrl+W | Close a specific tab or the active tab |
| Document | Wheel, +, - | Zoom around the pointer or the center of the view |
| Document | Drag, arrow keys | Pan the document |
| Document | F or 0, 1 | Fit the document to the view or show it at actual size |
| Document | R, B | Reload the file or cycle through white, checkerboard, and dark backgrounds |
| File picker | Ctrl+O, Ctrl+L, Enter | Open the picker, enter a path, or open the file |
| Main window | Q, Esc | Quit. Esc dismisses an open dialog or error first. |

## VS Code

On Linux x86-64, install the C/C++ extension and open `svgviewer/`.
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
