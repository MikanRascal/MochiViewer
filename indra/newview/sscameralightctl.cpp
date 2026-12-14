/**
 * @file sscameralightctl.cpp
 * @brief Camera mode's Lighting section: the personal environment. See sscameralightctl.h.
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

#include "llviewerprecompiledheaders.h"

#include "sscameralightctl.h"
#include "sscameramodel.h"
#include "sscamerarestore.h"
#include "slphotostudio.h"

#include "llenvironment.h"
#include "llsettingssky.h"
#include "llsettingswater.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llvirtualtrackball.h"
#include "rlvactions.h"

namespace
{
using sscamlight::Id;

// The version the rail stamps on its own writes (the classic window stamps -2 on its own).
constexpr S32 kVersion = -3;

LLSettingsSky::ptr_t   sLiveSky;    // the personal sky being edited (a copy; the classic window's mLiveSky)
LLSettingsWater::ptr_t sLiveWater;
LLSettingsSky::ptr_t   sSharedSky;  // the shared environment's sky, what "changed" compares with
LLEnvironment::connection_t sConnection;

// What Reset dropped, for its note's Undo (camera mode's session only): the personal day or fixed sky, and
// whether it was Lighting's own.
struct Undo
{
    bool                   valid = false, live = false;
    LLSettingsDay::ptr_t   day;
    S32                    dayLength = 0, dayOffset = 0;
    LLSettingsSky::ptr_t   sky;
    LLSettingsWater::ptr_t water;
};
Undo sUndo;

// The sun's and the moon's last written azimuth / elevation: the window reads them back from the rotation,
// which is not exact at the poles, so a row that was just set shows what was set.
struct Placed
{
    bool        valid = false;
    LLQuaternion rotation;
    F32         azimuth = 0.f, elevation = 0.f;
};
Placed sSun, sMoon;

void onEnvironmentChanged(LLEnvironment::EnvSelection_t env, S32 version)
{
    if (env == LLEnvironment::ENV_LOCAL)
    {
        if (version != kVersion)
        {
            // Something else (the classic window, Photo Studio's sky, a script) replaced the personal environment.
            sLiveSky.reset();
            sLiveWater.reset();
            sSun.valid = sMoon.valid = false;
        }
    }
    else
    {
        sSharedSky.reset();
    }
}

void listen()
{
    if (!sConnection.connected())
        sConnection = LLEnvironment::instance().setEnvironmentChanged(onEnvironmentChanged);
}

void forget()
{
    sConnection.disconnect();
    sLiveSky.reset();
    sLiveWater.reset();
    sSharedSky.reset();
    sUndo = Undo();
    sSun.valid = sMoon.valid = false;
}

bool autoAdjust()
{
    static LLCachedControl<bool> should_auto_adjust(gSavedSettings, "RenderSkyAutoAdjustLegacy", true);
    return should_auto_adjust;
}

// What the rows show: the personal sky once there is one, else whatever is lighting the picture.
LLSettingsSky::ptr_t shown()
{
    return sLiveSky ? sLiveSky : LLEnvironment::instance().getCurrentSky();
}

// The shared environment's sky (the one the classic window would copy), kept until the environment changes.
LLSettingsSky::ptr_t shared()
{
    if (!sSharedSky)
    {
        LLSettingsSky::ptr_t sky = LLEnvironment::instance().getEnvironmentFixedSky(LLEnvironment::ENV_PARCEL, true);
        if (sky)
            sSharedSky = sky->buildClone();
        listen();
    }
    return sSharedSky;
}

void toQuat(F32 azimuth, F32 elevation, LLQuaternion& quat)
{
    F32 az = azimuth * DEG_TO_RAD;
    F32 el = elevation * DEG_TO_RAD;
    if (is_approx_zero(el))
        el = F_APPROXIMATELY_ZERO;
    quat.setAngleAxis(-el, 0, 1, 0);
    LLQuaternion az_quat;
    az_quat.setAngleAxis(F_TWO_PI - az, 0, 0, 1);
    quat *= az_quat;
}

void azEl(const LLQuaternion& quat, Placed& placed, F32& azimuth, F32& elevation)
{
    if (placed.valid && placed.rotation == quat)
    {
        azimuth   = placed.azimuth;
        elevation = placed.elevation;
        return;
    }
    LLVirtualTrackball::getAzimuthAndElevationDeg(quat, azimuth, elevation);
    azimuth = (F32)sscamlight::wrapAzimuth(azimuth);
}

LLColor3 rawColour(const LLSettingsSky::ptr_t& sky, Id id)
{
    switch (id)
    {
    case Id::Ambient:     return sky->getAmbientColor();
    case Id::SunColour:   return sky->getSunlightColor();
    case Id::BlueHorizon: return sky->getBlueHorizon();
    case Id::BlueDensity: return sky->getBlueDensity();
    default:              return sky->getCloudColor();
    }
}

double scaleOf(Id id)
{
    switch (id)
    {
    case Id::Ambient:
    case Id::SunColour:   return sscamlight::kAmbientScale;
    case Id::BlueHorizon:
    case Id::BlueDensity: return sscamlight::kBlueScale;
    default:              return 1.0;
    }
}

double read(const LLSettingsSky::ptr_t& sky, Id id)
{
    if (!sky)
        return sscamlight::spec(id).def;
    switch (id)
    {
    case Id::Brightness:     return sky->getGamma();
    case Id::ProbeAmbiance:  return sky->getReflectionProbeAmbiance(autoAdjust());
    case Id::SunAzimuth:
    case Id::SunElevation:
    {
        F32 az, el;
        azEl(sky->getSunRotation(), sSun, az, el);
        return id == Id::SunAzimuth ? az : el;
    }
    case Id::MoonAzimuth:
    case Id::MoonElevation:
    {
        F32 az, el;
        azEl(sky->getMoonRotation(), sMoon, az, el);
        return id == Id::MoonAzimuth ? az : el;
    }
    case Id::SunScale:       return sky->getSunScale();
    case Id::GlowFocus:      return sscamlight::glowFocusToUi(sky->getGlow().mV[2]);
    case Id::GlowSize:       return sscamlight::glowSizeToUi(sky->getGlow().mV[0]);
    case Id::StarBrightness: return sky->getStarBrightness();
    case Id::CloudCoverage:  return sky->getCloudShadow();
    case Id::CloudScale:     return sky->getCloudScale();
    case Id::HazeHorizon:    return sky->getHazeHorizon();
    case Id::HazeDensity:    return sky->getHazeDensity();
    default:                 return sscamlight::spec(id).def;
    }
}

// The window's captureCurrentEnvironment(): a personal copy of what is lighting the picture, made the first
// time something is changed.
bool capture()
{
    if (!SSCameraLight::canChange())
        return false;
    LLEnvironment& env = LLEnvironment::instance();
    listen();
    const bool hasLocal = env.hasEnvironment(LLEnvironment::ENV_LOCAL);
    sUndo = Undo(); // an edit after Reset: its Undo would undo the edit too

    bool update = false;
    LLSettingsSky::ptr_t   sky;
    LLSettingsWater::ptr_t water;
    if (hasLocal)
    {
        const LLEnvironment::fixedEnvironment_t local = env.getEnvironmentFixed(LLEnvironment::ENV_LOCAL);
        if (env.getEnvironmentDay(LLEnvironment::ENV_LOCAL))
        {
            // A personal day cycle: freeze the sky, as the window does.
            sky    = local.first ? local.first->buildClone() : LLSettingsSky::ptr_t();
            water  = local.second ? local.second->buildClone() : LLSettingsWater::ptr_t();
            update = true;
        }
        else
        {
            sky   = local.first;
            water = local.second;
        }
    }
    else
    {
        const LLEnvironment::fixedEnvironment_t parcel = env.getEnvironmentFixed(LLEnvironment::ENV_PARCEL, true);
        sky    = parcel.first ? parcel.first->buildClone() : LLSettingsSky::ptr_t();
        water  = parcel.second ? parcel.second->buildClone() : LLSettingsWater::ptr_t();
        update = true;
    }
    if (!sky || !water)
        return false;
    sLiveSky   = sky;
    sLiveWater = water;
    if (update)
    {
        SSCameraRestore::OwnSky own; // camera mode's own change (leaving keeps it)
        env.setEnvironment(LLEnvironment::ENV_LOCAL, sLiveSky, kVersion);
        env.setEnvironment(LLEnvironment::ENV_LOCAL, sLiveWater, kVersion);
    }
    env.setSelectedEnvironment(LLEnvironment::ENV_LOCAL, LLEnvironment::TRANSITION_INSTANT);
    return true;
}

bool live()
{
    return (sLiveSky && sLiveWater) || capture();
}

void write(Id id, double value)
{
    LLSettingsSky* sky = sLiveSky.get();
    switch (id)
    {
    case Id::Brightness:     sky->setGamma((F32)value); break;
    case Id::ProbeAmbiance:  sky->setReflectionProbeAmbiance((F32)value); break;
    case Id::SunAzimuth:
    case Id::SunElevation:
    {
        F32 az, el;
        azEl(sky->getSunRotation(), sSun, az, el);
        (id == Id::SunAzimuth ? az : el) = (F32)value;
        LLQuaternion quat;
        toQuat(az, el, quat);
        sSun = { true, quat, az, el };
        sky->setSunRotation(quat);
        break;
    }
    case Id::MoonAzimuth:
    case Id::MoonElevation:
    {
        F32 az, el;
        azEl(sky->getMoonRotation(), sMoon, az, el);
        (id == Id::MoonAzimuth ? az : el) = (F32)value;
        LLQuaternion quat;
        toQuat(az, el, quat);
        sMoon = { true, quat, az, el };
        sky->setMoonRotation(quat);
        break;
    }
    case Id::SunScale:       sky->setSunScale((F32)value); break;
    case Id::GlowFocus:
    case Id::GlowSize:
    {
        LLColor3 glow(sky->getGlow());
        if (id == Id::GlowSize)
            glow.mV[0] = (F32)sscamlight::glowSizeFromUi(value);
        else
            glow.mV[2] = (F32)sscamlight::glowFocusFromUi(value);
        sky->setGlow(glow);
        break;
    }
    case Id::StarBrightness: sky->setStarBrightness((F32)value); break;
    case Id::CloudCoverage:  sky->setCloudShadow((F32)value); break;
    case Id::CloudScale:     sky->setCloudScale((F32)value); break;
    case Id::HazeHorizon:    sky->setHazeHorizon((F32)value); break;
    case Id::HazeDensity:    sky->setHazeDensity((F32)value); break;
    default: return;
    }
    sky->update();
}

void writeColour(Id id, const double rgb[3])
{
    const double scale = scaleOf(id);
    LLColor3 c((F32)sscamlight::rawOf(rgb[0], scale), (F32)sscamlight::rawOf(rgb[1], scale), (F32)sscamlight::rawOf(rgb[2], scale));
    switch (id)
    {
    case Id::Ambient:     sLiveSky->setAmbientColor(c); break;
    case Id::SunColour:   sLiveSky->setSunlightColor(c); break;
    case Id::BlueHorizon: sLiveSky->setBlueHorizon(c); break;
    case Id::BlueDensity: sLiveSky->setBlueDensity(c); break;
    default:              sLiveSky->setCloudColor(c); break;
    }
    sLiveSky->update();
}
} // namespace

namespace SSCameraLight
{
bool canChange()
{
    return RlvActions::canChangeEnvironment();
}

double get(Id id)
{
    return sscamlight::clampValue(id, read(shown(), id));
}

void set(Id id, double value)
{
    if (!live())
        return;
    write(id, sscamlight::clampValue(id, value));
}

void colour(Id id, double rgb[3])
{
    rgb[0] = rgb[1] = rgb[2] = 0.0;
    if (LLSettingsSky::ptr_t sky = shown())
    {
        const LLColor3 c = rawColour(sky, id);
        const double s = scaleOf(id);
        for (int i = 0; i < 3; ++i)
            rgb[i] = sscamlight::swatchOf(c.mV[i], s);
    }
}

void setColourChannel(Id id, int channel, double fraction)
{
    if (!live())
        return;
    double rgb[3];
    colour(id, rgb);
    sscamlight::setChannel(rgb, channel, fraction);
    writeColour(id, rgb);
}

void setColour(Id id, const double rgb[3])
{
    if (!live())
        return;
    writeColour(id, rgb); // rawOf clamps each channel and lets no NaN through
}

bool changed(Id id)
{
    // No personal environment: the picture is the shared one.
    if (!sLiveSky && !LLEnvironment::instance().hasEnvironment(LLEnvironment::ENV_LOCAL))
        return false;
    const LLSettingsSky::ptr_t base = shared();
    const LLSettingsSky::ptr_t sky  = shown();
    if (!base || !sky)
        return false;
    if (id == Id::Ambient || id == Id::SunColour || id == Id::BlueHorizon || id == Id::BlueDensity || id == Id::CloudColour)
    {
        // Unclamped: a colour brighter than the swatch can show still counts as changed.
        const LLColor3 a = rawColour(sky, id), b = rawColour(base, id);
        const double s = scaleOf(id);
        return sscamlight::changedColour(a.mV[0] / s, a.mV[1] / s, a.mV[2] / s, b.mV[0] / s, b.mV[1] / s, b.mV[2] / s);
    }
    return sscamlight::changed(id, read(sky, id), read(base, id));
}

void resetRow(Id id)
{
    const LLSettingsSky::ptr_t base = shared();
    if (!base || !live())
        return;
    if (id == Id::Ambient || id == Id::SunColour || id == Id::BlueHorizon || id == Id::BlueDensity || id == Id::CloudColour)
    {
        const LLColor3 b = rawColour(base, id);
        const double   s = scaleOf(id);
        const double   rgb[3] = { b.mV[0] / s, b.mV[1] / s, b.mV[2] / s };
        writeColour(id, rgb);
        return;
    }
    if (id == Id::SunAzimuth || id == Id::SunElevation)
    {
        // The sun's two rows share one rotation: set both, so the other one does not drift.
        const LLQuaternion q = base->getSunRotation();
        LLSettingsSky* sky = sLiveSky.get();
        sky->setSunRotation(q);
        sSun.valid = false;
        sky->update();
        return;
    }
    if (id == Id::MoonAzimuth || id == Id::MoonElevation)
    {
        const LLQuaternion q = base->getMoonRotation();
        LLSettingsSky* sky = sLiveSky.get();
        sky->setMoonRotation(q);
        sMoon.valid = false;
        sky->update();
        return;
    }
    write(id, sscamlight::clampValue(id, read(base, id)));
}

void reset()
{
    if (!canChange())
        return;
    LLEnvironment& env = LLEnvironment::instance();
    // What goes, for the note's Undo.
    Undo undo;
    if (env.hasEnvironment(LLEnvironment::ENV_LOCAL))
    {
        undo.valid = true;
        undo.live  = (bool)sLiveSky;
        undo.day   = env.getEnvironmentDay(LLEnvironment::ENV_LOCAL);
        if (undo.day)
        {
            undo.dayLength = env.getEnvironmentDayLength(LLEnvironment::ENV_LOCAL).value();
            undo.dayOffset = env.getEnvironmentDayOffset(LLEnvironment::ENV_LOCAL).value();
        }
        else
        {
            const LLEnvironment::fixedEnvironment_t fixed = env.getEnvironmentFixed(LLEnvironment::ENV_LOCAL);
            undo.sky   = fixed.first;
            undo.water = fixed.second;
        }
    }
    sLiveSky.reset();
    sLiveWater.reset();
    sSun.valid = sMoon.valid = false;
    // Photo Studio's hold goes with the personal environment (its Hold the sky unticks, nothing is given back later).
    if (SLPhotoStudio* studio = SLPhotoStudio::find())
        studio->releaseDayHold();
    {
        // As the classic window's Reset: back to the region's or the parcel's environment.
        SSCameraRestore::OwnSky own;
        env.clearEnvironment(LLEnvironment::ENV_LOCAL);
        env.setSelectedEnvironment(LLEnvironment::ENV_LOCAL);
    }
    sUndo = undo;
    // "Lighting reset · Undo" (the classic Reset asks first, in a modal camera mode holds back; this undoes instead).
    SSCameraModel::toast(LLTrans::getString("CameraModeLightReset"), 6.0, LLTrans::getString("CameraModeUndo"), []() { undoReset(); });
}

void undoReset()
{
    if (!sUndo.valid || !canChange())
        return;
    const Undo undo = sUndo;
    sUndo = Undo();
    LLEnvironment& env = LLEnvironment::instance();
    {
        SSCameraRestore::OwnSky own;
        if (undo.day)
            env.setEnvironment(LLEnvironment::ENV_LOCAL, undo.day, LLSettingsDay::Seconds(undo.dayLength),
                               LLSettingsDay::Seconds(undo.dayOffset));
        else
            env.setEnvironment(LLEnvironment::ENV_LOCAL, undo.sky, undo.water, undo.live ? kVersion : LLEnvironment::NO_VERSION);
        env.setSelectedEnvironment(LLEnvironment::ENV_LOCAL, LLEnvironment::TRANSITION_INSTANT);
        env.updateEnvironment(LLEnvironment::TRANSITION_INSTANT);
    }
    if (undo.live && undo.sky && undo.water)
    {
        // Lighting's own sky again: the rows edit it in place, and leaving keeps it.
        sLiveSky   = undo.sky;
        sLiveWater = undo.water;
        listen();
    }
    SSCameraModel::toast(std::string(), 0.0);
}

bool lightingLive()
{
    return sLiveSky && sLiveWater;
}

void leave()
{
    // The lighting stays (the classic Personal Lighting window's way); only Lighting's own state and its environment
    // listener go, read-only use included.
    forget();
}
} // namespace SSCameraLight
