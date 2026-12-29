// Desenha o HUD e a pintura num PC, sem headset: previa cena.pgm saida.ppm cor ganho contraste contorno fita ajuda toque
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../app/src/main/cpp/hud.h"

int main(int c, char** v) {
    // A curva nunca pode inverter: mais luz é sempre mais claro
    for (int g = 0; g <= 10; g++) for (int k = 0; k <= 10; k++) {
        Ajustes a; a.ganho = g; a.contraste = k; float ant = -1;
        for (int i = 0; i < 256; i++) { float x = curva(i / 255.f, a, 4); assert(x >= ant && x >= 0 && x <= 1); ant = x; }
    }
    if (c < 10) return 1;
    auto gd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    assert(eglInitialize(d, nullptr, nullptr)); eglBindAPI(EGL_OPENGL_ES_API);
    EGLint at[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}, n, ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig cf; eglChooseConfig(d, at, &cf, 1, &n);
    assert(eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(d, cf, EGL_NO_CONTEXT, ca)));
    assert(hudIniciar());
    GLuint t, f; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_SRGB8_ALPHA8, HUD_PX, HUD_PX);
    glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    EstadoHud e; e.a.cor = atoi(v[3]); e.a.ganho = atoi(v[4]); e.a.contraste = atoi(v[5]); e.a.contorno = atoi(v[6]); e.a.fita = atoi(v[7]);
    e.ajuda = atoi(v[8]) > 0; e.maos = atoi(v[8]) == 2; e.desdeToque = atof(v[9]); e.tempo = 754.3; e.bateria = 67; e.hora = 3; e.minuto = 13;
    hudDesenhar(f, e);
    assert(glGetError() == GL_NO_ERROR);
    std::vector<unsigned char> h(HUD_PX * HUD_PX * 4), cena(HUD_PX * HUD_PX), o(HUD_PX * HUD_PX * 3);
    glReadPixels(0, 0, HUD_PX, HUD_PX, GL_RGBA, GL_UNSIGNED_BYTE, h.data());
    FILE* a = fopen(v[1], "rb"); assert(a); fscanf(a, "P5 %*d %*d %*d"); fgetc(a); assert(fread(cena.data(), 1, cena.size(), a) == cena.size()); fclose(a);
    auto L = [&](int x, int y) { return (float)cena[std::clamp(y, 0, HUD_PX - 1) * HUD_PX + std::clamp(x, 0, HUD_PX - 1)]; };
    for (int y = 0; y < HUD_PX; y++) for (int x = 0; x < HUD_PX; x++) {
        Cor k = pintar(curva(L(x, y) / 255, e.a), e.a.cor);
        if (e.a.contorno) k = misturar(k, destaque(e.a.cor), std::min(.85f, (std::fabs(L(x + 2, y) - L(x - 2, y)) + std::fabs(L(x, y + 2) - L(x, y - 2))) / 12));
        unsigned char* q = &h[((HUD_PX - 1 - y) * HUD_PX + x) * 4];
        float r[3] = {k.r, k.g, k.b};
        for (int i = 0; i < 3; i++) o[(y * HUD_PX + x) * 3 + i] = std::min(255.f, q[i] + r[i] * (255 - q[3]));
    }
    a = fopen(v[2], "wb"); fprintf(a, "P6 %d %d 255\n", HUD_PX, HUD_PX); fwrite(o.data(), 1, o.size(), a); fclose(a);
}
