#include "ui/textures.h"

#include "core/help.h"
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

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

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

// Not in every system's OpenGL header (Windows has version 1.1).
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace {
// Freed textures wait for the next one to be made or freed on a later frame: this frame may still draw them.
void freeLater(GLuint id) {
    static std::vector<std::pair<GLuint, int>> waiting;
    const int now = ImGui::GetFrameCount();
    waiting.erase(std::remove_if(waiting.begin(), waiting.end(),
                                 [now](const std::pair<GLuint, int>& t) {
                                     if (t.second + 1 >= now) return false;
                                     glDeleteTextures(1, &t.first);
                                     return true;
                                 }),
                  waiting.end());
    if (id != 0) waiting.emplace_back(id, now);
}
} // namespace

Texture CreateDrawnTexture(int width, int height, int levels) {
    freeLater(0);
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    const std::vector<unsigned char> clear(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);
    for (int l = 0; l < levels; ++l)
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, std::max(1, width >> l), std::max(1, height >> l), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, clear.data());
    return {static_cast<ImTextureID>(static_cast<std::intptr_t>(id)), width, height};
}

void UpdateDrawnTexture(const Texture& texture, int level, int x, int y, int width, int height,
                        const unsigned char* rgba) {
    if (!texture.valid() || width <= 0 || height <= 0) return;
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(static_cast<std::intptr_t>(texture.id)));
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage2D(GL_TEXTURE_2D, level, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

void FreeDrawnTexture(Texture& texture) {
    if (texture.valid()) freeLater(static_cast<GLuint>(static_cast<std::intptr_t>(texture.id)));
    texture = {};
}

int MaxTextureSize() {
    GLint size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &size);
    return size;
}

namespace {
// Pictures that are part of the app never change: each is decoded once.
Texture bundledTexture(const std::string& key, const unsigned char* data, unsigned long size) {
    static std::unordered_map<std::string, Texture> loaded;
    if (const auto it = loaded.find(key); it != loaded.end()) return it->second;
    Texture t;
    int w = 0, h = 0, channels = 0;
    if (data) {
        if (unsigned char* px = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &channels, 4)) {
            t = uploadPixels(w, h, std::string(reinterpret_cast<const char*>(px), static_cast<std::size_t>(w) * h * 4));
            stbi_image_free(px);
        }
    }
    loaded[key] = t;
    return t;
}
} // namespace

Texture BackgroundTexture(const std::string& id) {
    unsigned long size = 0;
    const unsigned char* data = dnd::backgroundImage(id, size);
    return bundledTexture(id, data, size);
}

Texture HelpTexture(const std::string& name) {
    const dnd::HelpFile* file = dnd::helpPicture(name);
    return bundledTexture("help/" + name, file ? file->data : nullptr, file ? file->size : 0);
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
