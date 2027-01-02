/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgtproperties.h"
#include "editor.h"
#include "input.h"
#include "res.h"
#include <exiconv.h>
#include <exux2.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace {

using Ui::px;
using Drawing::Shape;
constexpr uint32 Inset = 0xff191c21U, Border = 0xff434c57U, Error = 0xffff9898U;

std::string number(double value) {
    char data[48];
    const auto result = std::to_chars(data, data + sizeof(data), value, std::chars_format::general, 8);
    return {data, result.ptr};
}

bool numeric(std::string_view text, double& value) {
    const auto start = text.find_first_not_of(" \t");
    if (start == std::string_view::npos) return false;
    const char* end = text.data() + text.find_last_not_of(" \t") + 1;
    const char* begin = text.data() + start;
    if (*begin == '+' && (++begin == end || *begin == '-')) return false;
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc{} && result.ptr == end && std::isfinite(value);
}

const char* typeName(Drawing::Kind kind) {
    switch (kind) {
    case Drawing::Kind::Rectangle: return "Rectangle";
    case Drawing::Kind::Ellipse: return "Ellipse";
    case Drawing::Kind::Line: return "Line";
    case Drawing::Kind::Path: return "Path";
    case Drawing::Kind::Text: return "Text";
    }
    return "";
}

} // namespace

int WgtProperties::init(ExWindow* parent) {
    if (ExWidget::init(parent, "Properties", nullptr)) return -1;
    setOpaque(true);
    drawFunc = ExDrawFunc(this, &WgtProperties::onDraw);
    const char* ids[] = {"x", "y", "width", "height", "rotate", "fill", "stroke", "stroke-width",
                         "opacity", "text", "font-family", "font-size"};
    const char* labels[] = {"Dashed", "Round cap", "Bold", "Italic"};
    const auto setup = [this](ExBasic* control, const char* id) {
        control->setId(id);
        control->setFg(0xff000000U | Ui::Ink);
        control->setBorderColor(Border);
        control->addListener(this, &WgtProperties::onFocus, Ex_CbGotFocus);
    };
    const auto addToggle = [&](Toggle i, const char* name, const char* yes, const char* no) {
        auto* box = toggles[i] = ExCheckBox::create(this);
        setup(box, name);
        box->setText(labels[i]);
        box->on(ExEvent::Change, [this, name, yes, no](ExBasic&, int32 enabled) {
            if (!editor) return;
            editor->setProperty(name, enabled ? yes : no);
            changed();
        });
    };
    for (int i = 0; i < FieldCount; ++i) {
        if (i == Text) {
            addToggle(Dashed, "stroke-dasharray", "6 4", "none");
            addToggle(Round, "stroke-linecap", "round", "butt");
        }
        auto* input = fields[i] = ExTextField::create(this);
        setup(input, ids[i]);
        input->setBg(Inset);
        input->onCommit = [this, i](std::string_view value) {
            const auto field = static_cast<Field>(i);
            if (apply(field, value)) return true;
            // The window displays the editor's reason for a rejected change.
            if (editor && !editor->error().empty()) changed();
            if (invalid != FieldCount) fields[invalid]->setBorderColor(Border);
            invalid = field;
            fields[i]->setBorderColor(Error);
            damage();
            return false;
        };
        input->on(ExEvent::Change, [this](ExBasic&, int32) { changed(); });
    }
    addToggle(Bold, "font-weight", "bold", "normal");
    addToggle(Italic, "font-style", "italic", "normal");
    anchor = ExTabBar::create(this);
    setup(anchor, "text-anchor");
    anchor->setBg(Inset);
    anchor->setItems("Start|Middle|End");
    anchor->on(ExEvent::Change, [this](ExBasic&, int32 index) {
        const char* names[] = {"start", "middle", "end"};
        if (!editor || index < 0 || index >= 3) return;
        editor->setProperty("text-anchor", names[index]);
        changed();
    });
    refresh();
    return 0;
}

int WgtProperties::preferredWidth() const {
    return px(256);
}

void WgtProperties::bind(SvgEditor* next) {
    if (editor != next) {
        finish(false);
        editor = next;
        offset = 0;
    }
    refresh();
}

void WgtProperties::changed() {
    if (onChanged) onChanged();
    else refresh();
}

