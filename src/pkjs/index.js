// Arcdot PebbleKit JS - calendar agenda + weather via SDK 4.44 plugin sources.
// Settings page via Clay (see config.js); colour values persist in localStorage
// and arrive on the watch as AppMessage keys COL_*.
// calendar/event  -> AGENDA "startMin,endMin;..." epoch minutes, max 10
// weather/location -> W_TEMP "8°", W_COND condition code (night-folded),
//                    W_TREND 0-22 superset (see TREND constants; friendly/
//                    chart tables live watch-side). Trend window is
//                    [now+LEAD_SEC, +1h] - flips to the second forecast
//                    slot in the last LEAD minutes of each hour - and
//                    recomputes at every top of the hour, not just on push.
// Watch sends REQ_SYNC to ask for a re-push of the cached values.
'use strict';

// --- Settings page (Clay) --------------------------------------------------
// Renders the phone-app config form from ./config; Clay handles the
// showSettingsPage/webviewclosed handshake, persists values in localStorage,
// and pushes messageKeys to the watch on Save.
var Clay = require('@rebble/clay');
var clay = new Clay(require('./config'), null, { autoShowSettingsOnFirstRun: true });

var HOUR_SEC = 3600;
var HORIZON_SEC = 12 * HOUR_SEC;
var SLOT_SEC = 15 * 60;
// W_TREND codes - superset protocol, keep in sync with main.c mode tables.
// heavy codes (8-11) and sleet (12/13) carry detail the friendly table
// collapses; chart mode shows it all. 14-21 need Weather Enhanced extras
// (WMO + wind series); the built-in plugin serves none, so they stay 0.
var TREND_NONE = 0, TREND_UP = 1, TREND_DOWN = 2, TREND_RAIN_START = 3,
    TREND_RAIN_STOP = 4, TREND_SNOW_START = 5, TREND_SNOW_STOP = 6,
    TREND_STABLE = 7, TREND_RAIN_START_HEAVY = 8, TREND_RAIN_STOP_HEAVY = 9,
    TREND_SNOW_START_HEAVY = 10, TREND_SNOW_STOP_HEAVY = 11,
    TREND_SLEET_START = 12, TREND_SLEET_STOP = 13,
    TREND_STORM_START = 14, TREND_STORM_STOP = 15, TREND_HAIL_START = 16,
    TREND_HAIL_STOP = 17, TREND_WIND_UP = 18, TREND_WIND_DOWN = 19,
    TREND_FOG_UP = 21, TREND_FOG_STOP = 22;
    // 20 RESERVED: 1-step wind rise retired to stable (Julian: a single
    // Beaufort step is as insignificant as a 1-degree temp drift).

// Hazard ladder (Julian 2026-12-18): 1 storm/hail start, 2 precip start/
// phase change, 3 fog developing, 4 hazard easing (hail stop > storm stop >
// precip stop > fog clearing), 5 major wind rise (>=2 Beaufort steps),
// 6 temp change > 2 degC, 7 wind fall, else stable. Arriving hazards rank
// above easing ones - the safety signal is what's COMING. One-step wind
// rises are insignificant, same as sub-2C temp drifts: stable.
// Wind units -> km/h, and Beaufort force by km/h upper bounds.
var WIND_TO_KMH = { 'km/h': 1, mph: 1.609344, 'm/s': 3.6, knots: 1.852 };
var BEAUFORT_KMH = [1, 5.5, 11, 19, 28, 40, 50, 62, 75, 88, 103, 118];
var TEMP_TREND_C = 2;  // significance floor for the temp arrow

// Raw WMO weather-code classifiers (95-99 are the thunder/hail family).
function isStorm(wmoCode) { return typeof wmoCode === 'number' && wmoCode >= 95 && wmoCode <= 99; }
function isHail(wmoCode) { return wmoCode === 96 || wmoCode === 97 || wmoCode === 99; }
function isFog(wmoCode) { return wmoCode === 45 || wmoCode === 48; }

