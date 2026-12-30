// bake/sound.cpp: a map's sounds for the Vita, in one pack (vita/sound.cpp reads it).  build/sounds <out> <game's main folder> <list of the archives' files> <zone.snd>...
// zone.snd: SNDOUT of build/account. Streamed sounds (speech, music) are copied from the archives as they are (MS-ADPCM, 512 frames in 262 bytes for each channel); so are loaded sounds that already are MS-ADPCM
// (the loops). The rest is xWMA, which a Vita cannot decode cheaply: decoded here, brought to 32 kHz (the source holds nothing above) and stored as MS-ADPCM as well.
#include "port.h"
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <thread>
#include <atomic>
#include <algorithm>
#include <array>
#include <zlib.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/opt.h>
}
#include "../vita/soundpack.h"
using std::string; using std::vector;
typedef vector<uint8_t> Bytes;
struct Head { uint32_t version, frames, rate, channels, header, block, buffer, format, places, flags, seeks; }; // the file's first 44 bytes; after 4 of a pointer (0 in a file) the data's size... see below
struct Sound { string name; Head h; vector<uint32_t> seek; Bytes data; bool stream; SoundEntry e; Bytes out; double err = 0, sum = 0; };
static const int C1[7] = { 256, 512, 0, 192, 240, 460, 392 }, C2[7] = { 0, -256, 0, 64, 0, -208, -232 }, STEP[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230 };
static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

