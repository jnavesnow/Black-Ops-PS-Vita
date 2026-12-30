// bake/films ZONE... : the short films that lie inside the level files (build/kbz) -> build/films/*.bik; bake/video.sh turns them into what the Vita plays.
#include <sys/stat.h>
#include "zone.h"
int main(int n, char **a) { mkdir("build/films", 0755); for (int k = 1; k < n; ++k) { Zone *z = zoneRead(std::string("build/kbz/") + a[k] + ".kbz"); for (auto &i : z->assets) if (i.type == 0x24) { const char *m = *(const char **)i.p; int len = *(int *)(i.p + 8); const char *b = *(const char **)(i.p + 16); if (!m || !strstr(m, ".bik") || !b) continue; printf("%s %s %d %.4s\n", a[k], m, len, b); std::string f = std::string("build/films") + strrchr(m, '/') ; FILE *o = fopen(f.c_str(), "wb"); fwrite(b, 1, len, o); fclose(o); } } }
