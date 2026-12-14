/**
 * @file slposestudioview.cpp
 * @brief Pose Studio's native windows (#1669): the window frame, the controls' plumbing, the
 *        pointer and keyboard, and their place in the RmlUi host. See slposestudioview.h and
 *        slposewindow.h; the controllers are slposestudiopanel.cpp and slposecreatorpanel.cpp.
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

#include "slposestudioview.h"
#include "slposewindow.h"
#include "slposestudiodocs.h"

#include "llcalc.h"
#include "llfloater.h"
#include "llfloaterreg.h"
#include "llkeyboard.h"
#include "ssnewuikit.h"
#include "llnotificationsutil.h"
#include "ssrmluihost.h"   // ssRmlUiNativeWindowsUsable
#include "llui.h"
#include "llviewercontrol.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <new>
#include <utility>

namespace slpose
{
// ---------------------------------------------------------------------------
// The dial (classic SLPoseDialCtrl's geometry and rules)
// ---------------------------------------------------------------------------

void Dial::geometry(F32& cx, F32& cy, F32& radius)
{
    cx = WIDTH * 0.5f;
    cy = LABEL_SPACE + 2.f;
    radius = llmax(4.f, llmin(WIDTH * 0.5f - 3.f, HEIGHT - cy - 3.f));
}

F32 Dial::valueToAngle(F32 value) const
{
    // min at the left end (pi), max at the right end (0).
    return F_PI * (1.f - (value - mMin) / (mMax - mMin));
}

bool Dial::onHub(F32 x, F32 y) const
{
    // Never on the value label under the centre line.
    if (y <= 1.f + LABEL_HEIGHT)
        return false;
    F32 cx, cy, radius;
    geometry(cx, cy, radius);
    const F32 dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= HUB_RADIUS * HUB_RADIUS;
}

F32 Dial::applySnap(F32 value, F32 lo, F32 hi) const
{
    if (mSnap > 0.f)
        value = mSnap * ll_round(value / mSnap);
    return llclamp(value, lo, hi);
}

void Dial::setRange(F32 lo, F32 hi)
{
    mMin = lo;
    mMax = llmax(lo + 1.f, hi);
}

// ---------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------

namespace
{
Window* sStudio = nullptr;      // process lifetime (never deleted: the native windows and RmlUi hold them)
Window* sCreator = nullptr;

std::string format(F32 value, S32 digits)
{
    return llformat("%.*f", llclamp(digits, 0, 6), value);
}

Rml::ElementFormControlSelect* asSelect(Rml::Element* e)
{
    return dynamic_cast<Rml::ElementFormControlSelect*>(e);
}

Rml::ElementFormControl* asControl(Rml::Element* e)
{
    return dynamic_cast<Rml::ElementFormControl*>(e);
}

bool isFocused(const Rml::Element* e)
{
    Rml::Context* context = e ? e->GetContext() : nullptr;
    return context && context->GetFocusElement() == e;
}

// Markup with the whitespace between a tag's end and the next tag removed (text inside elements kept).
std::string collapseTagSpace(const std::string& rml)
{
    std::string out;
    out.reserve(rml.size());
    for (size_t i = 0; i < rml.size(); ++i)
    {
        out += rml[i];
        if (rml[i] != '>')
            continue;
        size_t j = i + 1;
        while (j < rml.size() && (rml[j] == ' ' || rml[j] == '\n' || rml[j] == '\r' || rml[j] == '\t'))
            ++j;
        if (j < rml.size() && rml[j] == '<')
            i = j - 1;
    }
    return out;
}
}

Window::Window() = default;
Window::~Window() = default;

std::string Window::escape(const std::string& text)
{
    return SSNewUIKit::escapeText(text);
}

Rml::Element* Window::el(const std::string& id) const
{
    return doc ? doc->GetElementById(id) : nullptr;
}

bool Window::isOpen() const
{
    return SSNativeWindows::isOpen(name());
}

const char* Window::rml() const
{
    if (mRml.empty())
    {
        std::string text = markup();
        const std::string tag = "$POSESTYLE";
        if (const size_t at = text.find(tag); at != std::string::npos)
            text.replace(at, tag.size(), kPoseStyle);
        // No whitespace between tags: RmlUi lays a whitespace-only text node out as an item of a flex
        // row (a gap before the first control).
        mRml = collapseTagSpace(text);
    }
    return mRml.c_str();
}

bool Window::bind(Rml::DataModelConstructor&)
{
    return true; // (the frame's title only: the controls are written by id)
}

void Window::wire()
{
    doc->AddEventListener(Rml::EventId::Click, this);
    doc->AddEventListener(Rml::EventId::Dblclick, this);
    doc->AddEventListener(Rml::EventId::Change, this);
    // The numeric fields: - / + around a text field.
    Rml::ElementList nums;
    doc->GetElementsByClassName(nums, "num");
    for (Rml::Element* e : nums)
    {
        const std::string id = e->GetId();
        const std::string label = e->GetAttribute<Rml::String>("label", "");
        std::string inner;
        if (!label.empty())
            inner += "<span class=\"nl\">" + escape(label) + "</span>";
        inner += "<div class=\"psst\" act=\"step\" step=\"-1\">-</div><div class=\"nf field\"><input class=\"bare\" type=\"text\" num=\""
                 + escape(id) + "\"/></div><div class=\"psst\" act=\"step\" step=\"1\">+</div>";
        e->SetInnerRML(inner);
    }
    // A field commits when it is left (as a classic spinner's editor does).
    Rml::ElementList inputs;
    doc->GetElementsByTagName(inputs, "input");
    for (Rml::Element* e : inputs)
        e->AddEventListener(Rml::EventId::Blur, this);
}

bool Window::sync(F64)
{
    if (!doc)
        return false;
    if (doc != mWired)
    {
        // A new document (the first show, a theme switch): wired, and every value written again.
        mWired = doc;
        mTexts.clear();
        mProps.clear();
        mFields.clear();
        mSelected.clear();
        mChoices.clear();
        mRows.clear();
        mRowSel.clear();
        mClasses.clear();
        wire();
        mApplying = true;
        for (auto& [id, n] : mNums)
        {
            setNumEnabled(id, n.enabled);
            setNum(id, n.value);
        }
        loaded();
        mApplying = false;
        mChanged = true;
    }
    refresh();
    return std::exchange(mChanged, false);
}

void Window::closed()
{
    onClosed();
    mChanged = true;
}

bool Window::fieldKey(Rml::Element* f, KEY key, MASK mask)
{
    // Up / Down in a numeric field step it, as in a classic spinner.
    if (f && f->HasAttribute("num") && (key == KEY_UP || key == KEY_DOWN) && !(mask & (MASK_CONTROL | MASK_ALT)))
    {
        stepNum(numOf(f), key == KEY_UP ? 1 : -1);
        return true;
    }
    return false;
}

bool Window::wheel(Rml::Element* hover, S32 clicks, MASK mask)
{
    const std::string id = numOf(hover);
    if (!id.empty())
    {
        // as a classic spinner: one step per click, wheel up is up
        for (S32 i = 0; i < llabs(clicks); ++i)
            stepNum(id, clicks < 0 ? 1 : -1);
        return true;
    }
    return wheelControl(hover, clicks, mask);
}

// ---- events ----

std::string Window::numOf(Rml::Element* e)
{
    for (; e; e = e->GetParentNode())
        if (e->IsClassSet("num"))
            return e->GetId();
    return std::string();
}

S32 Window::rowOf(Rml::Element* e, std::string& list)
{
    for (; e; e = e->GetParentNode())
        if (e->GetAttribute<Rml::String>("act", "") == "row")
        {
            list = e->GetAttribute<Rml::String>("list", "");
            return e->GetAttribute<int>("idx", -1);
        }
    return -1;
}

void Window::ProcessEvent(Rml::Event& event)
{
    Rml::Element* target = event.GetTargetElement();
    const Rml::EventId id = event.GetId();
    if (id == Rml::EventId::Blur)
    {
        if (target && target->HasAttribute("num"))
            commitField(target);
        return;
    }
    if (id == Rml::EventId::Change)
    {
        if (mApplying || !target)
            return;
        if (Rml::ElementFormControlSelect* select = asSelect(target))
        {
            const std::string sid = select->GetId();
            mSelected[sid] = select->GetValue();
            choice(sid, select->GetValue());
            mChanged = true;
        }
        return;
    }
    if (id != Rml::EventId::Click && id != Rml::EventId::Dblclick)
        return;
    const bool dbl = id == Rml::EventId::Dblclick;
    for (Rml::Element* e = target; e && e != doc; e = e->GetParentNode())
    {
        const std::string act = e->GetAttribute<Rml::String>("act", "");
        if (act.empty())
            continue;
        if (act == "row")
        {
            action(act, e, dbl);
        }
        else if (dbl)
        {
            // (the second click already came as a click: a double click acts twice, as on a classic button)
        }
        else if (act == "step")
        {
            stepNum(numOf(e), e->GetAttribute<int>("step", 1));
        }
        else if (e->IsClassSet("off"))
        {
            // greyed: nothing
        }
        else if (act == "tg")
        {
            toggled(e->GetId(), !e->IsClassSet("on"));
        }
        else
        {
            action(act, e, false);
        }
        mChanged = true;
        return;
    }
}

void Window::commitField(Rml::Element* field)
{
    const std::string id = field ? field->GetAttribute<Rml::String>("num", "") : std::string();
    auto it = mNums.find(id);
    if (it == mNums.end())
        return;
    Num& n = it->second;
    Rml::ElementFormControl* control = asControl(field);
    const std::string text = control ? control->GetValue() : std::string();
    F32 value = 0.f;
    // (as a classic spinner: an expression is evaluated, a bad one puts the value back)
    if (n.enabled && !text.empty() && LLCalc::getInstance()->evalString(text, value) && std::isfinite(value))
    {
        value = llclamp(value, n.lo, n.hi);
        n.value = value;
        number(id, value);
    }
    mApplying = true;
    if (control)
        control->SetValue(format(n.value, n.digits));
    mApplying = false;
    mChanged = true;
}

void Window::stepNum(const std::string& id, S32 dir)
{
    auto it = mNums.find(id);
    if (it == mNums.end() || !it->second.enabled || dir == 0)
        return;
    Num& n = it->second;
    // From what the field shows (a value typed but not committed yet steps from there).
    F32 current = n.value;
    Rml::ElementList inputs;
    if (Rml::Element* box = el(id))
        box->GetElementsByTagName(inputs, "input");
    if (!inputs.empty())
        if (Rml::ElementFormControl* control = asControl(inputs.front()))
        {
            F32 typed = 0.f;
            if (LLCalc::getInstance()->evalString(control->GetValue(), typed) && std::isfinite(typed))
                current = typed;
        }
    F32 value = current + (F32)dir * n.inc;
    const F32 scale = powf(10.f, (F32)llclamp(n.digits, 0, 6));
    value = ll_round(value * scale) / scale;
    value = llclamp(value, n.lo, n.hi);
    n.value = value;
    number(id, value);
    mApplying = true;
    if (!inputs.empty())
        if (Rml::ElementFormControl* control = asControl(inputs.front()))
            control->SetValue(format(n.value, n.digits));
    mApplying = false;
    mChanged = true;
}

// ---- writing the controls ----

void Window::setText(const std::string& id, const std::string& text)
{
    auto it = mTexts.find(id);
    if (it != mTexts.end() && it->second == text)
        return;
    Rml::Element* e = el(id);
    if (!e)
        return;
    mTexts[id] = text;
    e->SetInnerRML(escape(text));
    mChanged = true;
}

void Window::setClass(const std::string& id, const std::string& cls, bool on)
{
    const std::string key = id + " " + cls;
    auto it = mClasses.find(key);
    if (it != mClasses.end() && it->second == on)
        return;
    Rml::Element* e = el(id);
    if (!e)
        return;
    mClasses[key] = on;
    e->SetClass(cls, on);
    mChanged = true;
}

void Window::setProperty(const std::string& id, const std::string& property, const std::string& value)
{
    const std::string key = id + " " + property;
    auto it = mProps.find(key);
    if (it != mProps.end() && it->second == value)
        return;
    Rml::Element* e = el(id);
    if (!e)
        return;
    mProps[key] = value;
    e->SetProperty(property, value);
    mChanged = true;
}

void Window::setChoices(const std::string& id, const Choices& choices)
{
    auto it = mChoices.find(id);
    if (it != mChoices.end() && it->second == choices)
        return;
    Rml::ElementFormControlSelect* select = asSelect(el(id));
    if (!select || select->IsSelectBoxVisible())
        return; // (an open list is not yanked away: next frame)
    mApplying = true;
    select->RemoveAll();
    for (const auto& [value, label] : choices)
        select->Add(escape(label), value);
    mApplying = false;
    mChoices[id] = choices;
    mSelected.erase(id);
    mChanged = true;
}

void Window::selectValue(const std::string& id, const std::string& value)
{
    Rml::ElementFormControlSelect* select = asSelect(el(id));
    if (!select || select->IsSelectBoxVisible())
        return;
    auto it = mSelected.find(id);
    if (it != mSelected.end() && it->second == value && select->GetValue() == value)
        return;
    S32 index = -1;
    for (S32 i = 0, n = select->GetNumOptions(); i < n; ++i)
        if (Rml::Element* option = select->GetOption(i); option && option->GetAttribute<Rml::String>("value", "") == value)
        {
            index = i;
            break;
        }
    mApplying = true;
    if (index >= 0)
        select->SetSelection(index);
    mApplying = false;
    mSelected[id] = value;
    mChanged = true;
}

std::string Window::selectedValue(const std::string& id) const
{
    Rml::ElementFormControlSelect* select = asSelect(el(id));
    return select ? select->GetValue() : std::string();
}

void Window::defineNum(const std::string& id, F32 lo, F32 hi, F32 inc, S32 digits, F32 value)
{
    Num& n = mNums[id];
    n.lo = lo;
    n.hi = hi;
    n.inc = inc;
    n.digits = digits;
    n.value = value;
    setNum(id, value);
}

Num& Window::num(const std::string& id)
{
    return mNums[id];
}

void Window::setNum(const std::string& id, F32 value)
{
    Num& n = mNums[id];
    n.value = value;
    Rml::ElementList inputs;
    if (Rml::Element* box = el(id))
        box->GetElementsByTagName(inputs, "input");
    if (inputs.empty() || isFocused(inputs.front()))
        return; // being typed in: the field keeps what is typed (as a classic spinner)
    const std::string text = format(value, n.digits);
    std::string& shown = mFields[id];
    if (shown == text)
        return;
    shown = text;
    if (Rml::ElementFormControl* control = asControl(inputs.front()))
    {
        const bool applying = mApplying;
        mApplying = true;
        control->SetValue(text);
        mApplying = applying;
    }
    mChanged = true;
}

void Window::setNumRange(const std::string& id, F32 lo, F32 hi)
{
    Num& n = mNums[id];
    n.lo = lo;
    n.hi = hi;
}

void Window::setNumIncrement(const std::string& id, F32 inc)
{
    mNums[id].inc = inc;
}

void Window::setNumEnabled(const std::string& id, bool on)
{
    Num& n = mNums[id];
    if (n.enabled == on && mClasses.count(id + " off"))
        return;
    n.enabled = on;
    setClass(id, "off", !on);
    Rml::ElementList inputs;
    if (Rml::Element* box = el(id))
        box->GetElementsByTagName(inputs, "input");
    if (!inputs.empty())
    {
        if (on)
            inputs.front()->RemoveAttribute("disabled");
        else
        {
            if (isFocused(inputs.front()))
                inputs.front()->Blur();
            inputs.front()->SetAttribute("disabled", "");
        }
    }
}

void Window::setField(const std::string& id, const std::string& text)
{
    Rml::Element* e = el(id);
    Rml::ElementFormControl* control = asControl(e);
    if (!control || isFocused(e))
        return;
    if (control->GetValue() == text)
        return;
    mApplying = true;
    control->SetValue(text);
    mApplying = false;
    mChanged = true;
}

std::string Window::field(const std::string& id) const
{
    Rml::ElementFormControl* control = asControl(el(id));
    return control ? control->GetValue() : std::string();
}

void Window::setRows(const std::string& id, const std::vector<std::string>& rows, const std::vector<S32>& selected)
{
    auto r = mRows.find(id);
    auto s = mRowSel.find(id);
    if (r != mRows.end() && r->second == rows && s != mRowSel.end() && s->second == selected)
        return;
    Rml::Element* e = el(id);
    if (!e)
        return;
    std::string inner;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const bool sel = std::find(selected.begin(), selected.end(), (S32)i) != selected.end();
        inner += llformat("<div class=\"prw%s\" act=\"row\" list=\"%s\" idx=\"%d\">", sel ? " sel" : "", escape(id).c_str(), (S32)i);
        inner += rows[i];
        inner += "</div>";
    }
    e->SetInnerRML(inner);
    mRows[id] = rows;
    mRowSel[id] = selected;
    mChanged = true;
}

bool Window::localUp(Rml::Element* e, F32 x, F32 y, F32& lx, F32& ly) const
{
    if (!e)
        return false;
    const Rml::Context* context = e->GetContext();
    const F32 dp = llmax(0.01f, context ? context->GetDensityIndependentPixelRatio() : 1.f);
    const F32 left = e->GetAbsoluteLeft(), top = e->GetAbsoluteTop();
    const F32 w = e->GetOffsetWidth(), h = e->GetOffsetHeight();
    lx = (x - left) / dp;
    ly = (top + h - y) / dp;
    return x >= left && x <= left + w && y >= top && y <= top + h;
}

// ---------------------------------------------------------------------------
// The windows
// ---------------------------------------------------------------------------

Window* studioWindow()
{
    if (!sStudio)
        sStudio = makeStudio().release();
    return sStudio;
}

Window* creatorWindow()
{
    if (!sCreator)
        sCreator = makeCreator().release();
    return sCreator;
}

void openWindow(const char* name)
{
    SLPoseStudioView::open(name);
}
} // namespace slpose

// ---------------------------------------------------------------------------
// SLPoseStudioView
// ---------------------------------------------------------------------------

void SLPoseStudioView::registerWindows()
{
    SSNativeWindows::add(slpose::studioWindow());
    SSNativeWindows::add(slpose::creatorWindow());
    for (const char* name : { STUDIO, CREATOR })
    {
        LLFloaterReg::NativeWindow window;
        const std::string n(name);
        window.open = [n](const LLSD& key, bool toggle_it)
        {
            if (toggle_it)
                toggle(n, key);
            else
                open(n, key);
        };
        window.close = [n]() { close(n); };
        window.visible = [n]() { return isOpen(n); };
        LLFloaterReg::addNativeWindow(n, std::move(window));
    }
}

void SLPoseStudioView::open(const std::string& name, const LLSD&)
{
    if (!SSNativeWindows::has(name))
        return;
    if (!SSNativeWindows::isOpen(name) && !ssRmlUiNativeWindowsUsable())
    {
        LLSD args;
        args["MESSAGE"] = (name == STUDIO ? std::string("Pose Studio") : std::string("Pose Creator"))
                          + " needs the Vulkan interface layer (RmlUi), which isn't running.";
        LLNotificationsUtil::add("SystemMessageTip", args);
        return;
    }
    SSNativeWindows::open(name);
}

void SLPoseStudioView::toggle(const std::string& name, const LLSD& key)
{
    // open behind another native window: raised; open in front: closed; closed: opened
    if (!SSNativeWindows::isOpen(name))
        open(name, key);
    else
        SSNativeWindows::toggle(name);
}

void SLPoseStudioView::close(const std::string& name)
{
    SSNativeWindows::close(name);
}

bool SLPoseStudioView::isOpen(const std::string& name)
{
    return SSNativeWindows::isOpen(name);
}

bool SLPoseStudioView::studioOpen()
{
    return SSNativeWindows::isOpen(STUDIO);
}

void SLPoseStudioView::selectBone(const std::string& joint_name)
{
    if (studioOpen())
        slpose::studioSelectBone(slpose::sStudio, joint_name);
}
