/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgtopen.h"
#include "res.h"
#include "files.h"
#include "input.h"
#include <exiconv.h>
#include <explat.h>

#include <algorithm>
#include <filesystem>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr uint32 Surface = 0xFF24282FU, Inset = 0xFF191C21U, Button = 0xFF383F49U;
constexpr uint32 Ink = 0xFFF1F4F8U, Muted = 0xFFA7B2C2U, Mint = 0xFF74E4C1U;

template <typename T>
T* control(ExPanel* parent, const char* id, uint32 bg = 0U) {
    auto* widget = T::create(parent);
    widget->setId(id);
    widget->setBg(bg);
    widget->setFg(Ink);
    widget->setRadius(Ui::px(3));
    return widget;
}

} // namespace

class WgtOpen::FileList final : public ExListBox {
public:
    static FileList* create(ExPanel* parent) {
        auto* rows = new FileList;
        rows->setFlags(Ex_FreeMemory);
        rows->uiInit(parent);
        return rows;
    }

    void populate(std::vector<std::string> names, const std::string& current) {
        // Store rows directly because a filename may contain the '|' separator.
        list = std::move(names);
        const auto found = std::find(list.begin(), list.end(), current);
        scrollTo(0);
        setSelected(found == list.end() ? -1 : static_cast<int32>(found - list.begin()));
    }
};

WgtOpen::~WgtOpen() {
    if (layer) layer->destroy();
}

bool WgtOpen::show(ExWindow* window, const std::string& currentPath,
                   std::function<void(const std::string&)> onOpen) {
    if (!window || active()) return false;
    layer = ExDialog::createBackdrop(window, 0x99080B0FU);
    if (!layer) return false;
    panel = ExPanel::create(layer);
    panel->setBg(Surface);
    panel->setRadius(Ui::px(6));
    panel->setBorderWidth(1);
    panel->setBorderColor(0xFF424B57U);
    title = control<ExLabel>(panel, "openTitle");
    title->setText("Open SVG");
    up = control<ExXmlButton>(panel, "up", Button);
    up->setText("Up");
    up->on(ExEvent::Click, [this](ExBasic&, int32) { browse(exDirName(directory)); });
    pathBox = ExPanel::create(panel);
    path = control<ExTextField>(pathBox, "path", Inset);
    path->setPlaceholder("File or folder path");
    files = control<FileList>(panel, "files", Inset);
    files->on(ExEvent::Change, [this](ExBasic&, int32 index) {
        lastClick = {};
        path->setValue(exJoinPath(directory, files->getItem(index)));
        notify("Enter to open");
    });
    files->on(ExEvent::Click, [this](ExBasic&, int32 index) {
        path->setValue(exJoinPath(directory, files->getItem(index)));
        const auto now = Clock::now();
        const bool twice = now - lastClick < std::chrono::milliseconds(450);
        lastClick = now;
        if (twice) submit();
    });
    message = control<ExLabel>(panel, "openMessage");
    cancel = control<ExXmlButton>(panel, "cancel", Button);
    cancel->setText("Cancel");
    cancel->on(ExEvent::Click, [this](ExBasic&, int32) { layer->reject(); });
    open = control<ExXmlButton>(panel, "open", Mint);
    open->setText("Open");
    open->setFg(Inset);
    open->on(ExEvent::Click, [this](ExBasic&, int32) { submit(); });
    layout(window->area.w, window->area.h);

    std::error_code ec;
    directory = exCurrentDir();
    const auto initial = exJoinPath(directory, currentPath);
    if (currentPath.empty() || fs::is_directory(fs::u8path(initial), ec)) {
        browse(currentPath.empty() ? directory : initial);
    } else {
        browse(exDirName(initial), exBaseName(initial));
    }
    if (layer->open(files, [this, onOpen = std::move(onOpen)](bool accepted) {
            auto* dialog = std::exchange(layer, nullptr);
            if (dialog->getFlags(Ex_Destroyed)) return;
            const auto chosen = path->getText();
            dialog->destroy();
            if (accepted && onOpen) onOpen(chosen);
        })) return true;
    std::exchange(layer, nullptr)->destroy();
    return false;
}

