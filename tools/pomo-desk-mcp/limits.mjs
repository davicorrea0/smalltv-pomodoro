// Keep in sync with docs/PACOTES.md, facepack.cpp and appdata.h.
export const limits = {
  layers: 48, spriteDefinitions: 12, spriteWidth: 32, spriteHeight: 32,
  visibleColorsPerSprite: 15, transparentPixel: '.', maxSpriteFps: 10,
  textBytesPerLayer: 47, textPoolBytes: 1536, dataReferencesPerPackage: 8,
  format1: { fileBytes: 16384, spriteBytes: 6144, framesPerSprite: 8 },
  format2: { fileBytes: 24576, spriteBytes: 8192, framesPerSprite: 16, motionLayers: 12 },
  spriteStorage: '34 + frames × ceil(width × height / 2) bytes per sprite; include repeated frames and budget the worst redraw.'
};
