# Morcego

Visão noturna para o Meta Quest 2, usando as câmeras do próprio headset.

As câmeras do Quest 2 enxergam infravermelho. O Morcego pinta o passthrough com mais ganho, contraste, cor e contorno. Com pouca luz ele puxa detalhe. No breu total é preciso uma luz infravermelha de 850 nm.

## Controles

| Botão | Faz |
| --- | --- |
| A | Troca a cor |
| B | Liga o contorno |
| X | Esconde o HUD |
| Y | Modo fita |
| Analógico para cima e para baixo | Ganho |
| Analógico para os lados | Contraste |
| Gatilho | Reforço de luz enquanto segura |

## Instalar

1. Ligue o modo desenvolvedor do Quest.
2. Baixe o APK em [Releases](https://github.com/CaioDamascenoLK/morcego/releases).
3. Com o Quest no cabo USB, rode `adb install -r Morcego-0.1.0.apk` ou arraste o APK no SideQuest.
4. No headset, abra em Apps, no filtro de fontes desconhecidas.

## Cuidado

- Não ande em escada nem na rua com o headset.
- Não aponte luz infravermelha forte para os olhos. Ela não parece brilhante, então você não desvia.

## O que ele não faz

Não grava. O "REC" do modo fita é enfeite. O app não recebe a imagem das câmeras: ele só pede ao sistema para mudar as cores.

## Desenvolver

App nativo em C++ com OpenXR. `gradle :app:assembleRelease` gera o APK. Para ver o HUD sem headset, use `ferramentas/previa.cpp`.

Fonte do HUD: B612 Mono (SIL OFL 1.1, em `LICENCA-B612.txt`). A chave `morcego.keystore` é pública e serve só para instalação manual.

Projeto independente, sem ligação com a Meta.
