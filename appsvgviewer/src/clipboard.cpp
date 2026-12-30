/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef WIN32
#include "clipboard.h"

#ifdef CONF_X11
#include "drawing.h"
#include <xcb/xcb.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

// A separate connection lets the Main Watch handle selection events without
// intercepting EXTK's Xlib input. Keep a copy even if the source tab closes.
class Clipboard {
    using Data = std::shared_ptr<const std::string>;
    struct Transfer {
        xcb_window_t window;
        xcb_atom_t property, type;
        Data data;
        size_t sent;
    };

    xcb_connection_t* connection = nullptr;
    xcb_window_t owner = 0;
    xcb_atom_t clipboard = 0, targets = 0, svg = 0, uri = 0, incr = 0, drawing = 0;
    std::string folder, source, fileList;
    Data selection, shapes;
    std::vector<Transfer> transfers;
    ExCallback input{this, &Clipboard::dispatch};
    size_t chunk = 0;

    xcb_atom_t atom(const char* name) const {
        const auto request = xcb_intern_atom(connection, false, std::strlen(name), name);
        auto* reply = xcb_intern_atom_reply(connection, request, nullptr);
        const xcb_atom_t id = reply ? reply->atom : 0;
        std::free(reply);
        return id;
    }

    bool init() {
        connection = xcb_connect(nullptr, nullptr);
        if (!connection || xcb_connection_has_error(connection)) return false;
        const auto* setup = xcb_get_setup(connection);
        const auto* screen = xcb_setup_roots_iterator(setup).data;
        owner = xcb_generate_id(connection);
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, owner, screen->root, 0, 0, 1, 1, 0,
                          XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
        clipboard = atom("CLIPBOARD");
        targets = atom("TARGETS");
        svg = atom("image/svg+xml");
        drawing = atom("application/x-openoffice-drawing;windows_formatname=\"Drawing Format\"");
        uri = atom("text/uri-list");
        incr = atom("INCR");
        chunk = (setup->maximum_request_length - 16U) * 4U;
        return clipboard && targets && svg && uri && incr && drawing &&
               exWatchDisp->ioAdd(input, xcb_get_file_descriptor(connection));
    }

    void clear() {
        if (!source.empty()) unlink(source.c_str());
        if (!folder.empty()) rmdir(folder.c_str());
        source.clear();
        folder.clear();
        fileList.clear();
        selection.reset();
        shapes.reset();
    }

