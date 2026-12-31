/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wgtsvg_h__
#define __wgtsvg_h__

#include <extk2.h>
#include <functional>
#include <memory>
#include "editor.h"
#include "svgdoc.h"

class WgtSvg final : public ExWidget {
public:
    enum class Paper { White, Grid, Dark };

    // One viewport buffer is shared by all pages. Each tab owns its vector and transform.
    struct Page {
        SvgDoc doc;
        SvgEditor editor{doc};
        bool editing = false;
        EditTool tool = EditTool::Select;
        bool autoFit = true;
        double zoomLevel = 1.;
        double offsetX = 0., offsetY = 0.;
    };

    bool init(ExWidget* parent);
    void show(Page* selected);
    void arrange(const ExRect& bounds);
    void fit();
    void actualSize();
    void zoom(double factor, double x, double y);
    void pan(double dx, double dy);
    void switchPaper();
    bool prepare(std::string& error);
    const SvgDoc& document() const noexcept { return page->doc; }
    double scale() const noexcept { return page->zoomLevel; }
    bool fitting() const noexcept { return page->autoFit; }
    Paper paper() const noexcept { return background; }
    bool editing() const noexcept { return page->editing; }
    void setEditing(bool enabled);
    EditTool tool() const noexcept { return page->tool; }
    void setTool(EditTool tool);
    bool cancelEdit();
    void setSpace(bool held) noexcept { space = held; }
    void refresh();
    std::function<void()> onEdited, onEditText;

private:
    Page empty;
    Page* page = &empty;
    std::unique_ptr<exgl_surface_t, decltype(&exgl_surface_destroy)> image{nullptr, exgl_surface_destroy};
    Paper background = Paper::White;
    bool dirty = true;
    bool space = false;
    enum class Gesture { Idle, Pan, Move, Resize, Rotate, Node, Marquee, Create };
    struct Drag {
        Gesture action = Gesture::Idle;
        ExPoint start{0}, last{0};
        Drawing::Point from, to;
        EditBox bounds;
        int handle = -1;
        size_t command = 0;
        int part = 0;
        bool additive = false, moved = false;
    } drag;

    double fitScale() const noexcept;
    Drawing::Point origin() const;
    Drawing::Point toDocument(ExPoint point) const;
    void changed();
    void notify();
    void stopDrag();
    void beginEdit(const ExMsg& msg);
    void endEdit();
    void drawEdit(exgl_t* cr) const;
    EditBox previewBox() const;
    double rotation() const;
    const Drawing::Shape* nodeShape() const;
    uint32 onInput(ExWidget* widget, ExCbInfo* info);
    void onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
};

#endif//__wgtsvg_h__
