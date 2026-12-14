/**
 * @file slviewerimportkeys.h
 * @brief Viewer importer (#232): key_bindings.xml read and write. Plain C++17 plus expat
 *        (no viewer dependencies) so it can be tested on its own (scripts/check
 *        viewer_import_keys); slviewerimportplan merges the bindings with it.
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

#ifndef SL_VIEWERIMPORTKEYS_H
#define SL_VIEWERIMPORTKEYS_H

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace slimport
{
// The key binding modes of key_bindings.xml, numbered like LLViewerInput's EKeyboardMode
// (slviewerimportplan.cpp asserts that the two agree, so a new mode cannot leave a hole).
enum EKeyMode
{
    KEY_MODE_FIRST_PERSON = 0,
    KEY_MODE_THIRD_PERSON,
    KEY_MODE_EDIT_AVATAR,
    KEY_MODE_SITTING,
    KEY_MODE_FLYCAM,
    KEY_MODE_COUNT
};

// The mode's element name ("first_person", ...) and its label ("First person", ...).
// Never null: an out-of-range mode gives "".
const char* keyModeTag(int mode);
const char* keyModeLabel(int mode);
// The mode an element name stands for; -1 for anything else (an empty or unknown name).
int keyModeIndex(const std::string& tag);

// One <binding> as written in the file.
struct KeyBindingLine
{
    std::string key, mask, mouse, controller, command;
    // Attributes we do not interpret, in file order: written back as they were.
    std::vector<std::pair<std::string, std::string>> other;

    bool operator==(const KeyBindingLine& o) const
    {
        return key == o.key && mask == o.mask && mouse == o.mouse && controller == o.controller
            && command == o.command && other == o.other;
    }
};

// A key_bindings.xml document. Everything that is not a mode block (the <commands> section,
// anything a later version or another viewer adds) is kept as its XML text and written back.
struct KeyBindingsDoc
{
    int  version = 0;               // xml_version
    bool has_version = false;       // the file had an xml_version attribute
    std::array<bool, KEY_MODE_COUNT> present{};
    std::array<std::vector<KeyBindingLine>, KEY_MODE_COUNT> modes;
    std::vector<std::string> kept;  // other elements under <keys>, in file order
};

// Read leniently: attributes only, unknown attributes and elements kept. Returns false (and
// a reason) for text that is not a well-formed <keys> document; doc is then left empty.
bool parseKeyBindings(const std::string& text, KeyBindingsDoc& doc, std::string* error = nullptr);
// The document as key_bindings.xml text: each mode block once, in LL's order, then the kept elements.
std::string writeKeyBindings(const KeyBindingsDoc& doc);
// Copy each mode block `doc` lacks from `defaults` (the shipped file). A file from an import
// made before #1609 was fixed has no <flycam>. Returns how many blocks were added.
int addMissingModes(KeyBindingsDoc& doc, const KeyBindingsDoc& defaults);
}

#endif
