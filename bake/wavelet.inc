#include <vector>
// One level of a wavelet picture (as Image_LoadWavelet, r_image_load_obj.cpp): from the smallest up to the one asked for; o: "bpp" bytes a point.
std::vector<unsigned char> waveletLevel(const unsigned char *data, int w, int h, int channels, int level)
{
    int top = 0; while ((w >> top) > 1 || (h >> top) > 1) ++top; WaveletDecode d = {}; d.data = data; d.width = w; d.height = h; d.channels = channels; d.bpp = channels == 3 ? 4 : channels; std::vector<unsigned char> was, now;
    for (d.mipLevel = top; d.mipLevel >= level; --d.mipLevel) { const int a = w >> d.mipLevel ? w >> d.mipLevel : 1, b = h >> d.mipLevel ? h >> d.mipLevel : 1; now.assign(a * b * d.bpp + 16, 0); if (was.empty()) was.resize(16); Wavelet_DecompressLevel(was.data(), now.data(), &d); was = now; } return now;
}