// One block of one channel: the best of 7 predictors and of a few first step sizes.
struct Block { int pred, delta, s1, s2; uint8_t nib[510]; double err; };
static double run(const int16_t *x, int p, int delta, Block *b)
{
    int s2 = x[0], s1 = x[1], d = delta; double e = 0; if (b) b->pred = p, b->delta = delta, b->s1 = s1, b->s2 = s2;
    for (int i = 2; i < 512; ++i)
    {
        const int g = (s1 * C1[p] + s2 * C2[p]) >> 8, diff = x[i] - g; int n = (diff >= 0 ? diff + d / 2 : diff - d / 2) / d; n = n < -8 ? -8 : n > 7 ? 7 : n;
        const int y = clamp16(g + n * d); const double r = x[i] - y; e += r * r; if (b) b->nib[i - 2] = n & 15; s2 = s1; s1 = y; d = STEP[n & 15] * d >> 8; if (d < 16) d = 16;
    }
    return e;
}
static void encode(const vector<int16_t> &pcm, int ch, Sound &s) // pcm: interleaved
{
    const size_t frames = pcm.size() / ch, blocks = (frames + 511) / 512; s.out.resize(blocks * 262 * ch); vector<int16_t> x(512);
    for (size_t b = 0; b < blocks; ++b)
    {
        Block k[2];
        for (int c = 0; c < ch; ++c)
        {
            for (int i = 0; i < 512; ++i) { const size_t f = b * 512 + i; x[i] = f < frames ? pcm[f * ch + c] : 0; }
            double best = 1e30; int bp = 0, bd = 16;
            for (int p = 0; p < 7; ++p)
            {
                int m = 0; for (int i = 2; i < 10; ++i) m = std::max(m, abs(x[i] - ((x[i - 1] * C1[p] + x[i - 2] * C2[p]) >> 8))); // a step that fits the first samples, and others near it
                for (int d : { m / 8, m / 5, m / 3, m / 14, 16 }) { d = std::max(16, std::min(d, 32767)); const double e = run(x.data(), p, d, nullptr); if (e < best) best = e, bp = p, bd = d; }
            }
            k[c].err = run(x.data(), bp, bd, &k[c]); s.err += k[c].err; for (int v : x) s.sum += (double)v * v;
        }
        uint8_t *o = &s.out[b * 262 * ch]; auto w = [&](int v) { *o++ = v; *o++ = v >> 8; };
        for (int c = 0; c < ch; ++c) *o++ = k[c].pred; for (int c = 0; c < ch; ++c) w(k[c].delta); for (int c = 0; c < ch; ++c) w(k[c].s1); for (int c = 0; c < ch; ++c) w(k[c].s2);
        if (ch == 1) for (int i = 0; i < 510; i += 2) *o++ = k[0].nib[i] << 4 | k[0].nib[i + 1]; else for (int i = 0; i < 510; ++i) *o++ = k[0].nib[i] << 4 | k[1].nib[i];
    }
}
static bool wma(Sound &s, vector<int16_t> &out) // at 32 kHz
{
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_WMAV2); AVCodecContext *c = avcodec_alloc_context3(codec); const int ch = s.h.channels, align = ch == 1 ? 2230 : 4096; // iSND_CreateVoice
    c->sample_rate = s.h.rate; av_channel_layout_default(&c->ch_layout, ch); c->block_align = align; c->bit_rate = 48000 * ch; c->extradata_size = 6; c->extradata = (uint8_t *)av_mallocz(6 + AV_INPUT_BUFFER_PADDING_SIZE); c->extradata[4] = 31;
    if (avcodec_open2(c, codec, nullptr) < 0) return false;
    SwrContext *r = nullptr; AVChannelLayout lay; av_channel_layout_default(&lay, ch); swr_alloc_set_opts2(&r, &lay, AV_SAMPLE_FMT_S16, SOUND_RATE, &lay, AV_SAMPLE_FMT_FLTP, s.h.rate, 0, nullptr); av_opt_set_int(r, "filter_size", 64, 0); av_opt_set_double(r, "cutoff", 0.97, 0); swr_init(r);
    AVPacket *p = av_packet_alloc(); AVFrame *f = av_frame_alloc(); vector<int16_t> b; bool ok = true; size_t in = 0;
    auto take = [&](const uint8_t **d, int n) { b.resize((size_t)(swr_get_out_samples(r, n) + 64) * ch); uint8_t *o = (uint8_t *)b.data(); const int k = swr_convert(r, &o, b.size() / ch, d, n); if (k > 0) out.insert(out.end(), b.begin(), b.begin() + k * ch); };
    for (size_t at = 0; at + align <= s.data.size() && at / align < s.h.seeks; at += align)
    {
        av_new_packet(p, align); memcpy(p->data, &s.data[at], align); if (avcodec_send_packet(c, p) < 0) ok = false; av_packet_unref(p);
        while (avcodec_receive_frame(c, f) >= 0) { in += f->nb_samples; take((const uint8_t **)f->extended_data, f->nb_samples); }
    }
    avcodec_send_packet(c, nullptr); while (avcodec_receive_frame(c, f) >= 0) { in += f->nb_samples; take((const uint8_t **)f->extended_data, f->nb_samples); } take(nullptr, 0);
    av_frame_free(&f); av_packet_free(&p); swr_free(&r); avcodec_free_context(&c);
    if (in + 4096 < s.h.frames) printf("  short: %s, %zu of %u frames\n", s.name.c_str(), in, s.h.frames); return ok && !out.empty();
}
static bool find(const string &zip, const string &name, Bytes &out) // one file out of an archive
{
    static std::map<string, std::map<string, std::array<uint32_t, 4>>> dirs; static std::map<string, FILE *> files; auto &f = files[zip]; auto &d = dirs[zip];
    if (!f)
    {
        f = fopen(zip.c_str(), "rb"); if (!f) return false; fseeko(f, 0, SEEK_END); const off_t n = ftello(f); Bytes t(std::min<off_t>(n, 66000)); fseeko(f, n - t.size(), SEEK_SET); fread(t.data(), 1, t.size(), f);
        for (int i = (int)t.size() - 22; i >= 0; --i) if (!memcmp(&t[i], "PK\5\6", 4))
        {
            uint32_t size, at; memcpy(&size, &t[i + 12], 4); memcpy(&at, &t[i + 16], 4); Bytes c(size); fseeko(f, at, SEEK_SET); fread(c.data(), 1, size, f);
            for (size_t k = 0; k + 46 <= size; ) { const uint8_t *q = &c[k]; uint16_t how, nl, xl, cl; uint32_t cs, us, off; memcpy(&how, q + 10, 2); memcpy(&cs, q + 20, 4); memcpy(&us, q + 24, 4); memcpy(&nl, q + 28, 2); memcpy(&xl, q + 30, 2); memcpy(&cl, q + 32, 2); memcpy(&off, q + 42, 4); string m((const char *)q + 46, nl); for (char &x : m) x = tolower(x); d[m] = { how, cs, us, off }; k += 46 + nl + xl + cl; }
            break;
        }
    }
    auto i = d.find(name); if (i == d.end()) return false; auto [how, cs, us, off] = i->second; uint8_t h[30]; fseeko(f, off, SEEK_SET); fread(h, 1, 30, f); uint16_t nl, xl; memcpy(&nl, h + 26, 2); memcpy(&xl, h + 28, 2); fseeko(f, off + 30 + nl + xl, SEEK_SET);
    Bytes c(cs); if (fread(c.data(), 1, cs, f) != cs) return false; if (!how) { out = c; return true; } out.resize(us); z_stream z = {}; z.next_in = c.data(); z.avail_in = cs; z.next_out = out.data(); z.avail_out = us; inflateInit2(&z, -15); const int r = inflate(&z, Z_FINISH); inflateEnd(&z); return r == Z_STREAM_END;
}
int main(int n, char **a)
{
    if (n < 5) return 1; av_log_set_level(AV_LOG_ERROR); std::map<string, string> where; { FILE *f = fopen(a[3], "r"); char l[1024]; while (f && fgets(l, sizeof l, f)) { char z[256], p[512]; unsigned s; if (sscanf(l, "%255[^\t]\t%u\t%511[^\n]", z, &s, p) == 3) { for (char *c = p; *c; ++c) *c = tolower(*c); where[p] = z; } } }
    vector<Sound> all; std::map<uint32_t, string> seen;
    for (int i = 4; i < n; ++i)
    {
        FILE *f = fopen(a[i], "rb"); if (!f) { printf("no %s\n", a[i]); return 1; } fseek(f, 0, SEEK_END); Bytes d(ftell(f)); rewind(f); fread(d.data(), 1, d.size(), f); fclose(f);
        for (size_t p = 0; p < d.size(); )
        {
            const size_t e = std::find(d.begin() + p, d.end(), '\n') - d.begin(); Sound s = {}; s.stream = d[p] == 'S'; s.name.assign((char *)&d[p + 1], e - p - 1); p = e + 1; for (char &c : s.name) c = c == '\\' ? '/' : tolower(c);
            if (!s.stream) { memcpy(&s.h, &d[p], 44); uint32_t k, b; memcpy(&k, &d[p + 44], 4); memcpy(&b, &d[p + 48], 4); p += 52; s.seek.resize(k); if (k) memcpy(s.seek.data(), &d[p], 4 * k); p += 4 * k; s.data.assign(d.begin() + p, d.begin() + p + b); p += b; }
            const uint32_t h = soundHash(s.name.c_str()); auto o = seen.find(h); if (o != seen.end()) { if (o->second != s.name) { printf("same number: %s %s\n", o->second.c_str(), s.name.c_str()); return 1; } continue; } seen[h] = s.name;
            if (s.stream)
            {
                auto w = where.find(s.name); Bytes raw; if (w == where.end() || !find(string(a[2]) + "/" + w->second, s.name, raw) || raw.size() < 2096) { printf("  not found: %s\n", s.name.c_str()); continue; }
                memcpy(&s.h, raw.data(), 44); if (s.h.format != 6 || s.h.header != 2096) { printf("  other format %u: %s\n", s.h.format, s.name.c_str()); continue; } s.data.assign(raw.begin() + 2096, raw.end());
            }
            all.push_back(std::move(s));
        }
    }
    printf("%zu sounds\n", all.size()); std::atomic<size_t> next(0); vector<std::thread> t; std::atomic<int> bad(0);
    for (int k = 0; k < 6; ++k) t.emplace_back([&]() { for (size_t i; (i = next++) < all.size(); )
    {
        Sound &s = all[i]; const int ch = s.h.channels; s.e.hash = soundHash(s.name.c_str()); s.e.channels = ch; s.e.stream = s.stream;
        if (s.h.format == 6) { s.e.rate = s.h.rate; const size_t blocks = s.data.size() / (262 * ch); s.out.assign(s.data.begin(), s.data.begin() + blocks * 262 * ch); s.e.frames = std::min<size_t>(blocks * 512, s.h.frames ? s.h.frames : 1u << 31); }
        else if (s.h.format == 7)
        {
            vector<int16_t> pcm; if (!wma(s, pcm)) { printf("  not decoded: %s\n", s.name.c_str()); ++bad; continue; } size_t f = pcm.size() / ch; f = std::min(f, (size_t)((uint64_t)s.h.frames * SOUND_RATE / s.h.rate)); // what the codec adds at the end is silence
            auto quiet = [&](size_t i) { for (int c = 0; c < ch; ++c) if (abs(pcm[i * ch + c]) > 3) return false; return true; }; while (f > 512 && quiet(f - 1)) --f; pcm.resize(f * ch); s.e.rate = SOUND_RATE; s.e.frames = f; encode(pcm, ch, s);
        }
        else { printf("  format %u: %s\n", s.h.format, s.name.c_str()); ++bad; }
        s.data.clear(); s.data.shrink_to_fit();
    } });
    for (auto &x : t) x.join(); FILE *o = fopen(a[1], "wb"); all.erase(std::remove_if(all.begin(), all.end(), [](Sound &s) { return s.out.empty(); }), all.end());
    std::sort(all.begin(), all.end(), [](const Sound &x, const Sound &y) { return x.stream != y.stream ? !x.stream : x.name < y.name; }); SoundPackHead h = { SOUND_MAGIC, (uint32_t)all.size() }; uint64_t at = (sizeof h + all.size() * sizeof(SoundEntry) + 2047) & ~2047ull; double err = 0, sum = 0; uint64_t part[2] = {};
    for (Sound &s : all) { s.e.at = at / 64; s.e.bytes = s.out.size(); at = (at + s.out.size() + 63) & ~63ull; part[s.stream] += s.out.size(); err += s.err; sum += s.sum; } if (at / 64 > 0xffffffffu) return 1;
    vector<SoundEntry> e; for (Sound &s : all) e.push_back(s.e); std::sort(e.begin(), e.end(), [](const SoundEntry &x, const SoundEntry &y) { return x.hash < y.hash; }); fwrite(&h, sizeof h, 1, o); fwrite(e.data(), sizeof(SoundEntry), e.size(), o);
    for (Sound &s : all) { fseeko(o, (off_t)s.e.at * 64, SEEK_SET); fwrite(s.out.data(), 1, s.out.size(), o); } fflush(o); ftruncate(fileno(o), at); fclose(o);
    if (getenv("NAMES")) { FILE *f = fopen(getenv("NAMES"), "w"); for (Sound &s : all) fprintf(f, "%08x %s %u Hz %u ch %.2f s %zu bytes%s\n", s.e.hash, s.name.c_str(), s.e.rate, s.e.channels, (double)s.e.frames / s.e.rate, s.out.size(), s.stream ? " stream" : ""); fclose(f); }
    printf("%s: %zu sounds, loaded %.1f MB, streamed %.1f MB, noise of the new packing %.1f dB below, %d not usable\n", a[1], all.size(), part[0] / 1e6, part[1] / 1e6, err > 0 ? 10 * log10(sum / err) : 0, (int)bad); return bad ? 1 : 0;
}
