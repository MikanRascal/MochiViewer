// The Weather window's document (#783, #1669): the RML, std only, so the offscreen lab (indra/rmluilab,
// scripts/ui/weather_render.py) renders exactly what the viewer shows (slweatherview.cpp binds its data
// model "weather"; ssnativewindows.cpp hosts it and handles its frame: <whead/>, <wgrip/>).
#pragma once

// Layout only; every colour, radius and type size comes from the kit's tokens ($name). The tooltips are the
// classic floater's (floater_sl_weather.xml, deleted with #1669), word for word.
inline const char* const kWeatherRml = R"rml(<rml><head><title>weather</title><style>
body.window { background-color: $solidRaised; }
body.window.glass { background-color: $raised; }
#wdtabs { display: none; } /* (no docking: no tabs) */
#wxbody { padding: 4dp 0 0 0; gap: 0; }
#wxscroll { flex: 1 1 0; min-height: 0; overflow-y: auto; padding: 0 12dp 4dp 12dp; }
#wxscroll scrollbarvertical { width: 6dp; margin-left: 4dp; }
#wxscroll scrollbarvertical slidertrack { background-color: transparent; }
#wxscroll scrollbarvertical sliderbar { min-height: 24dp; border-radius: 3dp; background-color: $borderStrong; }
#wxscroll scrollbarvertical sliderarrowdec, #wxscroll scrollbarvertical sliderarrowinc { width: 0; height: 0; }
.wxsec { height: 22dp; line-height: 22dp; margin-top: 12dp; color: $accent; font-weight: $weightStrong; }
.wxsec.first { margin-top: 2dp; }
.wxnote { margin: 2dp 0 4dp 0; }
.rrow { height: 26dp; }
.rrow .rl { width: 134dp; }
.rrow.tg .rl { flex: 1 1 0; width: auto; }
.rrow input.range { flex: 1 1 0; width: auto; }
.rrow .segmented { flex: 1 1 0; }
.rrow .seg { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.wxnum { width: 76dp; flex: 0 0 76dp; text-align: right; }
.wxstep { flex: 0 0 22dp; width: 22dp; padding: 0; text-align: center; box-sizing: border-box; border: 1dp $border; }
.wxunit { flex: 0 0 auto; color: $muted; }
.wxbtns { display: flex; flex-direction: row; gap: 6dp; margin: 6dp 0 2dp 0; }
.wxbtns .btn { flex: 1 1 0; text-align: center; border: 1dp $border; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.btn.off { opacity: 0.45; cursor: default; }
.btn.off:hover, .btn.off:active { background-color: transparent; }
.rrow.dim .toggle, .rrow.dim .seg { cursor: default; }
.rrow.wxsincerow { height: auto; min-height: 26dp; padding: 2dp 0; }
.wxsince { flex: 1 1 0; }
.wxstamp { flex: 0 0 auto; border: 1dp $border; }
#wxstatus { flex: 0 0 auto; padding: 8dp 12dp 12dp 12dp; border-top: 1dp $border; min-height: 30dp; }
</style></head>
<body class="window"><div data-model="weather" class="wframe">
<whead/>
<div id="wxbody" class="wbody">
<div id="wxscroll">
  <div class="rrow tg" title="Turns ALL weather on or off: your own, a parcel's and the region sky's rain, snow, wind effects, lightning and weather sounds. Off: no weather cost at all. Your other settings are kept and come back when this is on again.">
    <div class="rl">Weather</div><div class="toggle" data-class-on="tg_master" data-event-click="flip(0)"><div class="knob"></div></div></div>
  <div class="wxnote caption" data-if="masterNote != ''">{{masterNote}}</div>
  <div class="rrow tg" data-class-dim="!master" title="Turn on your own weather: rain or snow, wind and wet surfaces. Off: no weather cost at all once the surfaces have dried.">
    <div class="rl">Local weather</div><div class="toggle" data-class-on="tg_local" data-event-click="flip(1)"><div class="knob"></div></div></div>

  <div class="wxsec">Precipitation</div>
  <div class="rrow" data-class-dim="!master" title="Rain falls as streaks and wets the ground; snow drifts down as flakes.">
    <div class="rl">Type</div>
    <div class="segmented"><div class="seg" data-class-on="!snow" data-event-click="setType(0)">Rain</div><div class="seg" data-class-on="snow" data-event-click="setType(1)">Snow</div></div></div>
  <div class="rrow" data-class-dim="!master" title="How hard it rains or snows, on the rate ladder: 0.25 is about 1 mm/h of rain (0.4 cm/h of snow), 0.5 about 5 mm/h (1.5 cm/h), 0.75 about 23 mm/h (5 cm/h), 1 a 100 mm/h downpour (a 15 cm/h blizzard). Moving it sets the rate from it again.">
    <div class="rl">Intensity</div><input id="r_intensity" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_intensity"/><div class="rv">{{tx_intensity}}</div></div>
  <div class="rrow" data-class-dim="!master" title="The precipitation rate: rain in millimetres per hour (light below 2.5, moderate to 7.6, heavy to 50, violent above), snow in centimetres of fresh snow per hour (light below 0.5, moderate to 2.5, heavy to 8, a blizzard above with strong wind). It sets how dense and big the drops / flakes are, how far you can see, how fast the ground gets wet or the snow deep, and how loud it sounds.">
    <div class="rl">Rate</div>
    <div class="btn wxstep" data-event-click="step(0, -1)">-</div><input id="fallField" class="field wxnum" type="text"/><div class="btn wxstep" data-event-click="step(0, 1)">+</div>
    <div class="wxunit">{{fallUnit}}</div></div>
  <div class="rrow" data-class-dim="!master" title="A preset rate: drizzle / rain / heavy rain / downpour (1 / 5 / 20 / 80 mm/h), or flurries / snow / heavy snow / blizzard (0.3 / 1.5 / 5 / 12 cm/h; the blizzard also raises the wind to at least 15 m/s). Shows the class of the rate set now.">
    <div class="segmented"><div class="seg" data-for="p : presets" data-class-on="it_index == preset" data-event-click="pickPreset(it_index)">{{p}}</div></div></div>
  <div class="rrow" data-class-dim="!master" title="How much the rate varies over time: 0 = steady; higher = heavier and lighter bands every few minutes, short bursts, and now and then a downpour or squall passing over (up to about 2.5 x for a minute or two). The same for everyone sharing the weather.">
    <div class="rl">Rate bands</div><input id="r_fallVar" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_fallVar"/><div class="rv">{{tx_fallVar}}</div></div>

  <div class="wxsec">Wind</div>
  <div class="rrow" data-class-dim="!master" title="The direction the wind blows FROM, in degrees: 0 north, 90 east, 180 south, 270 west.">
    <div class="rl">Wind from (deg)</div><input id="r_windDir" class="range" type="range" min="0" max="360" step="5" data-value="sl_windDir"/><div class="rv">{{tx_windDir}}</div></div>
  <div class="rrow" data-class-dim="!master" title="How strongly the wind drives the rain and snow sideways.">
    <div class="rl">Wind speed (m/s)</div><input id="r_windSpeed" class="range" type="range" min="0" max="20" step="0.5" data-value="sl_windSpeed"/><div class="rv">{{tx_windSpeed}}</div></div>
  <div class="rrow" data-class-dim="!master" title="How far the wind speed swings around the set speed: 0.5 = between 50% and 150%. The direction wanders a little with it.">
    <div class="rl">Wind variation</div><input id="r_windVar" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_windVar"/><div class="rv">{{tx_windVar}}</div></div>
  <div class="rrow" data-class-dim="!master" title="How far the wind direction swings around the set direction, in degrees: 0 = steady (apart from the slight wander of the wind variation), 90 = veers up to a quarter turn either way, 180 = fully variable. Smooth; the gustiness adds quicker veers.">
    <div class="rl">Direction swing (deg)</div><input id="r_windDirVar" class="range" type="range" min="0" max="180" step="5" data-value="sl_windDirVar"/><div class="rv">{{tx_windDirVar}}</div></div>
  <div class="rrow" data-class-dim="!master" title="How fast the wind picks up and dies down: low = slow swells over tens of seconds, high = sharp gusts within a second or two.">
    <div class="rl">Gustiness</div><input id="r_windGust" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_windGust"/><div class="rv">{{tx_windGust}}</div></div>

  <div class="wxsec">Storm and timing</div>
  <div class="rrow" data-class-dim="!master" title="How long a change of weather takes to settle. 0 = immediate.">
    <div class="rl">Transition (s)</div><input id="r_transition" class="range" type="range" min="0" max="120" step="1" data-value="sl_transition"/><div class="rv">{{tx_transition}}</div></div>
  <div class="rrow" data-class-dim="!master" title="Lightning and thunder. 0 = none. Strikes come more often in heavier rain, and a heavier storm strikes closer; the thunder arrives after the flash, later the farther away it struck.">
    <div class="rl">Thunderstorm</div><input id="r_storm" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_storm"/><div class="rv">{{tx_storm}}</div></div>

  <div class="wxsec">Surfaces</div>
  <div class="rrow tg" data-class-dim="!master" title="Rain darkens and glosses surfaces that are open to the sky, forms puddles and ripples on flat ground, and they dry after the rain. Sheltered surfaces stay dry.">
    <div class="rl">Wet surfaces (puddles, ripples)</div><div class="toggle" data-class-on="tg_wet" data-event-click="flip(2)"><div class="knob"></div></div></div>
  <div class="rrow tg" data-class-dim="!master" title="Rain on roofs, awnings, tables and trees runs off and falls from their edges as drips, or as thin streams where a lot of water collects. The ground under a drip line puddles first, and walls carry rivulets. It keeps draining for a while after the rain stops.">
    <div class="rl">Run-off (drips, streams, rivulets)</div><div class="toggle" data-class-on="tg_runoff" data-event-click="flip(3)"><div class="knob"></div></div></div>
  <div class="rrow tg" data-class-dim="!master" title="Falling snow builds up in patches on upward surfaces that are open to the sky and melts after the snow stops, leaving them wet. Sheltered surfaces and walls stay clear.">
    <div class="rl">Snow settles on surfaces</div><div class="toggle" data-class-on="tg_snowCoat" data-event-click="flip(4)"><div class="knob"></div></div></div>
  <div class="rrow tg" data-class-dim="!master" title="What an avatar wears shelters it: under an umbrella it stays dry and the rain splashes on the canopy, a hat keeps the face dry, and snow settles on hats and shoulders and falls off when running. Applies to avatars near you.">
    <div class="rl">Umbrellas and hats shelter avatars</div><div class="toggle" data-class-on="tg_shelter" data-event-click="flip(5)"><div class="knob"></div></div></div>
  <div class="rrow tg" title="Waves on open water that follow the wind and storms, breakers and swash on beaches, and the foam and crests on them. Off: flat water, as it always was, and none of their cost. Not part of the weather switch above: it works without any weather.">
    <div class="rl">Water effects (waves, surf, foam)</div><div class="toggle" data-class-on="waterFx" data-event-click="flipWater()"><div class="knob"></div></div></div>
  <div class="rrow" data-class-dim="!master" title="The deepest the snow gets on open, level ground, in metres (0 to 10). Drifts against walls pile up to about three times this. It melts away with the snow cover once the snow stops. 0 = no snow depth, only the coating.">
    <div class="rl">Snow max depth (m)</div><input id="r_snowMax" class="range" type="range" min="0" max="10" step="0.05" data-value="sl_snowMax"/><div class="rv">{{tx_snowMax}}</div></div>

  <div class="wxsec">Sound</div>
  <div class="rrow tg" data-class-dim="!master" title="Recorded rain, wind and snow that follow the weather (under a roof you hear the rain on the roof instead), and surf, waves and splashes by the water. Uses the ambient sound volume.">
    <div class="rl">Weather and water sounds</div><div class="toggle" data-class-on="tg_audio" data-event-click="flip(6)"><div class="knob"></div></div></div>
  <div class="rrow" data-class-dim="!master" title="Volume of the weather sounds, on top of the ambient sound volume.">
    <div class="rl">Sound volume</div><input id="r_audioVol" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_audioVol"/><div class="rv">{{tx_audioVol}}</div></div>
  <div class="rrow" data-class-dim="!master" title="Volume of the water sounds: surf at the nearest shore (gentle lapping on a calm day, crashing breakers in a storm), the open-water swell, under water, splashes and wading. On top of the ambient sound volume; 0 turns them off. Many shores already play their own scripted surf: turn this down there.">
    <div class="rl">Water volume</div><input id="r_waterVol" class="range" type="range" min="0" max="1" step="0.05" data-value="sl_waterVol"/><div class="rv">{{tx_waterVol}}</div></div>

  <div class="wxsec">Shared weather</div>
  <div class="rrow tg" data-class-dim="!master" title="A parcel can publish weather in its description (an [slwx ...] tag); with this on you see it, in step with everyone else on the parcel who uses it. Your local weather, when on, takes priority. Nothing is sent to the region.">
    <div class="rl">Use the weather a parcel publishes</div><div class="toggle" data-class-on="tg_allowRegion" data-event-click="flip(7)"><div class="knob"></div></div></div>
  <div class="rrow tg" data-class-dim="!master" title="When the parcel publishes no weather, a heavily clouded region sky sometimes brings rain (the same for everyone in the region who uses this). The region's sky itself is never changed.">
    <div class="rl">Rain from the region's cloudy sky</div><div class="toggle" data-class-on="tg_fromEnv" data-event-click="flip(8)"><div class="knob"></div></div></div>
  <div class="wxnote caption">{{region}}</div>
  <div class="rrow tg" data-class-dim="!master" title="Set as parcel weather also writes a snow depth, so everyone on the parcel sees the same snow level -- someone who just arrived sees the same drifts as someone who has been there an hour. Off: each viewer builds its own snow up from when it arrived.">
    <div class="rl">Share the snow depth with the parcel</div><div class="toggle" data-class-on="tg_snowShare" data-event-click="flip(9)"><div class="knob"></div></div></div>
  <div class="rrow" data-class-dim="!shareOn" title="The parcel's snow depth on open, level ground at the time below, in metres. It cannot be deeper than your Snow max depth; each visitor's own max depth also caps it.">
    <div class="rl">Depth (m)</div>
    <div class="btn wxstep" data-event-click="step(1, -1)">-</div><input id="depthField" class="field wxnum" type="text"/><div class="btn wxstep" data-event-click="step(1, 1)">+</div></div>
  <div class="rrow" data-class-dim="!rateOn" title="How fast the snow gets deeper while it snows on the parcel, in metres per hour. 0 = the depth holds (snow that fell earlier stays); negative = it melts. It replaces the snowfall-based build-up for the depth; the snowfall rate still sets how much snow falls. Used when Rate follows the snowfall is off.">
    <div class="rl">Rate (m/h)</div>
    <div class="btn wxstep" data-event-click="step(2, -1)">-</div><input id="rateField" class="field wxnum" type="text"/><div class="btn wxstep" data-event-click="step(2, 1)">+</div></div>
  <div class="rrow tg" data-class-dim="!shareOn" title="Set as parcel weather writes the depth rate from your snowfall rate: every hour of snowfall adds the rate in cm x 0.7 (fresh snow settles), the same build-up you see locally. Off: the Rate field above is written as it is.">
    <div class="rl">Rate follows the snowfall</div><div class="toggle" data-class-on="tg_rateFromFall" data-event-click="flip(10)"><div class="knob"></div></div></div>
  <div class="rrow wxsincerow" data-class-dim="!master">
    <div class="wxsince caption">{{since}}</div>
    <div class="btn wxstamp" data-class-off="!shareOn" data-event-click="stamp()" title="The depth above is the parcel's depth NOW: sets its time to the current UTC time. From then on every viewer adds the rate per hour of snowfall.">Stamp now</div></div>
  <div class="wxbtns">
    <div class="btn" data-class-off="!exportOn" data-attr-title="exportTip" data-event-click="exportParcel(0)">Set as parcel weather</div>
    <div class="btn" data-class-off="!clearOn" data-attr-title="clearTip" data-event-click="exportParcel(1)">Clear parcel weather</div></div>
</div>
</div>
<div id="wxstatus" class="caption">{{status}}</div>
<wgrip/>
</div></body></rml>)rml";
