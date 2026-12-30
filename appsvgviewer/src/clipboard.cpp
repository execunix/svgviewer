/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef WIN32
#include "clipboard.h"

#ifdef CONF_X11
#include <xcb/xcb.h>
#include <glib/gstdio.h>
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
        xcb_atom_t property;
        Data data;
        size_t sent;
    };

    xcb_connection_t* connection = nullptr;
    xcb_window_t owner = 0;
    xcb_atom_t clipboard = 0, targets = 0, svg = 0, uri = 0, incr = 0;
    std::string folder, source, fileList;
    Data selection;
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
        uri = atom("text/uri-list");
        incr = atom("INCR");
        chunk = (setup->maximum_request_length - 16U) * 4U;
        return clipboard && targets && svg && uri && incr &&
               exWatchDisp->ioAdd(input, xcb_get_file_descriptor(connection));
    }

    void clear() {
        if (!source.empty()) g_unlink(source.c_str());
        if (!folder.empty()) g_rmdir(folder.c_str());
        source.clear();
        folder.clear();
        fileList.clear();
        selection.reset();
    }

    // Draw requests a file URI instead of the SVG MIME type. Materialize the
    // copied bytes only on demand, so a later document edit cannot change them.
    bool provideFile() {
        if (!fileList.empty()) return true;
        if (folder.empty()) {
            auto* name = g_build_filename(g_get_user_runtime_dir(), "svgviewer-XXXXXX", nullptr);
            if (g_mkdtemp(name)) folder = name;
            g_free(name);
            if (folder.empty()) return false;
            source = folder + "/drawing.svg";
        }
        if (!g_file_set_contents(source.c_str(), selection->data(), selection->size(), nullptr)) return false;
        auto* path = g_filename_to_uri(source.c_str(), nullptr, nullptr);
        if (!path) return false;
        fileList = std::string(path) + "\r\n";
        g_free(path);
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
        if (selection && request.selection == clipboard) {
            if (request.target == targets) {
                const xcb_atom_t types[] = {targets, svg, uri};
                xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, XCB_ATOM_ATOM, 32, 3, types);
                reply.property = property;
            } else if (request.target == uri && provideFile()) {
                xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, uri, 8,
                                    static_cast<uint32_t>(fileList.size()), fileList.data());
                reply.property = property;
            } else if (request.target == svg) {
                if (selection->size() <= chunk) {
                    write(window, property, selection->data(), selection->size());
                } else {
                    // ICCCM INCR. Send one block after each deletion by the reader.
                    const uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
                    xcb_change_window_attributes(connection, window, XCB_CW_EVENT_MASK, &mask);
                    const auto bytes = static_cast<uint32_t>(selection->size());
                    xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, incr, 32, 1, &bytes);
                    transfers.push_back({window, property, selection, 0});
                }
                reply.property = property;
            }
        }
        // XSendEvent reads the complete 32-byte wire event, including padding.
        char event[32]{};
        std::memcpy(event, &reply, sizeof(reply));
        xcb_send_event(connection, false, window, XCB_EVENT_MASK_NO_EVENT, event);
    }

    void write(xcb_window_t window, xcb_atom_t property, const char* bytes, size_t length) {
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, property, svg, 8,
                            static_cast<uint32_t>(length), bytes);
    }

    void next(const xcb_property_notify_event_t& event) {
        if (event.state != XCB_PROPERTY_DELETE) return;
        for (auto it = transfers.begin(); it != transfers.end(); ++it) {
            if (it->window != event.window || it->property != event.atom) continue;
            const size_t count = std::min(chunk, it->data->size() - it->sent);
            write(it->window, it->property, it->data->data() + it->sent, count);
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
    bool publish(Data data) {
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

bool copyVector(HWND owner, const SvgDoc& doc, std::string& error) {
    auto data = std::make_shared<std::string>();
    if (!doc.svgData(*data, error)) return false;
    if (owner && clipboard.publish(std::move(data))) return true;
    error = "Cannot access the X11 clipboard.";
    return false;
}

#else

bool copyVector(HWND, const SvgDoc&, std::string& error) {
    error = "Copy requires a desktop clipboard.";
    return false;
}

#endif
#endif
