/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wgtproperties_h__
#define __wgtproperties_h__

#include <extk2.h>
#include <functional>
#include <string>
#include <string_view>

class ExCheckBox;
class ExTabBar;
class ExTextField;
class SvgEditor;

class WgtProperties final : public ExWidget {
public:
    int init(ExWindow* parent);
    int preferredWidth() const;
    void arrange(const ExRect& rect);
    void bind(SvgEditor* next);
    void refresh();
    void finish(bool commit = true);
    void editText();
    bool key(ExMsg& msg);
    void wheel(int direction);
    std::function<void()> onChanged;

private:
    enum Field { X, Y, Width, Height, Rotate, Fill, Stroke, Weight, Opacity, Text, Family, Size, FieldCount };
    enum Toggle { Dashed, Round, Bold, Italic, ToggleCount };
    SvgEditor* editor = nullptr;
    ExTextField* fields[FieldCount]{};
    ExCheckBox* toggles[ToggleCount]{};
    ExTabBar* anchor = nullptr;
    bool selected = false, textStyle = false, singleText = false;
    int offset = 0, contentHeight = 0;
    std::string description;
    Field invalid = FieldCount;

    bool apply(Field field, std::string_view value);
    void changed();
    void layoutControls();
    uint32 onFocus(ExWidget* widget, ExCbInfo* info);
    void onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
};

#endif//__wgtproperties_h__
