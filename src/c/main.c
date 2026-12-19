// Arcdot M2 - agenda, battery + alarm rings, Gabbro (260x260)
// Matrixtype is a dot-grid font on a 26-unit em: use sizes that are integer
// multiples of 26 (26, 52, ...) so dots rasterise with clean gaps.
// Custom fonts have line height == declared pixelHeight (no line-height API
// exists in the gabbro header).
#include <pebble.h>

#define TIME_FONT RESOURCE_ID_ARCDOTFOUR_54
#define TIME_LH 60
#define DATE_FONT RESOURCE_ID_ARCDOTFOUR_23
#define DATE_LH 26
#define TEMP_FONT RESOURCE_ID_ARCDOTFOUR_23
#define TEMP_LH 26

// Component layout anchors - CENTRE point of each element in px on the
// 260x260 gabbro dial. Move a component = edit its pair of numbers.
// Text layers are centred on the anchor via TEXT_BOX(); PDC icons are
// drawn so their canvas centre lands on the anchor.
#define LAYOUT_DATE_CX   130
#define LAYOUT_DATE_CY    63
#define LAYOUT_TIME_CX   133
#define LAYOUT_TIME_CY   121
#define LAYOUT_TEMP_CX    64
#define LAYOUT_TEMP_CY   192
#define LAYOUT_COND_CX   130
#define LAYOUT_COND_CY   196
#define LAYOUT_TREND_CX  200
#define LAYOUT_TREND_CY  192

// TextLayer box of size w x h centred on (cx, cy).
#define TEXT_BOX(cx, cy, w, h) GRect((cx) - (w) / 2, (cy) - (h) / 2, (w), (h))

// Agenda arc: 48 dots = 12 h top semicircle, 15 min per dot. 0 deg = 12
// o'clock, clockwise. Dots are slot-centred: dot i sits at -90 deg +
// 3.75 deg * (i + 0.5), so the arc peak falls between dots 24 and 25 (1-based)
// and the sweep ends at +/-88.125 deg. Integer-trig step with deg*8 = 30i -
// 705, so trigangle_i = (30*i - 705) * TRIG_MAX_ANGLE / 2880 (fits int32).
#define AGENDA_NUM_DOTS 48
#define AGENDA_ARC_RADIUS 125
#define AGENDA_DOT_RADIUS 2.5
// Pie-slice wedge geometry (spike): 48 slots x 3 deg, 1 deg gaps, 191 deg
// centred on 12 o'clock; band = 8 px annulus at the display edge (r122..130).
// NOTE: inset_thickness = band THICKNESS measured from the outside, not a radius.
#define AGENDA_WEDGE_START_DEG   (-95)
#define AGENDA_WEDGE_SPAN_DEG    3
#define AGENDA_WEDGE_PITCH_DEG   4
#define AGENDA_WEDGE_INSET       8

// Battery arc: 10 dots, 10 % per dot, filling left->right across the bottom,
// centred on 6 o'clock; dot i (0 = left) at
// 196.875 - 3.75*i deg. Pitch matches the agenda arc (3.75 deg) so dot
// spacing reads consistent ring-to-ring. Integer step deg*8 = 1575 - 30*i,
// so trigangle_i = (1575 - 30*i) * TRIG_MAX_ANGLE / 2880.
#define BATTERY_NUM_DOTS 10
#define BATTERY_ARC_RADIUS 125
#define BATTERY_DOT_RADIUS 2.5

// Alarm ring: 48 ticks mirroring the agenda arc - same rolling 12 h window
// from now, same slot-centred angles: tick k sits at -90 deg + 3.75 deg *
// (k + 0.5), integer step deg*8 = 30k - 705 (identical to the agenda dots),
// drawn just inside the agenda arc (r=112 vs 125). Idle ticks are BLACK:
// invisible on the black face, so the alarm reads as a single dot alongside
// the agenda dots at the agenda's own 4 px scale. An alarm is quantised to
// its slot ((alarm - now) / 15 min); out-of-window alarms (>= 12 h) light
// nothing. M5 replaces the test offset with alarm_service_peek_next().
#define ALARM_NUM_TICKS 48
#define ALARM_ARC_RADIUS 118
#define ALARM_DOT_RADIUS 2.5
#define ALARM_TEST_OFFSET_MIN 24

// Dot rendering style: circles are the current pick; axis-aligned squares are
// the mockup-texture alternative (rotation experiments live on salvage/branch
// history - 4px rotated shapes need dithering, which gpath fill lacks).
// NOTE: the 2.5 radius values above land in draw_matrix_dot's int parameter
// as 2 - paint is 4 px dots; 2.5 is dial maths, not paint size.
#define AGENDA_DOT_STYLE_CIRCLE 0
#define AGENDA_DOT_STYLE_SQUARE 1
#define AGENDA_DOT_STYLE AGENDA_DOT_STYLE_CIRCLE

// GColorFromHEX floors each 8-bit channel (v >> 6) into the 64-colour GColor8
// space: #CCCCCC would floor to white, so greys are authored at true palette
// levels. Mockup blue #008AC2 lands on #00AAFF, mockup red #CE344B on #FF5555.
#define AGENDA_COLOR_EVENT_BLUE  GColorFromHEX(0x008AC2)
#define AGENDA_COLOR_EVENT_RED   GColorFromHEX(0xCE344B)

// Runtime colours, editable on the Clay settings page (AppMessage keys
// COL_*), persisted as one blob. Defaults match the original fixed palette.
typedef struct {
  GColor8 bg;           // dial background
  GColor8 lit;          // time/date/temp text + white icon fills
  GColor8 inactive;     // free agenda slots, empty battery dots
  GColor8 batt;         // lit battery dots
  GColor8 battLow;      // lit battery dots at <= BATTERY_LOW_PCT
  GColor8 cal;          // agenda event colour - ALL events, chosen at draw time
  uint8_t battCentered; // 0: left-aligned with empty dots, 1: lit dots centred
  uint8_t iconChart;    // 0: friendly trend icons, 1: chart trend icons
} FaceSettings;
#define SETTINGS_KEY      0xACD0006  // v6: +iconChart; old blobs ignored
#define BATTERY_LOW_PCT   10
static FaceSettings sSettings = {
  .bg = GColorBlack, .lit = GColorWhite, .inactive = GColorDarkGray,
  .batt = GColorWhite, .battLow = GColorFromHEX(0xFF5555),
  .cal = GColorFromHEX(0x8855A8), .battCentered = 0, .iconChart = 0
};
static void recolor_white_fills(GDrawCommandImage *img, GColor8 litColor);

