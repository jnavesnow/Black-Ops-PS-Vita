// bake/raw.cpp: a zone's scripts and text files as files, for reading here only.   build/raw frontend build/gsc
#include "zone.h"
#include <zlib.h>
int main(int n, char **a) {
    for (Zone *z : { zoneRead(std::string("build/kbz/") + a[1] + ".kbz") }) for (auto &s : z->assets) if (s.type == 0x24) {
        const char *name = *(const char **)s.p; int len = *(int *)(s.p + 8); const u8 *b = *(const u8 **)(s.p + 16); if (!b || *name == ',') continue; std::vector<u8> o(b, b + len);
        if (len > 10) { u32 us; memcpy(&us, b, 4); if (us < 50000000) { std::vector<u8> t(us + 1); uLongf l = us; if (uncompress(t.data(), &l, b + 8, len - 8) == Z_OK) { t.resize(l); o = t; } } }
        while (o.size() && !o.back()) o.pop_back(); std::string f = name; for (char &c : f) if (c == '/') c = '_'; f = std::string(a[2]) + "/" + a[1] + "__" + f; if (FILE *q = fopen(f.c_str(), "wb")) { fwrite(o.data(), 1, o.size(), q); fclose(q); } }
}
