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
    widget->setFontSize(Ui::font());
    widget->setRadius(Ui::px(6));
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

    std::string_view nameAt(int32 index) const noexcept {
        if (index < 0 || index >= getItemCount()) return {};
        return list[index];
    }

    void populate(std::vector<std::string> names, std::string_view current) {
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

bool WgtOpen::show(ExWindow* window, std::string_view currentPath,
                   std::function<void(const std::string&)> onOpen, bool saveAs) {
    if (!window || active()) return false;
    if (!ExPath::currentDirectory(directory)) return false;
    saving = saveAs;
    confirming = false;
    suggested = saving ? ExPath::baseName(currentPath) : std::string_view{};
    layer = ExDialog::createBackdrop(window, 0x99080B0FU);
    if (!layer) return false;
    panel = ExPanel::create(layer);
    panel->setBg(Surface);
    panel->setRadius(Ui::px(12));
    panel->setBorderWidth(1);
    panel->setBorderColor(0xFF424B57U);
    title = control<ExLabel>(panel, "openTitle");
    title->setText(saving ? "Save as SVG" : "Open SVG");
    title->setFontSize(Ui::font());
    up = control<ExXmlButton>(panel, "up", Button);
    up->setText("Up");
    up->on(ExEvent::Click, [this](ExBasic&, int32) { browse(std::string(ExPath::dirName(directory))); });
    path = control<ExTextField>(panel, "path", Inset);
    path->setPlaceholder("File or folder path");
    files = control<FileList>(panel, "files", Inset);
    files->setItemHeight(Ui::px(32));
    files->on(ExEvent::Change, [this](ExBasic&, int32 index) {
        lastClick = {};
        path->setText(ExPath::join(directory, files->nameAt(index)));
        notify(saving ? "Enter to select this location" : "Enter to open");
    });
    files->on(ExEvent::Click, [this](ExBasic&, int32 index) {
        path->setText(ExPath::join(directory, files->nameAt(index)));
        const auto now = Clock::now();
        const bool twice = now - lastClick < std::chrono::milliseconds(450);
        lastClick = now;
        if (twice) submit();
    });
    message = control<ExLabel>(panel, "openMessage");
    message->setFontSize(Ui::font());
    cancel = control<ExXmlButton>(panel, "cancel", Button);
    cancel->setText("Cancel");
    cancel->on(ExEvent::Click, [this](ExBasic&, int32) { layer->reject(); });
    open = control<ExXmlButton>(panel, "open", Mint);
    open->setText(saving ? "Save" : "Open");
    open->setFg(Inset);
    open->on(ExEvent::Click, [this](ExBasic&, int32) { submit(); });
    layout(window->area.w, window->area.h);

    std::error_code ec;
    const auto initial = ExPath::join(directory, currentPath);
    if (currentPath.empty() || fs::is_directory(fs::u8path(initial), ec)) {
        browse(currentPath.empty() ? directory : initial);
    } else {
        browse(std::string(ExPath::dirName(initial)), ExPath::baseName(initial));
    }
    if (layer->open(saving ? static_cast<ExWidget*>(path) : files, [this, onOpen = std::move(onOpen)](bool accepted) {
            auto* dialog = std::exchange(layer, nullptr);
            if (dialog->getFlags(Ex_Destroyed)) return;
            const auto chosen = path->getText();
            dialog->destroy();
            if (accepted && onOpen) onOpen(chosen);
        })) {
        if (saving) path->selectAll();
        return true;
    }
    std::exchange(layer, nullptr)->destroy();
    return false;
}

bool WgtOpen::confirm(ExWindow* window, Confirm action, std::string_view description,
                      std::function<void()> onAccept) {
    if (!window || active()) return false;
    layer = ExDialog::createBackdrop(window, 0x99080B0FU);
    if (!layer) return false;
    confirming = true;
    panel = ExPanel::create(layer);
    panel->setBg(Surface);
    panel->setRadius(Ui::px(12));
    title = control<ExLabel>(panel, "confirmTitle");
    title->setText(action == Confirm::Discard ? "Discard unsaved changes?" : "Replace existing SVG?");
    message = control<ExLabel>(panel, "confirmMessage");
    message->setText(description);
    message->setFg(Muted);
    cancel = control<ExXmlButton>(panel, "cancel", Button);
    cancel->setText("Cancel");
    cancel->on(ExEvent::Click, [this](ExBasic&, int32) { layer->reject(); });
    open = control<ExXmlButton>(panel, "confirm", 0xFFFF9898U);
    open->setText(action == Confirm::Discard ? "Discard" : "Replace");
    open->setFg(Inset);
    open->on(ExEvent::Click, [this](ExBasic&, int32) { layer->accept(); });
    layout(window->area.w, window->area.h);
    if (layer->open(cancel, [this, onAccept = std::move(onAccept)](bool accepted) {
            auto* dialog = std::exchange(layer, nullptr);
            if (dialog->getFlags(Ex_Destroyed)) return;
            dialog->destroy();
            if (accepted) onAccept();
        })) return true;
    std::exchange(layer, nullptr)->destroy();
    return false;
}

void WgtOpen::layout(int width, int height) {
    if (!layer) return;
    layer->setArea(ExRect(0, 0, width, height));
    using Ui::px;
    const int w = std::min(width - px(32), px(confirming ? 490 : 660));
    const int h = std::min(height - px(32), px(confirming ? 144 : 510));
    panel->setGeometry((width - w) / 2, (height - h) / 2, w, h);
    title->setGeometry(px(18), px(12), w - px(36), px(28));
    cancel->setGeometry(w - px(216), h - px(50), px(94), px(34));
    open->setGeometry(w - px(112), h - px(50), px(94), px(34));
    if (confirming) {
        message->setGeometry(px(18), px(48), w - px(36), px(28));
        return;
    }
    up->setGeometry(px(18), px(50), px(60), px(34));
    path->setGeometry(px(86), px(50), w - px(104), px(34));
    files->setGeometry(px(18), px(96), w - px(36), std::max(px(32), h - px(182)));
    files->ensureVisible(files->getSelected());
    message->setGeometry(px(18), h - px(82), w - px(36), px(24));
}

void WgtOpen::notify(std::string_view text, bool error) {
    message->setFg(error ? 0xFFFF9898U : Muted);
    message->setText(text);
}

void WgtOpen::browse(const std::string& folder, std::string_view selected) {
    const auto target = ExPath::absolute(folder);
    std::vector<FileRow> entries;
    std::string error;
    if (!listSvgFolder(target, entries, error)) {
        notify(error, true);
        return;
    }
    std::vector<std::string> rows;
    rows.reserve(entries.size());
    for (auto& entry : entries) {
        if (entry.folder) entry.name += '/';
        rows.push_back(std::move(entry.name));
    }
    directory = target;
    up->setEnabled(directory != ExPath::dirName(directory));
    lastClick = {};
    files->populate(std::move(rows), selected);
    if (saving) {
        path->setText(ExPath::join(directory, suggested));
        notify("Choose a folder and enter an .svg filename.");
        return;
    }
    path->setText(files->getSelected() < 0 ? directory : ExPath::join(directory, selected));
    notify(files->getItemCount() ? "Ctrl+L  Edit path     Alt+Up  Parent folder" : "No folders or SVG files.");
}

void WgtOpen::submit() {
    if (path->getText().empty()) {
        notify("Enter a path or select an SVG file.", true);
        return;
    }
    const auto target = ExPath::join(directory, path->getText());
    std::error_code ec;
    const auto file = fs::u8path(target);
    if (fs::is_directory(file, ec)) {
        browse(target);
        layer->getWindow()->giveFocus(files);
    } else if (saving) {
        if (!svgName(target, false)) {
            notify("Use an .svg filename.", true);
            return;
        }
        const auto parent = fs::canonical(file.parent_path(), ec);
        if (ec || !fs::is_directory(parent, ec)) {
            notify("Choose an existing destination folder.", true);
            return;
        }
        path->setText((parent / file.filename()).u8string());
        layer->accept();
    } else if (fs::is_regular_file(file, ec) && svgName(target)) {
        path->setText(target);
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
    if (confirming) {
        if (msg.message == WM_KEYDOWN) {
            const bool shift = msg.lParam & Ex_KeyModShift;
            if (shift) msg.flag |= Ex_PtrModShift;
            if (!ExFocusScope(*layer).dispatchKey(msg)) layer->onKeyDown(msg, shift);
        }
        return true;
    }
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
        browse(std::string(ExPath::dirName(directory)));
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
    if (active() && !confirming) files->scrollTo(files->getScroll() + direction * 3 * files->getItemHeight());
}
