#undef NDEBUG
#include <cassert>
#include <cstdio>
#include "../app/src/main/cpp/maos.h"
static Gestos g; static Ajustes a; static Mao m[2];
static Gestos::Saida rodar(int n) {
    Gestos::Saida t;
    for (int i = 0; i < n; i++) {
        auto s = g.passo(m, 1 / 72.f, a);
        assert(!(t.cor && s.cor) && !(t.contorno && s.contorno) && !(t.fita && s.fita) && !(t.hud && s.hud));
        t.cor |= s.cor; t.contorno |= s.contorno; t.fita |= s.fita; t.hud |= s.hud; t.ajuste |= s.ajuste; t.reforco = s.reforco;
    }
    return t;
}
static void soltar() { m[0] = m[1] = {}; m[0].valida = m[1].valida = true; rodar(3); }
int main() {
    soltar();
    m[1].dedo[1] = true; assert(!rodar(2).cor);                    // tremida curta não vale
    auto s = rodar(100); assert(s.cor && !s.contorno);             // segurar troca uma vez só
    m[1].dedo[2] = true; assert(!rodar(50).contorno); soltar();    // outro dedo encostando junto não vale
    m[1].dedo[2] = true; assert(rodar(20).contorno); soltar();
    m[0].dedo[1] = true; assert(rodar(20).fita); soltar();
    m[0].dedo[2] = true; assert(rodar(20).hud); soltar();
    m[0].dedo[0] = true; m[0].forca = .8f; assert(rodar(20).reforco == .8f); soltar(); assert(rodar(1).reforco == 0);
    a.ganho = 5; a.contraste = 3; m[1].dedo[0] = true; rodar(20);
    for (int i = 0; i < 80; i++) { m[1].y += .001f; m[1].x += .0004f; rodar(1); }
    assert(a.ganho == 8 && a.contraste == 3); soltar();            // 8 cm pra cima = 3 pontos, sem mexer no contraste
    m[1].dedo[0] = true; rodar(20); for (int i = 0; i < 500; i++) { m[1].x -= .002f; rodar(1); }
    assert(a.contraste == 0 && a.ganho == 8); soltar();
    m[1].valida = false; m[1].dedo[0] = m[1].dedo[1] = true; s = rodar(50); assert(!s.cor && !s.ajuste);  // menu da Meta
    puts("gestos ok");
}