// km/h -> Beaufort force (0-12; table holds each force's upper bound).
function beaufort(kmh) {
  for (var forceIdx = 0; forceIdx < 12; forceIdx++) { if (kmh < BEAUFORT_KMH[forceIdx]) return forceIdx; }
  return 12;
}

// All pkjs logging funnels through here - grep the phone-side console for [arcdot].
function log(message) {
  console.log('[arcdot] ' + message);
}

// Find a plugin source by category/item. Defensive: the bridge API is absent
// on platforms without plugin support, and enumeratePlugins can throw.
function findSource(category, item) {
  if (typeof Pebble === 'undefined' ||
      typeof Pebble.enumeratePlugins !== 'function' ||
      typeof Pebble.subscribeToSource !== 'function') {
    return null;
  }
  var plugins = [];
  try {
    plugins = Pebble.enumeratePlugins() || [];
  } catch (err) {
    log('enumeratePlugins failed: ' + err.message);
    return null;
  }
  for (var pluginIdx = 0; pluginIdx < plugins.length; pluginIdx++) {
    var sources = plugins[pluginIdx].sources || [];
    for (var sourceIdx = 0; sourceIdx < sources.length; sourceIdx++) {
      var source = sources[sourceIdx];
      if (source.category === category && (source.items || []).indexOf(item) !== -1) {
        return source;
      }
    }
  }
  return null;
}

// Subscribe to a source's properties, intersecting the wanted list with what
// the source actually declares (an undeclared property fails the whole
// subscription). Returns false when no usable subscription exists.
function subscribe(category, item, wanted, onData) {
  var source = findSource(category, item);
  if (!source) {
    log('no source for ' + category + '/' + item);
    return false;
  }
  var declared = Object.keys(source.properties || {});
  log('source ' + category + '/' + item + ' declares: ' + declared.join(','));
  var props = wanted.filter(function (propName) { return declared.indexOf(propName) !== -1; });
  if (props.length === 0) {
    log('source ' + category + '/' + item + ' has none of ' + wanted.join(','));
    return false;
  }
  log('subscribing ' + category + '/' + item + ': ' + props.join(',') +
      ' (refresh ' + source.suggestedRefreshIntervalSec + 's)');
  Pebble.subscribeToSource({
    category: category,
    item: item,
    properties: props,
    onData: onData,
    onError: function (err) {
      log(category + '/' + item + ' error: ' + ((err && err.code) || 'UNKNOWN'));
    }
  });
  return true;
}

// Payload reading helpers: numeric timestamp, display text (shortText first),
// numeric series, string-coded series. All null-safe, return 0/''/null when
// the property is absent.
function tsOf(payloads) {
  var rawVal = payloads && payloads.timestamp ? Number(payloads.timestamp.value) : NaN;
  return isFinite(rawVal) && rawVal > 0 ? Math.round(rawVal) : 0;
}

function txtOf(payloads) {
  if (!payloads) return '';
  if (payloads.shortText && payloads.shortText.text) return payloads.shortText.text;
  if (payloads.longText && payloads.longText.text) return payloads.longText.text;
  return '';
}

// series numericValue shape -> {start epoch sec, stepSec, values[]}; null if absent.
function seriesVals(prop) {
  var series = prop && prop.series;
  if (!series || !series.numericValue || typeof series.start !== 'number') return null;
  return { start: series.start, step: series.stepSec || HOUR_SEC,
           vals: series.numericValue.values || [],
           unit: series.numericValue.unit };
}

// series longText shape -> {start, step, values[]} for string-coded series.
function seriesText(prop) {
  var series = prop && prop.series;
  if (!series || !series.longText || typeof series.start !== 'number') return null;
  return { start: series.start, step: series.stepSec || HOUR_SEC,
           vals: series.longText.values || [] };
}

