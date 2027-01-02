/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wndmain.h"
#include "clipboard.h"
#include "input.h"
#include "res.h"
#include <explat.h>
#include <algorithm>
#include <filesystem>

void WndMain::updateTabs() {
    std::vector<std::string> paths;
    for (const auto& page : pages) {
        const auto& path = page->doc.path();
        paths.push_back(page->editor.modified()
            ? ExPath::join(ExPath::dirName(path), "* " + std::string(ExPath::baseName(path)))
            : path);
    }
    tabs.setTabs(paths, active);
    tabs.damage();
    dirtyTab = active >= 0 && pages[active]->editor.modified();
    filename = (dirtyTab ? "* " : "") + std::string(ExPath::baseName(svg.document().path()));
    if (getHwnd() != None) setTitle(active >= 0 ? filename + " - SVG Viewer" : "SVG Viewer");
}

void WndMain::syncEditor() {
    properties.bind(svg.editing() ? &pages[active]->editor : nullptr);
    layout(area);
    damage();
}

void WndMain::edited(bool refreshCanvas) {
    if (active < 0) return;
    auto& editor = pages[active]->editor;
    error = editor.error();
    if (dirtyTab != editor.modified()) updateTabs();
    if (refreshCanvas) svg.refresh();
    properties.refresh();
    status.damage();
    if (svg.editing()) damage(editStrip);
}

void WndMain::copy(bool shapesOnly) {
    const auto& editor = pages[active]->editor;
    if (svg.editing() && !editor.selection().empty()) {
        SvgDoc fragment;
        std::string xml;
        copied = editor.selectionSvg(xml, error) && fragment.setXml(std::move(xml), error) &&
                 copyVector(getHwnd(), fragment, error, &copiedObjects, shapesOnly);
    } else {
        copied = copyVector(getHwnd(), svg.document(), error, &copiedObjects, shapesOnly);
    }
    buttons[Copy].damage();
    status.damage();
}

void WndMain::saveAs() {
    namespace fs = std::filesystem;
    const auto src = fs::u8path(svg.document().path());
    const auto suggested = src.parent_path() / fs::u8path(src.stem().u8string() + "-edited.svg");
    if (!picker.show(this, suggested.u8string(), [this](const std::string& path) {
            const auto file = fs::u8path(path);
            for (int i = 0; i < tabCount(); ++i) {
                std::error_code ec;
                if (i != active && (pages[i]->doc.path() == path ||
                    fs::equivalent(fs::u8path(pages[i]->doc.path()), file, ec))) {
                    error = "That file is open in another tab.";
                    status.damage();
                    return;
                }
            }
            const auto save = [this, path] {
                auto& page = *pages[active];
                if (page.doc.saveAs(path, error)) {
                    page.editor.markSaved();
                    updateTabs();
                    tree.refresh();
                    tree.reveal(path);
                }
                status.damage();
            };
            std::error_code ec;
            const bool exists = fs::exists(file, ec);
            if (ec) {
                error = "Cannot check the destination file.";
                status.damage();
            } else if (exists) {
                picker.confirm(this, WgtOpen::Confirm::Replace, path, save);
            } else save();
        }, true)) {
        error = "Cannot open the save dialog.";
        status.damage();
    }
}

void WndMain::reload() {
    auto& page = *pages[active];
    if (page.doc.load(page.doc.path(), error)) {
        page.editor.reset();
        selectTab(active, false);
    } else {
        status.damage();
    }
}

void WndMain::requestQuit() {
    if (picker.active()) return;
    if (svg.editing()) properties.finish();
    const auto count = std::count_if(pages.begin(), pages.end(), [](const auto& p) { return p->editor.modified(); });
    if (!count) ExQuitMainLoop();
    else picker.confirm(this, WgtOpen::Confirm::Discard,
                        "Quit and discard changes in " + std::to_string(count) + (count > 1 ? " tabs?" : " tab?"),
                        [] { ExQuitMainLoop(); });
}