bool WgtProperties::apply(Field field, std::string_view value) {
    if (!editor || editor->selection().empty()) return false;
    const auto& id = fields[field]->getId();
    if (field == Text || field == Family) return editor->setProperty(id, value);
    if (field == Fill || field == Stroke) {
        if (value.empty()) return editor->setProperty(id, "none");
        if ((value.size() == 3 || value.size() == 6) &&
            value.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos)
            return editor->setProperty(id, std::string("#").append(value));
        return editor->setProperty(id, value);
    }
    double n = 0;
    if (!numeric(value, n)) return false;
    auto bounds = editor->bounds();
    switch (field) {
    case X: return n == bounds.x || editor->move(n - bounds.x, 0);
    case Y: return n == bounds.y || editor->move(0, n - bounds.y);
    case Width: bounds.w = n; return n > 0 && editor->resize(bounds);
    case Height: bounds.h = n; return n > 0 && editor->resize(bounds);
    case Rotate: return n == 0 || editor->rotate(n);
    case Opacity: return n >= 0 && n <= 100 && editor->setProperty(id, number(n / 100));
    default: return editor->setProperty(id, number(n));
    }
}

void WgtProperties::refresh() {
    if (invalid != FieldCount) fields[invalid]->setBorderColor(Border);
    invalid = FieldCount;
    selected = editor && !editor->selection().empty();
    textStyle = singleText = false;
    description.clear();
    if (selected) {
        const auto& ids = editor->selection();
        const auto& shapes = editor->drawing().shapes;
        const auto& first = shapes[ids.front()];
        const auto mixed = [&](auto member) {
            return std::any_of(ids.begin() + 1, ids.end(), [&](size_t index) {
                return shapes[index].*member != first.*member;
            });
        };
        description = ids.size() == 1 ? typeName(first.kind) : std::to_string(ids.size()) + " selected";
        textStyle = first.kind == Drawing::Kind::Text && !mixed(&Shape::kind);
        singleText = textStyle && ids.size() == 1;
        const auto show = [this](Field i, const std::string& value, bool different = false) {
            fields[i]->setPlaceholder(different ? "Mixed" : i == Text ? "Text content" : "");
            if (different) fields[i]->setText({});
            else fields[i]->setText(value);
        };
        const auto box = editor->bounds();
        show(X, number(box.x));
        show(Y, number(box.y));
        show(Width, number(box.w));
        show(Height, number(box.h));
        show(Rotate, "0");
        show(Fill, !first.gradient.empty() ? "Gradient" : first.fill.empty() ? "none" : "#" + first.fill,
             mixed(&Shape::fill) || (ids.size() > 1 && std::any_of(ids.begin(), ids.end(),
                 [&](size_t i) { return !shapes[i].gradient.empty(); })));
        show(Stroke, first.stroke.empty() ? "none" : "#" + first.stroke, mixed(&Shape::stroke));
        show(Weight, number(first.strokeWidth), mixed(&Shape::strokeWidth));
        show(Opacity, number(first.opacity * 100), mixed(&Shape::opacity));
        toggles[Dashed]->setChecked(first.dashed && !mixed(&Shape::dashed));
        toggles[Round]->setChecked(first.roundCap && !mixed(&Shape::roundCap));
        if (textStyle) {
            if (singleText) show(Text, first.text);
            show(Family, first.family, mixed(&Shape::family));
            show(Size, number(first.fontSize), mixed(&Shape::fontSize));
            toggles[Bold]->setChecked(first.bold && !mixed(&Shape::bold));
            toggles[Italic]->setChecked(first.italic && !mixed(&Shape::italic));
            anchor->setSelected(mixed(&Shape::anchor) ? -1 : static_cast<int32>(first.anchor));
        }
    }
    layoutControls();
}

void WgtProperties::arrange(const ExRect& rect) {
    setArea(rect);
    layoutControls();
}

void WgtProperties::layoutControls() {
    const int pad = px(14), gap = px(8), row = Ui::font() + px(14), step = row + px(6);
    const int full = std::max(1, area.w - 2 * pad), half = (full - gap) / 2;
    const int label = std::min(px(78), full * 2 / 5), unit = px(31);
    const int section = px(36), top = px(42);
    contentHeight = selected ? top + section * (textStyle ? 3 : 2) +
        step * (8 + (textStyle ? 4 : 0) + (singleText ? 1 : 0)) + pad : 0;
    offset = std::clamp(offset, 0, std::max(0, contentHeight - area.h));
    int y = top + section - offset;
    const auto put = [&](ExBasic* control, int x, int width, bool visible) {
        control->setVisible(visible);
        if (!visible) return;
        control->setFontSize(Ui::font());
        control->setRadius(px(5));
        control->setGeometry(x, y, std::max(1, width), row);
    };
    for (int i = X; i <= Height; i += 2) {
        put(fields[i], pad + px(18), half - px(18), selected);
        put(fields[i + 1], pad + half + gap + px(18), half - px(18), selected);
        y += step;
    }
    put(fields[Rotate], pad + label, full - label - unit, selected);
    y += step + section;
    for (int i = Fill; i <= Opacity; ++i) {
        const int left = label + (i <= Stroke ? px(26) : 0);
        put(fields[i], pad + left, full - left - (i <= Stroke ? 0 : unit), selected);
        y += step;
    }
    put(toggles[Dashed], pad, half, selected);
    toggles[Round]->setText(half >= px(98) ? "Round cap" : "Round");
    put(toggles[Round], pad + half + gap, half, selected);
    y += step + section;
    put(fields[Text], pad, full, singleText);
    if (singleText) y += step;
    put(fields[Family], pad + label, full - label, textStyle);
    y += step;
    put(fields[Size], pad + label, full - label - unit, textStyle);
    y += step;
    put(toggles[Bold], pad, half, textStyle);
    put(toggles[Italic], pad + half + gap, half, textStyle);
    y += step;
    put(anchor, pad, full, textStyle);
    damage();
}

