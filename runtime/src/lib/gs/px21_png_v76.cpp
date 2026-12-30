// PX21 V76: leitura de PNG (texturas HD dos presets) isolada do resto do GS: o raylib
// define nomes globais (Image, Texture, Color...) que nao devem vazar para o backend.
// LoadImage so decodifica na CPU (stb_image); pode rodar fora da thread da janela.
#include "raylib.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

bool px21LoadPngRgbaV76(const std::string &path, std::vector<uint32_t> &rgba, uint32_t &width, uint32_t &height) {
    Image image = LoadImage(path.c_str());
    if (!image.data || image.width <= 0 || image.height <= 0) {
        if (image.data) UnloadImage(image);
        return false;
    }
    ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    width = uint32_t(image.width);
    height = uint32_t(image.height);
    rgba.resize(size_t(width) * height);
    std::memcpy(rgba.data(), image.data, rgba.size() * 4u);
    UnloadImage(image);
    return true;
}

// PX21 V79: grava RGBA8 em PNG (diagnostico do GS nativo: fotos dos alvos e texturas).
bool px21SavePngV79(const std::string &path, const uint32_t *rgba, uint32_t width, uint32_t height) {
    if (!rgba || !width || !height) return false;
    Image image{};
    image.data = const_cast<uint32_t *>(rgba);
    image.width = int(width);
    image.height = int(height);
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    return ExportImage(image, path.c_str());
}