// Canned mockup sample state (M3 test fixture, 0-based dot indices):
// blue block dots 4-8  = event +1 h -> +2 h
// red  block dots 25-41 = event +6 h 15 m -> +10 h 15 m
#define AGENDA_FIXTURE_BLUE_FIRST 4
#define AGENDA_FIXTURE_BLUE_LAST  8
#define AGENDA_FIXTURE_RED_FIRST  25
#define AGENDA_FIXTURE_RED_LAST   41

// Weather test fixture: renders a canned condition + trend so icon placement
// and the trend icons can be judged in the emulator (no plugin sources exist
// there, so pkjs never pushes weather). Flip to 1 for testing, 0 for real
// use. Overrides whatever restore_state() replayed from PersistentStorage.
#define WEATHER_FIXTURE         0
#define FIXTURE_TEMP            "-22°"
#define FIXTURE_COND            "light_snow"
#define FIXTURE_TREND           5   // 0-22: 3/8 rain start -/+ 4/9 rain stop 5/10 snow start -/+ 6/11 snow stop 7 stable 12/13 sleet 14/15 thunder +/- 16/17 hail +/- 18 wind up 19 wind down 21 fog in 22 fog clear
#define FIXTURE_ICON_MODE       0   // 0 = friendly icons, 1 = chart icons

// --- appstore preview mode -------------------------------------------------
// PREVIEW_PALETTE: 0 = shipping build; 1..5 = force a colour preset LAST in
// init (after blob replay + weather fixture), for emulator screenshots.
// Preset iconChart/battCentered override the fixture knobs. Preview builds
// persist their palette: 'pebble wipe' before returning to a shipping build.
#define PREVIEW_PALETTE 0
// AGENDA_FIXTURE: seed two canned events after restore_state (overwrites any
// persisted agenda) so agenda-arc screenshots have content in the emulator.
#define AGENDA_FIXTURE 0

#if PREVIEW_PALETTE
// Screenshot palettes; colours palette-exact (channels 00/55/AA/FF).
// Agenda events paint in the ink colour (cal == lit) on presets 1-4;
// preset 5 is the designated accent-colour shot.
static const FaceSettings PREVIEW_TABLE[5] = {
  // 1 mono: white on black, left-aligned battery, friendly icons
  { .bg = GColorBlack, .lit = GColorWhite, .inactive = GColorDarkGray,
    .batt = GColorWhite, .battLow = GColorFromHEX(0xFF5555),
    .cal = GColorWhite, .battCentered = 0, .iconChart = 0 },
  // 2 paper: black on white, chart trend icons (wind arrows need chart mode)
  { .bg = GColorWhite, .lit = GColorBlack, .inactive = GColorLightGray,
    .batt = GColorBlack, .battLow = GColorFromHEX(0xFF5555),
    .cal = GColorBlack, .battCentered = 0, .iconChart = 1 },
  // 3 coral: coral in the deep ocean, centred battery
  { .bg = GColorFromHEX(0x000055), .lit = GColorFromHEX(0xFFAAAA),
    .inactive = GColorFromHEX(0x5555AA), .batt = GColorFromHEX(0xFFAAAA),
    .battLow = GColorFromHEX(0xFF5555), .cal = GColorFromHEX(0xFFAAAA),
    .battCentered = 1, .iconChart = 0 },
  // 4 amber: warm amber on black, centred battery
  { .bg = GColorBlack, .lit = GColorFromHEX(0xFFAA00),
    .inactive = GColorDarkGray, .batt = GColorFromHEX(0xFFAA00),
    .battLow = GColorFromHEX(0xFF5555), .cal = GColorFromHEX(0xFFAA00),
    .battCentered = 1, .iconChart = 0 },
  // 5 sea glass: teal on paper with inactive == bg - agenda gaps vanish,
  // ONLY event blocks float on the dial; the accent-colour shot (blue events)
  { .bg = GColorWhite, .lit = GColorFromHEX(0x005555),
    .inactive = GColorWhite, .batt = GColorFromHEX(0x005555),
    .battLow = GColorFromHEX(0xFF5555), .cal = GColorFromHEX(0x0055AA),
    .battCentered = 1, .iconChart = 0 },
};
#endif

static Window *sMainWindow;
static TextLayer *sTimeLayer;
static TextLayer *sDateLayer;
static Layer *sAlarmLayer;
static Layer *sArcLayer;
static Layer *sBatteryLayer;
static GFont sTimeFont;
static GFont sDateFont;
static GFont sTempFont;
static int8_t sBatteryPct = 100;
static int sAlarmSlot = -1;
static GDrawCommandImage *sWeatherImg;
static GDrawCommandImage *sTrendImg;
static Layer *sWeatherLayer;

// M4/M5 data path: agenda events + weather pushed from pkjs (epoch minutes).
#define AGENDA_MAX_EVENTS 10
typedef struct {
  int32_t startMin;
  int32_t endMin;
  uint32_t color;  // design hex, quantised via GColorFromRGB at draw time
} AgendaEvent;
static AgendaEvent sEvents[AGENDA_MAX_EVENTS];
static int sEventsCount = 0;
static time_t sNowSec = 0;
static char sTempText[16] = "";
static char sCond[24] = "";
static int8_t sTrend = 0;
static TextLayer *sTempLayer;

// ASCII lowercase -> uppercase in place. The date string goes through this
// because Matrixtype's caps glyphs are the ones the dial is sized for.
static void upper(char *text) {
  for (; *text; text++) {
    if (*text >= 'a' && *text <= 'z') *text -= 32;
  }
}

static void request_sync(void);

