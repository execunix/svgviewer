/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgxml.h"
#include <charconv>
#include <utility>

namespace SvgXml {
namespace {

using View = std::string_view;

struct Invalid {};
void check(bool ok) {
    if (!ok) throw Invalid{};
}

bool space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool xmlChar(unsigned c) {
    return c == 9 || c == 10 || c == 13 || (c >= 32 && c < 0xd800) ||
           (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff);
}

void validate(View text) {
    for (size_t i = 0; i < text.size();) {
        unsigned c = static_cast<unsigned char>(text[i++]);
        if (c >= 0x80) {
            check(c >= 0xc2 && c <= 0xf4);
            const int n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
            c &= 0x3f >> n;
            for (int j = 0; j < n; ++j) {
                check(i < text.size());
                const auto b = static_cast<unsigned char>(text[i++]);
                check((b & 0xc0) == 0x80);
                c = (c << 6) | (b & 63);
            }
            check(c >= (n == 1 ? 0x80u : n == 2 ? 0x800u : 0x10000u));
        }
        check(xmlChar(c));
    }
}

void entity(std::string& out, View ref) {
    if (ref == "amp") out += '&';
    else if (ref == "lt") out += '<';
    else if (ref == "gt") out += '>';
    else if (ref == "quot") out += '"';
    else if (ref == "apos") out += '\'';
    else {
        check(ref.size() >= 2 && ref[0] == '#');
        const bool hex = ref[1] == 'x';
        const auto end = ref.data() + ref.size();
        unsigned c;
        const auto result = std::from_chars(ref.data() + (hex ? 2 : 1), end, c, hex ? 16 : 10);
        check(result.ec == std::errc{} && result.ptr == end && xmlChar(c));
        const int n = c < 0x80 ? 0 : c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
        constexpr unsigned prefix[] = {0, 0xc0, 0xe0, 0xf0};
        out += static_cast<char>(prefix[n] | (c >> (6 * n)));
        for (int i = n - 1; i >= 0; --i) out += static_cast<char>(0x80 | ((c >> (6 * i)) & 63));
    }
}

void decode(std::string& out, View text, bool attribute = false) {
    for (size_t pos = 0; pos < text.size(); ++pos) {
        char c = text[pos];
        if (c == '&') {
            const auto end = text.find(';', pos + 1);
            check(end != View::npos);
            entity(out, text.substr(pos + 1, end - pos - 1));
            pos = end;
        } else {
            if (c == '\r') {
                if (pos + 1 < text.size() && text[pos + 1] == '\n') ++pos;
                c = '\n';
            }
            out += attribute && space(c) ? ' ' : c;
        }
    }
}

class Reader {
    View input;
    const size_t size;
    size_t nodes = 0, attrs = 0;

    size_t offset() const { return size - input.size(); }

    bool take(View token) {
        if (input.substr(0, token.size()) != token) return false;
        input.remove_prefix(token.size());
        return true;
    }

    View through(View delimiter) {
        const auto end = input.find(delimiter);
        check(end != View::npos);
        const auto value = input.substr(0, end);
        input.remove_prefix(end + delimiter.size());
        return value;
    }

    bool whitespace() {
        const auto len = input.size();
        while (!input.empty() && space(input.front())) input.remove_prefix(1);
        return len != input.size();
    }

    View name() {
        size_t n = 0;
        for (unsigned char c : input) {
            if (!(c >= 0x80 || c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (n && (c == ':' || c == '-' || c == '.' || (c >= '0' && c <= '9'))))) break;
            ++n;
        }
        check(n && n <= 1024);
        const auto result = input.substr(0, n);
        const auto colon = result.find(':');
        check(colon == View::npos || (colon + 1 < n && result.find(':', colon + 1) == View::npos));
        input.remove_prefix(n);
        return result;
    }

    View quoted() {
        check(!input.empty() && (input.front() == '\'' || input.front() == '"'));
        const auto quote = input.substr(0, 1);
        input.remove_prefix(1);
        const auto value = through(quote);
        check(value.find('<') == View::npos);
        return value;
    }

