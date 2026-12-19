// Clay config page - six dial colours via Clay's native color field:
// its picker is the 64-cell GColor8 swatch grid, palette-exact by construction.
// CAUTION (learned 2026-12-17 the hard way): Clay color fields use
// "0xRRGGBB" defaults - a "#RRGGBB" defaultValue is rejected, leaving the field
// empty, and Clay then SAVES THE FIELD EMPTY. Values ship to the watch as strings
// ("0xRRGGBB"); main.c parses with validation and rejects empty/garbage so a
// missing field can never paint the dial transparent. COL_CAL (agenda event
// colour) is consumed by the WATCH: it lives in the FaceSettings blob and is
// applied at draw time, so Save recolours the arc instantly.
//
// Calendar->colour PAIRS were built and rolled back 2026-12-17 by Julian's
// decision: agenda items take one consistent colour - the palette cannot
// supply ~8 distinct shades that stay legible against the inactive dots.
"use strict";

function colorField(key, label, defHex) {
  return { "type": "color", "messageKey": key, "label": label,
           "defaultValue": "0x" + defHex };
}

module.exports = [
  { "type": "heading", "defaultValue": "Arcdot settings" },
  { "type": "text", "defaultValue": "Pick dial colours from the 64-colour palette. The face applies them on Save and keeps them across restarts." },
  { "type": "section", "items": [
    { "type": "heading", "defaultValue": "Colours" },
    colorField("COL_BG", "Background", "000000"),
    colorField("COL_LIT", "Main lit colour (time, date, temp, icon ink)", "FFFFFF"),
    colorField("COL_INACTIVE", "Inactive dots (free agenda slots, empty battery)", "555555"),
    colorField("COL_BATT", "Battery dots (lit)", "FFFFFF"),
    colorField("COL_BATT_LOW", "Battery dots at 10 % or below", "FF5555"),
    colorField("COL_CAL", "Agenda event colour (all calendars)", "8855A8"),
    { "type": "select", "messageKey": "BATT_MODE", "label": "Battery arc style",
      "defaultValue": 0,
      "options": [
        { "label": "Left-aligned (with empty dots)", "value": 0 },
        { "label": "Centred (lit dots only)", "value": 1 }
      ] },
    { "type": "select", "messageKey": "ICON_MODE", "label": "Trend icon style",
      "defaultValue": 0,
      "options": [
        { "label": "Friendly icons", "value": 0 },
        { "label": "Chart icons (more detail)", "value": 1 }
      ] }
  ] },
  { "type": "submit", "defaultValue": "Save settings" }
];