// One minute tick: repaint time and date, re-quantise the alarm slot (the
// rolling window moves as "now" moves), dirty the rings.
static void update_time(void) {
  time_t nowSec = time(NULL);
  sNowSec = nowSec;
  struct tm *timeParts = localtime(&nowSec);

  static char timeStr[6];
  strftime(timeStr, sizeof(timeStr), "%H:%M", timeParts);
  text_layer_set_text(sTimeLayer, timeStr);

  static char dateStr[16];
  strftime(dateStr, sizeof(dateStr), "%a %d", timeParts);
  upper(dateStr);
  text_layer_set_text(sDateLayer, dateStr);

  // Alarm quantised to its agenda slot: minutes-to-next-alarm / 15.
  // No alarm, or beyond the 12 h window, lights nothing.
  sAlarmSlot = -1;
  time_t nextAlarmSec;
  bool hasAlarm = alarm_service_peek_next(&nextAlarmSec);
  int minsToAlarm = -1;
  // char when[8] = "--:--";   // alarm log helper - wear test passed 2026-12-17
  if (hasAlarm) {
    minsToAlarm = (int)((int64_t)nextAlarmSec - (int64_t)nowSec) / 60;
    // struct tm *al = localtime(&next);
    // strftime(when, sizeof(when), "%H:%M", al);
    if (minsToAlarm >= 0) {
      int slotIdx = (int)(minsToAlarm / 15);
      if (slotIdx < ALARM_NUM_TICKS) sAlarmSlot = slotIdx;
    }
  }
  // Wear-test logging (alarm marker hunt): closed 2026-12-17 - marker confirmed
  // working; alarm is watch-local, phone alarms have no source (see PLAN M7).
  // static int s_last_logged_slot = -999;
  // if (s_alarm_slot != s_last_logged_slot) {
  //   s_last_logged_slot = s_alarm_slot;
  //   APP_LOG(APP_LOG_LEVEL_INFO,
  //           "arcdot: alarm peek=%d next=%s mins=%d slot=%d",
  //           (int)have_alarm, when, mins, s_alarm_slot);
  // }
  layer_mark_dirty(sAlarmLayer);
  layer_mark_dirty(sArcLayer);   // agenda slots roll with "now"
}

// Fires every MINUTE_UNIT tick: repaint, and ping the phone for fresh
// agenda/weather twice an hour, on the dot.
static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  update_time();
  // Ask the phone for fresh agenda/weather twice an hour, on the dot.
  if (tick_time->tm_min % 30 == 0 && bluetooth_connection_service_peek()) {
    request_sync();
  }
}

// Paint one gauge dot at `centre`, colour supplied by the caller. Shape
// (circle vs square) is a compile-time pick via AGENDA_DOT_STYLE.
static void draw_matrix_dot(GContext *ctx, GPoint centre, GColor8 dotCol, int dotRadius) {
  graphics_context_set_fill_color(ctx, dotCol);
#if AGENDA_DOT_STYLE == AGENDA_DOT_STYLE_SQUARE
  graphics_fill_rect(ctx, GRect(centre.x - dotRadius, centre.y - dotRadius, 2 * dotRadius, 2 * dotRadius), 0, GCornerNone);
#else
  graphics_fill_circle(ctx, centre, dotRadius);
#endif
}

// Alarm ring: 48 ticks mirroring the agenda slots. Only the slot the next
// alarm falls into lights up in the lit colour; idle ticks paint the
// background colour, so they vanish on a black dial.
static void alarm_layer_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  GRect ringRect = GRect((bounds.size.w - 2 * ALARM_ARC_RADIUS) / 2,
                         (bounds.size.h - 2 * ALARM_ARC_RADIUS) / 2,
                         2 * ALARM_ARC_RADIUS, 2 * ALARM_ARC_RADIUS);

  for (int slotIdx = 0; slotIdx < ALARM_NUM_TICKS; slotIdx++) {
    GColor8 tickCol = (slotIdx == sAlarmSlot) ? sSettings.lit : sSettings.bg;  // idle ticks hide on the background
    int32_t tickAngle = ((30 * slotIdx - 705) * TRIG_MAX_ANGLE / 2880);
    GPoint dotPos = gpoint_from_polar(ringRect, GOvalScaleModeFitCircle, tickAngle);
    draw_matrix_dot(ctx, dotPos, tickCol, ALARM_DOT_RADIUS);
  }
}

// Slot colour: latest-starting covering event wins (later events paint over
// earlier); no event -> free grey. Slot i spans [now + 15i, now + 15(i+1)).
// Quantised semantics (decision 2026-12-17, rev 3): each event paints a
// block anchored at the slot nearest its start. A future event's block
// length is round(duration / 15); a RUNNING event's block is
// round(remaining / 15) from now - the agenda reads as "when does it
// start and how long do I still have", not elapsed time. The painted end
// may drift from the true end - accepted. Min 1 dot for any live event.
// C division truncates toward zero: (x + 7) / 15 is nearest-15 with ties
// rounding up for x >= 0; negative starts clip to slot 0 (running events).
static GColor8 agenda_color_for_slot(int slotIdx) {
  int32_t nowMin = (int32_t)(sNowSec / 60);
  for (int evIdx = sEventsCount - 1; evIdx >= 0; evIdx--) {
    int32_t relStartMin = sEvents[evIdx].startMin - nowMin;
    int32_t relEndMin = sEvents[evIdx].endMin - nowMin;
    if (relEndMin <= 0) continue;  // fully past: paints nothing
    int32_t startSlot = (relStartMin + 7) / 15;
    if (startSlot < 0) startSlot = 0;
    int32_t dotCount = (relStartMin < 0 ? relEndMin : relEndMin - relStartMin) + 7;
    dotCount /= 15;
    if (dotCount < 1) dotCount = 1;
    if (slotIdx >= startSlot && slotIdx < startSlot + dotCount) {
      return sSettings.cal;
    }
  }
  return sSettings.inactive;
}

// Agenda ring: 48 pie-slice wedge slots around the dial edge, each coloured
// by agenda_color_for_slot (event colour or free-slot grey).
static void arc_layer_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);

  // Wedge spike: pie slices from the centre, hollowed by the inset -
  // 48 slots x 3 deg, 1 deg gaps, 191 deg centred on 12 o'clock.
  for (int slotIdx = 0; slotIdx < AGENDA_NUM_DOTS; slotIdx++) {
    GColor8 wedgeCol = agenda_color_for_slot(slotIdx);
    graphics_context_set_fill_color(ctx, wedgeCol);
    int startDeg = AGENDA_WEDGE_START_DEG + AGENDA_WEDGE_PITCH_DEG * slotIdx;
    graphics_fill_radial(ctx, bounds, GOvalScaleModeFitCircle, AGENDA_WEDGE_INSET,
                         DEG_TO_TRIGANGLE(startDeg),
                         DEG_TO_TRIGANGLE(startDeg + AGENDA_WEDGE_SPAN_DEG));
  }
}

