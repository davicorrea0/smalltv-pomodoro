// pxscene.h — integracao do motor PXS1 (pxscene_core.h) com o SmallTV Pomodoro.
#pragma once
#include "ui.h"

bool pxSceneLoadMem(const uint8_t *buf, size_t len, char *err, size_t errLen);
bool pxSceneLoadFile(const char *path, char *err, size_t errLen);
void pxSceneRelocate(const char *path);
void pxSceneUnload();
bool pxSceneLoaded();
uint16_t pxSceneFrameMs();
uint16_t pxSceneBytes();
const char *pxSceneId();
const char *pxSceneName();
const char *pxSceneDesc();
const char *pxSceneAuthor();
void pxSceneRender(const UiState &s, bool full);
