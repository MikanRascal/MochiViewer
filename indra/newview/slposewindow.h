/**
 * @file slposewindow.h
 * @brief Pose Studio's native windows (#1669): what both of them (Pose Studio, slposestudiopanel.cpp;
 *        Pose Creator, slposecreatorpanel.cpp) add to a native-only window (ssnativewindows.h): their
 *        controls' plumbing. Internal to the native Pose Studio; the rest of the viewer sees
 *        slposestudioview.h.
 *
 * The frame, the geometry (moved, resized, kept on the floater area, the classic floater's rect
 * control), the pointer and the keyboard routing and the document's life are ssnativewindows'. Here:
 * controls are addressed by element id (the classic XUI names); a controller writes them with the
 * setters below, which skip unchanged values and never overwrite a field that is being typed in (as
 * a classic spinner leaves its focused editor alone). Input arrives as action() (a click on an
 * element carrying an "act" attribute), choice() (a select changed), toggled() (a switch), number()
 * (a numeric field committed: Enter, leaving it, its - / +, Up / Down in it or the wheel) and the
 * pointer hooks for the custom controls (the figure, the dials).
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

#ifndef SL_POSEWINDOW_H
#define SL_POSEWINDOW_H

#include "indra_constants.h"
#include "llsd.h"
#include "stdtypes.h"

#include "ssnativewindows.h"

#include <RmlUi/Core/EventListener.h>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Rml
{
class Context;
class Element;
class ElementDocument;
class Event;
}

namespace slpose
{
// The numeric fields (the classic spinners): range, step and decimals; the value as last set or
// committed (what the classic getValue() returned).
struct Num
{
    F32 lo = 0.f, hi = 1.f, inc = 1.f;
    S32 digits = 1;
    F32 value = 0.f;
    bool enabled = true;
};

// One choice of a select (value, label).
using Choices = std::vector<std::pair<std::string, std::string>>;

// The OP Pose HUD dial (classic SLPoseDialCtrl, #1459), on its own: min at the left end, max at the
// right, zero marked. A press grabs it and the value moves by the turn from there (a tenth as fast
// with Shift); a value past an end is kept; the press signal fires first; commits while dragging,
// the release once after a change; the small centre hub resets to zero; the wheel nudges by one
// snap step. Geometry in dp, y up from the dial's bottom (the classic control's frame).
struct Dial
{
    static constexpr F32 WIDTH = 94.f, HEIGHT = 70.f;
    static constexpr F32 LABEL_SPACE = 16.f;     // below the ring's centre line: label + value
    static constexpr F32 HUB_RADIUS = 5.f;       // a click this near the centre dot resets to zero
    static constexpr F32 DRAG_DEAD_RADIUS = 6.f; // nearer the centre the pointer angle is noise
    static constexpr F32 LABEL_HEIGHT = 14.f;    // the value label's line (never the hub's)
    static constexpr F32 RING = 7.f;             // ring thickness

    F32 mMin = -180.f, mMax = 180.f, mValue = 0.f, mSnap = 0.f;
    bool mDragging = false, mMoved = false, mChanged = false, mHasAngle = false, mEnabled = true;
    F32 mLastAngle = 0.f, mDragValue = 0.f, mDragLo = 0.f, mDragHi = 0.f;
    F32 mPressX = 0.f, mPressY = 0.f;
    std::string mLabel;

    static void geometry(F32& cx, F32& cy, F32& radius);
    F32 valueToAngle(F32 value) const;
    bool onHub(F32 x, F32 y) const;
    F32 applySnap(F32 value, F32 lo, F32 hi) const;
    void setValue(F32 value) { mValue = value; } // not clamped (#1459)
    void setRange(F32 lo, F32 hi);
};

class Window : public SSNativeWindow, public Rml::EventListener
{
public:
    Window();
    ~Window() override;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // ---- what a window is (name, title, model, sizes: SSNativeWindow's) ----
    virtual std::string markup() const = 0;  // the RML document ($POSESTYLE: the shared style)

    // ---- the controller (LLFloater's postBuild / onOpen / onClose / draw) ----
    // The document was (re)loaded (first show, a theme switch): fill its choices; every value is
    // written again by refresh.
    virtual void loaded() = 0;
    virtual void onOpened() = 0;
    virtual void onClosed() = 0;
    // Every frame while shown (the classic draw()).
    virtual void refresh() = 0;
    virtual void action(const std::string& act, Rml::Element* element, bool double_click) = 0;
    virtual void choice(const std::string& id, const std::string& value) = 0;
    virtual void toggled(const std::string& id, bool on) = 0;
    virtual void number(const std::string& id, F32 value) = 0;
    // The wheel over a custom control (not a numeric field): true when taken.
    virtual bool wheelControl(Rml::Element* hover, S32 clicks, MASK mask) { return false; }

    // ---- SSNativeWindow ----
    const char* rml() const override;
    bool bind(Rml::DataModelConstructor& m) override;
    bool sync(F64 now) override;
    bool fieldKey(Rml::Element* field, KEY key, MASK mask) override;
    bool wheel(Rml::Element* hover, S32 clicks, MASK mask) override;
    void opened() override { onOpened(); }
    void closed() override;

    bool isOpen() const;

    // ---- RmlUi events (click, dblclick, change on the document; blur on its fields) ----
    void ProcessEvent(Rml::Event& event) override;
    // A numeric field typed in: commit its text (Enter or leaving it).
    void commitField(Rml::Element* field);
    // A step of a numeric field (its - / +, Up / Down in it, the wheel over it).
    void stepNum(const std::string& id, S32 dir);
    // The element under the pointer belongs to a numeric field: its id ("" none).
    static std::string numOf(Rml::Element* e);
    // A row of a list under the pointer: list id and row index (-1 none).
    static S32 rowOf(Rml::Element* e, std::string& list);

    // ---- writing the controls (no-ops while unchanged; the document is marked changed) ----
    Rml::Element* el(const std::string& id) const;
    void setText(const std::string& id, const std::string& text);
    void setClass(const std::string& id, const std::string& cls, bool on);
    void setEnabled(const std::string& id, bool on) { setClass(id, "off", !on); }
    void setVisible(const std::string& id, bool on) { setClass(id, "hid", !on); }
    void setToggle(const std::string& id, bool on) { setClass(id, "on", on); }
    void setProperty(const std::string& id, const std::string& property, const std::string& value);
    // A select's choices (rebuilt only when they changed; never while its list is open) and its value.
    void setChoices(const std::string& id, const Choices& choices);
    void selectValue(const std::string& id, const std::string& value);
    std::string selectedValue(const std::string& id) const;
    // A numeric field: its spec (once, at load), range changes, value (shown unless typed in).
    void defineNum(const std::string& id, F32 lo, F32 hi, F32 inc, S32 digits, F32 value);
    Num& num(const std::string& id);
    void setNum(const std::string& id, F32 value);
    void setNumRange(const std::string& id, F32 lo, F32 hi);
    void setNumIncrement(const std::string& id, F32 inc);
    void setNumEnabled(const std::string& id, bool on);
    // A text field's text (not while typed in) and what it holds.
    void setField(const std::string& id, const std::string& text);
    std::string field(const std::string& id) const;
    // Rows of a list: each row's inner RML (escaped by the caller), the selected rows marked.
    void setRows(const std::string& id, const std::vector<std::string>& rows, const std::vector<S32>& selected);
    void markChanged() { mChanged = true; }

    static std::string escape(const std::string& text);
    // A point in window pixels in an element's box, in dp, y up from its bottom (the classic
    // controls' frame). True when inside it.
    bool localUp(Rml::Element* e, F32 x, F32 y, F32& lx, F32& ly) const;

protected:
    bool mApplying = false;     // values written by the controller: their change events are not the user's

private:
    void wire();
    mutable std::string mRml;
    Rml::ElementDocument* mWired = nullptr;   // the document wired and loaded() for
    bool mChanged = false;
    std::map<std::string, Num> mNums;
    std::map<std::string, std::string> mTexts, mProps, mFields, mSelected;
    std::map<std::string, Choices> mChoices;
    std::map<std::string, std::vector<std::string>> mRows;
    std::map<std::string, std::vector<S32>> mRowSel;
    std::map<std::string, bool> mClasses;    // "id class" -> on
};

// The two windows (slposestudiopanel.cpp, slposecreatorpanel.cpp).
std::unique_ptr<Window> makeStudio();
std::unique_ptr<Window> makeCreator();
Window* studioWindow();
Window* creatorWindow();
// Pose Studio's figure: pick this bone (an FK bone clicked in the world, #1566).
void studioSelectBone(Window* studio, const std::string& joint);
// A window opens another (Creator... in Pose Studio).
void openWindow(const char* name);
}

#endif // SL_POSEWINDOW_H