static void battery_layer_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);

  // Band wedges (same annulus as agenda): 10 x 3 deg, 1 deg gaps, centred on
  // 6 o'clock, filling left -> right; lit = white, empty = dark grey.
  // CW-from-top angles: bottom-LEFT is ~197 deg, bottom-RIGHT ~161 deg, so
  // wedge 0 (leftmost, first to light) starts at 197 and marches downwards.
  int litWedges = (sBatteryPct + 9) / 10;
  GColor8 litColor = (sBatteryPct <= BATTERY_LOW_PCT) ? sSettings.battLow : sSettings.batt;
  if (sSettings.battCentered) {
    // Centred mode: only lit dots, band midpoint pinned to 179 deg (the 10-slot
    // band's own centre = 6 o'clock). Slack wedges split evenly left/right; an
    // odd remainder shifts the whole band by half a pitch (2 deg) to stay centred.
    int gapWedges = (BATTERY_NUM_DOTS - litWedges) / 2;
    int centerShiftDeg = ((BATTERY_NUM_DOTS - litWedges) % 2) * 2;
    for (int wedgeIdx = 0; wedgeIdx < litWedges; wedgeIdx++) {
      graphics_context_set_fill_color(ctx, litColor);
      int startDeg = 197 - 4 * (gapWedges + wedgeIdx) - centerShiftDeg;
      graphics_fill_radial(ctx, bounds, GOvalScaleModeFitCircle, AGENDA_WEDGE_INSET,
                           DEG_TO_TRIGANGLE(startDeg),
                           DEG_TO_TRIGANGLE(startDeg + 3));
    }
    return;
  }
  for (int wedgeIdx = 0; wedgeIdx < BATTERY_NUM_DOTS; wedgeIdx++) {
    GColor8 wedgeCol = (wedgeIdx < litWedges) ? litColor : sSettings.inactive;
    graphics_context_set_fill_color(ctx, wedgeCol);
    int startDeg = 197 - 4 * wedgeIdx;
    graphics_fill_radial(ctx, bounds, GOvalScaleModeFitCircle, AGENDA_WEDGE_INSET,
                         DEG_TO_TRIGANGLE(startDeg),
                         DEG_TO_TRIGANGLE(startDeg + 3));
  }
}

// Battery service callback: cache the percent, repaint the band.
static void battery_handler(BatteryChargeState charge) {
  sBatteryPct = charge.charge_percent;
  layer_mark_dirty(sBatteryLayer);
}

// M5 weather: condition code from pkjs selects a PDC glyph; the trend code
// selects a 48x48 PDC icon (trend-icons/) drawn right of the condition icon.
// Condition code -> PDC resource id. The table is exhaustive: night-folded
// codes arrive from pkjs, 'unknown' and anything unmapped land on no-data.
static bool cond_resource_for(const char *condCode, uint32_t *resOut) {
  if (!strcmp(condCode, "sun")) *resOut = RESOURCE_ID_WEATHER_SUN;
  else if (!strcmp(condCode, "partly_cloudy")) *resOut = RESOURCE_ID_WEATHER_PART_CLOUD;
  else if (!strcmp(condCode, "cloudy")) *resOut = RESOURCE_ID_WEATHER_CLOUD;
  else if (!strcmp(condCode, "light_rain") || !strcmp(condCode, "heavy_rain")) *resOut = RESOURCE_ID_WEATHER_RAIN;
  else if (!strcmp(condCode, "light_snow") || !strcmp(condCode, "heavy_snow") ||
           !strcmp(condCode, "rain_and_snow")) *resOut = RESOURCE_ID_WEATHER_SNOW;
  else if (!strcmp(condCode, "clear_night")) *resOut = RESOURCE_ID_WEATHER_CLEAR_NIGHT;
  else if (!strcmp(condCode, "part_cloud_night")) *resOut = RESOURCE_ID_WEATHER_PART_CLOUD_NIGHT;
  else *resOut = RESOURCE_ID_WEATHER_NO_DATA;  // 'unknown' + no-data placeholder
  return true;
}

// Swap the condition glyph when the code actually changes: free the old
// image, load the new one, tint its white fills, dirty the layer.
static void set_condition(const char *condCode) {
  if (strcmp(condCode, sCond) == 0) {
    return;
  }
  snprintf(sCond, sizeof(sCond), "%s", condCode);
  uint32_t resId;
  if (sWeatherImg) {
    gdraw_command_image_destroy(sWeatherImg);
    sWeatherImg = NULL;
  }
  if (cond_resource_for(condCode, &resId)) {
    sWeatherImg = gdraw_command_image_create_with_resource(resId);
    recolor_white_fills(sWeatherImg, sSettings.lit);
  }
  layer_mark_dirty(sWeatherLayer);
}

