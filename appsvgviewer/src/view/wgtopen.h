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

class WgtOpen {
public:
    WgtOpen() = default;
    ~WgtOpen();
    WgtOpen(const WgtOpen&) = delete;
    WgtOpen& operator=(const WgtOpen&) = delete;

    bool show(ExWindow* window, const std::string& currentPath,
              std::function<void(const std::string&)> onOpen, bool saveAs = false);
    enum class Confirm { Discard, Replace };
    bool confirm(ExWindow* window, Confirm action, const std::string& description, std::function<void()> onAccept);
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

    void browse(const std::string& folder, const std::string& selected = {});
    void submit();
    void notify(const char* text, bool error = false);
};

#endif//__wgtopen_h__
