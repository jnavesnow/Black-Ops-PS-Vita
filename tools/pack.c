/* tools/pack.c: a zone file of the game, unpacked from zlib and packed again with LZ4 in the pieces the loader asks for
   (engine/src/database/db_auth.cpp, Vita_Unpack). pack <in.ff> <out.ff>; reads the result back and compares.
   clang -O2 -I/opt/homebrew/include tools/pack.c /opt/homebrew/lib/liblz4.a -lz -o build/pack */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include <lz4.h>
#include <lz4hc.h>
static int die(const char *a, const char *b) { fprintf(stderr, "%s: %s\n", a, b); return 1; }
int main(int c, char **v)
{
    if (c < 3) return die("pack", "<in.ff> <out.ff>"); FILE *f = fopen(v[1], "rb"); if (!f) return die(v[1], "not there");
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); unsigned char *in = malloc(n); if (fread(in, 1, n, f) != n) return die(v[1], "not read"); fclose(f);
    if (n < 16 || memcmp(in, "IWffu100", 8) || in[12] != 0x78) return die(v[1], "not a packed zone of the PC game");
    size_t cap = 64 << 20, raw = 0; unsigned char *d = malloc(cap); z_stream z = {0}; z.next_in = in + 12; z.avail_in = n - 12; inflateInit(&z); int r;
    do { if (raw == cap) d = realloc(d, cap *= 2); z.next_out = d + raw; z.avail_out = cap - raw; r = inflate(&z, Z_NO_FLUSH); raw = cap - z.avail_out; } while (r == Z_OK && (z.avail_in || !z.avail_out));
    if (raw < 36) return die(v[1], "too short"); unsigned size; memcpy(&size, d, 4); if ((size_t)size + 36 > raw) return die(v[1], "shorter than it says"); raw = (size_t)size + 36;
    unsigned char *o = malloc(raw + raw / 100 + 65536), *check = malloc(32768); size_t at = 16; memcpy(o, in, 12); memcpy(o + 12, "VLZ4", 4);
    for (size_t i = 0; i < raw;)
    {
        unsigned part = i ? raw - i < 32768 ? raw - i : 32768 : 36, k = LZ4_compress_HC((char *)d + i, (char *)o + at + 4, part, LZ4_compressBound(part), 12), head = k;
        if (!k || k >= part) { memcpy(o + at + 4, d + i, k = part); head = k | 0x80000000u; }
        else if (LZ4_decompress_safe((char *)o + at + 4, (char *)check, k, part) != (int)part || memcmp(check, d + i, part)) return die(v[1], "does not come back the same");
        memcpy(o + at, &head, 4); at += 4 + k; i += part;
    }
    if (!(f = fopen(v[2], "wb")) || fwrite(o, 1, at, f) != at || fclose(f)) return die(v[2], "not written"); printf("%s %ld -> %zu KB\n", strrchr(v[1], '/') ? strrchr(v[1], '/') + 1 : v[1], n >> 10, at >> 10); return 0;
}
