#pragma once
// Fork próprio davicorrea0/AnimatedGIF-LowMem (perfil transiente de baixa RAM)
#define GIF_PROFILE_TRANSIENT
#define MAX_WIDTH 480
// Checagens que moravam no safe_parse.h (1.18.1) e continuam valendo no decodificador do fork:
//  - leitura e salto conferidos (GIFReadExact, GIFSkipExact): nada além dos bytes recebidos;
//  - assinatura GIF87a/GIF89a, tela e quadro sem largura ou altura zero, quadro dentro da tela;
//  - extensões só 0xF9 (bloco de 4 bytes terminado em 0), 0xFF, 0xFE e 0x01; paleta global ou local obrigatória;
//  - tamanho mínimo do código LZW entre 2 e 8; sub-blocos do LZW lidos sem passar do buffer;
//  - primeiro código menor que o clear, código nunca acima do próximo, dicionário parado em 4.096.
// O fork aceita até 32.767 de altura; aqui a tela fica em 480 x 480, como no safe_parse.h.
#define GIF_MAX_HEIGHT 480
// Só RGB565: a paleta RGB888 escreveria 768 B numa tabela de 512 B (o safe_parse.h também recusava).
#define GIF_RGB565_ONLY 1
