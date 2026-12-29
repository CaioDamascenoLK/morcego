#include "hud.h"
#include "fonte.h"
#include <GLES3/gl3.h>
#include <cstdio>
#include <cstring>
#include <vector>

static GLuint progTexto, progFita, tex, vbo, vaoTexto, vaoFita;
struct V { float x, y, u, v, r, g, b, a; };
static std::vector<V> lote;

static GLuint compilar(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    for (auto [tipo, src] : {std::pair{GL_VERTEX_SHADER, vs}, std::pair{GL_FRAGMENT_SHADER, fs}}) {
        GLuint s = glCreateShader(tipo);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char m[512]; glGetShaderInfoLog(s, 512, nullptr, m); fprintf(stderr, "shader: %s\n", m); return 0; }
        glAttachShader(p, s); glDeleteShader(s);
    }
    glLinkProgram(p);
    GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}

bool hudIniciar() {
    // Tudo sai com alfa pré-multiplicado, que é o que o compositor espera
    progTexto = compilar(R"(#version 300 es
layout(location=0) in vec2 p; layout(location=1) in vec2 uv; layout(location=2) in vec4 c;
out vec2 vuv; out vec4 vc;
void main(){ vuv=uv; vc=c; gl_Position=vec4(p.x*2.-1., 1.-p.y*2., 0., 1.); })", R"(#version 300 es
precision mediump float; in vec2 vuv; in vec4 vc; uniform sampler2D t; out vec4 o;
// O swapchain é sRGB: a cor precisa sair linear
void main(){ float a = vuv.x<-.5 ? vc.a : texture(t,vuv).r*vc.a; o=vec4(pow(vc.rgb,vec3(2.2))*a,a); })");
    progFita = compilar(R"(#version 300 es
out vec2 p; void main(){ p=vec2(gl_VertexID==1?3.:-1., gl_VertexID==2?3.:-1.); gl_Position=vec4(p,0.,1.); })", R"(#version 300 es
precision highp float; in vec2 p; uniform float tempo; out vec4 o;
float h(vec2 q){ q=fract(q*vec2(123.34,456.21)); q+=dot(q,q+45.32); return fract(q.x*q.y); }
void main(){
  float linha=.10*step(.5,fract(gl_FragCoord.y/6.));
  float borda=smoothstep(.72,1.25,length(p))*.75;
  float y=fract(p.y*.5+.5+tempo*.07);
  float faixa=smoothstep(.05,0.,abs(y-.5))*step(.62,h(vec2(floor(gl_FragCoord.y/4.),floor(tempo*8.))));
  float chuvisco=faixa*step(.55,h(floor(gl_FragCoord.xy/vec2(18.,4.))+floor(tempo*8.)));
  float esc=max(linha,borda);
  o=vec4(vec3(.8)*chuvisco*.22, max(esc,chuvisco*.22));
})");
    if (!progTexto || !progFita) return false;

    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::vector<unsigned char> px(FONTE_L * FONTE_A);
    // O atlas vem em 4 bits por ponto
    for (size_t i = 0; i < px.size(); i++) px[i] = ((FONTE_PX[i / 2] >> (i % 2 ? 0 : 4)) & 15) * 17;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, FONTE_L, FONTE_A, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
    for (auto [k, v] : {std::pair{GL_TEXTURE_MIN_FILTER, GL_LINEAR}, std::pair{GL_TEXTURE_MAG_FILTER, GL_LINEAR},
                        std::pair{GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE}, std::pair{GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE}})
        glTexParameteri(GL_TEXTURE_2D, k, v);
    glGenVertexArrays(1, &vaoFita);
    glGenVertexArrays(1, &vaoTexto); glBindVertexArray(vaoTexto);
    glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    size_t o = 0; int i = 0;
    for (int n : {2, 2, 4}) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i++, n, GL_FLOAT, GL_FALSE, sizeof(V), (void*)(o * sizeof(float)));
        o += n;
    }
    return glGetError() == GL_NO_ERROR;
}

static void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Cor c, float a) {
    float k = 1.f / HUD_PX;
    V q[4] = {{x * k, y * k, u0, v0, c.r, c.g, c.b, a}, {(x + w) * k, y * k, u1, v0, c.r, c.g, c.b, a},
              {(x + w) * k, (y + h) * k, u1, v1, c.r, c.g, c.b, a}, {x * k, (y + h) * k, u0, v1, c.r, c.g, c.b, a}};
    for (int i : {0, 1, 2, 0, 2, 3}) lote.push_back(q[i]);
}
static void caixa(float x, float y, float w, float h, Cor c, float a) { quad(x, y, w, h, -1, -1, -1, -1, c, a); }

static int contar(const char* s) { int n = 0; for (; *s; s++) n += (*s & 0xC0) != 0x80; return n; }