// W_TREND codes (pkjs -> app), superset protocol - each mode table maps the
// detailed code to its own glyph set. 0 none/no data, 1 temp up, 2 temp down,
// 3 rain start light, 4 rain stop light, 5 snow start light, 6 snow stop
// light, 7 stable, 8 rain start heavy, 9 rain stop heavy, 10 snow start
// heavy, 11 snow stop heavy, 12 sleet start, 13 sleet stop, 14 storm start,
// 15 storm stop, 16 hail start, 17 hail stop, 18 wind up (major, >=2
// Beaufort), 19 wind down, 20 RESERVED (1-step wind rise retired to stable
// per Julian), 21 fog developing, 22 fog clearing.
// Friendly mode: heavy->light, sleet->snow, and ONE octagon for every
// precipitation stop incl. storm/hail stops (Julian: stops are all the same
// "bad weather ending" sign); wind chart-only. Fog pair uses the dissolving
// rows glyph. Chart mode: full resolution, per-type stop brackets.
// Icons land centred on LAYOUT_TREND_*.
static const uint32_t TREND_RES_FRIENDLY[23] = {
  0,
  RESOURCE_ID_TREND_UP, RESOURCE_ID_TREND_DOWN,
  RESOURCE_ID_TREND_FRIENDLY_RAIN, RESOURCE_ID_TREND_FRIENDLY_STOP,
  RESOURCE_ID_TREND_FRIENDLY_SNOW, RESOURCE_ID_TREND_FRIENDLY_STOP,
  RESOURCE_ID_TREND_STABLE,
  RESOURCE_ID_TREND_FRIENDLY_RAIN, RESOURCE_ID_TREND_FRIENDLY_STOP,
  RESOURCE_ID_TREND_FRIENDLY_SNOW, RESOURCE_ID_TREND_FRIENDLY_STOP,
  RESOURCE_ID_TREND_FRIENDLY_SNOW, RESOURCE_ID_TREND_FRIENDLY_STOP,
  RESOURCE_ID_TREND_FRIENDLY_THUNDER, RESOURCE_ID_TREND_FRIENDLY_STOP,
  RESOURCE_ID_TREND_FRIENDLY_HAIL, RESOURCE_ID_TREND_FRIENDLY_STOP,
  0, 0, 0,      // 18-20 wind: chart-mode only
  RESOURCE_ID_TREND_FRIENDLY_FOG, RESOURCE_ID_TREND_FRIENDLY_FOG_CLEAR
};
static const uint32_t TREND_RES_CHART[23] = {
  0,
  RESOURCE_ID_TREND_UP, RESOURCE_ID_TREND_DOWN,
  RESOURCE_ID_TREND_RAIN_LIGHT, RESOURCE_ID_TREND_RAIN_STOP,
  RESOURCE_ID_TREND_SNOW_LIGHT, RESOURCE_ID_TREND_SNOW_STOP,
  RESOURCE_ID_TREND_STABLE,
  RESOURCE_ID_TREND_RAIN_HEAVY, RESOURCE_ID_TREND_RAIN_STOP,
  RESOURCE_ID_TREND_SNOW_HEAVY, RESOURCE_ID_TREND_SNOW_STOP,
  RESOURCE_ID_TREND_SLEET, RESOURCE_ID_TREND_SNOW_STOP,
  RESOURCE_ID_TREND_CHART_THUNDER, RESOURCE_ID_TREND_CHART_THUNDER_STOP,
  RESOURCE_ID_TREND_CHART_HAIL, RESOURCE_ID_TREND_CHART_HAIL_STOP,
  RESOURCE_ID_TREND_CHART_WIND_UP, RESOURCE_ID_TREND_CHART_WIND_DOWN,
  0,            // 20 reserved
  RESOURCE_ID_TREND_CHART_FOG, RESOURCE_ID_TREND_CHART_FOG_CLEAR
};

// Swap the trend glyph when the code actually changes; the friendly/chart
// table is chosen from the live settings, 0 and code 20 draw nothing.
static void set_trend(int8_t trendCode) {
  if (trendCode == sTrend) {
    return;
  }
  sTrend = trendCode;
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: trend=%d (dbg)", (int)trendCode);  // TEMP diag
  if (sTrendImg) {
    gdraw_command_image_destroy(sTrendImg);
    sTrendImg = NULL;
  }
  if (trendCode > 0 && trendCode <= 22) {
    uint32_t resId = sSettings.iconChart ? TREND_RES_CHART[trendCode]
                                         : TREND_RES_FRIENDLY[trendCode];
    if (resId) {
      sTrendImg = gdraw_command_image_create_with_resource(resId);
      recolor_white_fills(sTrendImg, sSettings.lit);
    }
  }
  layer_mark_dirty(sWeatherLayer);
}

// Replace the main lit colour onto commands filled white, leaving authored
// accent colours (the blue rain/snow dots) intact.
static void recolor_white_fills(GDrawCommandImage *img, GColor8 litColor) {
  GDrawCommandList *cmdList = gdraw_command_image_get_command_list(img);
  uint8_t numCmds = gdraw_command_list_get_num_commands(cmdList);
  for (uint8_t cmdIdx = 0; cmdIdx < numCmds; cmdIdx++) {
    GDrawCommand *command = gdraw_command_list_get_command(cmdList, cmdIdx);
    if (gdraw_command_get_fill_color(command).argb == GColorWhite.argb) {
      gdraw_command_set_fill_color(command, litColor);
    }
    if (gdraw_command_get_stroke_color(command).argb == GColorWhite.argb) {
      gdraw_command_set_stroke_color(command, litColor);
    }
  }
}

// Length-safe integer out of a gabbro Tuplet: read the union member matching
// the tuple's stored width. Reading value->int32 on a 1-byte tuple reads PAST
// the value (little-endian LSB first, so small values survive - everything
// else is adjacent-memory garbage).
static bool tuple_int(Tuple *tuple, long *valueOut) {
  if (tuple->type == TUPLE_UINT) {
    if (tuple->length == 1) { *valueOut = (long)tuple->value->uint8; return true; }
    if (tuple->length == 2) { *valueOut = (long)tuple->value->uint16; return true; }
    if (tuple->length == 4) { *valueOut = (long)tuple->value->uint32; return true; }
  } else if (tuple->type == TUPLE_INT) {
    if (tuple->length == 1) { *valueOut = (long)tuple->value->int8; return true; }
    if (tuple->length == 2) { *valueOut = (long)tuple->value->int16; return true; }
    if (tuple->length == 4) { *valueOut = (long)tuple->value->int32; return true; }
  }
  return false;
}

// Binary setting out of a Clay tuple: int/uint (any width) or cstring ("1"/"0").
static bool clay_flag_from_tuple(Tuple *tuple, uint8_t *flagOut) {
  long num;
  if (tuple_int(tuple, &num)) { *flagOut = num ? 1 : 0; return true; }
  if (tuple->type == TUPLE_CSTRING) { *flagOut = atoi(tuple->value->cstring) ? 1 : 0; return true; }
  return false;
}

// Colour value from a Clay AppMessage tuple: accept int/uint tuples (Clay
// may send colours as numbers) AND strings ("0xRRGGBB"; tolerate "#RRGGBB").
// Garbage/empty is REJECTED - applying 0 paints GColorClear and invisibly
// wipes the dial (2026-12-17 field failure).
static bool clay_color_from_tuple(Tuple *tuple, GColor8 *colOut) {
  switch (tuple->type) {
    case TUPLE_UINT:
    case TUPLE_INT: {
      long num;
      if (!tuple_int(tuple, &num)) return false;
      *colOut = GColorFromHEX((uint32_t)num);
      return true;
    }
    case TUPLE_CSTRING: {
      const char *hexStr = tuple->value->cstring;
      if (hexStr[0] == '#') hexStr++;
      else if (hexStr[0] == '0' && (hexStr[1] == 'x' || hexStr[1] == 'X')) hexStr += 2;
      char *parseEnd = NULL;
      long num = strtol(hexStr, &parseEnd, 16);
      if (parseEnd == hexStr || num < 0 || num > 0xFFFFFF) return false;
      *colOut = GColorFromHEX((uint32_t)num);
      return true;
    }
    default:
      return false;
  }
  return false;
}

