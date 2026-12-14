// #703 The place field (board 1c, decision 1.1): the place chip on the top bar turns into a text field
// where it stands (a click on it, or Alt+L), with a short list of places under it: the favourites and
// three recent places; typed, one ranked list of favourites, landmarks, places visited, regions and the
// world search; a SLURL, one "Go to" row. Enter takes the highlighted row, Esc puts the name back and
// gives the keys back to the world. The star on the chip means Favourites: hollow, one click makes this
// place a favourite (a copy of its landmark from another folder, else a new landmark); filled, a click
// moves the favourite to the Landmarks folder, never to the Trash, with Undo on the note.
//
// The rules are ssplace (ssnewuiplacelist.h, host-tested). Its markup is in the top bar's document
// (ssnewuidocs.h kBarRml) and its variables in the bar's data model; ssnewui.cpp hands it the clicks, the
// keys and the frame. Landmarks are indexed when the inventory changes them (an observer marks the index;
// it is read again on the next open, at most once every two seconds while open), never per keystroke or
// per frame. While RLVa hides the location the field does not open and the star is hidden; teleports go
// through the agent (RLVa's teleport restrictions are checked there).
#pragma once

#include "stdtypes.h"

#include <string>

namespace Rml
{
class DataModelConstructor;
class DataModelHandle;
class Element;
class ElementDocument;
}
class LLFocusableElement;

class SSNewUIPlace
{
public:
    static SSNewUIPlace& instance();

    // Its variables and events in the bar's data model (before the model's handle is taken).
    void bind(Rml::DataModelConstructor& bar);
    // The model's handle and the view that holds the keyboard while the field types (ssnewui.cpp's input).
    void start(const Rml::DataModelHandle& bar, LLFocusableElement* input);
    void stop();
    // The bar's document as loaded (again after a theme switch): the field closes.
    void setDocument(Rml::ElementDocument* bar);

    bool isOpen() const;
    // A click on the chip or Alt+L: the field opens with `name` (the place's name as the chip shows it)
    // selected. False when it does not (RLVa hides the location, not started).
    bool open(const std::string& name);
    // Esc, a click outside, a row taken: the name back, the keyboard back to the world.
    void close();
    // A left press at `hover` (ssnewui.cpp, before RmlUi has it): outside the field, its list and its menu
    // the field closes (final A-I1). True when it closed.
    bool closeUnless(Rml::Element* hover);
    // The field types: open, the keyboard with ssnewui.cpp's input and RmlUi's focus on #address. Only then
    // do the keys go to its list ahead of everything (another field typing keeps its keys; final A-I1, A-M8).
    bool typing() const;
    // A key while the field is open: Up / Down choose, Enter takes, Esc closes, Tab stays. True when taken
    // (the field's editing keys are not: ssnewui.cpp forwards them to the field).
    bool key(KEY key, MASK mask);
    // A right press over the top bar's document at `hover` (`xDp`, `yDp` from the window's top left): the
    // chip's menu (About this place first), a favourite's (Remove from favourites). True when taken.
    bool rightPress(Rml::Element* hover, float xDp, float yDp);
    // The star on the chip.
    void starClick();

    // Each frame (ssnewui.cpp): the field's focus once shown, the typed text, the region names the grid
    // sent, the field and list placed under the left pill (`atBottom`: above it), and at 4 Hz the star
    // (gated) and RLVa. True when the document changed.
    bool sync(bool atBottom);

    // The key the place field takes (Alt+L, the place_field command): the generated Menu and Ctrl+K show
    // no key on the classic item bound to it (the Places window).
    static bool takesKey(KEY key, MASK mask);

    // (internal, public for the bound callbacks)
    void pick(int row);
    void menuPick(int row);
    void refresh();
    void textChanged();
    void reindex(bool withLandmarks); // the favourites always; the landmarks too when asked (the field open)

private:
    SSNewUIPlace() = default;
};