void WgtProperties::wheel(int direction) {
    offset -= direction * px(52);
    layoutControls();
}

uint32 WgtProperties::onFocus(ExWidget* widget, ExCbInfo*) {
    const int margin = px(8);
    const int delta = std::min(0, widget->area.y - margin) +
                      std::max(0, widget->area.bottom() + margin - area.h);
    if (delta) {
        offset = (widget == fields[X] || widget == fields[Y]) ? 0 : offset + delta;
        layoutControls();
    }
    return Ex_Continue;
}

void WgtProperties::finish(bool commit) {
    auto* window = getWindow();
    auto* focus = window ? window->getFocused() : nullptr;
    if (!focus || focus->getParent() != this) return;
    if (!commit) {
        for (auto* field : fields) if (focus == field) field->revert();
    }
    window->giveFocus(nullptr); // ExTextField commits on loss of focus.
}

void WgtProperties::editText() {
    if (!singleText || !isVisible()) return;
    getWindow()->giveFocus(fields[Text]);
    fields[Text]->selectAll();
}

bool WgtProperties::key(ExMsg& msg) {
    if (!selected || (msg.message != WM_KEYDOWN && msg.message != WM_CHAR)) return false;
    auto* focus = getWindow()->getFocused();
    if (!ExFocusScope::available(*this, focus)) return false;
    int index = 0;
    while (index < FieldCount && fields[index] != focus) ++index;
    auto* input = index < FieldCount ? fields[index] : nullptr;
    const auto vk = msg.wParam;
    if (msg.message == WM_CHAR) {
        if (input && vk >= 0x20 && vk != 0x7f) {
            const char32_t scalar = vk;
            std::string text;
            if (exU32ToUtf8(std::u32string_view(&scalar, 1), text)) input->insert(text);
        }
        return true;
    }
    const bool shift = msg.lParam & Ex_KeyModShift;
    if (msg.lParam & Ex_KeyModCtrl) {
        if (input && vk == 'A') input->selectAll();
        else if (input && vk == 'Z') input->revert();
        else if (!input || (vk != 'C' && vk != 'X' && vk != 'V')) return false;
    } else if (vk == VK_ESCAPE) {
        finish(false);
    } else if (vk == VK_TAB) {
        auto* next = ExFocusScope(*this).move(shift ? -1 : 1);
        for (auto* field : fields) if (next == field) field->selectAll();
    } else if (!input) {
        if (vk == VK_RETURN || vk == VK_SPACE) ExFocusScope(*this).activate(msg);
        else return ExFocusScope(*this).dispatchKey(msg);
    } else if (vk == VK_RETURN) {
        if (input->commit()) finish();
        else input->selectAll();
    } else if ((vk == VK_UP || vk == VK_DOWN) && index != Fill && index != Stroke &&
               index != Text && index != Family) {
        double n = 0;
        if (numeric(input->getText(), n)) {
            input->selectAll();
            input->insert(number(n + (vk == VK_UP ? 1 : -1) * (shift ? 10 : 1)));
            input->selectAll();
        }
    } else {
        input->onKeyDown(vk, shift);
    }
    return true;
}

void WgtProperties::onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
#if CONF_CAIRO
    if (!canvas->prepare<AppGl>()) return;
    AppGl& gc = canvas->gc<AppGl>();
    if (!gc.saveDraw()) return;
    cairo_identity_matrix(gc);
#else
    if (!canvas->isReady()) return;
    ExglCtx& gc = canvas->gc();
    if (!gc.saveDraw()) return;
    if (gc.depth == ExglCtx::SaveCapacity) return gc.restoreDraw();
    gc.identityMatrix();