// Apply the live sSettings: recolour text and background, rebuild both icons
// so the lit colour reaches their white fills, redraw everything, persist blob.
static void apply_settings(void) {
  window_set_background_color(sMainWindow, sSettings.bg);
  text_layer_set_text_color(sTimeLayer, sSettings.lit);
  text_layer_set_text_color(sDateLayer, sSettings.lit);
  text_layer_set_text_color(sTempLayer, sSettings.lit);

  // Stash the current weather state, then force set_condition/set_trend to
  // rebuild the glyphs from the new lit colour (they early-return on
  // "unchanged", so the caches are cleared first).
  char prevCond[24];
  snprintf(prevCond, sizeof(prevCond), "%s", sCond);
  int8_t prevTrend = sTrend;
  if (sWeatherImg) { gdraw_command_image_destroy(sWeatherImg); sWeatherImg = NULL; }
  if (sTrendImg) { gdraw_command_image_destroy(sTrendImg); sTrendImg = NULL; }
  sCond[0] = '\0';
  sTrend = -1;
  set_condition(prevCond);
  set_trend(prevTrend);

  layer_mark_dirty(window_get_root_layer(sMainWindow));
  layer_mark_dirty(text_layer_get_layer(sTimeLayer));
  layer_mark_dirty(text_layer_get_layer(sDateLayer));
  layer_mark_dirty(text_layer_get_layer(sTempLayer));
  layer_mark_dirty(sWeatherLayer);
  layer_mark_dirty(sArcLayer);
  layer_mark_dirty(sBatteryLayer);
  layer_mark_dirty(sAlarmLayer);

  persist_write_data(SETTINGS_KEY, &sSettings, sizeof(sSettings));
}

// Weather icon: PDC canvases are tight-cropped to content and vary per icon
// (census 2026-12-17: cloud 54x29, thunder 34x62, clear_night 31x34, ...),
// so centre each icon's ACTUAL canvas on the LAYOUT_COND_* anchor at draw
// time via gdraw_command_image_get_bounds_size. (The old 64x64 canvas
// assumption sat small icons ~17 px too high.)

// Draw condition + trend glyphs, each centred on its layout anchor at its
// measured canvas size.
static void weather_layer_update(Layer *layer, GContext *ctx) {
  if (sWeatherImg) {
    GSize canvasSize = gdraw_command_image_get_bounds_size(sWeatherImg);
    gdraw_command_image_draw(ctx, sWeatherImg,
        GPoint(LAYOUT_COND_CX - canvasSize.w / 2, LAYOUT_COND_CY - canvasSize.h / 2));
  }
  if (sTrendImg) {
    GSize canvasSize = gdraw_command_image_get_bounds_size(sTrendImg);
    gdraw_command_image_draw(ctx, sTrendImg,
        GPoint(LAYOUT_TREND_CX - canvasSize.w / 2, LAYOUT_TREND_CY - canvasSize.h / 2));
  }
}

// --- AppMessage + cache ---------------------------------------------------

#define PS_KEY_AGENDA 0xACD0001
#define PS_KEY_WEATHER 0xACD0002

static void parse_agenda(const char *payload);

// Cache the weather triple as "temp,trend,cond" for the next cold start.
static void persist_state(void) {
  char buf[256];
  snprintf(buf, sizeof(buf), "%s,%d,%s", sTempText, (int)sTrend, sCond);
  persist_write_string(PS_KEY_WEATHER, buf);
}

// Replay everything cached in PersistentStorage after (re)start: settings
// blob first (window/layer setup reads sSettings during load), then agenda,
// then the weather triple.
static void restore_state(void) {
  // Colours first: window/layer setup reads sSettings during load.
  if (persist_read_data(SETTINGS_KEY, &sSettings, sizeof(sSettings)) < 0) {
    // No saved blob - static defaults stand.
  }
  char buf[128];
  if (persist_read_string(PS_KEY_AGENDA, buf, sizeof(buf)) > 0) {
    parse_agenda(buf);
  }
  if (persist_read_string(PS_KEY_WEATHER, buf, sizeof(buf)) > 0) {
    char condCode[24];
    int trendCode = 0;
    // buf = "temp,trend,cond" — hand-parsed; sscanf drags newlib FILE
    // stubs (_read/_close/setlocale) that gabbro's libc does not provide.
    char *firstComma = strchr(buf, ',');
    char *secondComma = firstComma ? strchr(firstComma + 1, ',') : NULL;
    if (firstComma && secondComma) {
      *firstComma = '\0';
      snprintf(sTempText, sizeof(sTempText), "%s", buf);
      trendCode = (int)strtol(firstComma + 1, NULL, 10);
      snprintf(condCode, sizeof(condCode), "%s", secondComma + 1);
      set_trend((int8_t)trendCode);
      if (condCode[0]) {
        set_condition(condCode);  // marks weather layer dirty
      }
    }
  }
  if (sTempText[0] && sTempLayer) {
    text_layer_set_text(sTempLayer, sTempText);
  }
  // Diagnostics from M4 bring-up - agenda pipeline proven, log silenced.
  // APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: restore -> agenda %d, cond='%s' temp='%s'",
  //         s_events_n, s_cond, s_temp_text);
}

// "startMin,endMin;..." epoch minutes; fills sEvents. Colour is NOT in the
// payload - all events paint sSettings.cal, applied at draw time from settings.
static void parse_agenda(const char *payload) {
  AgendaEvent parsed[AGENDA_MAX_EVENTS];
  int numEvents = 0;
  const char *cursor = payload;
  while (cursor && *cursor && numEvents < AGENDA_MAX_EVENTS) {
    char *parseEnd = NULL;
    long startMin = strtol(cursor, &parseEnd, 10);
    if (!parseEnd || *parseEnd != ',') break;
    long endMin = strtol(parseEnd + 1, &parseEnd, 10);
    parsed[numEvents].startMin = (int32_t)startMin;
    parsed[numEvents].endMin = (int32_t)endMin;
    parsed[numEvents].color = 0;
    numEvents++;
    cursor = (parseEnd && *parseEnd == ';') ? parseEnd + 1 : NULL;
  }
  memcpy(sEvents, parsed, sizeof(parsed[0]) * numEvents);
  sEventsCount = numEvents;
}

