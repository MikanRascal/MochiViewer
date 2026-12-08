// #703 The world menu (decision 14, board 14): a right-click in the world opens the kit's menu for the kind
// of thing clicked, in place of the classic context menu, while the new interface runs and pie menus are
// off (someone who switched pies on keeps the classic pie). LLToolPie::handleRightClickPick prepares the
// classic menu as always (the selection, the parcel, the mute label) and asks open() before showing it.
//
// Every row runs the classic menu's own entry (its commit, as a click on it) and takes its state from the
// classic entry's own callbacks (visible, enabled, checked: RLVa's restrictions, permissions and edge cases
// are theirs); what the rows are, in what order and words, is ssnewuiworldrows.h (ssworld, host-tested). A
// person's rows are the person menu's (ssnewuiperson.h: the same menu as a right-click on their name, rule
// 7.9), run by SSNewUIPerson::run; Go here is the land pie's own slice. The classic entries are read once
// when the menu opens (rows never come or go while it is open, rule 9.8); a row asks its classic entry
// again when picked and does nothing if it turned off.
//
// One menu at a time. It never takes the keyboard; Esc closes the last submenu or the menu, a press
// anywhere else closes it and goes on (ssnewui.cpp).
#pragma once

#include "ssnewuiworldrows.h" // ssworld::Kind
#include "llkeyboard.h"
#include "stdtypes.h"

#include <functional>

namespace Rml
{
class Context;
class ElementDocument;
}
class LLMenuGL;
class LLUUID;
class LLViewerObject;

class SSNewUIWorldMenu
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUIWorldMenu& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    bool reload(const DocumentLoader& load);
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // Each frame (ssnewui.cpp). True when the document changed.
    bool sync();

    // A right-click in the world: the kit menu for `kind` from the classic `menu` (prepared by the caller,
    // not shown) at the view point `x`, `y` (UI units from the bottom left). `who`: the person (the person
    // kinds); `object`: what was clicked (an object, an attachment). False when the kit menu does not
    // replace the classic one (not running, pie menus on, camera mode, nothing to show): show the classic.
    bool open(ssworld::Kind kind, LLMenuGL* menu, S32 x, S32 y, const LLUUID& who, LLViewerObject* object);
    bool isOpen() const;
    void close();
    // Esc: the last submenu, then the menu. True when handled.
    bool handleKey(KEY key, MASK mask);
};