// Condition code -> precipitation kind: 'rain' | 'snow' | '' (dry).
// 'rain_and_snow' counts as snow: mixed flake beats drop.
function precipKind(code) {
  if (!code) return '';
  if (code.indexOf('snow') !== -1) return 'snow';
  if (code.indexOf('rain') !== -1) return 'rain';
  return '';
}

// Detailed transition codes: sleet tests first (its code contains both
// words), then the light/heavy intensity from the code name.
function startCode(kind, code) {
  if (code === 'rain_and_snow') return TREND_SLEET_START;
  var heavy = code.indexOf('heavy') !== -1;
  if (kind === 'snow') return heavy ? TREND_SNOW_START_HEAVY : TREND_SNOW_START;
  return heavy ? TREND_RAIN_START_HEAVY : TREND_RAIN_START;
}
function stopCode(kind, code) {
  if (code === 'rain_and_snow') return TREND_SLEET_STOP;
  var heavy = code.indexOf('heavy') !== -1;
  if (kind === 'snow') return heavy ? TREND_SNOW_STOP_HEAVY : TREND_SNOW_STOP;
  return heavy ? TREND_RAIN_STOP_HEAVY : TREND_RAIN_STOP;
}

function send(payload) {
  Pebble.sendAppMessage(payload,
    function () { /* ack */ },
    function (err) { log('sendAppMessage failed: ' + (err && err.error)); });
}

// --- Calendar -------------------------------------------------------------

var lastAgenda = null;

// calendar onData: filter instances to the rolling 12 h window (all-day and
// finished events dropped), sort by start, cap at 10, and send only when the
// packed string changed. Payload: "startMin,endMin;..." in epoch minutes.
function onCalendar(envelope) {
  var now = Math.floor(Date.now() / 1000);
  var horizon = now + HORIZON_SEC;
  var events = [];
  var instances = (envelope && envelope.instances) || [];
  log('calendar onData: ' + instances.length + ' instances');
  // Full envelope dump - M4 discovery done, dump silenced.
  // if (insts.length > 0) {
  //   log('calendar envelope: ' + JSON.stringify(envelope).slice(0, 2000));
  // }
  instances.forEach(function (instance) {
    var props = instance.properties || {};
    var start = tsOf(props.starts_at);
    if (!start) return;
    var end = tsOf(props.ends_at) || start;
    if (props.all_day && props.all_day.boolean && props.all_day.boolean.value) return; // all-day excluded
    if (start > horizon) return;                       // beyond 12 h window
    if (end < now - SLOT_SEC) return;                  // finished
    if (end - start >= HORIZON_SEC) return;            // all-day: excluded
    events.push({ start: start, end: end });
  });
  events.sort(function (first, second) { return first.start - second.start; });
  events = events.slice(0, 10);
  var agendaStr = events.map(function (ev) {
    return Math.round(ev.start / 60) + ',' + Math.round(ev.end / 60);
  }).join(';');
  if (agendaStr !== lastAgenda) {
    lastAgenda = agendaStr;
    log('agenda: ' + events.length + ' events');
    send({ AGENDA: agendaStr });
  }
}

// --- Weather --------------------------------------------------------------

var lastWeather = null;
var lastWeatherP = null;   // latest properties bag (for boundary recomputes)
var hourTimer = null;

// Trend window is [now+LEAD, now+LEAD+1h]. Mid-hour this is slot k -> k+1;
// in the last LEAD minutes it becomes k+1 -> k+2 - at 16:57 "the next hour"
// is the 17:00->18:00 pair, so the face never renders the imminent present
// as the future (Julian's boundary rule, 2026-12-18).
var LEAD_SEC = 16 * 60;