// Phone -> watch: agenda string, weather triple (temp/cond/trend), and the
// Clay settings page's colours + flags. Anything changed dirties the right
// layers; weather is cached, settings are applied + persisted.
static void inbox_received_callback(DictionaryIterator *iter, void *context) {
  bool weatherDirty = false;
  Tuple *tuple;
#if WEATHER_FIXTURE
  // Fixture mode: live weather pushes - the emulator's mock plugin source
  // serves canned partly_cloudy + flat series, and the phone serves real
  // data - would stomp the fixture icons. Drop weather keys entirely.
  if (dict_find(iter, MESSAGE_KEY_W_TEMP) || dict_find(iter, MESSAGE_KEY_W_COND) ||
      dict_find(iter, MESSAGE_KEY_W_TREND)) {
    return;
  }
#endif
  tuple = dict_find(iter, MESSAGE_KEY_AGENDA);
  if (tuple) {
    persist_write_string(PS_KEY_AGENDA, tuple->value->cstring);
    parse_agenda(tuple->value->cstring);
    // Agenda event dump from M4 bring-up - pipeline proven, log silenced.
    // APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: agenda %d events", s_events_n);
    // int32_t now_min = (int32_t)(time(NULL) / 60);
    // for (int e = 0; e < s_events_n; e++) {
    //   APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: event %d: start+%dmin end+%dmin color=%06X",
    //           e, (int)(s_events[e].start_min - now_min),
    //           (int)(s_events[e].end_min - now_min), s_events[e].color);
    // }
    layer_mark_dirty(sArcLayer);
  }
  // Plugin-inventory probe - verdict recorded PLAN M7 step 1, send silenced
  // (pkjs machinery kept for future discovery).
  // t = dict_find(iter, MESSAGE_KEY_INV);
  // if (t) {
  //   APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: INV %s", t->value->cstring);
  // }
  tuple = dict_find(iter, MESSAGE_KEY_W_TEMP);
  if (tuple) {
    snprintf(sTempText, sizeof(sTempText), "%s", tuple->value->cstring);
    if (sTempLayer) {
      text_layer_set_text(sTempLayer, sTempText);
    }
    weatherDirty = true;
  }
  tuple = dict_find(iter, MESSAGE_KEY_W_COND);
  if (tuple) {
    // Weather data dump - pipeline proven, log silenced.
    // APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: weather temp='%s' cond='%s' trend=%d",
    //         s_temp_text, t->value->cstring, (int)s_trend);
    set_condition(tuple->value->cstring);
    weatherDirty = true;
  }
  tuple = dict_find(iter, MESSAGE_KEY_W_TREND);
  if (tuple) {
    set_trend((int8_t)tuple->value->int8);
    weatherDirty = true;
  }
  bool settingsDirty = false;
  GColor8 col;
  uint8_t flag;
  tuple = dict_find(iter, MESSAGE_KEY_COL_BG);
  if (tuple && clay_color_from_tuple(tuple, &col)) { sSettings.bg = col; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_COL_LIT);
  if (tuple && clay_color_from_tuple(tuple, &col)) { sSettings.lit = col; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_COL_INACTIVE);
  if (tuple && clay_color_from_tuple(tuple, &col)) { sSettings.inactive = col; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_COL_BATT);
  if (tuple && clay_color_from_tuple(tuple, &col)) { sSettings.batt = col; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_COL_BATT_LOW);
  if (tuple && clay_color_from_tuple(tuple, &col)) { sSettings.battLow = col; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_COL_CAL);
  if (tuple && clay_color_from_tuple(tuple, &col)) { sSettings.cal = col; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_BATT_MODE);
  if (tuple && clay_flag_from_tuple(tuple, &flag)) { sSettings.battCentered = flag; settingsDirty = true; }
  tuple = dict_find(iter, MESSAGE_KEY_ICON_MODE);
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: ICON_MODE t=%p type=%d", (void *)tuple,
          tuple ? (int)tuple->type : -1);  // TEMP diag - remove after field check
  if (tuple && clay_flag_from_tuple(tuple, &flag)) {
    sSettings.iconChart = flag;
    APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: ICON_MODE -> chart=%d (dbg)", (int)flag);
    settingsDirty = true;
  }
  if (settingsDirty) {
    apply_settings();
  }
  if (weatherDirty) {
    persist_state();
  }
}

// Ask the phone (pkjs) to re-push its cached agenda/weather - sent on connect
// and twice an hour.
static void request_sync(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) == APP_MSG_OK) {
    dict_write_uint8(iter, MESSAGE_KEY_REQ_SYNC, 1);
    app_message_outbox_send();
    // Routine sync marker - kept silent; failure warning below stays on.
    // APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: REQ_SYNC sent");
  } else {
    APP_LOG(APP_LOG_LEVEL_WARNING, "arcdot: REQ_SYNC outbox begin failed");
  }
}

// The bridge requires an outbox-failed handler; a dropped REQ_SYNC is
// harmless (next tick re-sends), so there is nothing to do.
static void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason,
                                   void *ctx) {
  (void)iter;
  (void)reason;
  (void)ctx;
}

