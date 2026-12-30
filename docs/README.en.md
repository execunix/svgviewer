# svgviewer user guide

[Repository setup and build](../README.en.md) · [한국어](README.md)

## First launch

The file tree appears on the left, with the document tabs and SVG on the right.
The explorer starts at the file system root `/`.
It automatically expands the tree to the working directory where you launched the app and selects
that folder.

![Explorer with the appsvgviewer folder selected and the Alpine.svg sample open](img/overview.png)

After [building the app](../README.en.md) on Linux x86-64, run these commands from `svgviewer/`.
The explorer selects `appsvgviewer` and the app opens the default sample,
[Alpine.svg](../appsvgviewer/res/Alpine.svg), as shown above.

```sh
cd appsvgviewer
../out/dbg/appsvgviewer_x11_x64_a.bin
```

The screenshots in this guide were captured at 1280 × 748 pixels with Xvfb on Ubuntu 24.04.
The folders in the explorer and the zoom level in Fit mode vary by environment.

## Find and open files

Click a folder to see its subfolders and `.svg` and `.svgz` files.
Click a file to open it in a new tab.
If a file with the same path is already open, the app switches to its tab.

| Explorer control | Action |
| --- | --- |
| Home button | Select the original launch directory again. |
| Refresh button or F5 | Reload the contents of expanded folders. |
| Collapse All button | Collapse all folders below the root. |
| ↑, ↓ or Page Up, Page Down | Move one row or one page at a time. |
| →, ← | Expand or collapse a folder, move to a child item, or move to the parent folder. |
| Enter or Space | Expand or collapse the selected folder or open the selected file. |

If you know the path, click **Open** at the top or press Ctrl+O to open the file picker.
Press Ctrl+L, enter a folder path, and press Enter to see the contents of that folder.
The screenshot below shows the result of entering the relative path `res` from `appsvgviewer/`.

![The res folder and Alpine.svg in the file picker](img/open.png)

Select a file and press Enter or double-click the file to open it.
Press Alt+↑ to go to the parent folder or Esc to close the picker.

## Work with multiple tabs

When the tabs no longer fit in the tab bar, left and right buttons appear at the right end.
In Bash on Linux, run these commands from `svgviewer/appsvgviewer/` to open eight EXTK sample
diagrams and `Alpine.svg` at once.

```sh
images=../../extk/extk-1.2/docs/refdoc/ko/api/img
../out/dbg/appsvgviewer_x11_x64_a.bin \
    "$images"/{ExButton,ExDialog,ExLayout,ExLink,ExListView,ExRender,ExTimer,ExWidget}.svg \
    res/Alpine.svg
```

A green line appears under the last tab opened, `Alpine.svg`.

![The active Alpine.svg tab at the right end of the tab bar](img/tabs-end.png)

Place the pointer over the tab bar and scroll the wheel up to see earlier tabs.
Scroll down to see later tabs.
Even when the active tab scrolls out of view, the document, zoom level, and file name at the bottom
stay the same.

![Alpine.svg still visible after scrolling to the left end of the tab bar](img/tabs-start.png)

Click the `ExButton.svg` tab on the left to change the document and the selection in the explorer.
Press Ctrl+Tab to select the next tab or Ctrl+Shift+Tab to select the previous tab.
Click × on a tab to close that tab or press Ctrl+W to close the active tab.

![ExButton.svg selected in both the tab bar and the file tree](img/select.png)

## Adjust the explorer width

If file names are cut off, drag the vertical divider between the explorer and the document to
the right.
Drag it to the left to give the document more space.
When you move the pointer over the divider, it changes color and instructions appear at the bottom.

![Full file names visible after dragging the divider to the right](img/splitter.png)

Double-click the divider to restore the default width.
The explorer keeps the width you set when you hide it and show it again with Ctrl+B.
When you shrink the window, the app limits the explorer width to leave room for the document.
When you enlarge the window again, the app restores your chosen width.

## Zoom and pan

Scroll the wheel over the document to zoom in or out around the pointer.
In the example below, scrolling up two steps increased the zoom level from 100% to 156%.
Drag the document to center the area you want to see.

![The mountains and lake in Alpine.svg at 156% zoom](img/zoom.png)

| Control | Action |
| --- | --- |
| +, - | Zoom in or out around the center of the document area. |
| Fit, F, or 0 | Fit the entire document in the view and adjust the zoom level as the window resizes. |
| 1:1 or 1 | Show the document at actual size. |
| Arrow keys | Pan when the document has focus. |
| B | Cycle through white, checkerboard, and dark backgrounds. |
| R | Reload the file in the active tab. |

Each tab remembers its zoom level and position in the document.
If the app cannot read a file, an error appears at the bottom.
Press Esc to clear the error or Q to quit the app.

## Save a screenshot as a PNG

On Linux x86-64, run this command from `svgviewer/`.
The app saves the entire view, including the explorer, tabs, and document, as a PNG and exits.
The command works without an X server.

```sh
./out/dbg/appsvgviewer_x11_x64_a.bin --snapshot out/dbg/preview.png appsvgviewer/res/Alpine.svg
```