    View assignment() {
        whitespace();
        check(take("="));
        whitespace();
        return quoted();
    }

    void declaration() {
        if (input.size() <= 5 || input.substr(0, 5) != "<?xml" || !space(input[5])) return;
        input.remove_prefix(5);
        whitespace();
        check(name() == "version");
        const auto version = assignment();
        check(version == "1.0" || version == "1.1");
        bool separated = whitespace();
        if (separated && take("encoding")) {
            std::string encoding(assignment());
            for (char& c : encoding)
                if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            check(encoding == "UTF-8" || encoding == "UTF8" || encoding == "US-ASCII");
            separated = whitespace();
        }
        if (separated && take("standalone")) {
            const auto value = assignment();
            check(value == "yes" || value == "no");
            whitespace();
        }
        check(take("?>"));
    }

    bool misc() {
        if (take("<!--")) {
            through("--");
            check(take(">"));
        } else if (take("<?")) {
            check(name() != "xml");
            if (!take("?>")) {
                check(whitespace());
                through("?>");
            }
        } else return false;
        return true;
    }

    void element(Node& node, int depth) {
        node.index = nodes;
        node.begin = offset();
        check(depth <= 128 && ++nodes <= 50000 && take("<"));
        const auto tag = name();
        const auto colon = tag.find(':');
        node.name = colon == View::npos ? tag : tag.substr(colon + 1);
        for (;;) {
            const bool separated = whitespace();
            if (take("/>")) {
                node.openEnd = node.close = node.end = offset();
                return;
            }
            if (take(">")) break;
            check(separated && ++attrs <= 250000 && node.attributes.size() < 512);
            auto it = node.attributes.try_emplace(std::string(name()));
            check(it.second);
            const auto value = assignment();
            node.ranges.push_back({it.first->first, offset() - 1 - value.size(), offset() - 1});
            decode(it.first->second, value, true);
        }
        node.openEnd = offset();
        for (;;) {
            check(!input.empty());
            if (take("</")) {
                node.close = offset() - 2;
                check(name() == tag);
                whitespace();
                check(take(">"));
                node.end = offset();
                return;
            }
            if (take("<![CDATA[")) {
                node.text += through("]]>");
            } else if (input.front() != '<') {
                const auto end = input.find('<');
                check(end != View::npos);
                const auto value = input.substr(0, end);
                check(value.find("]]>") == View::npos);
                decode(node.text, value);
                input.remove_prefix(end);
            } else if (!misc()) {
                auto& child = node.children.emplace_back();
                child.textOffset = node.text.size();
                element(child, depth + 1);
            }
        }
    }

public:
    explicit Reader(View source) : input(source), size(source.size()) {}

    void read(Node& root, bool allowSvgDoctype) {
        validate(input);
        take("\xef\xbb\xbf");
        declaration();
        while (whitespace() || misc()) {}
        if (allowSvgDoctype && take("<!DOCTYPE")) {
            // Accept the SVG 1.1 prolog for display only. Never resolve the
            // system identifier or read an internal subset.
            check(whitespace() && name() == "svg");
            const bool separated = whitespace();
            const bool publicId = separated && take("PUBLIC");
            if (publicId || (separated && take("SYSTEM"))) {
                if (publicId) {
                    check(whitespace());
                    quoted();
                }
                check(whitespace());
                quoted();
            }
            whitespace();
            check(take(">"));
            root.hasDoctype = true;
            while (whitespace() || misc()) {}
        }
        element(root, 0);
        while (whitespace() || misc()) {}
        check(input.empty());
    }
};

} // namespace

bool parse(std::string_view source, Node& root, bool allowSvgDoctype) {
    if (source.size() > 64 * 1024 * 1024) return false;
    Node next;
    try {
        Reader(source).read(next, allowSvgDoctype);
    } catch (const Invalid&) {
        return false;
    }
    root = std::move(next);
    return true;
}

} // namespace SvgXml
