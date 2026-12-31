# svgviewer user guide

[Repository setup and build](../README.en.md) · [SVG support](#svg-support-and-limitations) · [Edit objects](#edit-objects) · [Copy shapes](#copy-an-svg-to-another-app) · [한국어](README.md)

## First launch

The file tree appears on the left, with the document tabs and SVG on the right.
The explorer starts at the file system root `/` on Linux and **This PC** on Windows.
It automatically expands the tree to the working directory where you launched the app and selects
that folder.

![Explorer with the appsvgviewer folder selected and the Alpine.svg sample open](img/overview.png)

On Windows, open the [Visual Studio solution](../README.en.md#visual-studio-2022-and-2026) and press F5.
The viewer starts in `appsvgviewer/` and opens `Alpine.svg`.
If you move the executable, take the `res/` folder containing the sample and fonts with it.

After [building the app](../README.en.md#build-and-run-on-linux) on Linux x86-64, run these commands from `svgviewer/`.
The explorer selects `appsvgviewer` and the app opens the default sample,
[Alpine.svg](../appsvgviewer/res/Alpine.svg), as shown above.

```sh
cd appsvgviewer
../out/dbg/appsvgviewer_x11_x64_a.bin
```

The screenshots in this guide were captured at 1280 × 748 pixels with Xvfb on Ubuntu 24.04.
The folders in the explorer, Fit zoom level, fonts, and some shapes may vary by environment or version.

## Find and open files

Click a folder to see its subfolders and `.svg` and `.svgz` files.
Click a file to open it in a new tab.
If a file with the same path is already open, the app switches to its tab.

| Explorer control | Action |
| --- | --- |
| Home button | Select the original launch directory again. |
| Refresh button or F5 | Reload expanded folders. F5 applies here when the explorer has focus. |
| Collapse All button | Collapse all folders below the root. |
| ↑, ↓ or Page Up, Page Down | Move one row or one page at a time. |
| →, ← | Expand or collapse a folder, move to a child item, or move to the parent folder. |
| Enter or Space | Expand or collapse the selected folder or open the selected file. |

When indentation and file names exceed the explorer width, a horizontal scrollbar appears at
the bottom.
Drag the thumb left or right, or click the track on either side to move one page at a time.
In the explorer, hold Shift and scroll up to move left or down to move right.
You can also use a horizontal wheel.

![Explorer scrolled right to show the ends of file names in nested folders](img/horizontal-scroll.png)

If you know the path, click **Open** at the top or press Ctrl+O to open the file picker.
Press Ctrl+L, type a path, and press Enter. A folder path updates the list and a file path opens the document.
Relative paths start from the folder shown in the picker.
The screenshot below shows the result of entering the relative path `res` from `appsvgviewer/`.

![The res folder and Alpine.svg in the file picker](img/open.png)

Select a file and press Enter or double-click the file to open it.
Press Alt+↑ to go to the parent folder or Esc to close the picker.

## SVG support and limitations

The viewer opens UTF-8 SVG files and gzip-compressed SVGZ files up to **64 MiB**.
For SVGZ files, the decompressed SVG must also fit within 64 MiB.

The built-in renderer displays rectangles, circles, ellipses, lines, polylines, polygons,
paths, and basic text. It also supports groups, transforms, linear and radial gradients, `<use>`
references within the document, and simple style rules based on element names, classes, or IDs.

If the status bar shows **Some SVG features omitted**, the preview skipped elements or effects.
Saving or copying the entire SVG retains omitted elements.

- Filters, masks, clipping paths, `<image>` elements, and complex CSS may be missing or look different.
  The viewer does not load images, fonts, or stylesheets from external files or the network.
- By default, the viewer displays text using `NanumGothic.ttf` and `NanumGothicBold.ttf` from
  `res/font/`. Substituting these fonts can change the width and position of labels.
  Characters missing from these fonts may display incorrectly.

## Edit objects

Click **Edit** or press **E** in the active tab. The editing tools appear below the tabs
and the **Properties** panel opens on the right. Hover over a tool for a status bar hint.
Click **View** or press **E** again to return to the viewer with your changes intact.

### Change a label and save a copy

1. Launch from `appsvgviewer/`, press Ctrl+O and Ctrl+L, enter
   `../../extk/extk-1.2/docs/refdoc/ko/api/img/ExButton.svg`, and press Enter.
2. Click **Edit** and double-click **Confirm** inside the left button in the diagram.
   Type `Approved` in the **Text** field and press Enter.
3. In **Fill**, press Ctrl+A, type `#BD3291`, and press Enter.
   To copy just this label to a slide, press Ctrl+Shift+C.
4. Click **Save as** or press Ctrl+S. The suggested name is `ExButton-edited.svg`.
   Choose a writable folder and press Enter. The current tab now points to the saved file.

### Select and transform objects

| Control | Action |
| --- | --- |
| V, click, drag from empty space | Use the selection tool to pick one object or enclose several objects completely in a rectangle. |
| Shift+click, Ctrl+click | Toggle a whole object or group, or toggle individual objects inside a group. |
| Double-click, Ctrl+A | Select a member inside a group or select everything. Double-clicking text focuses its input field. |
| Drag an object, arrows, Shift+arrows | Move freely or by 1 or 10 document pixels. |
| Eight square handles, circle handle | Resize the selection or rotate it about its center. |
| Ctrl+D, Delete | Duplicate or delete the selection. |
| Ctrl+G, Ctrl+Shift+G | Group objects with a common parent or ungroup selected groups. |
| Six alignment buttons | Align selected objects to their left, horizontal center, right, top, vertical center, or bottom. |
| Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | Undo or redo in this tab. A drag counts as one step. |
| Space+drag, wheel over the document | Pan or zoom around the pointer. |
| Esc | Cancel field input or a drag, clear the selection, then return to viewing. |

Press **M** for a rectangle, **O** for an ellipse, **L** for a line, or **P** for a cubic Bezier curve,
then drag on the page. Press **T** and click to add text.
Press **N** to edit nodes on lines, polylines, polygons, and paths, including Bezier control points.
Editing path nodes writes absolute coordinates and converts arcs and quadratic curves to cubic Beziers.

### Properties and saving

- **Transform** accepts X and Y positions and W and H dimensions in pixels.
  **Rotate by** adds an angle in degrees to the current orientation.
- **Appearance** controls fill and stroke colors (`#RRGGBB` or `none`), line width, opacity (0–100%),
  dashes, and round caps. **Mixed** indicates different values across the selection.
- **Text** controls a single line of text, font family, size, bold, italic, and alignment.
  The SVG stores the font family. The preview uses the bundled NanumGothic fonts.
  Press Enter to apply a value or Tab to move to the next field. Scroll over the panel in a short window.
- Each tab keeps its own selection and history. Undo keeps up to 100 steps, evicting the oldest entries
  when their combined XML exceeds 64 MiB. An asterisk marks unsaved changes.
  Choose **Cancel** when prompted on reload, close, or quit to continue editing.
- Ctrl+S and Ctrl+Shift+S open Save As. SVGZ input is saved as uncompressed `.svg`.
  Confirm before replacing an existing file. Files open in other tabs cannot be overwritten.
- Edits update the affected portions of the source, preserving untouched comments and unsupported elements.
  Transforming a `<use>` instance keeps its shared definition intact. Some operations are restricted,
  including replacing the content of text with nested `<tspan>` runs and ungrouping objects with masks.

## Copy an SVG to another app

To edit text or colors on a slide, press **Ctrl+Shift+C** to copy shapes only.
Click **Copy** or press **Ctrl+C** to copy the current SVG, including unsaved changes.
The viewer also supplies editable shapes when conversion succeeds.
In Edit mode, a selection limits the copy to those objects. Clear the selection or click **View** to copy
the entire page. For SVGZ files, the viewer copies decompressed SVG data.
Zoom, pan, and the viewer background have no effect on the copy.

| Status after copying | Meaning and next step |
| --- | --- |
| **Copied shapes** | The clipboard contains an editable group. Press Ctrl+V on the slide to paste it. |
| **Copied SVG only** | Standard copy supplied only the current SVG. It may paste as one picture. |
| **Cannot convert this SVG to shapes** | Copying shapes only failed. The previous clipboard contents are intact. Press Ctrl+C to copy the current SVG. |

![Copied shapes in the status bar](img/copy.png)

### Edit a label on a slide

This example assumes you started in `appsvgviewer/` as described in [First launch](#first-launch).

1. Click Home in the explorer to return to the launch folder. Press Ctrl+O, then Ctrl+L to select the path field.
2. Enter `../../extk/extk-1.2/docs/refdoc/en/api/img/ExButton.svg` and press Enter.
3. Press Ctrl+Shift+C and check for **Copied shapes**.
4. Open a slide in PowerPoint on Windows or LibreOffice Impress on Linux with X11 and press Ctrl+V. On X11, keep the viewer open until you paste.
5. Select the **Confirm** text box inside the group and change the label. Ungroup the objects if you want to move individual arrows or rectangles.

If standard copy pastes one picture even though the status said **Copied shapes**, the receiving app may have chosen an image format.
Return to the viewer and copy again with Ctrl+Shift+C.

### Formats and limitations

| Platform | Shapes only | Additional formats with standard copy |
| --- | --- | --- |
| Windows | Office drawing group (GVML) for PowerPoint | Current SVG and a vector EMF when available |
| Linux with X11 | LibreOffice drawing group | Current SVG and a file URI |

The viewer converts rectangles, circles, ellipses, lines, straight lines with triangular arrowheads,
polylines, polygons, paths, and simple text.
Fonts and gradients may look different. EMF approximates gradients and transparency with solid colors.

Shape conversion accepts **up to 16 MiB of uncompressed SVG**.
Even if a file opens, images, filters, masks, `<style>` blocks, or text containing `<tspan>`
can prevent conversion. You can still press Ctrl+C to copy the current SVG.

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

## Adjust the UI font size

Use **A−** and **A+** on the toolbar to choose a font size of 9, 11, 13, 15, or 17 pixels.
The number between the two buttons shows the current size.
Click it to restore the default size of 13 pixels.

| Toolbar | Shortcut | Action |
| --- | --- | --- |
| A− | `Ctrl+-` | Decrease the font size by one step. |
| Current size | `Ctrl+0` | Restore the default size. |
| A+ | `Ctrl++` | Increase the font size by one step. |

The shortcuts also work with the `-`, `0`, and `+` keys on the numeric keypad.
Press `+` or `-` without Ctrl to zoom the SVG document.

Vertical padding stays constant as the font size changes.

| Area | Padding above and below | Height at the default 13 px font size |
| --- | --- | --- |
| File tree row | 1 px on each side | 15 px |
| Toolbar button, tab bar, status bar | 4 px above and below text and icons | 21 px |
| Entire toolbar | 4 px above and below the buttons | 29 px |

Icons scale with the font size.
In a narrow window, the **Open**, **Copy**, and **Fit** buttons show only their icons.

![UI font size set to 17 pixels](img/font-size.png)

## Zoom and pan

Scroll the wheel over the document to zoom in or out around the pointer.
In the example below, scrolling up two steps increased the zoom level from 100% to 156%.
Drag the document in View mode or use Space+drag in Edit mode to center the area you want to see.

![The mountains and lake in Alpine.svg at 156% zoom](img/zoom.png)

| Control | Action |
| --- | --- |
| +, - | Zoom in or out around the center of the document area. |
| Fit, F, or 0 | Fit the entire document in the view and adjust the zoom level as the window resizes. |
| 1:1 or 1 | Show the document at actual size. |
| Arrow keys | Pan when the document has focus. In Edit mode, arrows move selected objects first. |
| B | Cycle through white, checkerboard, and dark backgrounds. |
| R or F5 with the document focused | Reload the file in the active tab. |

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
