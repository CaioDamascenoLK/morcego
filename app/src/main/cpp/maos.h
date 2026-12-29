#pragma once
// Gestos de pinça. Sem OpenXR, pra poder testar no PC.
#include <cmath>
#include "visao.h"

struct Mao {
    bool valida = false;              // rastreada, e a pessoa não está no gesto do menu da Meta
    bool dedo[4] = {};                // pinça com indicador, médio, anelar, mindinho
    float forca = 0;                  // aperto do indicador, 0 a 1
    float x = 0, y = 0;               // posição em metros, x já na direção de quem olha
};

struct Gestos {
    static constexpr float ESPERA = .07f;  // a pinça precisa durar isso pra valer
    static constexpr float PASSO = .025f;  // 2,5 cm de mão = 1 ponto na barra
    float tempo[2][4] = {};
    bool usado[2] = {};
    bool arrastando = false;
    float ancX = 0, ancY = 0;
    int eixo = 0;                          // 0 indefinido, 1 ganho, 2 contraste

    struct Saida { bool cor = false, contorno = false, fita = false, hud = false, ajuste = false; float reforco = 0; };

    Saida passo(const Mao (&m)[2], float dt, Ajustes& a) {
        Saida s;
        for (int h = 0; h < 2; h++) {
            int ativo = -1;
            bool solta = true;
            for (int d = 0; d < 4; d++) {
                bool p = m[h].valida && m[h].dedo[d];
                tempo[h][d] = p ? tempo[h][d] + dt : 0;
                solta = solta && !p;
                // Dois dedos encostam juntos com facilidade: vale o que encostou primeiro
                if (p && tempo[h][d] >= ESPERA && (ativo < 0 || tempo[h][d] > tempo[h][ativo])) ativo = d;
            }
            if (solta) usado[h] = false;
            if (h == 1 && ativo != 0) arrastando = false;
            if (ativo < 0) continue;
            if (ativo == 0) {
                if (h == 0) { if (!usado[0]) s.reforco = m[0].forca; }
                else if (!usado[1]) arrastar(m[1], a, s);
            } else if (!usado[h]) {
                usado[h] = true;  // uma ação por pinça, até soltar
                if (h == 1) { s.cor = ativo == 1; s.contorno = ativo == 2; }
                else { s.fita = ativo == 1; s.hud = ativo == 2; }
            }
        }
        return s;
    }

private:
    void arrastar(const Mao& m, Ajustes& a, Saida& s) {
        if (!arrastando) { arrastando = true; eixo = 0; ancX = m.x; ancY = m.y; s.ajuste = true; return; }
        float dx = m.x - ancX, dy = m.y - ancY;
        // O primeiro movimento escolhe a barra, pra não mexer nas duas sem querer
        if (!eixo) {
            if (std::max(std::fabs(dx), std::fabs(dy)) < PASSO) return;
            eixo = std::fabs(dy) >= std::fabs(dx) ? 1 : 2;
        }
        float& anc = eixo == 1 ? ancY : ancX;
        int& alvo = eixo == 1 ? a.ganho : a.contraste;
        int n = (int)((eixo == 1 ? dy : dx) / PASSO);
        if (!n) return;
        anc += n * PASSO;
        int novo = std::clamp(alvo + n, 0, 10);
        if (novo != alvo) { alvo = novo; s.ajuste = true; }
    }
};