// Build the dial: three text layers (time, date, temp) centred on their
// anchors, then four drawing layers (alarm ticks, agenda wedges, battery
// band, weather glyphs) stacked in that paint order.
static void main_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  sTimeFont = fonts_load_custom_font(resource_get_handle(TIME_FONT));
  sDateFont = fonts_load_custom_font(resource_get_handle(DATE_FONT));
  sTempFont = fonts_load_custom_font(resource_get_handle(TEMP_FONT));

  sTimeLayer = text_layer_create(TEXT_BOX(LAYOUT_TIME_CX, LAYOUT_TIME_CY, bounds.size.w, TIME_LH + 2));
  text_layer_set_background_color(sTimeLayer, GColorClear);
  text_layer_set_text_color(sTimeLayer, sSettings.lit);
  text_layer_set_font(sTimeLayer, sTimeFont);
  text_layer_set_text_alignment(sTimeLayer, GTextAlignmentCenter);
  layer_add_child(window_layer, text_layer_get_layer(sTimeLayer));

  sDateLayer = text_layer_create(TEXT_BOX(LAYOUT_DATE_CX, LAYOUT_DATE_CY, bounds.size.w, DATE_LH + 2));
  text_layer_set_background_color(sDateLayer, GColorClear);
  text_layer_set_text_color(sDateLayer, sSettings.lit);
  text_layer_set_font(sDateLayer, sDateFont);
  text_layer_set_text_alignment(sDateLayer, GTextAlignmentCenter);
  layer_add_child(window_layer, text_layer_get_layer(sDateLayer));

  sTempLayer = text_layer_create(TEXT_BOX(LAYOUT_TEMP_CX, LAYOUT_TEMP_CY, bounds.size.w, TEMP_LH + 2));
  text_layer_set_background_color(sTempLayer, GColorClear);
  text_layer_set_text_color(sTempLayer, sSettings.lit);
  text_layer_set_font(sTempLayer, sTempFont);
  text_layer_set_text_alignment(sTempLayer, GTextAlignmentCenter);
  layer_add_child(window_layer, text_layer_get_layer(sTempLayer));

  sAlarmLayer = layer_create(bounds);
  layer_set_update_proc(sAlarmLayer, alarm_layer_update);
  layer_add_child(window_layer, sAlarmLayer);

  sArcLayer = layer_create(bounds);
  layer_set_update_proc(sArcLayer, arc_layer_update);
  layer_add_child(window_layer, sArcLayer);

  sBatteryLayer = layer_create(bounds);
  layer_set_update_proc(sBatteryLayer, battery_layer_update);
  layer_add_child(window_layer, sBatteryLayer);

  sWeatherLayer = layer_create(bounds);
  layer_set_update_proc(sWeatherLayer, weather_layer_update);
  layer_add_child(window_layer, sWeatherLayer);
}

// Mirror of load: every create has its destroy.
static void main_window_unload(Window *window) {
  layer_destroy(sWeatherLayer);
  if (sWeatherImg) {
    gdraw_command_image_destroy(sWeatherImg);
    sWeatherImg = NULL;
  }
  if (sTrendImg) {
    gdraw_command_image_destroy(sTrendImg);
    sTrendImg = NULL;
  }
  text_layer_destroy(sTempLayer);
  layer_destroy(sBatteryLayer);
  layer_destroy(sArcLayer);
  layer_destroy(sAlarmLayer);
  text_layer_destroy(sTimeLayer);
  text_layer_destroy(sDateLayer);
  fonts_unload_custom_font(sTimeFont);
  fonts_unload_custom_font(sDateFont);
  fonts_unload_custom_font(sTempFont);
}

// Bluetooth reconnect: ask the phone for fresh data straight away.
static void bt_received_callback(bool connected) {
  if (connected) {
    request_sync();
  }
}

// Boot: message bridge, window (layers built in its load handler), cached
// state replay, then subscriptions.
static void init(void) {
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: init, firmware face");

  app_message_register_inbox_received(inbox_received_callback);
  app_message_register_inbox_dropped(NULL);
  app_message_register_outbox_failed(outbox_failed_callback);
  app_message_register_outbox_sent(NULL);
  app_message_open(app_message_inbox_size_maximum(),
                   app_message_outbox_size_maximum());

  bluetooth_connection_service_subscribe(bt_received_callback);

  sMainWindow = window_create();
  window_set_background_color(sMainWindow, sSettings.bg);
  window_set_window_handlers(sMainWindow, (WindowHandlers){
    .load = main_window_load,
    .unload = main_window_unload,
  });
  window_stack_push(sMainWindow, false);

  sBatteryPct = battery_state_service_peek().charge_percent;

  update_time();
  restore_state();  // last cached agenda/weather while phone is away
  if (sCond[0] == '\0') {
    // Never received weather this install: paint the no-data placeholder
    // so the slot reads as "no data", not as a missing glyph.
    set_condition("unknown");
  }
#if AGENDA_FIXTURE
  // Canned agenda for screenshots: a running event (started 10 min ago, ends
  // +25 min) and a late block (+2 h .. +3.5 h). Epoch minutes, like real
  // pushes; overwrites whatever restore_state replayed.
  int32_t fixNowMin = (int32_t)(time(NULL) / 60);
  sEvents[0] = (AgendaEvent){ fixNowMin - 10, fixNowMin + 25, 0 };
  sEvents[1] = (AgendaEvent){ fixNowMin + 120, fixNowMin + 210, 0 };
  sEventsCount = 2;
  layer_mark_dirty(sArcLayer);
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: agenda FIXTURE 2 events");
#endif
#if WEATHER_FIXTURE
  // Fixture temp: the live temp text only arrives via pkjs pushes, which the
  // fixture drops, so seed the Arcdot Five string here too.
  snprintf(sTempText, sizeof(sTempText), "%s", FIXTURE_TEMP);
  if (sTempLayer) {
    text_layer_set_text(sTempLayer, sTempText);
  }
  set_condition(FIXTURE_COND);
  set_trend((int8_t)FIXTURE_TREND);
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: weather FIXTURE %s trend=%d",
          FIXTURE_COND, (int)FIXTURE_TREND);
#endif
  // Persisted colours load AFTER the window (window_stack_push precedes
  // restore_state), so the blob must be re-applied once layers exist.
  apply_settings();
#if WEATHER_FIXTURE
  // apply_settings replayed the persisted blob (incl. its icon mode) -
  // override with the fixture mode and repaint the trend glyph.
  sSettings.iconChart = FIXTURE_ICON_MODE;
  set_trend((int8_t)FIXTURE_TREND);
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: FIXTURE icon mode %s",
          FIXTURE_ICON_MODE ? "chart" : "friendly");
#endif
#if PREVIEW_PALETTE
  // Palette LAST: wins over the persisted blob and the fixture icon mode so
  // the screenshot shows exactly the preset. apply_settings() also persists
  // it - wipe the emulator before a shipping install.
  sSettings = PREVIEW_TABLE[PREVIEW_PALETTE - 1];
  apply_settings();
  APP_LOG(APP_LOG_LEVEL_INFO, "arcdot: PREVIEW palette %d applied",
          PREVIEW_PALETTE);
#endif
  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  battery_state_service_subscribe(battery_handler);
}

// Mirror of init: unsubscribe everything, destroy the window.
static void deinit(void) {
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  bluetooth_connection_service_unsubscribe();
  window_destroy(sMainWindow);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
