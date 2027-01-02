/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "files.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace {

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "files_test: %s\n", what);
        std::exit(EXIT_FAILURE);
    }
}

} // namespace

int main() {
    constexpr std::string_view name = u8"sub/.hidden/\uadf8\ub9bc.SvGz.extra";
    const auto compressed = name.substr(0, name.rfind('.'));
    const auto plain = compressed.substr(0, compressed.size() - 1);
    check(svgName(plain) && svgName(plain, false), "open and save bounded SVG names");
    check(svgName(compressed) && !svgName(compressed, false), "open SVGZ but save only SVG");
    check(svgName(".hidden.SVG") && !svgName(".svg") && !svgName("sub/.SVGZ"), "hidden file extensions");
    check(!svgName({}) && !svgName(name) && !svgName("a.svg/") && !svgName("a.svg/b") &&
          !svgName("a.sv") && !svgName("a.svgx"), "reject missing and invalid extensions");

    namespace fs = std::filesystem;
    std::string dir = (fs::temp_directory_path() / "tree-XXXXXX").string();
    check(mkdtemp(dir.data()) != nullptr, "creating test directory");
    dir = fs::canonical(dir).string();
    const auto launch = fs::current_path();
    fs::current_path(dir);
    const std::string file = u8"sub/.hidden/\uadf8\ub9bc | 1.SvGz";
    fs::create_directories("sub/.hidden");
    fs::create_directories("empty");
    fs::create_directory_symlink("sub", "link");
    fs::create_directory_symlink("..", "sub/loop");
    std::ofstream{file};
    std::ofstream{"other.png"};
    std::ofstream{"A.SVG"};

    FileTree tree;
    std::string error;
    const auto& rows = tree.rows();
    check(tree.init(".", error) && error.empty(), "initializing tree");
    check(rows.size() == 5 && rows[0].depth == 0 && rows[0].expanded &&
          rows[1].name == "empty" && rows[2].name == "link" &&
          rows[3].name == "sub" && rows[4].name == "A.SVG", "folders first and SVG filter");
    check(tree.toggle(1, error) && rows[1].expanded && rows.size() == 5, "opening empty folder");
    const int sub = tree.reveal("./sub/", error);
    check(sub == 3 && rows[sub].expanded, "revealing a directory");
    const int loop = sub + 1;
    check(rows[loop].name == "loop" && !tree.toggle(loop, error) && !error.empty(), "symlink cycle");
    const int index = tree.reveal(file, error);
    check(index > 0 && rows[index].path == dir + "/" + file &&
          !rows[index].folder && rows[index].depth == 3, "revealing nested UTF-8 file");
    check(tree.reveal("other.png", error) == -1 && tree.reveal("..", error) == -1, "non-SVG and outside");
    check(tree.toggle(sub, error) && rows.size() == 5, "hiding descendants");
    check(tree.reveal("link/.hidden", error) > 0 && rows[2].expanded, "linked folder");

    std::ofstream{"sub/.hidden/new.svg"};
    fs::remove(file);
    check(tree.refresh(error) && rows[2].expanded && rows.size() == 8, "refreshing expanded folders");
    check(rows[5].name == "new.svg" && tree.reveal(file, error) == -1, "refreshed contents");
    tree.collapse();
    check(rows.size() == 5 && rows[0].expanded && !rows[2].expanded, "collapse to root");
    check(tree.toggle(0, error) && rows.size() == 1, "closing root");
    tree.collapse();
    check(rows.size() == 5, "restoring open root");
    check(tree.init("/", error) && rows[0].name == "/", "filesystem root");
    fs::current_path(launch);
    const int cwd = tree.reveal(".", error);
    check(cwd > 0 && rows[cwd].path == dir && rows[cwd].expanded, "launch directory from root");
    check(tree.reveal("sub/.hidden/new.svg", error) > cwd, "relative to launch directory");
    fs::remove_all(dir);
    std::puts("files_test: passed");
}
