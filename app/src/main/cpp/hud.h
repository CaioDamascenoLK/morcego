#pragma once
#include "visao.h"

struct EstadoHud {
    Ajustes a;
    float tempo = 0;        // segundos com o app aberto
    float desdeToque = 0;   // segundos desde o último botão
    int bateria = -1;
    int hora = 0, minuto = 0;
    bool ajuda = false;     // só na primeira vez
    bool maos = false;      // sem controle na mão
};

/// O HUD é um quadrado de 90 graus. O texto fica no meio, onde a lente é nítida.
constexpr int HUD_PX = 1600;

bool hudIniciar();
void hudDesenhar(unsigned fbo, const EstadoHud& e);
