/**
 * @file slweatherview.cpp
 * @brief The Weather window on the new interface kit (#783, #1669): see slweatherview.h.
 *
 * One document (slweatherdoc.h), data model "weather". Every control is a setting: the toggles and the
 * sliders read it (so a change made anywhere else shows) and write it; the rate, the parcel depth and
 * the parcel rate are typed fields with steps (a field being typed in is left alone); the status lines,
 * the preset ladder, water effects and the parcel export come from slweatherpanel.h.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * (LGPL v2.1, see slweatherview.h)
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slweatherview.h"

#include "llnotificationsutil.h"
#include "ssrmluihost.h"
#include "lltimer.h"
#include "llviewercontrol.h"
#include "ssnativewindows.h"
#include "slweatherdoc.h"
#include "slweatherpanel.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
constexpr F64 kRefreshSeconds = 0.25;   // the status lines and the settings changed elsewhere (as the classic floater)

// The switches: their data variable and setting. 0 is the master switch (saved at once); the rest are
// greyed while it is off, and the last one also while the depth is not shared.
struct ToggleDef
{
    const char* var;
    const char* setting;
};
constexpr ToggleDef kToggles[] = {
    {"tg_master", "WeatherMasterEnabled"},
    {"tg_local", "WeatherEnabled"},
    {"tg_wet", "WeatherWetSurfaces"},
    {"tg_runoff", "RenderVKWeatherRunoff"},
    {"tg_snowCoat", "WeatherSnowCoating"},
    {"tg_shelter", "RenderVKWeatherAvatarShelter"},
    {"tg_audio", "WeatherAudio"},
    {"tg_allowRegion", "WeatherAllowRegion"},
    {"tg_fromEnv", "WeatherFromEnvironment"},
    {"tg_snowShare", "WeatherParcelSnowShare"},
    {"tg_rateFromFall", "WeatherParcelSnowRateFromFall"},
};
constexpr size_t kToggleCount = sizeof(kToggles) / sizeof(kToggles[0]);
constexpr size_t kMasterToggle = 0, kRateFromFallToggle = 10;

// The sliders (greyed while the weather is off): "sl_<name>" the value, "tx_<name>" its text, "r_<name>" the
// input; the range, the step and the decimals of the classic slider. (scripts/ui/settings_round3_ranges.py
// reads the ranges and steps for Settings > Debug, as it read them from the classic floater's XUI.)
struct SliderDef
{
    const char* name;
    const char* setting;
    F32 lo, hi, step;
    S32 digits;
};
constexpr SliderDef kSliders[] = {
    {"intensity", "WeatherIntensity", 0.f, 1.f, 0.05f, 2},
    {"fallVar", "WeatherPrecipVariation", 0.f, 1.f, 0.05f, 2},
    {"windDir", "WeatherWindDirection", 0.f, 360.f, 5.f, 0},
    {"windSpeed", "WeatherWindSpeed", 0.f, 20.f, 0.5f, 1},
    {"windVar", "WeatherWindVariation", 0.f, 1.f, 0.05f, 2},
    {"windDirVar", "WeatherWindDirVariation", 0.f, 180.f, 5.f, 0},
    {"windGust", "WeatherWindGustiness", 0.f, 1.f, 0.05f, 2},
    {"transition", "WeatherTransitionSeconds", 0.f, 120.f, 1.f, 0},
    {"storm", "WeatherStorm", 0.f, 1.f, 0.05f, 2},
    {"snowMax", "WeatherSnowMaxDepth", 0.f, 10.f, 0.05f, 2},
    {"audioVol", "WeatherAudioVolume", 0.f, 1.f, 0.05f, 2},
    {"waterVol", "WaterAudioVolume", 0.f, 1.f, 0.05f, 2},
};
constexpr size_t kSliderCount = sizeof(kSliders) / sizeof(kSliders[0]);
constexpr size_t kIntensitySlider = 0;

// The typed fields (the classic spinners): the precipitation rate, the parcel's snow depth and rate.
enum Field
{
    FIELD_FALL = 0,
    FIELD_DEPTH = 1,
    FIELD_RATE = 2,
    FIELD_COUNT
};
const char* const kFieldIds[FIELD_COUNT] = {"fallField", "depthField", "rateField"};
// The parcel fields' range and step (the classic spinners'; settings_round3_ranges.py reads them too). The rate
// field's follow the precipitation type (slweatherpanel.h).
struct RangeDef
{
    const char* setting;
    F32 lo, hi, step;
};
constexpr RangeDef kFieldRanges[] = {
    {"WeatherParcelSnowDepth", 0.f, 10.f, 0.05f},
    {"WeatherParcelSnowRate", -100.f, 100.f, 0.05f},
};

F32 fieldValue(int f)
{
    switch (f)
    {
    case FIELD_FALL: return slweatherpanel::localFall();
    case FIELD_DEPTH: return gSavedSettings.getF32("WeatherParcelSnowDepth");
    default: return gSavedSettings.getF32("WeatherParcelSnowRate");
    }
}
F32 fieldStep(int f)
{
    return f == FIELD_FALL ? slweatherpanel::fallStep() : kFieldRanges[f - 1].step;
}
S32 fieldDigits(int f)
{
    return f == FIELD_FALL ? slweatherpanel::fallDigits() : f == FIELD_DEPTH ? 2 : 3;
}
std::string fieldText(int f)
{
    return f == FIELD_FALL ? slweatherpanel::fallText(fieldValue(f)) : llformat("%.*f", (int)fieldDigits(f), fieldValue(f));
}
bool fieldEnabled(int f)
{
    return f == FIELD_FALL ? slweatherpanel::masterOn() : f == FIELD_DEPTH ? slweatherpanel::snowShareOn() : slweatherpanel::snowRateEditable();
}
// Clamped to the spinner's range, as the classic spinner did.
void setField(int f, F32 v)
{
    if (!std::isfinite(v)) return;
    switch (f)
    {
    case FIELD_FALL: slweatherpanel::setFall(v); break;
    default: gSavedSettings.setF32(kFieldRanges[f - 1].setting, llclamp(v, kFieldRanges[f - 1].lo, kFieldRanges[f - 1].hi)); break;
    }
}

class WeatherWindow final : public SSNativeWindow
{
public:
    const char* name() const override { return SLWeatherView::kName; }
    const char* title() const override { return "Weather"; }
    const char* rml() const override { return kWeatherRml; }
    const char* model() const override { return "weather"; }
    float defaultWidth() const override { return 380.f; }
    float defaultHeight() const override { return 720.f; }
    float minWidth() const override { return 335.f; }
    float minHeight() const override { return 300.f; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        for (size_t i = 0; i < kToggleCount; ++i) m.Bind(kToggles[i].var, &mToggle[i]);
        for (size_t i = 0; i < kSliderCount; ++i)
        {
            m.Bind(std::string("sl_") + kSliders[i].name, &mSlider[i]);
            m.Bind(std::string("tx_") + kSliders[i].name, &mSliderText[i]);
        }
        m.RegisterArray<std::vector<std::string>>();
        m.Bind("presets", &mPresets);
        m.Bind("preset", &mPreset);
        m.Bind("master", &mMaster);
        m.Bind("snow", &mSnow);
        m.Bind("waterFx", &mWaterFx);
        m.Bind("shareOn", &mShareOn);
        m.Bind("rateOn", &mRateOn);
        m.Bind("exportOn", &mExport.exportOn);
        m.Bind("clearOn", &mExport.clearOn);
        m.Bind("exportTip", &mExport.exportTip);
        m.Bind("clearTip", &mExport.clearTip);
        m.Bind("masterNote", &mMasterNote);
        m.Bind("fallUnit", &mFallUnit);
        m.Bind("region", &mRegion);
        m.Bind("since", &mSince);
        m.Bind("status", &mStatus);
        m.BindEventCallback("flip", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            { if (!args.empty()) flip(args[0].Get<int>()); });
        m.BindEventCallback("flipWater", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                slweatherpanel::setWaterEffects(!slweatherpanel::waterEffectsOn());
                                refreshNow();
                            });
        m.BindEventCallback("setType", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (args.empty() || !slweatherpanel::masterOn()) return;
                                gSavedSettings.setU32("WeatherType", args[0].Get<int>() == 1 ? 1u : 0u);
                                refreshNow();
                            });
        m.BindEventCallback("step", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (args.size() < 2) return;
                                const int f = args[0].Get<int>();
                                if (f < 0 || f >= FIELD_COUNT || !fieldEnabled(f)) return;
                                setField(f, fieldValue(f) + (F32)args[1].Get<int>() * fieldStep(f));
                                refreshNow();
                            });
        m.BindEventCallback("pickPreset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                if (args.empty() || !slweatherpanel::masterOn()) return;
                                slweatherpanel::pickPreset(args[0].Get<int>());
                                refreshNow();
                            });
        m.BindEventCallback("stamp", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!slweatherpanel::snowShareOn()) return;
                                slweatherpanel::stampNow();
                                refreshNow();
                            });
        m.BindEventCallback("exportParcel", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                            {
                                const bool clear = !args.empty() && args[0].Get<int>() == 1;
                                refreshNow();   // (the rights and the parcel as they are now)
                                if (clear ? !mExport.clearOn : !mExport.exportOn) return;
                                slweatherpanel::exportParcel(clear);
                            });
        mSeen.fill(-1e30f);
        mRead.fill(-1e30f);
        mPrimed = false;
        mDisabled.fill(-1);
        mFieldShown.fill(std::string("\x01"));
        mNext = 0.0;
        return true;
    }

    bool sync(F64 now) override
    {
        if (!mPrimed)
        {
            refresh(now);   // (the values first: nothing below is taken for a move before they are shown)
            mPrimed = true;
        }
        // A slider the person moved: its setting now (every frame, so the weather follows the drag). Only a
        // value changed while the pointer worked the window is the person's; one the slider changed itself
        // (a setting outside its range or between its steps, shown at the nearest) writes nothing.
        const U32 serial = SSNativeWindows::inputSerial();
        const bool person = serial != mInputSerial;
        mInputSerial = serial;
        for (size_t i = 0; i < kSliderCount; ++i)
        {
            if (mSlider[i] == mSeen[i]) continue;
            mSeen[i] = mSlider[i];
            if (!person || !slweatherpanel::masterOn()) continue;
            const F32 v = llclamp(mSlider[i], kSliders[i].lo, kSliders[i].hi);
            gSavedSettings.setF32(kSliders[i].setting, v);
            mRead[i] = v;
            setText(i, v);
            if (i == kIntensitySlider) slweatherpanel::intensityMoved();   // the rate follows the intensity again
            mNext = 0.0;
        }
        if (now >= mNext) refresh(now);
        // A field typing: its caret blinks.
        if (typing()) changed();
        return false;   // (dirty() and changed() report the changes)
    }

    void fieldDone(Rml::Element* field) override
    {
        const int f = fieldOf(field);
        if (f < 0) return;
        auto* input = dynamic_cast<Rml::ElementFormControl*>(field);
        if (input && fieldEnabled(f))
        {
            std::string text = input->GetValue();
            LLStringUtil::trim(text);
            char* end = nullptr;
            const double v = text.empty() ? NAN : std::strtod(text.c_str(), &end);
            if (end && *end == '\0' && std::isfinite(v)) setField(f, (F32)v);   // (not a number: back to the value)
        }
        mFieldShown[(size_t)f] = "\x01";   // shown again from the setting
        refreshNow();
    }

    void opened() override { mNext = 0.0; }

private:
    void refreshNow()
    {
        mNext = 0.0;
        refresh(LLTimer::getTotalSeconds());
    }

    int fieldOf(const Rml::Element* e) const
    {
        if (!e) return -1;
        for (int f = 0; f < FIELD_COUNT; ++f)
            if (e->GetId() == kFieldIds[f]) return f;
        return -1;
    }
    bool typing() const
    {
        if (!doc) return false;
        for (int f = 0; f < FIELD_COUNT; ++f)
            if (Rml::Element* e = doc->GetElementById(kFieldIds[f]); e && e->IsPseudoClassSet("focus")) return true;
        return false;
    }

    void flip(int i)
    {
        if (i < 0 || i >= (int)kToggleCount) return;
        if (i != (int)kMasterToggle && !slweatherpanel::masterOn()) return;
        if (i == (int)kRateFromFallToggle && !slweatherpanel::snowShareOn()) return;
        gSavedSettings.setBOOL(kToggles[i].setting, !gSavedSettings.getBOOL(kToggles[i].setting));
        if (i == (int)kMasterToggle) slweatherpanel::masterChanged();
        refreshNow();
    }

    void setText(size_t i, F32 v)
    {
        const std::string t = llformat("%.*f", (int)kSliders[i].digits, v);
        if (t == mSliderText[i]) return;
        mSliderText[i] = t;
        dirty((std::string("tx_") + kSliders[i].name).c_str());
    }

    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value) return;
        field = value;
        dirty(variable);
    }

    // An input greyed or not (RmlUi's disabled attribute: no drag, no typing), only on a change.
    void setDisabled(size_t slot, const char* id, bool off)
    {
        if (!doc || mDisabled[slot] == (off ? 1 : 0)) return;
        Rml::Element* e = doc->GetElementById(id);
        if (!e) return;
        mDisabled[slot] = off ? 1 : 0;
        if (off) e->SetAttribute("disabled", Rml::String());
        else e->RemoveAttribute("disabled");
        changed();
    }

    void refresh(F64 now)
    {
        mNext = now + kRefreshSeconds;
        const bool master = slweatherpanel::masterOn();
        set(mMaster, master, "master");
        set(mMasterNote, slweatherpanel::masterNote(), "masterNote");
        for (size_t i = 0; i < kToggleCount; ++i) set(mToggle[i], (bool)gSavedSettings.getBOOL(kToggles[i].setting), kToggles[i].var);
        for (size_t i = 0; i < kSliderCount; ++i)
        {
            // (a change made anywhere else shows; the slider shows it within its range, as the classic one)
            const F32 v = llclamp(gSavedSettings.getF32(kSliders[i].setting), kSliders[i].lo, kSliders[i].hi);
            if (v != mRead[i])
            {
                mRead[i] = mSeen[i] = mSlider[i] = v;
                dirty((std::string("sl_") + kSliders[i].name).c_str());
            }
            setText(i, v);
            setDisabled(i, (std::string("r_") + kSliders[i].name).c_str(), !master);
        }
        const bool snow = slweatherpanel::snowSelected();
        set(mSnow, snow, "snow");
        set(mFallUnit, slweatherpanel::fallUnit(), "fallUnit");
        std::vector<std::string> presets;
        for (S32 k = 0; k < 4; ++k) presets.push_back(slweatherpanel::presetLabel(k));
        set(mPresets, presets, "presets");
        set(mPreset, (int)slweatherpanel::presetIndex(), "preset");
        set(mWaterFx, slweatherpanel::waterEffectsOn(), "waterFx");
        set(mShareOn, slweatherpanel::snowShareOn(), "shareOn");
        set(mRateOn, slweatherpanel::snowRateEditable(), "rateOn");
        const slweatherpanel::ExportState ex = slweatherpanel::exportState();
        if (!(ex == mExport))
        {
            mExport = ex;
            dirty("exportOn");
            dirty("clearOn");
            dirty("exportTip");
            dirty("clearTip");
        }
        set(mRegion, slweatherpanel::regionText(), "region");
        set(mSince, slweatherpanel::sinceText(), "since");
        set(mStatus, slweatherpanel::statusText(), "status");
        // The typed fields: their value from the setting, except one being typed in (left alone).
        for (int f = 0; f < FIELD_COUNT; ++f)
        {
            setDisabled(kSliderCount + (size_t)f, kFieldIds[f], !fieldEnabled(f));
            Rml::Element* e = doc ? doc->GetElementById(kFieldIds[f]) : nullptr;
            auto* input = dynamic_cast<Rml::ElementFormControl*>(e);
            if (!input || e->IsPseudoClassSet("focus")) continue;
            const std::string text = fieldText(f);
            if (text == mFieldShown[(size_t)f]) continue;
            mFieldShown[(size_t)f] = text;
            input->SetValue(text);
            changed();
        }
    }

    std::array<bool, kToggleCount> mToggle{};
    std::array<F32, kSliderCount> mSlider{};
    std::array<F32, kSliderCount> mSeen{};   // the slider's value as last seen here
    std::array<F32, kSliderCount> mRead{};   // its setting as last shown on it
    std::array<std::string, kSliderCount> mSliderText{};
    std::array<int, kSliderCount + FIELD_COUNT> mDisabled{};
    std::array<std::string, FIELD_COUNT> mFieldShown{};
    std::vector<std::string> mPresets;
    int mPreset = 0;
    bool mMaster = true, mSnow = false, mWaterFx = false, mShareOn = false, mRateOn = false;
    slweatherpanel::ExportState mExport;
    std::string mMasterNote, mFallUnit, mRegion, mSince, mStatus;
    F64 mNext = 0.0;
    bool mPrimed = false;
    U32 mInputSerial = 0;
};

WeatherWindow& window()
{
    static WeatherWindow w;
    static const bool added = (SSNativeWindows::add(&w), true);
    (void)added;
    return w;
}
} // namespace

void SLWeatherView::open()
{
    window();
    if (!ssRmlUiNativeWindowsUsable())
    {
        LLSD args;
        args["MESSAGE"] = "The Weather window needs the Vulkan interface layer (RmlUi), which isn't running.";
        LLNotificationsUtil::add("SystemMessageTip", args);
        return;
    }
    SSNativeWindows::open(kName);
}

void SLWeatherView::close()
{
    window();
    SSNativeWindows::close(kName);
}

void SLWeatherView::toggle()
{
    if (!isOpen()) open();                 // (says so when it cannot show)
    else SSNativeWindows::toggle(kName);   // open behind another: raised; else closed
}

bool SLWeatherView::isOpen()
{
    window();
    return SSNativeWindows::isOpen(kName);
}