/// alinhar: 0 esquerda, 1 meio, 2 direita
static void texto(const char* s, float x, float y, float tam, Cor c, float a, int alinhar = 0) {
    float e = tam / GLIFO_A, passo = AVANCO * e, larg = GLIFO_L * e, sobra = (larg - passo) / 2;
    x -= contar(s) * passo * alinhar / 2;
    for (; *s;) {
        unsigned cp = (unsigned char)*s++;
        if (cp >= 0xC0) cp = ((cp & 0x1F) << 6) | (*s++ & 0x3F);
        const unsigned* g = std::find(FONTE_CP, FONTE_CP + FONTE_N, cp);
        int i = g - FONTE_CP;
        if (i < FONTE_N && cp != ' ') {
            float u = (i % COLUNAS) * GLIFO_L / (float)FONTE_L, v = (i / COLUNAS) * GLIFO_A / (float)FONTE_A;
            float du = GLIFO_L / (float)FONTE_L, dv = GLIFO_A / (float)FONTE_A;
            // Sombra: o fundo muda o tempo todo e o texto precisa aguentar
            quad(x - sobra + 2, y + 2, larg, tam, u, v, u + du, v + dv, {0, 0, 0}, a * .8f);
            quad(x - sobra, y, larg, tam, u, v, u + du, v + dv, c, a);
        }
        x += passo;
    }
}

static void barra(const char* nome, int valor, float y, Cor c, float a) {
    const float x = 800 - 112;
    texto(nome, x - 16, y - 13, 34, c, a, 2);
    for (int i = 0; i < 10; i++) {
        caixa(x + i * 23, y - 1, 18, 14, {0, 0, 0}, a * .55f);
        caixa(x + i * 23 + 2, y + 1, 14, 10, c, a * (i < valor ? 1 : .18f));
    }
}

void hudDesenhar(unsigned fbo, const EstadoHud& e) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, HUD_PX, HUD_PX);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    if (e.a.fita) {
        glUseProgram(progFita);
        glUniform1f(glGetUniformLocation(progFita, "tempo"), std::fmod(e.tempo, 600.f));
        glBindVertexArray(vaoFita); glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    lote.clear();
    Cor c = destaque(e.a.cor);
    const float L = 470, R = 1130, T = 500, B = 1090;
    char s[48];

    if (e.a.fita) {
        Cor b = {.95f, .95f, .95f};
        for (int i = 0; i < 4; i++) {
            float x = i & 1 ? R : L, y = i & 2 ? B : T, dx = i & 1 ? -1 : 1, dy = i & 2 ? -1 : 1;
            caixa(std::min(x, x + dx * 60), std::min(y, y + dy * 4), 60, 4, b, .8f);
            caixa(std::min(x, x + dx * 4), std::min(y, y + dy * 60), 4, 60, b, .8f);
        }
        if (std::fmod(e.tempo, 1.f) < .6f) caixa(L + 26, T + 32, 20, 20, {1, .15f, .12f}, 1);
        int t = (int)e.tempo;
        snprintf(s, sizeof s, "REC %02d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
        texto(s, L + 58, T + 22, 40, b, .95f);
        snprintf(s, sizeof s, "%02d:%02d", e.hora, e.minuto);
        texto(s, R - 24, B - 62, 40, b, .95f, 2);
        c = b;
    }

    if (e.bateria >= 0) {
        bool fraca = e.bateria <= 15;
        Cor k = fraca ? Cor{1, .3f, .25f} : c;
        float a = e.a.fita || fraca ? .95f : .6f, x = R - 78, y = T + 30;
        caixa(x - 3, y - 3, 58, 30, {0, 0, 0}, a * .5f);
        caixa(x, y, 48, 3, k, a); caixa(x, y + 21, 48, 3, k, a);
        caixa(x, y, 3, 24, k, a); caixa(x + 45, y, 3, 24, k, a); caixa(x + 48, y + 7, 5, 10, k, a);
        caixa(x + 6, y + 6, 36 * e.bateria / 100.f, 12, k, a);
    }

    // Os ajustes aparecem quando você mexe e somem sozinhos
    float a = std::clamp(3.5f - e.desdeToque, 0.f, 1.f);
    if (a > 0) {
        Cor d = destaque(e.a.cor);
        snprintf(s, sizeof s, "%s%s", nomeCor(e.a.cor), e.a.contorno ? " + CONTORNO" : "");
        texto(s, 800, 905, 46, d, a, 1);
        barra("GANHO", e.a.ganho, 975, d, a);
        barra("CONTRASTE", e.a.contraste, 1017, d, a);
    }
    if (e.ajuda) {
        Cor d = {.95f, .95f, .95f};
        float y = 640;
        static const char* botoes[] = {"A  COR", "B  CONTORNO", "Y  FITA", "ANALÓGICO  GANHO"};
        static const char* pincas[] = {"PINÇA COM A DIREITA", "INDICADOR E ARRASTA  GANHO", "MÉDIO  COR", "ANELAR  CONTORNO"};
        for (const char* l : e.maos ? pincas : botoes) { texto(l, 800, y, 38, d, 1, 1); y += 50; }
    }

    glUseProgram(progTexto);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(glGetUniformLocation(progTexto, "t"), 0);
    glBindVertexArray(vaoTexto); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, lote.size() * sizeof(V), lote.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, lote.size());
    glBindVertexArray(0);
}