// Icon style read from Clay's persisted settings: Clay 1.x stores all
// fields as ONE JSON object under the localStorage key 'clay-settings'.
// Friendly mode (0 / unset / parse trouble) wind-blinds the ladder below:
// wind verdicts have no friendly glyph, and a major wind rise must not
// swallow the temp arrow that friendly mode does have a glyph for.
function chartModeActive() {
  try {
    var blob = JSON.parse(localStorage.getItem('clay-settings')) || {};
    var mode = blob.ICON_MODE;
    if (mode === undefined) return false;
    return (typeof mode === 'string') ? parseInt(mode, 10) > 0 : mode > 0;
  } catch (err) { return false; }
}

// Hazard-ladder verdict for the LEAD window, computed from the cached
// properties bag: raw WMO series drive storm/hail/fog (the nine-code
// condition series drives precipitation starts/stops), wind and temperature
// series the rest. Returns a W_TREND code; 0 means no usable data.
function computeTrend() {
  var props = lastWeatherP;
  if (!props) return TREND_NONE;
  var now = Math.floor(Date.now() / 1000);
  var wmoSeries = seriesVals(props.hourly_weather_code);   // null on built-in plugin
  var windSeries = seriesVals(props.hourly_wind_speed);    // null on built-in plugin
  var codeSeries = seriesText(props.hourly_condition_code);
  var tempSeries = seriesVals(props.hourly_temperature);

  // Shared LEAD window pair [idxNow, idxNext = +1h] on one series' own geometry.
  function pair(series) {
    var idxNow = Math.max(0, Math.floor((now + LEAD_SEC - series.start) / series.step));
    var idxNext = Math.max(0, Math.floor((now + LEAD_SEC + HOUR_SEC - series.start) / series.step));
    return [idxNow, idxNext];
  }
  var wmoNowProp = props.weather_code && props.weather_code.numericValue;
  var wmoNow = (wmoNowProp && typeof wmoNowProp.value === 'number') ? wmoNowProp.value : null;
  var wmoNext = wmoSeries ? wmoSeries.vals[pair(wmoSeries)[1]] : null;
  var nowCode = null, nextCode = null, nowKind = '', nextKind = '';
  if (codeSeries) {
    var codePair = pair(codeSeries);
    // Seeded by the OBSERVED current condition (phantom-stop fix).
    nowCode = txtOf(props.condition_code) || codeSeries.vals[codePair[0]];
    nextCode = codeSeries.vals[codePair[1]];
    nowKind = precipKind(nowCode);
    nextKind = precipKind(nextCode);
    log('trend dbg codes ' + nowCode + ' -> ' + nextCode);
  }

  // P1 - hazard arriving: storm/hail starting (raw WMO only; the nine
  // codes fold STRM into heavy_rain).
  if (isHail(wmoNext) && !isHail(wmoNow)) return TREND_HAIL_START;
  if (isStorm(wmoNext) && !isStorm(wmoNow)) return TREND_STORM_START;

  // P2 - precipitation starting / phase change (rain -> snow reads as
  // "snow starting", never as "rain ending").
  if (nextKind && nowKind !== nextKind) return startCode(nextKind, nextCode);

  // P3 - fog developing (WMO 45/48 only; the nine codes fold fog into cloudy).
  if (isFog(wmoNext) && !isFog(wmoNow)) return TREND_FOG_UP;

  // P4 - hazard easing tier (Julian's call 2026-12-18: stops are important,
  // not safety-critical; they ride with precipitation ending): hail stop >
  // storm stop > precipitation stop > fog clearing.
  if (isHail(wmoNow) && !isHail(wmoNext)) return TREND_HAIL_STOP;
  if (isStorm(wmoNow) && !isStorm(wmoNext)) return TREND_STORM_STOP;
  if (codeSeries && !nextKind && nowKind) return stopCode(nowKind, nowCode);
  if (isFog(wmoNow) && !isFog(wmoNext)) return TREND_FOG_STOP;

  // P5-P7 - wind (Beaufort steps) and significant temperature, in ladder
  // order: major rise > temp > fall or 1-step rise.
  var beaufortUp = 0, beaufortDown = 0;
  if (windSeries) {
    var windPair = pair(windSeries);
    var windNow = windSeries.vals[windPair[0]], windNext = windSeries.vals[windPair[1]];
    if (typeof windNow === 'number' && typeof windNext === 'number') {
      var kmhFactor = WIND_TO_KMH[windSeries.unit] || 1;
      var bfNow = beaufort(windNow * kmhFactor), bfNext = beaufort(windNext * kmhFactor);
      beaufortUp = Math.max(0, bfNext - bfNow);
      beaufortDown = Math.max(0, bfNow - bfNext);
    }
  }
  // Friendly mode skips the wind-rise verdict: the event falls through to
  // the temp/stable tier (a wind scene with no other signal shows STABLE,
  // not a blank slot). Chart mode keeps the arrow.
  if (chartModeActive() && beaufortUp >= 2) return TREND_WIND_UP;
  var tempDeltaC = 0;
  if (tempSeries) {
    var tempPair = pair(tempSeries);
    var tempNow = tempSeries.vals[tempPair[0]], tempNext = tempSeries.vals[tempPair[1]];
    if (typeof tempNow === 'number' && typeof tempNext === 'number') {
      if (tempSeries.unit === '°F') { tempNow = (tempNow - 32) * 5 / 9; tempNext = (tempNext - 32) * 5 / 9; }
      tempDeltaC = tempNext - tempNow;
    }
  }
  if (Math.abs(tempDeltaC) > TEMP_TREND_C) return tempDeltaC > 0 ? TREND_UP : TREND_DOWN;
  // P7 - wind easing: same significance floor as P5 (>=2 Beaufort steps;
  // a 1-step fall is insignificant and falls through to stable, mirroring
  // the 1-step rise). Friendly mode stays wind-blind here too.
  if (chartModeActive() && beaufortDown >= 2) return TREND_WIND_DOWN;
  // 1-step rise is insignificant -> falls through to stable (20 reserved).
  // P8 - stable: the catch-all when both temp points are known (a small,
  // insignificant drift IS stable); no usable temp data means no data, no
  // icon (the "phone silent" signal rides on TREND_NONE).
  return (typeof tempNow === 'number' && typeof tempNext === 'number')
    ? TREND_STABLE : TREND_NONE;
}

