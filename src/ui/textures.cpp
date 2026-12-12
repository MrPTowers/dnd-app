#include "ui/textures.h"

#include "core/storage.h"
#include "core/themes.h"

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h> // OpenGL headers

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_ONLY_BMP
#include <stb_image.h>
#include <webp/decode.h>

#include <cstdint>
#include <unordered_map>

namespace MyApp {

namespace {
struct CachedTexture {
    Texture texture;
    dnd::FileStamp stamp;
};

std::unordered_map<std::string, CachedTexture>& cache() {
    static std::unordered_map<std::string, CachedTexture> textures;
    return textures;
}

Texture uploadPixels(int w, int h, const std::string& rgba);

Texture upload(const std::string& path) {
    int w = 0, h = 0;
    std::string rgba;
    if (!LoadImagePixels(path, w, h, rgba)) return {};
    return uploadPixels(w, h, rgba);
}

Texture uploadPixels(int w, int h, const std::string& rgba) {
    const auto* pixels = reinterpret_cast<const unsigned char*>(rgba.data());
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    return {static_cast<ImTextureID>(static_cast<std::intptr_t>(id)), w, h};
}
} // namespace

bool LoadImagePixels(const std::string& path, int& width, int& height, std::string& rgba) {
    const auto bytes = dnd::readFile(path); // handles UTF-8 paths on Windows
    if (!bytes) return false;
    int w = 0, h = 0, channels = 0;
    const auto* data = reinterpret_cast<const unsigned char*>(bytes->data());
    // WebP (stb_image doesn't read it): libwebp's decoder (#335).
    const bool webp = bytes->size() >= 12 && bytes->compare(0, 4, "RIFF") == 0 && bytes->compare(8, 4, "WEBP") == 0;
    unsigned char* pixels = webp ? WebPDecodeRGBA(data, bytes->size(), &w, &h)
                                 : stbi_load_from_memory(data, static_cast<int>(bytes->size()), &w, &h, &channels, 4);
    if (!pixels) return false;
    width = w;
    height = h;
    rgba.assign(reinterpret_cast<const char*>(pixels), static_cast<std::size_t>(w) * h * 4);
    if (webp)
        WebPFree(pixels);
    else
        stbi_image_free(pixels);
    return true;
}

Texture BackgroundTexture(const std::string& id) {
    static std::unordered_map<std::string, Texture> loaded; // the bundled pictures never change: decoded once
    if (const auto it = loaded.find(id); it != loaded.end()) return it->second;
    unsigned long size = 0;
    const unsigned char* data = dnd::backgroundImage(id, size);
    Texture t;
    int w = 0, h = 0, channels = 0;
    if (data) {
        if (unsigned char* px = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &channels, 4)) {
            t = uploadPixels(w, h, std::string(reinterpret_cast<const char*>(px), static_cast<std::size_t>(w) * h * 4));
            stbi_image_free(px);
        }
    }
    loaded[id] = t;
    return t;
}

Texture LoadTexture(const std::string& path) {
    auto& entries = cache();
    const dnd::FileStamp stamp = dnd::fileStamp(path);
    auto it = entries.find(path);
    if (it != entries.end() && it->second.stamp == stamp) return it->second.texture;
    if (it != entries.end() && it->second.texture.valid()) {
        const auto id = static_cast<GLuint>(static_cast<std::intptr_t>(it->second.texture.id));
        glDeleteTextures(1, &id);
    }
    CachedTexture entry{stamp.exists ? upload(path) : Texture{}, stamp};
    entries[path] = entry;
    return entry.texture;
}

} // namespace MyApp
