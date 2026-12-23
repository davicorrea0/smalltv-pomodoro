// lang_pack.h: pacote de idioma da tela baixado pelo painel (/lang.pack, formato LNG1 em lang_pack_core.h).
// Idioma 6 = "o pacote instalado". Sem pacote, com pacote inválido, na recuperação ou no boot depois de uma queda,
// o relógio desenha em inglês. Quem não usa o pacote não paga RAM: nada é alocado e nenhum arquivo fica aberto.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "lang_pack_core.h"  // LP_MAX e o formato

static const uint8_t LANG_PACK = 6;  // valor de cfg.lang / uiLang

bool langPackOpen();   // abre e confere /lang.pack (depois do fsMount); false = sem pacote utilizável
void langPackClose();  // fecha o arquivo: antes de formatar, apagar ou trocar o pacote
bool langPackOn();
bool langPackText(uint32_t hash, char *dst, size_t n);  // texto do tr() de hash `hash` (FNV-1a do português)
bool langPackGlyph(uint16_t cp, uint8_t *out18);       // bitmap 12x12 do code point
uint8_t langPackOrder();                                // 0 = "SEG 16 DEZ"; 1 = "12月16日 周三"
const char *langPackCode();                             // "zh"; "" sem pacote
const char *langPackDaySuffix();                        // "日" depois do dia na ordem 1; "" sem pacote
uint32_t langPackCrc();                                 // CRC do pacote aberto (o painel compara com o do site)
bool langPackCheckTmp();                                // confere o /lang.tmp recebido (envio) sem abri-lo como pacote