// Assemble W_TEMP/W_COND/W_TREND from the cached properties bag (night-fold
// the two day conditions outside sunrise..sunset) and send only on change.
function pushWeather() {
  var props = lastWeatherP;
  if (!props) return;
  var now = Math.floor(Date.now() / 1000);
  var tempNum = props.temperature && props.temperature.numericValue;
  var temp = (tempNum && typeof tempNum.value === 'number')
    ? Math.round(tempNum.value) + '°'
    : txtOf(props.temperature);   // keep shortText as last-resort fallback
  var condCode = txtOf(props.condition_code) || 'unknown';
  var sunrise = tsOf(props.sunrise), sunset = tsOf(props.sunset);
  var isDay = !(sunrise && sunset) ? true : (now >= sunrise && now <= sunset);
  if (!isDay) {
    if (condCode === 'sun') condCode = 'clear_night';
    else if (condCode === 'partly_cloudy') condCode = 'part_cloud_night';
  }
  var payload = { W_TEMP: temp, W_COND: condCode, W_TREND: computeTrend() };
  var payloadKey = JSON.stringify(payload);
  if (payloadKey !== lastWeather) {
    lastWeather = payloadKey;
    log('weather: ' + temp + ' ' + condCode + ' trend=' + JSON.stringify(payload.W_TREND));
    send(payload);
  }
}

// Trend verdicts are TIME-relative, not data-relative: a 15-minute push
// must not strand a stale window across the hour boundary. Recompute and
// re-push at every top of the hour (plus a 1.5 s grace), self-rescheduling.
function scheduleHourBoundary() {
  if (hourTimer) clearTimeout(hourTimer);
  var nowDate = new Date();
  var msToNextHour = (60 - nowDate.getMinutes()) * 60000 - nowDate.getSeconds() * 1000 + 1500;
  hourTimer = setTimeout(function () {
    hourTimer = null;
    pushWeather();
    scheduleHourBoundary();
  }, msToNextHour);
}

