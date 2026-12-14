/**
 * @file slweatherview.h
 * @brief The Weather window (#783) on the new interface kit, native only (#1669): your own local weather
 *        (on / off, rain or snow, intensity and rate, wind and gusts, thunderstorm, transition), the
 *        surfaces, the sounds, water effects, and the region / parcel weather opt-ins with their status and
 *        the parcel export. A view onto the settings and slweatherpanel.h (no weather logic here), hosted
 *        by ssnativewindows.h in every UIRenderer mode; there is no classic floater.
 *
 * Entry points: World > Weather, the "weather" toolbar command (its button lit while open), the command
 * surface (Ctrl+K: the menu item), secondlife:///app/openfloater/sl_weather.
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

#ifndef SL_WEATHERVIEW_H
#define SL_WEATHERVIEW_H

class SLWeatherView
{
public:
    // The window's name: the one its classic floater had (SLURLs and scripts that open "sl_weather").
    static constexpr const char* kName = "sl_weather";
    // Opens it (raises it when open). Says so when the interface layer that draws it is not running.
    static void open();
    static void close();
    static void toggle();
    static bool isOpen();
};

#endif // SL_WEATHERVIEW_H
