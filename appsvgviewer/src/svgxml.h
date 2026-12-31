/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __svgxml_h__
#define __svgxml_h__

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace SvgXml {

// Half-open byte offsets into the exact UTF-8 source. Attribute ranges omit
// the quotes, so editing one value leaves the rest of the markup unchanged.
struct Attribute {
    std::string name;
    size_t begin, end;
};

struct Source {
    size_t begin = 0, openEnd = 0, close = 0, end = 0;
    std::vector<Attribute> ranges;
};

struct Node : Source {
    size_t index = 0;
    std::string name, text;
    std::unordered_map<std::string, std::string> attributes;
    std::vector<Node> children;
    // Byte position within the parent's direct text, for mixed content.
    size_t textOffset = 0;
    bool hasDoctype = false;
};

// Read UTF-8 XML without loading external resources or expanding custom entities.
bool parse(std::string_view source, Node& root, bool allowSvgDoctype = false);

} // namespace SvgXml

#endif//__svgxml_h__
