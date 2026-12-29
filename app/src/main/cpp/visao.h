#pragma once
// Curva da visão noturna. Sem Android nem OpenXR, pra poder testar no PC.
#include <algorithm>
#include <cmath>

struct Cor { float r, g, b; };

struct Ajustes {
    int cor = 0;
    int ganho = 5;       // 0 a 10
    int contraste = 3;   // 0 a 10
    bool contorno = false;
    bool fita = false;   // visual de câmera antiga
};

constexpr int CORES = 5;
inline const char* nomeCor(int c) {
    static const char* n[CORES] = {"VERDE", "BRANCO", "ROXO", "ÂMBAR", "TÉRMICO"};
    return n[c];
}
inline Cor destaque(int c) {
    static const Cor d[CORES] = {{.45f, 1, .55f}, {.92f, .95f, 1}, {.78f, .55f, 1}, {1, .72f, .25f}, {1, .62f, .3f}};
    return d[c];
}

inline Cor misturar(Cor a, Cor b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

/// Luz da câmera (0 a 1) depois de ganho e contraste
inline float curva(float x, const Ajustes& a, float reforco = 0) {
    // Cada passo de ganho puxa mais o escuro; o contraste corta o granulado do preto
    float corte = a.contraste * .006f;
    x = std::max(0.f, x - corte) / (1 - corte);
    float ganho = std::pow(2.f, (a.ganho + reforco) * .4f);
    // Sobe quase reto no escuro e dobra suave no claro, sem estourar lâmpada
    x = x * ganho / (1 + x * (ganho - 1));
    float forca = a.contraste * .08f;
    float s = x * x * (3 - 2 * x);
    return std::clamp(x + (s - x) * forca, 0.f, 1.f);
}

inline Cor pintar(float v, int cor) {
    static const Cor rampas[CORES][5] = {
        {{0, .01f, 0}, {.01f, .2f, .06f}, {.08f, .55f, .18f}, {.35f, .9f, .42f}, {.88f, 1, .85f}},
        {{0, 0, .01f}, {.2f, .22f, .25f}, {.48f, .51f, .55f}, {.77f, .8f, .82f}, {1, 1, 1}},
        {{.01f, 0, .02f}, {.17f, .05f, .32f}, {.45f, .2f, .74f}, {.74f, .53f, .98f}, {.98f, .91f, 1}},
        {{.01f, 0, 0}, {.24f, .1f, 0}, {.63f, .33f, .02f}, {.96f, .67f, .2f}, {1, .96f, .8f}},
        {{0, 0, .1f}, {.28f, 0, .5f}, {.86f, .15f, .3f}, {1, .62f, .1f}, {1, 1, .8f}},
    };
    float p = v * 4;
    int i = std::min(3, (int)p);
    return misturar(rampas[cor][i], rampas[cor][i + 1], p - i);
}
