# ArcDot

A dot-matrix watchface for the Pebble Round 2 (gabbro, 260×260): your next 12 hours, your battery, and weather information that matters — all sitting next to the time, glanceable at a wrist-flick.

<table>
<tr>
<td><img src="screenshots/gabbro_1.png" width="180"></td>
<td><img src="screenshots/gabbro_2.png" width="180"></td>
<td><img src="screenshots/gabbro_3.png" width="180"></td>
<td><img src="screenshots/gabbro_4.png" width="180"></td>
<td><img src="screenshots/gabbro_5.png" width="180"></td>
</tr>
</table>

## What's on the dial

- **Agenda arc (top edge)** — 48 slots × 15 minutes covering the next 12 hours. Calendar events appear as dots at the right and march left as they approach the present. Uses the calendars you pick in the Pebble mobile app. (A future update is planned to bring per-calendar colour syncing so you'll know instantly if that entry half an hour from now is on your "work stuff" calendar or your "partner's birthday don't forget again" calendar.)
- **Alarm tick (inner ring)** — one marker at the slot your *next watch alarm* lands in, if it's within the next 12 hours. (Note: Pebble alarms live on the watch, but alarms set on your phone do not sync. Trying to make phone alarms show up is a goal for future versions.)
- **Battery arc (bottom edge)** — 10 dots, each representing 10% of your battery. Choose one of two styles: left-aligned with visible empty dots, or centred lit-only. Switches to your chosen low-battery colour at ≤10%.
- **Weather row** — temperature , an icon for current conditions, and **one trend icon**: the single most important forecasted change over the next hour. After all, you don't need your watch to tell you everything the weather's going to do for the rest of the week; you need it to tell you whether to grab a hat before you walk to the corner shop. The standard Pebble weather plugin works, but Weather Enhanced by Null Syntax is recommended for better hourly condition data.
- All colours, the battery style, and the trend icon style are configurable from the face's settings page in the Pebble phone app.

## How the trend icon works

One number arrives from the phone side, and the dial maps it through the icon set you chose (friendly or chart). The verdict follows a priority ladder:

1. storm / hail start
2. rain or snow start
3. fog developing
4. easings (storm, hail, rain, snow, or fog ending)
5. major wind rise (≥2 steps on the Beaufort scale)
6. significant temperature change (>2 °C)
7. wind fall
8. **stable** — the catch-all when the data is known and nothing significant is coming

## Chart trend icons

Chart mode gives you a little more detail, using symbols based on maritime weather chart notation. The trade-off is getting used to a visual vocabulary that's not as intuitive as the icons you're used to seeing on the weather channel. Here's the cheat sheet:

<table>
<tr>
<th>Stable</th><th>Temperature</th>
</tr>
<tr>
<td><img src="trend-icons/both-stable.svg" width="96"><br><b>stable</b> — nothing significant in the next hour</td>
<td><img src="trend-icons/both-increase.svg" width="96"><br><b>temp rising</b> (Δ > 2 °C)</td>
<td><img src="trend-icons/both-decrease.svg" width="96"><br><b>temp falling</b> (Δ > 2 °C)</td>
</tr>
<tr>
<th colspan="3">Rain</th>
</tr>
<tr>
<td><img src="trend-icons/chart-rain-light.svg" width="96"><br><b>light rain starting</b></td>
<td><img src="trend-icons/chart-rain-heavy.svg" width="96"><br><b>heavy rain starting</b></td>
<td><img src="trend-icons/chart-rain-stopping.svg" width="96"><br><b>rain stopping</b></td>
</tr>
<tr>
<th colspan="4">Snow</th>
</tr>
<tr>
<td><img src="trend-icons/chart-snow-light.svg" width="96"><br><b>light snow starting</b></td>
<td><img src="trend-icons/chart-snow-heavy.svg" width="96"><br><b>heavy snow starting</b></td>
<td><img src="trend-icons/chart-rain-and-snow.svg" width="96"><br><b>rain & snow mix starting</b></td>
<td><img src="trend-icons/chart-snow-stopping.svg" width="96"><br><b>snow stopping</b></td>
</tr>
<tr>
<th colspan="4">Thunder & hail</th>
</tr>
<tr>
<td><img src="trend-icons/chart-thunder.svg" width="96"><br><b>thunderstorm starting</b></td>
<td><img src="trend-icons/chart-thunder-stopping.svg" width="96"><br><b>thunderstorm stopping</b></td>
<td><img src="trend-icons/chart-hail.svg" width="96"><br><b>hail starting</b></td>
<td><img src="trend-icons/chart-hail-stopping.svg" width="96"><br><b>hail stopping</b></td>
</tr>
<tr>
<th colspan="4">Wind & fog (chart mode only for wind)</th>
</tr>
<tr>
<td><img src="trend-icons/chart-wind-increase.svg" width="96"><br><b>wind rising</b></td>
<td><img src="trend-icons/chart-wind-decrease.svg" width="96"><br><b>wind falling</b></td>
<td><img src="trend-icons/chart-fog.svg" width="96"><br><b>fog developing</b></td>
<td><img src="trend-icons/chart-fog-clearing.svg" width="96"><br><b>fog clearing</b></td>
</tr>
</table>

## Friendly trend icons

Friendly mode is deliberately coarser: rain, snow, storm, or hail, a single icon for precipitation ending, and no wind change signals.

<table>
<tr>
<td><img src="trend-icons/friendly-rain.svg" width="96"><br><b>rain starting</b></td>
<td><img src="trend-icons/friendly-snow.svg" width="96"><br><b>snow starting</b></td>
<td><img src="trend-icons/friendly-thunder.svg" width="96"><br><b>storm starting</b></td>
<td><img src="trend-icons/friendly-hail.svg" width="96"><br><b>hail starting</b></td>
<td><img src="trend-icons/friendly-precip-stopping.svg" width="96"><br><b>any precipitation or storm stopping</b></td>
</tr>
<tr>
<td><img src="trend-icons/friendly-fog.svg" width="96"><br><b>fog developing</b></td>
<td><img src="trend-icons/friendly-fog-clearing.svg" width="96"><br><b>fog clearing</b></td>
<td><img src="trend-icons/both-stable.svg" width="96"><br><b>stable</b> — nothing significant in the next hour</td>
<td><img src="trend-icons/both-increase.svg" width="96"><br><b>temp rising</b> (Δ > 2 °C)</td>
<td><img src="trend-icons/both-decrease.svg" width="96"><br><b>temp falling</b> (Δ > 2 °C)</td>
</tr>
</table>

## Building

Built with the community Pebble SDK (4.44) for the **gabbro** target (Pebble Round 2) — `targetPlatforms: ["gabbro"]`.

```bash
uv tool install pebble-tool        # Python 3.10–3.13
pebble sdk install latest
cd pebble-arcdot
pebble package install @rebble/clay
pebble build                       # -> build/pebble-arcdot.pbw
pebble install --cloudpebble       # or: pebble install --emulator gabbro
```

## Data sources

- **Agenda** — the 4.44 Pebble app's `calendar/event` plugin source; honours the calendar selection made in the phone app.
- **Weather** — the built-in `weather/location` source works out of the box. For richer hourly data (true per-hour conditions, precipitation amounts, WMO codes) the **Weather Enhanced** plugin by Null Syntax is recommended — the dial's protocol degrades gracefully with the built-in source.
- **Alarm** — `alarm_service` on the watch: alarms set in the watch's alarm app.

## Icon pipeline (`tools/`)

The weather and trend icons are authored on a dot grid and converted to PDC (Pebble's vector image format) with scripts in `tools/`:

- `weather_author.py` — icon shapes as grid-cell lists → rect-grid SVGs
- `svg_grid_snap.py` — quantises hand-edited Vectorcraft SVG exports onto the grid
- `svg2pdc_zenith.py` — SVG → PDC v1 converter (Python 3, precise paths)
- `pdc_render.py` — independent PDC decoder/rasteriser used to census-verify every conversion round-trip

## License

ArcDot is licensed under [CC BY-NC-SA 4.0](http://creativecommons.org/licenses/by-nc-sa/4.0/). See [LICENSE.md](LICENSE.md) for the full notice and third-party attributions (@rebble/clay is MIT).

## AI use disclosure

All design work, including icons and custom fonts, was done by human hands. An AI agent and the human designer worked collaboratively on the code, which was carefully reviewed line-by-line by the human coder before being published. The AI used in this project was a local model running on a home server, not a water-guzzling cloud service.