// weather onData: cache the freshest properties bag, push the face's
// triple, (re)arm the hour-boundary recompute.
function onWeather(envelope) {
  var instances = (envelope && envelope.instances) || [];
  var props = (instances[0] && instances[0].properties) || {};
  lastWeatherP = props;
  pushWeather();
  scheduleHourBoundary();
}

// --- Lifecycle ------------------------------------------------------------

function refreshCalendar() {
  // Android 4.44 app declares: name,location,description,starts_at,ends_at,
  // all_day,calendar - NOT the docs' start/end/title. Agenda needs only the
  // three timing properties (colours left the payload 2026-12-17).
  subscribe('calendar', 'event',
            ['starts_at', 'ends_at', 'all_day'],
            onCalendar);
}

function refreshWeather() {
  // hourly_precipitation is self-filtering: sources that do not declare it
  // (subscribe() wanted-filter) fall back to temperature trend only. Check
  // the "declares:" log line on the watch for the provider's real name.
  subscribe('weather', 'location',
            ['temperature', 'condition_code', 'weather_code',
             'hourly_temperature', 'hourly_condition_code',
             'hourly_weather_code', 'hourly_wind_speed',
             'sunrise', 'sunset', 'name'],
            onWeather);
}

// --- Plugin inventory probe (alarm source hunt) ---------------------------
// One digest line per source/action, chained over AppMessages so the watch
// logs them (pkjs console never reaches 'pebble logs').
function inventoryLines() {
  var lines = [];
  var plugins = [];
  try { plugins = Pebble.enumeratePlugins() || []; } catch (err) { return lines; }
  plugins.forEach(function (plugin) {
    var pluginName = plugin.displayName || plugin.uuid || '?';
    (plugin.sources || []).forEach(function (source) {
      lines.push(pluginName + ' | ' + source.category + '/' + (source.items || []).join(',') +
               ' props=' + Object.keys(source.properties || {}).join(','));
    });
    (plugin.actions || []).forEach(function (action) { lines.push(pluginName + ' | action ' + action.name); });
  });
  return lines;
}

function sendInventory(lines, lineIdx) {
  if (lineIdx >= lines.length) return;
  Pebble.sendAppMessage({ INV: lines[lineIdx] },
    function () { sendInventory(lines, lineIdx + 1); },
    function () { sendInventory(lines, lineIdx + 1); });
}

Pebble.addEventListener('ready', function () {
  // NB: Pebble.getAppVersion is not a function in the 4.44 Android JS bridge -
  // calling it here once killed the whole ready handler (subscriptions died).
  log('pkjs ready');
  // Source inventory: every plugin + source + property the app exposes.
  // Inventory probe closed 2026-12-17 (verdict: no alarm source, PLAN M7);
  // machinery kept below for future discovery - uncomment to re-run.
  // if (typeof Pebble.enumeratePlugins === 'function') {
  //   log('plugins: ' + JSON.stringify(Pebble.enumeratePlugins()).slice(0, 4000));
  //   sendInventory(inventoryLines(), 0);
  // }
  refreshCalendar();
  refreshWeather();
});

Pebble.addEventListener('appmessage', function (event) {
  var payload = event.payload || {};
  if (payload.REQ_SYNC) {
    log('REQ_SYNC: re-subscribing + re-pushing cached state');
    // Subscriptions issued before the user granted permissions may be dead -
    // resubscribing is the proven recovery path after a permission grant.
    refreshCalendar();
    refreshWeather();
    if (lastAgenda !== null) send({ AGENDA: lastAgenda });
    if (lastWeather !== null) send(JSON.parse(lastWeather));
  }
});
