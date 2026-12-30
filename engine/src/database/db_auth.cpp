#include "db_auth.h"
#include <universal/assertive.h>
#include <qcommon/common.h>
#ifdef __vita__
#include <arm_neon.h>
// Vita: zone files repacked on the Mac (tools/pack.c) from zlib to LZ4, which unpacks many times faster. After the file's
// own 12 bytes: "VLZ4", then one block for each piece the loader asks for (36 bytes, then 32 KB each): its packed size
// (top bit: not packed) and its bytes. Files as the game shipped them still load.
static struct { int kind; unsigned int have; unsigned char hold[4 + 0x8000 + 64]; } s_pack; // kind: 0 not known yet, 1 zlib, 2 LZ4
static bool Vita_UnpackBlock(const unsigned char *in, unsigned int inSize, unsigned char *out, unsigned int outSize)
{
    const unsigned char *const inEnd = in + inSize, *const outStart = out, *const outEnd = out + outSize;
    while (in < inEnd)
    {
        const unsigned int token = *in++;
        unsigned int n = token >> 4;
        if (n == 15)
        {
            unsigned int b;
            do { if (in >= inEnd) return false; n += b = *in++; } while (b == 255);
        }
        if (n > (unsigned int)(inEnd - in) || n > (unsigned int)(outEnd - out))
            return false;
        if (inEnd - in >= (int)n + 16 && outEnd - out >= (int)n + 16)
            for (unsigned int i = 0; i < n; i += 16) vst1q_u8(out + i, vld1q_u8(in + i));
        else
            memcpy(out, in, n);
        in += n;
        out += n;
        if (in == inEnd)
            break; // the last piece has no copy after it
        if (inEnd - in < 2)
            return false;
        const unsigned int back = in[0] | in[1] << 8;
        in += 2;
        n = token & 15;
        if (n == 15)
        {
            unsigned int b;
            do { if (in >= inEnd) return false; n += b = *in++; } while (b == 255);
        }
        n += 4;
        if (!back || back > (unsigned int)(out - outStart) || n > (unsigned int)(outEnd - out))
            return false;
        const unsigned char *from = out - back;
        if (back >= 16 && outEnd - out >= (int)n + 16)
            for (unsigned int i = 0; i < n; i += 16) vst1q_u8(out + i, vld1q_u8(from + i));
        else if (back >= 8 && outEnd - out >= (int)n + 8)
            for (unsigned int i = 0; i < n; i += 8) vst1_u8(out + i, vld1_u8(from + i));
        else if (back == 1)
            memset(out, *from, n);
        else
            for (unsigned int i = 0; i < n; ++i) out[i] = from[i];
        out += n;
    }
    return out == outEnd;
}
static int Vita_Unpack(z_stream_s *stream)
{
    for (;;)
    {
        const unsigned int size = s_pack.have >= 4 ? *(unsigned int *)s_pack.hold & 0x7FFFFFFF : 0, need = s_pack.have >= 4 ? 4 + size : 4;
        if (size > 0x8000 + 32)
            return Z_DATA_ERROR;
        if (s_pack.have == 4 && stream->avail_in >= size && size) // the whole block lies in the read buffer
        {
            const bool plain = s_pack.hold[3] & 0x80;
            if (plain ? size != stream->avail_out : !Vita_UnpackBlock(stream->next_in, size, stream->next_out, stream->avail_out))
                return Z_DATA_ERROR;
            if (plain)
                memcpy(stream->next_out, stream->next_in, size);
            stream->next_in += size;
            stream->avail_in -= size;
            break;
        }
        if (s_pack.have >= 4 && s_pack.have == need)
        {
            const bool plain = s_pack.hold[3] & 0x80;
            if (plain ? size != stream->avail_out : !Vita_UnpackBlock(s_pack.hold + 4, size, stream->next_out, stream->avail_out))
                return Z_DATA_ERROR;
            if (plain)
                memcpy(stream->next_out, s_pack.hold + 4, size);
            break;
        }
        if (!stream->avail_in)
            return Z_OK; // more with the next read
        const unsigned int part = need - s_pack.have < stream->avail_in ? need - s_pack.have : stream->avail_in;
        memcpy(s_pack.hold + s_pack.have, stream->next_in, part);
        s_pack.have += part;
        stream->next_in += part;
        stream->avail_in -= part;
    }
    s_pack.have = 0;
    stream->next_out += stream->avail_out;
    stream->avail_out = 0;
    return Z_OK;
}
#endif

int __cdecl DB_AuthLoad_InflateInit(z_stream_s *stream, bool isSecure)
{
    if ( isSecure
        && !Assert_MyHandler("C:\\projects_pc\\cod\\codsrc\\src\\database\\db_auth.cpp", 944, 0, "%s", "!isSecure") )
    {
        __debugbreak();
    }
#ifdef __vita__
    s_pack.kind = 0;
    s_pack.have = 0;
#endif
    return inflateInit_(stream, "1.2.3", sizeof(z_stream_s));
}

void __cdecl DB_AuthLoad_InflateEnd(z_stream_s *stream)
{
    inflateEnd(stream);
}

int __cdecl DB_AuthLoad_Inflate(z_stream_s *stream, int flush)
{
#ifdef __vita__
    if (!s_pack.kind && stream->avail_in >= 4)
    {
        s_pack.kind = memcmp(stream->next_in, "VLZ4", 4) ? 1 : 2;
        if (s_pack.kind == 2)
        {
            stream->next_in += 4;
            stream->avail_in -= 4;
        }
    }
    if (s_pack.kind == 2)
        return Vita_Unpack(stream);
#endif
    return inflate(stream, flush);
}

void *__cdecl tom_game_malloc(unsigned int size)
{
    return Com_LiveAllocate(size);
}

unsigned __int8 *__cdecl tom_game_realloc(unsigned __int8 *ptr, unsigned int size)
{
    return Com_LiveRealloc(ptr, size);
}

unsigned __int8 *__cdecl tom_game_calloc(unsigned int num, unsigned int size)
{
    return Com_LiveCalloc(num, size);
}

void __cdecl tom_game_free(void *ptr)
{
    Com_LiveDeallocate(ptr);
}