    // Draw requests a file URI instead of the SVG MIME type. Materialize the
    // copied bytes only on demand, so a later document edit cannot change them.
    bool provideFile() {
        if (!fileList.empty()) return true;
        if (folder.empty()) {
            const auto* runtime = std::getenv("XDG_RUNTIME_DIR");
            std::error_code ec;
            auto base = runtime && runtime[0] == '/' ? std::filesystem::path(runtime) :
                        std::filesystem::temp_directory_path(ec);
            if (ec || !base.is_absolute()) return false;
            auto name = (base / "svgviewer-XXXXXX").string();
            if (!mkdtemp(name.data())) return false;
            folder = name;
            source = folder + "/drawing.svg";
        }
        std::ofstream file(source, std::ios::binary);
        file.write(selection->data(), selection->size());
        file.close();
        if (!file) return false;
        constexpr char hex[] = "0123456789ABCDEF";
        fileList = "file://";
        for (unsigned char ch : source) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                (ch >= '0' && ch <= '9') || std::strchr("/-._~", ch)) {
                fileList += ch;
            } else {
                fileList += '%';
                fileList += hex[ch >> 4];
                fileList += hex[ch & 15];
            }
        }
        fileList += "\r\n";
        return true;
    }

    void send(const xcb_selection_request_event_t& request) {
        const auto window = request.requestor;
        const auto property = request.property ? request.property : request.target;
        xcb_selection_notify_event_t reply{};
        reply.response_type = XCB_SELECTION_NOTIFY;
        reply.time = request.time;
        reply.requestor = window;
        reply.selection = request.selection;
        reply.target = request.target;
        if ((selection || shapes) && request.selection == clipboard) {
            const Data data = request.target == svg ? selection : request.target == drawing ? shapes : nullptr;
            if (request.target == targets) {
                xcb_atom_t types[4] = {targets};
                unsigned count = 1;
                if (shapes) types[count++] = drawing;
                if (selection) {
                    types[count++] = svg;
                    types[count++] = uri;
                }
                xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, XCB_ATOM_ATOM, 32, count, types);
                reply.property = property;
            } else if (request.target == uri && selection && provideFile()) {
                xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, uri, 8,
                                    static_cast<uint32_t>(fileList.size()), fileList.data());
                reply.property = property;
            } else if (data) {
                if (data->size() <= chunk) {
                    write(window, property, request.target, data->data(), data->size());
                } else {
                    // ICCCM INCR. Send one block after each deletion by the reader.
                    const uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
                    xcb_change_window_attributes(connection, window, XCB_CW_EVENT_MASK, &mask);
                    const auto bytes = static_cast<uint32_t>(data->size());
                    xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, incr, 32, 1, &bytes);
                    transfers.push_back({window, property, request.target, data, 0});
                }
                reply.property = property;
            }
        }
        // XSendEvent reads the complete 32-byte wire event, including padding.
        char event[32]{};
        std::memcpy(event, &reply, sizeof(reply));
        xcb_send_event(connection, false, window, XCB_EVENT_MASK_NO_EVENT, event);
    }

    void write(xcb_window_t window, xcb_atom_t property, xcb_atom_t type, const char* bytes, size_t length) {
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, type, 8,
                            static_cast<uint32_t>(length), bytes);
    }

    void next(const xcb_property_notify_event_t& event) {
        if (event.state != XCB_PROPERTY_DELETE) return;
        for (auto it = transfers.begin(); it != transfers.end(); ++it) {
            if (it->window != event.window || it->property != event.atom) continue;
            const size_t count = std::min(chunk, it->data->size() - it->sent);
            write(it->window, it->property, it->type, it->data->data() + it->sent, count);
            it->sent += count;
            if (!count) {
                transfers.erase(it);
                if (std::none_of(transfers.begin(), transfers.end(), [&](const Transfer& t) {
                        return t.window == event.window;
                    })) {
                    const uint32_t mask = 0;
                    xcb_change_window_attributes(connection, event.window, XCB_CW_EVENT_MASK, &mask);
                }
            }
            return;
        }
    }

    uint32 dispatch(ExWatch*, const epoll_event*) {
        while (auto* event = xcb_poll_for_event(connection)) {
            switch (event->response_type & 0x7f) {
            case XCB_SELECTION_REQUEST:
                send(*reinterpret_cast<xcb_selection_request_event_t*>(event));
                break;
            case XCB_SELECTION_CLEAR:
                clear();
                break;
            case XCB_PROPERTY_NOTIFY:
                next(*reinterpret_cast<xcb_property_notify_event_t*>(event));
                break;
            case XCB_DESTROY_NOTIFY: {
                const auto window = reinterpret_cast<xcb_destroy_notify_event_t*>(event)->window;
                transfers.erase(std::remove_if(transfers.begin(), transfers.end(), [&](const Transfer& t) {
                    return t.window == window;
                }), transfers.end());
                break;
            }
            }
            std::free(event);
        }
        xcb_flush(connection);
        return Ex_Continue;
    }

public:
    bool publish(Data data, Data editable) {
        if (!connection && !init()) {
            if (connection) xcb_disconnect(connection);
            connection = nullptr;
            return false;
        }
        dispatch(nullptr, nullptr);
        xcb_set_selection_owner(connection, owner, clipboard, XCB_CURRENT_TIME);
        const auto request = xcb_get_selection_owner(connection, clipboard);
        auto* const reply = xcb_get_selection_owner_reply(connection, request, nullptr);
        const bool success = reply && reply->owner == owner;
        std::free(reply);
        if (success) {
            clear();
            selection = std::move(data);
            shapes = std::move(editable);
        }
        dispatch(nullptr, nullptr);
        return success;
    }

    void release() {
        if (!connection) return;
        exWatchDisp->ioDel(xcb_get_file_descriptor(connection));
        xcb_disconnect(connection);
        connection = nullptr;
        transfers.clear();
        clear();
    }
};

Clipboard clipboard;

} // namespace

void releaseClipboard() {
    clipboard.release();
}

bool copyVector(HWND owner, const SvgDoc& doc, std::string& error, bool* objects, bool shapesOnly) {
    if (objects) *objects = false;
    auto data = std::make_shared<std::string>();
    if (!doc.svgData(*data, error)) return false;
    Drawing::Document drawing;
    std::shared_ptr<std::string> editable;
    if (Drawing::parse(*data, doc.width(), doc.height(), drawing)) {
        auto xml = Drawing::openDrawing(drawing);
        if (!xml.empty()) editable = std::make_shared<std::string>(std::move(xml));
    }
    if (shapesOnly && !editable) {
        error = "Cannot convert this SVG to shapes. Use Ctrl+C for the original.";
        return false;
    }
    if (shapesOnly) data.reset();
    if (owner && clipboard.publish(std::move(data), editable)) {
        if (objects) *objects = editable != nullptr;
        return true;
    }
    error = "Cannot access the X11 clipboard.";
    return false;
}

#else

bool copyVector(HWND, const SvgDoc&, std::string& error, bool*, bool) {
    error = "Copy requires a desktop clipboard.";
    return false;
}

#endif
#endif
