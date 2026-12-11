// Minimal OpenGL texture wrapper (only GL 1.1 entry points, so it works everywhere).
#pragma once
#include <GLFW/glfw3.h>

#include "core/image.h"
#include "imgui.h"

#ifndef GL_UNPACK_ROW_LENGTH
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace sk {

struct GLTex {
    GLuint id = 0;
    int w = 0, h = 0;

    void create(int W, int H, bool nearest = true, bool repeat = false) {
        destroy();
        w = W;
        h = H;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        GLint filt = nearest ? GL_NEAREST : GL_LINEAR;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
        GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
    void upload(const Image& img) {
        if (!id || img.w != w || img.h != h) create(img.w, img.h, true, false);
        glBindTexture(GL_TEXTURE_2D, id);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, img.px.data());
    }
    void uploadRect(const Image& img, const IRect& rr) {
        if (!id || img.w != w || img.h != h) {
            upload(img);
            return;
        }
        IRect r = rr.intersect(IRect(0, 0, w, h));
        if (r.empty()) return;
        glBindTexture(GL_TEXTURE_2D, id);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, w);
        glTexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, r.w, r.h, GL_RGBA, GL_UNSIGNED_BYTE, &img.px[(size_t)r.y * w + r.x]);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    }
    void destroy() {
        if (id) glDeleteTextures(1, &id);
        id = 0;
        w = h = 0;
    }
    ImTextureID tid() const { return (ImTextureID)(intptr_t)id; }
    bool valid() const { return id != 0; }
};

}  // namespace sk
