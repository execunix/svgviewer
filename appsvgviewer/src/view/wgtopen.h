/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wgtopen_h__
#define __wgtopen_h__

#include <exux2.h>
#include <chrono>
#include <functional>
#include <string>
#include <string_view>

class WgtOpen {
public:
    WgtOpen() = default;
    ~WgtOpen();
    WgtOpen(const WgtOpen&) = delete;
    WgtOpen& operator=(const WgtOpen&) = delete;

    bool show(ExWindow* window, std::string_view currentPath,
              std::function<void(const std::string&)> onOpen, bool saveAs = false);
    enum class Confirm { Discard, Replace };
    bool confirm(ExWindow* window, Confirm action, std::string_view description, std::function<void()> onAccept);
    void layout(int width, int height);
    bool active() const noexcept { return layer != nullptr; }
    bool key(ExMsg& msg);
    void wheel(int direction);

private:
    class FileList;
    ExDialog* layer = nullptr;
    ExPanel* panel = nullptr;
    ExLabel* title = nullptr;
    ExXmlButton* up = nullptr;
    ExTextField* path = nullptr;
    FileList* files = nullptr;
    ExLabel* message = nullptr;
    ExXmlButton* cancel = nullptr;
    ExXmlButton* open = nullptr;
    bool saving = false, confirming = false;
    std::string directory, suggested;
    std::chrono::steady_clock::time_point lastClick{};

    void browse(const std::string& folder, std::string_view selected = {});
    void submit();
    void notify(std::string_view text, bool error = false);
};

#endif//__wgtopen_h__
