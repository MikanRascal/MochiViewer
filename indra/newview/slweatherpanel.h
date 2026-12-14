/**
 * @file slweatherpanel.h
 * @brief The Weather window's logic (#783, #954, #1020), without any view: what the native window
 *        (slweatherview.cpp) shows and what its controls do. Lifted unchanged from the classic
 *        floater it replaces (slfloaterweather.cpp, deleted with #1669): every control is a setting
 *        (Weather*, RenderVKWeather*, RenderVKWaterWaves, WaterAudioVolume); this adds the live
 *        status lines, the precipitation rate / preset ladder, water effects and the parcel export.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_WEATHERPANEL_H
#define SL_WEATHERPANEL_H

#include "stdtypes.h"

#include <string>

namespace slweatherpanel
{
// MASTER SWITCH (WeatherMasterEnabled): off disables every other control except water effects (their
// values are kept) and says why.
bool masterOn();
// The master switch was flipped: written to the settings file at once, not only at a clean exit (the
// user who turns the weather off, or back on, keeps that choice if the session then crashes).
void masterChanged();
std::string masterNote();   // empty while on

// #954 PRECIPITATION RATE of the selected type (WeatherType: rain or snow).
bool snowSelected();
F32 localFall();            // the type's WeatherRainFall / WeatherSnowFall, or the intensity's (-1 there)
F32 fallMax();
F32 fallStep();             // the classic spinner's increment
S32 fallDigits();           // ... and its decimal digits
std::string fallUnit();     // "mm/h" / "cm/h"
std::string fallText(F32 fall);   // the rate as the classic spinner printed it
void setFall(F32 fall);     // clamped to 0 .. fallMax()
// The intensity slider moved: the rate follows it again (the type's rate setting to -1).
void intensityMoved();
// The preset ladder (light / moderate / heavy / violent): its labels, the class of the rate set now, and a
// pick (a blizzard also raises the wind to at least 15 m/s).
std::string presetLabel(S32 k);
S32 presetIndex();
void pickPreset(S32 k);

// #1020 WATER EFFECTS (RenderVKWaterWaves; 0 = flat water). On picks the graphics preset's level for it
// (at least the low one), off writes 0. Not part of the weather switch.
bool waterEffectsOn();
void setWaterEffects(bool on);

// #783 SHARED SNOW DEPTH (WeatherParcelSnowShare / Depth / Rate / RateFromFall / Since).
bool snowShareOn();          // master on and the depth shared: the depth fields are live
bool snowRateEditable();     // ... and the rate written as it is (not from the snowfall)
// "Stamp now": the depth field is the parcel's depth at this UTC second.
void stampNow();
std::string sinceText();

// #783 PARCEL EXPORT: "Set as parcel weather" / "Clear parcel weather" edit the [slwx ...] tag in the
// description of the parcel the agent stands on, after a confirmation.
struct ExportState
{
    bool exportOn = false, clearOn = false;
    std::string exportTip, clearTip;
    bool operator==(const ExportState& o) const
    {
        return exportOn == o.exportOn && clearOn == o.clearOn && exportTip == o.exportTip && clearTip == o.clearTip;
    }
};
ExportState exportState();
void exportParcel(bool clear);

// The live (eased) state, not the settings: the transition shows and the surfaces dry after the rain.
std::string regionText();
std::string statusText();
} // namespace slweatherpanel

#endif // SL_WEATHERPANEL_H