void WndMain::editCommand(Action action) {
    if (active < 0) return;
    giveFocus(&svg);
    if (action == ToggleEdit) {
        svg.setEditing(!svg.editing());
        error.clear();
        syncEditor();
        return;
    }
    if (action == SaveSvg) {
        saveAs();
        return;
    }
    if (!svg.editing()) return;
    if (action >= Pick && action <= DrawPath) {
        svg.setTool(static_cast<EditTool>(action - Pick));
        return;
    }
    auto& editor = pages[active]->editor;
    switch (action) {
    case Undo: editor.undo(); break;
    case Redo: editor.redo(); break;
    case Duplicate: editor.duplicate(); break;
    case Remove: editor.erase(); break;
    case Group: editor.group(); break;
    case Ungroup: editor.ungroup(); break;
    default:
        if (action >= AlignLeft && action <= AlignBottom)
            editor.align(static_cast<EditAlign>(action - AlignLeft));
        break;
    }
    edited();
}

bool WndMain::editKey(ExMsg& msg) {
    const bool shift = msg.lParam & Ex_KeyModShift;
    const bool ctrl = msg.lParam & Ex_KeyModCtrl;
    if (active < 0) return false;
    if (msg.wParam == 'E') {
        command(ToggleEdit);
        return true;
    }
    if (ctrl && msg.wParam == 'S') {
        command(SaveSvg);
        return true;
    }
    if (!svg.editing()) return false;
    auto& editor = pages[active]->editor;
    if (ctrl) {
        switch (msg.wParam) {
        case 'Z': command(shift ? Redo : Undo); break;
        case 'Y': command(Redo); break;
        case 'D': command(Duplicate); break;
        case 'G': command(shift ? Ungroup : Group); break;
        case 'A': editor.selectAll(); edited(); break;
        default: return false;
        }
        return true;
    }
    switch (msg.wParam) {
    case VK_SPACE:
        if (getFocused() != &svg && ExFocusScope(*this).activate(msg)) return true;
        svg.setSpace(true);
        break;
    case VK_ESCAPE:
        if (!error.empty()) { error.clear(); status.damage(); }
        else if (!svg.cancelEdit()) command(ToggleEdit);
        break;
    case VK_DELETE: command(Remove); break;
    case 'V': command(Pick); break;
    case 'N': command(Points); break;
    case 'M': command(DrawRect); break;
    case 'O': command(DrawOval); break;
    case 'L': command(DrawLine); break;
    case 'T': command(DrawLabel); break;
    case 'P': command(DrawPath); break;
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: {
        if (editor.selection().empty()) return false;
        const int d = shift ? 10 : 1;
        editor.move(msg.wParam == VK_LEFT ? -d : msg.wParam == VK_RIGHT ? d : 0,
                    msg.wParam == VK_UP ? -d : msg.wParam == VK_DOWN ? d : 0);
        edited();
        break;
    }
    default: return false;
    }
    return true;
}

int WndMain::layoutEditor(int x, int top, int width, int height) {
    using Ui::px;
    const bool visible = svg.editing();
    for (int i = Pick; i < Count; ++i) buttons[i].setVisible(visible);
    properties.setVisible(visible);
    if (!visible) return 0;

    const int row = Ui::font() + 2 * Ui::BarPadding;
    const bool wrap = width < px(592);
    const int strip = row * (wrap ? 2 : 1) + (wrap ? 3 : 2) * Ui::BarPadding;
    editStrip = ExRect(x, top, width, strip);
    const int pad = px(8), gap = px(10);
    const int step = std::min(px(36), (width - 2 * pad - 4 * gap) / (wrap ? 12 : 21));
    int left = x + pad, y = top + Ui::BarPadding;
    for (int i = Pick; i < Count; ++i) {
        if (wrap && i == Duplicate) {
            left = x + pad;
            y += row + Ui::BarPadding;
        } else if (i == DrawRect || i == Undo || i == Group || i == AlignLeft) {
            left += gap;
        }
        const int w = i == SaveSvg ? 2 * step : step;
        if (i == SaveSvg) left = x + width - pad - w;
        buttons[i].setArea(ExRect(left, y, w, row));
        left += w;
    }
    const int panel = std::min(properties.preferredWidth(), std::max(px(208), width - 300));
    properties.arrange(ExRect(x + width - panel, top + strip, panel, std::max(1, height - strip)));
    return strip;
}