#endif
    gc.clip(damage);
    try {
        const auto rect = widget->calcRect();
#if CONF_CAIRO
        cairo_translate(gc, rect.x, rect.y);
#else
        gc.translate(rect.x, rect.y);
#endif
        const int pad = px(14), width = rect.w - 2 * pad, right = rect.w - pad;
        Ui::box(gc, 0, 0, rect.w, rect.h, 0, Ui::Panel);
        Ui::box(gc, 0, 0, 1, rect.h, 0, Ui::Edge);
        const int title = px(21) - offset;
        Ui::label(gc, "Properties", pad, title, width, Ui::Ink, true);
        Ui::box(gc, 0, px(42) - offset, rect.w, 1, 0, Ui::Edge);
        if (!selected) {
            const int x = rect.w / 2, y = px(93);
            Ui::box(gc, x - px(19), y - px(13), px(38), px(26), px(3), 0x374b4c);
            for (int dx : {-1, 1}) {
                for (int dy : {-1, 1})
                    Ui::box(gc, x + dx * px(18) - px(3), y + dy * px(12) - px(3),
                            px(6), px(6), 1, Ui::Accent);
            }
            Ui::label(gc, "Select an object", pad, y + px(40), width, Ui::Ink, true, true);
            Ui::label(gc, "to edit its properties.", pad, y + px(61), width, Ui::Muted, false, true);
            return gc.restoreDraw();
        }
        const std::string info = invalid == FieldCount ? description : "Invalid value";
        const int badge = std::min(width - px(79), Ui::textWidth(info) + px(16));
        if (badge > px(24)) {
            Ui::box(gc, right - badge, title - px(11), badge, px(22), px(6), 0x303b40);
            Ui::label(gc, info, right - badge + px(6), title, badge - px(12),
                      invalid == FieldCount ? Ui::Accent : Error, false, true);
        }
        const auto section = [&](const char* name, Field first) {
            const int y = fields[first]->area.y - px(19);
            const int start = pad + Ui::textWidth(name, true) + px(10);
            Ui::label(gc, name, pad, y, width, Ui::Ink, true);
            if (start < right) Ui::box(gc, start, y, right - start, 1, 0, Ui::Edge);
        };
        section("Transform", X);
        section("Appearance", Fill);
        if (textStyle) section("Text", singleText ? Text : Family);

        const char* labels[] = {"X", "Y", "W", "H", "Rotate by", "Fill", "Stroke",
                                "Line width", "Opacity", "", "Family", "Size"};
        for (int i = 0; i < FieldCount; ++i) {
            if (!fields[i]->isFlagVisible() || i == Text) continue;
            const auto& box = fields[i]->area;
            const int y = box.y + box.h / 2;
            const int x = i <= Height ? box.x - px(18) : pad;
            const int space = i <= Height ? px(2) : i == Fill || i == Stroke ? px(30) : px(4);
            Ui::label(gc, labels[i], x, y, box.x - x - space, Ui::Muted);
            if (i == Rotate || i == Weight || i == Opacity || i == Size) {
                Ui::label(gc, i == Rotate ? "deg" : i == Opacity ? "%" : "px",
                          box.right() + px(5), y, px(26), Ui::Muted);
            }
            if (i == Fill || i == Stroke) {
                const auto& paint = fields[i]->getText();
                const int cx = box.x - px(16), r = px(10);
                Ui::box(gc, cx - r, y - r, 2 * r, 2 * r, px(4), Border);
                if (paint.size() == 7 && paint.front() == '#') {
                    Ui::box(gc, cx - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, px(3),
                            static_cast<unsigned>(std::strtoul(paint.c_str() + 1, nullptr, 16)));
                } else if (paint == "none") {
                    Ui::box(gc, cx - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, px(3), Inset);
                    Ui::color(gc, Error);
#if CONF_CAIRO
                    cairo_set_line_width(gc, 1.5);
                    cairo_move_to(gc, cx - r + 3, y + r - 3);
                    cairo_line_to(gc, cx + r - 3, y - r + 3);
                    cairo_stroke(gc);
#else
                    gc.setLineWidth(1.5);
                    gc.moveTo(cx - r + 3, y + r - 3);
                    gc.lineTo(cx + r - 3, y - r + 3);
                    gc.stroke();
#endif
                } else {
                    Ui::box(gc, cx - r + 1, y - r + 1, r - 1, 2 * r - 2, px(2), Ui::Muted);
                }
            }
        }
        if (contentHeight > rect.h) {
            const int h = std::max(px(12), rect.h * rect.h / contentHeight);
            const int y = (rect.h - h) * offset / (contentHeight - rect.h);
            Ui::box(gc, rect.w - px(5), y, px(3), h, 1, 0x59636f);
        }
    } catch (...) {
        gc.restoreDraw();
        throw;
    }
    gc.restoreDraw();
}