void WgtOpen::layout(int width, int height) {
    if (!layer) return;
    layer->setArea(ExRect(0, 0, width, height));
    using Ui::px;
    const int row = Ui::rowHeight();
    const int edge = panel->getBorderWidth();
    const int side = px(10), gap = px(6);
    const int upWidth = px(36), buttonWidth = px(60);
    const int w = std::min(width - px(32), px(660));
    const int rows = std::clamp((height - px(32) - 2 * edge) / row, 5, 24);
    const int h = 2 * edge + rows * row;
    const int inner = w - 2 * side;
    const int pathWidth = inner - upWidth - gap;
    const int bottom = h - edge - row;
    panel->setGeometry((width - w) / 2, (height - h) / 2, w, h);
    title->setGeometry(side, edge, inner, row);
    up->setGeometry(side, edge + row, upWidth, row);
    pathBox->setGeometry(side + upWidth + gap, edge + row, pathWidth, row);
    // ExTextField insets the caret by five pixels. Clip four on each side
    // so the caret and its IME rectangle keep one pixel above and below.
    constexpr int clip = 4;
    path->setGeometry(0, -clip, pathWidth, row + 2 * clip);
    if (files->getItemHeight() != row) files->setItemHeight(row);
    files->setGeometry(side, edge + 2 * row, inner, (rows - 4) * row);
    files->ensureVisible(files->getSelected());
    message->setGeometry(side, bottom - row, inner, row);
    cancel->setGeometry(w - side - 2 * buttonWidth - gap, bottom, buttonWidth, row);
    open->setGeometry(w - side - buttonWidth, bottom, buttonWidth, row);
}

void WgtOpen::notify(const char* text, bool error) {
    message->setFg(error ? 0xFFFF9898U : Muted);
    message->setText(text);
}

void WgtOpen::browse(const std::string& folder, const std::string& selected) {
    const auto target = exAbsolutePath(folder);
    std::vector<FileRow> entries;
    std::string error;
    if (!listSvgFolder(target, entries, error)) {
        notify(error.c_str(), true);
        return;
    }
    std::vector<std::string> rows;
    rows.reserve(entries.size());
    for (auto& entry : entries) {
        if (entry.folder) entry.name += '/';
        rows.push_back(std::move(entry.name));
    }
    directory = target;
    up->setEnabled(directory != exDirName(directory));
    lastClick = {};
    files->populate(std::move(rows), selected);
    path->setValue(files->getSelected() < 0 ? directory : exJoinPath(directory, selected));
    notify(files->getItemCount() ? "Ctrl+L  Edit path     Alt+Up  Parent folder" : "No folders or SVG files.");
}

void WgtOpen::submit() {
    if (path->getText().empty()) {
        notify("Enter a path or select an SVG file.", true);
        return;
    }
    const auto target = exJoinPath(directory, path->getText());
    std::error_code ec;
    const auto file = fs::u8path(target);
    if (fs::is_directory(file, ec)) {
        browse(target);
        layer->getWindow()->giveFocus(files);
    } else if (fs::is_regular_file(file, ec) && svgName(target)) {
        path->setValue(target);
        layer->accept();
    } else {
        notify("Choose an existing .svg or .svgz file.", true);
    }
}

bool WgtOpen::key(ExMsg& msg) {
    if (!active() || (msg.message != WM_KEYDOWN && msg.message != WM_CHAR)) return false;
    auto* window = layer->getWindow();
    const auto* focus = window->getFocused();
    const uint32 vk = msg.wParam;
    if (msg.message == WM_CHAR) {
        if (focus == path && vk >= 0x20U && vk != 0x7fU) {
            const char32_t scalar = static_cast<char32_t>(vk);
            std::string text;
            if (exU32ToUtf8(std::u32string_view(&scalar, 1), text)) path->insert(text);
        }
        return true;
    }
    const bool ctrl = msg.lParam & Ex_KeyModCtrl;
    const bool alt = msg.lParam & Ex_KeyModAlt;
    const bool shift = msg.lParam & Ex_KeyModShift;
    if (vk == VK_ESCAPE) {
        layer->reject();
    } else if (ctrl && (vk == 'L' || (vk == 'A' && focus == path))) {
        window->giveFocus(path);
        path->selectAll();
    } else if ((vk == VK_UP && alt) || (vk == VK_BACK && focus == files)) {
        browse(exDirName(directory));
    } else if (vk == VK_RETURN && (focus == files || focus == path)) {
        submit();
    } else if (!ctrl && !alt) {
        if (vk == VK_DOWN && focus == path) window->giveFocus(files);
        if (shift) msg.flag |= Ex_PtrModShift;
        if (!ExFocusScope(*layer).dispatchKey(msg)) layer->onKeyDown(msg, shift);
    }
    return true;
}

void WgtOpen::wheel(int direction) {
    if (active()) files->scrollTo(files->getScroll() + direction * 3 * files->getItemHeight());
}
