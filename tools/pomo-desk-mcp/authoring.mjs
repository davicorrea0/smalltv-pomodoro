import { limits } from './limits.mjs';

/**
 * Repo-native authoring checklist. Sources: AGENTS.md, docs/PACOTES.md,
 * docs/PIXEL-ART.md, docs/DESIGN-MINIAPPS.md and docs/HOME-ASSISTANT.md.
 * Design targets are not parser limits. Keep hard limits in sync with facepack.cpp.
 */
export const authoringKinds = ['clock_face', 'animated_scene', 'miniapp'];

export const authoringInstructions = [
  'You are connected to the Smalltv Pomo Desk authoring server for the 240 × 240 RGB565 SmallTV Ultra.',
  'Before designing, call get_authoring_brief for clock_face, animated_scene, or miniapp. Read the recommended project guide and at least one original example before making a custom layout.',
  'Before drawing or animating, read get_guidelines animation_engine and pixel_art (for a scene, full_screen_scene too). Plan on paper first: the one thing that moves most, two or three smaller movements at other tempos, three depth planes, one light direction.',
  'Draw in rounds: silhouettes, then preview_package view "sprites"; the scene, then view "screen"; the movement, then view "animation". Judge each picture critically and redo what looks flat, empty, mechanical or blocky. A rectangle with a label is not a finished design.',
  'Choose one focal point; use the device safe area, readable type, original artwork, and the actual animation and memory budgets. Do not present generic starter geometry as a finished design. For a new design, treat examples as references only: choose a different composition, silhouette, and visual concept, not just new colors or labels. Preserve a specific layout only if the user asks for a variant.',
  'For miniapps, design normal, zero, missing, and fault states. Preserve an existing integration schema and do not invent a state or data source the sender does not provide.',
  'Run validate_face_package on the final JSON, then preview_package: it draws the package with the firmware renderer. Look at every frame and fix what is cut, boxed, blank or hard to read before showing the result. Night tint and on-device testing are separate.',
  'PXS1 .pxs scenes are a separate binary format, not installable JSON. This server does not install, upload, flash, or publish anything.'
].join('\n');

const display = {
  width: 240, height: 240, colorMode: 'RGB565',
  safeTextMarginPx: 12, minGapPx: 4, targetTextContrast: 4.5,
  secondaryPixelScaleMin: 2,
  notes: [
    'Judge readability at native 1× size and from 1–2 m. Background art can reach the edge; important content cannot.',
    'Use one focal point, deliberate spacing, and a clear color/value hierarchy. Do not fill the screen with same-size cards.',
    'RGB565 can merge similar colors. Check in grayscale, at low brightness, and with amber night tint; avoid relying on pure blue or on color alone.'
  ]
};

const animation = [
  'Use px for a static sprite and frames for animation. Preserve the same dimensions, palette, and anchor across frames. Cut empty margins where possible.',
  'Use key poses, anticipation, and pauses; do not just toggle two drawings. Look at the loop seam and at the frame with the largest redraw.',
  'For a small miniapp icon, start with 2–4 frames at 2–3 fps. For ambient scenes, use just a few small movers with different rates; never strobe or animate the whole background.',
  'Use format 2 motion when a stable silhouette should travel; use frames when the drawing changes. Test combined movement, and keep text over quiet space.'
];

const briefs = {
  clock_face: {
    summary: 'Make the time the first thing someone reads. Plan the hierarchy, not just a background panel.',
    guideIds: ['animation_engine', 'pixel_art', 'face_format'],
    exampleIds: ['large_clock', 'bento_clock', 'room_clock'],
    design: [
      'For a dedicated clock, target 40 px or more for the primary time. Pixel text should be at least scale 2 for secondary content.',
      'Give weather, date, and decoration lower contrast. Protect the Pomodoro timer from any full decoration drawn during focus.',
      'Check 00:00, a wide time such as 23:59, day/night tint, and unavailable weather where used.'
    ],
    simulatorCases: ['normal', 'wide time', 'day and night', 'focus overlap', 'offline/weather unavailable if applicable']
  },
  animated_scene: {
    summary: 'Give the scene personality without sacrificing the clock or the ESP8266 redraw budget.',
    guideIds: ['animation_engine', 'full_screen_scene', 'pixel_art'],
    exampleIds: ['showcase_scene', 'living_pond', 'animated_campfire', 'animated_aquarium', 'animated_tomato'],
    design: [
      'Separate background, subject, and foreground by value and scale. Leave calm negative space around the clock.',
      'Use a short color ramp, a legible silhouette, consistent pixel density, and selective highlights; reserve dithering for broad surfaces.',
      'Use format 2 for sprite motion or supported text overlay. PXS1 binary scenes require a separate workflow.'
    ],
    simulatorCases: ['first and last frame', 'loop seam', 'largest combined redraw', 'clock contrast over sprites', 'night tint']
  },
  miniapp: {
    summary: 'Show one useful value or state, supported by a small icon, a short label, and a stable clock.',
    guideIds: ['miniapp_design', 'animation_engine', 'pixel_art', 'home_assistant'],
    exampleIds: ['showcase_miniapp', 'washer', 'live_lights', 'smart_plugs'],
    design: [
      'Use format 2 for live data (firmware 1.26.2+). Use a clear color block, one dominant value, and no more than three or four supporting elements.',
      'Use pixel text for labels and units. Keep the time visible at the same position, preferably bottom-right at x=228.',
      'Make zero, offline, and off distinct. For a real zero use an explicit x.field=0 branch; x.field alone treats zero as false.',
      'Show a deliberately designed missing state (for example a pixel-font -- and SEM DADOS), not a blank value or false zero. Only show stale/fault as distinct when the sender supplies that state.',
      'Keep the integration field names stable. New fields have 1–8 lowercase letters, digits or underscores, and values are limited to 15 bytes.'
    ],
    simulatorCases: ['normal', 'zero or off', 'missing / expired', 'fault when supplied', 'widest value and translated labels', 'night tint']
  }
};

export function getAuthoringBrief(kind) {
  return {
    kind, ...briefs[kind], display, limits, animation,
    workflow: [
      'Choose the appropriate profile and read one guide and one existing project example.',
      'For a new design, sketch a different visual concept, composition and silhouette before generating layers. Use examples to learn the format, not as a base to recolor. Label an intentional remix and credit its original author.',
      'Validate the final file with validate_face_package (partial preflight). Check the specified cases with preview_package and change the design until each frame reads well.',
      'Label the simulator preview and the hardware photo separately. Do not publish without review.'
    ],
    scope: 'Local authoring only. The preview is the repository simulator; the MCP cannot install on the device or publish files.'
  };
}

export function getDraftReview(kind) {
  const brief = briefs[kind];
  return {
    briefTool: 'get_authoring_brief',
    kind,
    guideIds: brief.guideIds,
    exampleIds: brief.exampleIds,
    requiredSimulatorCases: brief.simulatorCases,
    status: 'starter_layout_not_reviewed'
  };
}
