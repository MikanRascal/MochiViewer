/**
 * @file slweatherpanel.cpp
 * @brief The Weather window's logic (#783): see slweatherpanel.h.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * (LGPL v2.1, see slweatherpanel.h)
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slweatherpanel.h"

#include "llagent.h"
#include "lldate.h"
#include "lldbstrings.h"
#include "llfeaturemanager.h"   // the water effects' preset level (#1020)
#include "llnotificationsutil.h"
#include "llparcel.h"
#include "llviewercontrol.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "roles_constants.h"
#include "slweather.h"
#include "slweatherregion.h"

#include <cmath>

namespace
{
// #954 PRESET LADDER (the classes: light / moderate / heavy / violent): rain mm/h, snow cm/h; the
// blizzard also raises the wind to at least kBlizzardWind m/s.
constexpr F32 kRainPresets[4] = {1.f, 5.f, 20.f, 80.f};
constexpr F32 kSnowPresets[4] = {0.3f, 1.5f, 5.f, 12.f};
constexpr F32 kBlizzardWind = 15.f;
const char* const kRainClass[4] = {"Drizzle", "Rain", "Heavy rain", "Downpour"};
const char* const kSnowClass[4] = {"Flurries", "Snow", "Heavy snow", "Blizzard"};

std::string percent(F32 v)
{
    return llformat("%d", (S32)ll_round(llclamp(v, 0.f, 1.f) * 100.f));
}

// WeatherParcelSnowSince: whole unix seconds, or empty / invalid (false).
bool parseSince(const std::string& v, S64& out)
{
    std::string s(v);
    LLStringUtil::trim(s);
    if (s.empty()) return false;
    for (char ch : s)
        if (ch < '0' || ch > '9') return false;
    if (s.size() > 12) return false;
    out = std::stoll(s);
    return out >= 0 && out <= SLWeatherRegion::kMaxSince;
}

std::string agoText(S64 secs)
{
    if (secs < 120) return llformat("%lld s", (long long)secs);
    if (secs < 2 * 3600) return llformat("%lld min", (long long)(secs / 60));
    if (secs < 2 * 86400) return llformat("%.1f h", (double)secs / 3600.0);
    return llformat("%.1f days", (double)secs / 86400.0);
}

const char* className(bool snow, U32 k)
{
    return (snow ? kSnowClass : kRainClass)[llmin(k, 3u)];
}

SLWeather::EPrecip selectedType()
{
    return slweatherpanel::snowSelected() ? SLWeather::PRECIP_SNOW : SLWeather::PRECIP_RAIN;
}

// The same check About Land uses for its Description field (llfloaterland.cpp, can_edit_identity),
// on the parcel the agent stands on: the parcel, if the agent may edit its description, else null.
LLParcel* editableParcel()
{
    LLParcel* parcel = LLViewerParcelMgr::getInstance()->getAgentParcel();
    if (!parcel || !gAgent.getRegion()) return nullptr;
    return LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_CHANGE_IDENTITY) ? parcel : nullptr;
}

// #783 SHARED SNOW DEPTH: the depth / rate / since fields (WeatherParcelSnow*) added to the exported
// target, validated (the parser clamps silently; here an out-of-range value is refused, so the owner sees
// what is written). false: a field is out of range (`why` says which; nothing is written).
// `stamp`: an unstamped since= taken as now (kept in WeatherParcelSnowSince once confirmed).
bool addSnowDepth(SLWeather::Target& t, std::string& why, std::string& stamp)
{
    if (!gSavedSettings.getBOOL("WeatherParcelSnowShare")) return true;   // (no depth: each viewer's own build-up)
    const F32 depth = gSavedSettings.getF32("WeatherParcelSnowDepth");
    // #954: by default the rate the local snowfall builds at (cm/h x (1 - settling) / 100 m/h), written
    // explicitly so viewers older than #954 agree on the level.
    const bool fromFall = gSavedSettings.getBOOL("WeatherParcelSnowRateFromFall");
    const F32 rate = fromFall ? std::round(t.snowFall * (1.f - SLWeather::kSnowSettle) / 100.f * 1000.f) / 1000.f
                              : gSavedSettings.getF32("WeatherParcelSnowRate");
    const F32 cap = llclamp(gSavedSettings.getF32("WeatherSnowMaxDepth"), 0.f, SLWeather::kSnowDepthMax);
    if (!std::isfinite(depth) || depth < 0.f || depth > cap + 0.005f)
    {
        why = llformat("the depth %.2f m is outside 0 .. %.2f m (your Snow max depth)", depth, cap);
        return false;
    }
    if (!std::isfinite(rate) || std::fabs(rate) > SLWeatherRegion::kMaxSnowRate)
    {
        why = llformat("the rate %.3f m/h is outside -%.0f .. %.0f m/h", rate, SLWeatherRegion::kMaxSnowRate, SLWeatherRegion::kMaxSnowRate);
        return false;
    }
    S64 since = 0;
    const std::string sinceStr = gSavedSettings.getString("WeatherParcelSnowSince");
    if (!parseSince(sinceStr, since))
    {
        std::string trimmed(sinceStr);
        LLStringUtil::trim(trimmed);
        if (!trimmed.empty())
        {
            why = "the time '" + trimmed + "' is not a unix time (use Stamp now)";
            return false;
        }
        // (not stamped: the depth applies from now -- kept once confirmed, so a re-export keeps it)
        since = (S64)std::floor(SLWeather::syncedSeconds());
        stamp = llformat("%lld", (long long)since);
    }
    t.haveDepth = true;
    t.snowDepthAt = depth;
    t.haveRate = true;
    t.snowRate = rate;
    t.haveSince = true;
    t.snowSince = (F64)since;
    return true;
}

void exportConfirmed(const LLSD& notification, const LLSD& response, bool clear, const std::string& new_desc, S32 parcel_id,
                     const std::string& stamp)
{
    if (LLNotificationsUtil::getSelectedOption(notification, response) != 0) return;
    // Re-check: the agent may have moved on, or lost the rights, while the dialog was up.
    LLParcel* parcel = editableParcel();
    if (!parcel || parcel->getLocalID() != parcel_id) return;
    if (parcel->getRegionID().isNull()) parcel->setRegionID(gAgent.getRegion()->getRegionID());
    parcel->setDesc(new_desc);   // (the region source sees it at its next poll; the server re-broadcasts it)
    if (!stamp.empty()) gSavedSettings.setString("WeatherParcelSnowSince", stamp);   // (#783: the time it was written with)
    LLViewerParcelMgr::getInstance()->sendParcelPropertiesUpdate(parcel);
    LL_INFOS("Weather") << (clear ? "cleared" : "set") << " the weather tag of parcel " << parcel_id << LL_ENDL;
}
} // namespace

namespace slweatherpanel
{
bool masterOn()
{
    return SLWeather::masterEnabled();
}

void masterChanged()
{
    gSavedSettings.saveToFile(gSavedSettings.getString("ClientSettingsFile"), true);
}

std::string masterNote()
{
    return masterOn() ? std::string() : std::string("Weather is switched off: no weather from any source. Your settings below are kept.");
}

bool snowSelected()
{
    return gSavedSettings.getU32("WeatherType") == SLWeather::PRECIP_SNOW;
}

F32 localFall()
{
    const SLWeather::EPrecip type = selectedType();
    const bool snow = type == SLWeather::PRECIP_SNOW;
    const F32 v = gSavedSettings.getF32(snow ? "WeatherSnowFall" : "WeatherRainFall");
    const F32 fall = v >= 0.f ? v : SLWeather::fallFromAmount(type, llclamp(gSavedSettings.getF32("WeatherIntensity"), 0.f, 1.f));
    return llclamp(fall, 0.f, snow ? SLWeather::kSnowFallMax : SLWeather::kRainFallMax);
}

F32 fallMax()
{
    return snowSelected() ? SLWeather::kSnowFallMax : SLWeather::kRainFallMax;
}

F32 fallStep()
{
    return snowSelected() ? 0.1f : 0.5f;
}

S32 fallDigits()
{
    return snowSelected() ? 2 : 1;
}

std::string fallUnit()
{
    return snowSelected() ? "cm/h" : "mm/h";
}

std::string fallText(F32 fall)
{
    return llformat("%.*f", (int)fallDigits(), fall);
}

void setFall(F32 fall)
{
    if (!std::isfinite(fall)) return;
    gSavedSettings.setF32(snowSelected() ? "WeatherSnowFall" : "WeatherRainFall", llclamp(fall, 0.f, fallMax()));
}

void intensityMoved()
{
    gSavedSettings.setF32(snowSelected() ? "WeatherSnowFall" : "WeatherRainFall", -1.f);
}

std::string presetLabel(S32 k)
{
    return className(snowSelected(), (U32)llclamp(k, 0, 3));
}

S32 presetIndex()
{
    return (S32)SLWeather::fallClass(selectedType(), localFall());
}

void pickPreset(S32 k)
{
    if (k < 0 || k > 3) return;
    const bool snow = snowSelected();
    gSavedSettings.setF32(snow ? "WeatherSnowFall" : "WeatherRainFall", snow ? kSnowPresets[k] : kRainPresets[k]);
    // (a blizzard is snow driven by a strong wind)
    if (snow && k == 3 && gSavedSettings.getF32("WeatherWindSpeed") < kBlizzardWind)
        gSavedSettings.setF32("WeatherWindSpeed", kBlizzardWind);
}

bool waterEffectsOn()
{
    return gSavedSettings.getU32("RenderVKWaterWaves") > 0u;
}

void setWaterEffects(bool on)
{
    U32 level = 0;
    if (on)
    {
        level = 2;
        if (LLFeatureManager::instance().isFeatureAvailable("RenderVKWaterWaves"))
        {
            const S32 rec = (S32)LLFeatureManager::instance().getRecommendedValue("RenderVKWaterWaves");
            level = (U32)llclamp(rec, 1, 2);
        }
    }
    gSavedSettings.setU32("RenderVKWaterWaves", level);
}

bool snowShareOn()
{
    return masterOn() && gSavedSettings.getBOOL("WeatherParcelSnowShare");
}

bool snowRateEditable()
{
    return snowShareOn() && !gSavedSettings.getBOOL("WeatherParcelSnowRateFromFall");
}

void stampNow()
{
    gSavedSettings.setString("WeatherParcelSnowSince", llformat("%lld", (long long)std::floor(SLWeather::syncedSeconds())));
}

std::string sinceText()
{
    S64 since = 0;
    if (!parseSince(gSavedSettings.getString("WeatherParcelSnowSince"), since))
        return "Depth applies: when the tag is written";
    const S64 now = (S64)std::floor(SLWeather::syncedSeconds());
    const std::string at = LLDate((F64)since).toHTTPDateString(std::string("%Y-%m-%d %H:%M"));
    if (since > now) return "Depth applies at: " + at + " UTC (in the future)";
    return "Depth applies at: " + at + " UTC (" + agoText(now - since) + " ago)";
}

ExportState exportState()
{
    static const std::string kNoRights =
        "Only the parcel's owner (or a group member with the right to change the parcel's description) can do this. You are not "
        "allowed to edit this parcel's description.";
    ExportState s;
    const bool can_edit = editableParcel() != nullptr;
    const bool local_on = SLWeather::instance().localSettings().active && masterOn();
    s.exportOn = can_edit && local_on;
    s.clearOn = can_edit && masterOn();
    s.exportTip = !can_edit ? kNoRights
                : !local_on ? std::string("Turn your own weather on first: it is what gets written to the parcel.")
                            : std::string("Write your current weather settings into this parcel's description as an [slwx ...] tag, so "
                                          "everyone on the parcel who uses shared weather sees it. You are asked first.");
    s.clearTip = can_edit ? std::string("Remove the [slwx ...] weather tag from this parcel's description. You are asked first.") : kNoRights;
    return s;
}

void exportParcel(bool clear)
{
    LLParcel* parcel = editableParcel();
    if (!parcel) return;   // (the button is disabled then; the parcel can change under the click)

    const SLWeather::Target local = SLWeather::instance().localSettings();
    std::string tag, stamp;
    if (!clear)
    {
        if (!local.active) return;
        SLWeather::Target out = local;
        std::string why;
        if (!addSnowDepth(out, why, stamp))
        {
            LLSD args;
            args["REASON"] = why;
            LLNotificationsUtil::add("WeatherParcelSnowInvalid", args);
            return;
        }
        tag = SLWeatherRegion::formatTag(out);
        if (!SLWeatherRegion::tagRoundTrips(tag, out))
        {
            LL_WARNS("Weather") << "parcel weather tag does not read back: " << tag << LL_ENDL;
            LLNotificationsUtil::add("WeatherParcelTagInvalid");
            return;
        }
    }
    std::string new_desc;
    if (!SLWeatherRegion::editDescription(parcel->getDesc(), tag, new_desc))
    {
        LLNotificationsUtil::add("WeatherParcelNoTag");
        return;
    }
    if (new_desc.size() > (size_t)DB_PARCEL_DESC_LEN)
    {
        LLSD args;
        args["TAG"] = tag;
        args["LENGTH"] = LLSD::Integer(new_desc.size());
        args["MAX"] = LLSD::Integer(DB_PARCEL_DESC_LEN);
        LLNotificationsUtil::add("WeatherParcelTooLong", args);
        return;
    }
    LLSD args;
    args["TAG"] = tag;
    args["PARCEL"] = parcel->getName();
    LLNotificationsUtil::add(clear ? "WeatherParcelClearConfirm" : "WeatherParcelExportConfirm", args, LLSD(),
                             [clear, new_desc, id = parcel->getLocalID(), stamp](const LLSD& n, const LLSD& r)
                             { exportConfirmed(n, r, clear, new_desc, id, stamp); });
}

std::string regionText()
{
    std::string text;
    const SLWeatherRegion::EStatus rs = SLWeatherRegion::status();
    switch (rs)
    {
    case SLWeatherRegion::STATUS_OFF:           text = "Region weather: not used"; break;
    case SLWeatherRegion::STATUS_NONE:          text = "This parcel publishes no weather"; break;
    case SLWeatherRegion::STATUS_PARCEL:        text = "This parcel publishes weather: in use"; break;
    case SLWeatherRegion::STATUS_PARCEL_ERRORS: text = "This parcel publishes weather (parts of its tag were not understood)"; break;
    case SLWeatherRegion::STATUS_SKY_RAIN:      text = "Rain from the region's cloudy sky"; break;
    case SLWeatherRegion::STATUS_SKY_DRY:       text = "The region's sky gives no rain right now"; break;
    }
    if ((rs == SLWeatherRegion::STATUS_PARCEL || rs == SLWeatherRegion::STATUS_PARCEL_ERRORS || rs == SLWeatherRegion::STATUS_SKY_RAIN)
        && SLWeather::instance().state().source == SLWeather::SOURCE_LOCAL)
        text += " -- your local weather is on and takes priority";
    return text;
}

std::string statusText()
{
    const SLWeather::State& st = SLWeather::instance().state();
    // (visible() counts lying snow too: "off" only once it has melted and dried)
    if (!st.visible()) return "No weather (surfaces dry)";
    // #954: the rates falling now (the bands included) and their class.
    std::string precip;
    for (U32 k = 0; k < 2; ++k)
    {
        const bool snow = k == 1;
        const F32 fall = snow ? st.snowFall : st.rainFall;
        if ((snow ? st.snow : st.rain) <= SLWeather::kEpsilon) continue;
        const SLWeather::EPrecip type = snow ? SLWeather::PRECIP_SNOW : SLWeather::PRECIP_RAIN;
        const std::string rate = llformat(snow ? (fall < 10.f ? "%.2f" : "%.1f") : (fall < 10.f ? "%.1f" : "%.0f"), fall);
        const std::string one = std::string(snow ? "Snow " : "Rain ") + rate + (snow ? " cm/h (" : " mm/h (")
                              + className(snow, (U32)SLWeather::fallClass(type, fall)) + ")";
        precip += (precip.empty() ? "" : ", ") + one;
    }
    if (precip.empty()) precip = "Nothing falling";
    if (st.blowing > 0.05f) precip += ", blowing snow";
    // (one decimal below 10 cm: a slow build-up is visible from its first millimetres)
    const F32 depthCm = st.snowDepth * 100.f;
    // (one line of parts, " · " between them: the classic floater's double spaces collapse in a native text)
    return precip + " \u00b7 Wind " + llformat("%.1f", std::sqrt(st.windMean[0] * st.windMean[0] + st.windMean[1] * st.windMean[1]))
         + " m/s (now " + llformat("%.1f", std::sqrt(st.wind[0] * st.wind[0] + st.wind[1] * st.wind[1])) + ") \u00b7 Wet "
         + percent(st.wetness) + "% \u00b7 Snow cover " + percent(st.snowCover) + "% \u00b7 Depth "
         + (depthCm < 10.f ? llformat("%.1f", depthCm) : llformat("%.0f", depthCm)) + " cm"
         + (st.snowDepthShared ? " (the parcel's)" : "");
}
} // namespace slweatherpanel
