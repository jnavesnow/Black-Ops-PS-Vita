// bake/port.h: where the game is, and what Windows' C library lacks. Before everything else in each tool.
// The game's folder: BO1_GAME, else where it lies on the maker's Mac.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
static const int portBinary = (_fmode = _O_BINARY, _setmode(1, _O_BINARY), 0); // files and what is printed stay as they are written: no \r
static inline const char *strcasestr(const char *a, const char *b) { const size_t n = strlen(b); for (; *a; ++a) if (!_strnicmp(a, b, n)) return a; return n ? nullptr : a; }
#endif
#include <cstdlib>
#include <filesystem>
#include <string>
static inline std::string gameMain() { if (const char *g = getenv("BO1_GAME")) return std::string(g) + "/main"; const char *h = getenv("HOME"); return std::string(h ? h : ".") + "/Documents/Call of Duty - Black Ops/main"; }
static inline void makeDir(const std::string &d) { std::error_code e; std::filesystem::create_directories(std::filesystem::path(d), e); }
