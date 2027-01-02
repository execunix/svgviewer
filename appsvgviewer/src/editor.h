/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __editor_h__
#define __editor_h__

#include "drawing.h"
#include <deque>
#include <string_view>

class SvgDoc;

enum class EditTool { Select, Nodes, Rectangle, Ellipse, Line, Text, Path };
enum class EditAlign { Left, HCenter, Right, Top, VCenter, Bottom };
struct EditBox { double x = 0, y = 0, w = 0, h = 0; };

class SvgEditor {
public:
    explicit SvgEditor(SvgDoc& doc) : doc(doc) {}
    SvgEditor(const SvgEditor&) = delete;
    SvgEditor& operator=(const SvgEditor&) = delete;
    void reset();
    const Drawing::Document& drawing() const;
    // Shape indices in the current drawing. A selected group includes its children.
    const std::vector<size_t>& selection() const;
    bool selected(size_t index) const;
    void clear();
    void select(size_t index, bool toggle = false, bool deep = false);
    void selectIn(EditBox box, bool additive = false);
    void selectAll();
    EditBox bounds() const;
    EditBox bounds(size_t index) const;

    bool move(double dx, double dy);
    bool resize(EditBox box);
    bool rotate(double degrees); // Relative to current orientation.
    bool align(EditAlign direction);
    bool group();
    bool ungroup();
    bool erase();
    bool duplicate();
    // SVG attribute names, or "text" for plain text content.
    bool setProperty(std::string_view name, std::string_view value);
    // Single selected path. Part 0 is the endpoint, 1 and 2 are cubic controls.
    bool setPoint(size_t command, int part, Drawing::Point point);
    bool create(EditTool tool, Drawing::Point a, Drawing::Point b);
    bool undo();
    bool redo();
    bool modified() const;
    void markSaved();
    const std::string& error() const { return message; }
    bool selectionSvg(std::string& xml, std::string& error) const;

private:
    // History stores exact XML, including comments and unsupported elements.
    struct State {
        std::string xml;
        std::vector<size_t> targets;
        size_t revision;
    };
    SvgDoc& doc;
    std::string message;
    std::vector<size_t> roots, indices;
    std::deque<State> history, future;
    size_t revision = 0, saved = 0, serial = 0;

    void selectElements(std::vector<size_t> targets);
    bool restore(std::deque<State>& from, std::deque<State>& to);
    template<class F> bool edit(F operation);
};

#endif//__editor_h__
