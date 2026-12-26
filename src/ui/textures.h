#pragma once

#include <imgui.h>

#include <string>

namespace MyApp {

struct Texture {
    ImTextureID id = 0;
    int width = 0, height = 0;
    bool valid() const { return id != 0; }
};

// Loads an image file (PNG, JPEG, GIF, BMP...) into an OpenGL texture, cached by path and
// reloaded if the file changes. Returns an invalid texture if it can't be decoded.
Texture LoadTexture(const std::string& path);
// A bundled sheet background (#427; core/themes.h backgrounds()), decoded once. Invalid when the id is unknown.
Texture BackgroundTexture(const std::string& id);
Texture HelpTexture(const std::string& name); // a picture of the help pages (core/help.h)
// Decodes an image file (the same formats, WebP included) to RGBA pixels, 4 bytes each, rows top to bottom.
bool LoadImagePixels(const std::string& path, int& width, int& height, std::string& rgba);

// A picture the app draws itself and changes a part at a time (the map maker, #260), with `levels` sizes for zooming
// out: each half the one before. Free it when done with it.
Texture CreateDrawnTexture(int width, int height, int levels);
void UpdateDrawnTexture(const Texture& texture, int level, int x, int y, int width, int height,
                        const unsigned char* rgba);
void FreeDrawnTexture(Texture& texture); // may still be drawn this frame
int MaxTextureSize();

} // namespace MyApp
