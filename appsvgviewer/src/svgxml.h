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

struct Node {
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
