// #1704 Selecting part of a read-only text in the new interface. RmlUi selects text only inside input
// fields; this measures what an element lays out (its text nodes' lines, in document order) so a press
// and a drag map to characters, the selected characters get boxes to draw behind them, and Copy takes
// exactly them. RmlUi is not patched: the lines and their widths are what it drew. Used by the Chat
// panel's log (ssnewuichat.cpp) and Profile's About text (ssnewuiprofile.cpp); the rules that need no
// layout (the selection's span per line, the nearest caret, a double click's word) are sschat's
// (ssnewuichatpanel.h, host-tested).
//
// Offsets count characters (code points) of the text as laid out: runs of spaces folded as drawn, a wrap
// keeping the space it broke at. Hidden elements and anything under a `.nosel` element are left out.
#pragma once

#include "llstring.h"

#include <RmlUi/Core/ObserverPtr.h>

#include <vector>

namespace Rml
{
class Element;
}

namespace ssnewui
{
struct TextBox
{
    float left = 0.f, top = 0.f, width = 0.f, height = 0.f; // RmlUi px, from the context's top left
};

// The text `root` shows, as laid out (one character per offset).
LLWString selectableText(Rml::Element* root);
// The offset nearest the point (`x`, `y`, RmlUi px from the context's top left): on a line's band, the caret
// nearest x; above the first line, or before it on its band, -1 (sschat::kHead: what comes before the text);
// below the last, the end; between lines, the nearer one.
int textOffsetAt(Rml::Element* root, float x, float y);
// Boxes over the characters [from, to) of `root`'s text, one per line run they cover (to past the end:
// the end).
void textBoxes(Rml::Element* root, int from, int to, std::vector<TextBox>& out);
// The box of everything `root` shows as text (its lines' union), for a part taken whole (a time, a name).
bool textBounds(Rml::Element* root, TextBox& out);

// A selection inside one element's text (Profile's About, a pick's text, First life): a press and a drag
// select characters, a double click a word, a triple click all of it; a click without a drag ends it.
// Points are RmlUi px from the context's top left (an event's mouse_x / mouse_y; a drag adds the window
// framework's dx, dy times its density, dy up).
class TextSelection
{
public:
    void press(Rml::Element* root, float x, float y);
    void move(float x, float y); // while held: from the press to here
    // Let go: true when it was a plain click (no drag, not a double or triple one): a link under it acts.
    bool release();
    void clear() { mOn = false; mHeld = false; }
    bool on() const { return mOn && mRoot; }
    bool held() const { return mHeld && mRoot; }
    float pressX() const { return mX; }
    float pressY() const { return mY; }
    Rml::Element* root() const { return mRoot.get(); }
    std::string text() const; // what is selected (UTF-8)
    // Its boxes from `frame`'s top left, in dp (`dp` the context's px per dp).
    void boxes(Rml::Element* frame, float dp, std::vector<TextBox>& out) const;

private:
    Rml::ObserverPtr<Rml::Element> mRoot;
    int   mAnchor = 0, mFocus = 0, mClicks = 0;
    bool  mOn = false, mHeld = false, mDragged = false;
    float mX = 0.f, mY = 0.f;
    double mClickAt = 0.0;
};
} // namespace ssnewui
