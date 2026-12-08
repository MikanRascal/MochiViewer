/**
 * @file slviewerimportkeys.cpp
 * @brief Viewer importer (#232): key_bindings.xml read and write. See the header.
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

#include "slviewerimportkeys.h"

#ifndef XML_STATIC
#define XML_STATIC
#endif
#if __has_include("expat/expat.h")
#include "expat/expat.h"
#else
#include <expat.h>
#endif

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstring>
#include <sstream>

namespace slimport
{
namespace
{
struct ModeName
{
    const char* tag;
    const char* label;
};

// Indexed by EKeyMode. Unsized, so a mode added to the enum without a name here fails to compile.
const ModeName MODE_NAMES[] = {
    { "first_person", "First person" },
    { "third_person", "Third person" },
    { "edit_avatar",  "Edit avatar"  },
    { "sitting",      "Sitting"      },
    { "flycam",       "Flycam"       },
};
static_assert(sizeof(MODE_NAMES) / sizeof(MODE_NAMES[0]) == KEY_MODE_COUNT, "every key mode needs a tag and a label");

// The order LL's key_bindings.xml lists the modes in. Every mode exactly once.
const EKeyMode WRITE_ORDER[] = {
    KEY_MODE_FIRST_PERSON, KEY_MODE_THIRD_PERSON, KEY_MODE_SITTING, KEY_MODE_EDIT_AVATAR, KEY_MODE_FLYCAM
};
static_assert(sizeof(WRITE_ORDER) / sizeof(WRITE_ORDER[0]) == KEY_MODE_COUNT, "every key mode is written once");

// expat 2.9 deprecates the 32-bit position calls; older ones have only those.
#if XML_MAJOR_VERSION > 2 || (XML_MAJOR_VERSION == 2 && XML_MINOR_VERSION >= 9)
long long byteIndex(XML_Parser p) { return (long long)XML_GetCurrentByteIndex64(p); }
long long byteCount(XML_Parser p) { return (long long)XML_GetCurrentByteCount64(p); }
unsigned long long lineNumber(XML_Parser p) { return (unsigned long long)XML_GetCurrentLineNumber64(p); }
#else
long long byteIndex(XML_Parser p) { return (long long)XML_GetCurrentByteIndex(p); }
long long byteCount(XML_Parser p) { return (long long)XML_GetCurrentByteCount(p); }
unsigned long long lineNumber(XML_Parser p) { return (unsigned long long)XML_GetCurrentLineNumber(p); }
#endif

// A key_bindings.xml is a few tens of KB; anything this big is not one.
constexpr size_t MAX_KEY_FILE_BYTES = 4 * 1024 * 1024;

std::string xmlEscape(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        switch (c)
        {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\n': out += "&#10;"; break;
            case '\r': out += "&#13;"; break;
            case '\t': out += "&#9;"; break;
            default: out += c; break;
        }
    }
    return out;
}

struct ParseState
{
    XML_Parser       parser = nullptr;
    const char*      text = nullptr;
    KeyBindingsDoc*  doc = nullptr;
    int              depth = 0;         // of the element being read (the root is 1)
    int              mode = -1;         // the mode block we are in (depth 2), -1 if none
    bool             repeat = false;    // a second block for the same mode (see onStart)
    bool             root_ok = false;
    // An element under <keys> that is not a mode block: kept as its text.
    long long        kept_begin = -1;
    long long        kept_start_tag_end = -1;
    int              kept_depth = 0;
    std::string      error;
};

void XMLCALL onStart(void* user, const XML_Char* name, const XML_Char** atts)
{
    ParseState& st = *static_cast<ParseState*>(user);
    ++st.depth;
    if (st.depth == 1)
    {
        if (std::strcmp(name, "keys") != 0)
        {
            st.error = std::string("the root element is <") + name + ">, not <keys>";
            XML_StopParser(st.parser, XML_FALSE);
            return;
        }
        st.root_ok = true;
        for (int i = 0; atts[i] && atts[i + 1]; i += 2)
        {
            if (std::strcmp(atts[i], "xml_version") != 0) continue;
            const char* v = atts[i + 1];
            int value = 0;
            const auto res = std::from_chars(v, v + std::strlen(v), value);
            if (res.ec == std::errc() && value >= 0)
            {
                st.doc->version = value;
                st.doc->has_version = true;
            }
        }
        return;
    }
    if (st.kept_begin >= 0) return;   // inside a kept element: its text is copied whole
    if (st.depth == 2)
    {
        st.mode = keyModeIndex(name);
        if (st.mode >= 0)
        {
            // An import before #1609 was fixed wrote <first_person> twice: a repeated block
            // adds only the bindings the first one does not have.
            st.repeat = st.doc->present[st.mode];
            st.doc->present[st.mode] = true;
        }
        else
        {
            st.kept_begin = byteIndex(st.parser);
            st.kept_start_tag_end = st.kept_begin + byteCount(st.parser);
            st.kept_depth = st.depth;
        }
        return;
    }
    if (st.depth == 3 && st.mode >= 0 && std::strcmp(name, "binding") == 0)
    {
        KeyBindingLine line;
        for (int i = 0; atts[i] && atts[i + 1]; i += 2)
        {
            const char* attr = atts[i];
            const std::string value = atts[i + 1];
            if (!std::strcmp(attr, "key")) line.key = value;
            else if (!std::strcmp(attr, "mask")) line.mask = value;
            else if (!std::strcmp(attr, "mouse")) line.mouse = value;
            else if (!std::strcmp(attr, "controller")) line.controller = value;
            else if (!std::strcmp(attr, "command")) line.command = value;
            else line.other.emplace_back(attr, value);
        }
        std::vector<KeyBindingLine>& list = st.doc->modes[st.mode];
        if (st.repeat && std::find(list.begin(), list.end(), line) != list.end()) return;
        list.push_back(std::move(line));
    }
    // Anything else inside a mode block is not read by LLViewerInput either.
}

void XMLCALL onEnd(void* user, const XML_Char*)
{
    ParseState& st = *static_cast<ParseState*>(user);
    if (st.kept_begin >= 0 && st.depth == st.kept_depth)
    {
        // An empty element (<commands/>) reports no bytes of its own for the end tag.
        const long long count = byteCount(st.parser);
        const long long end = count > 0 ? byteIndex(st.parser) + count : st.kept_start_tag_end;
        if (end > st.kept_begin)
        {
            st.doc->kept.emplace_back(st.text + st.kept_begin, (size_t)(end - st.kept_begin));
        }
        st.kept_begin = -1;
    }
    if (st.depth == 2) st.mode = -1;
    --st.depth;
}
}

const char* keyModeTag(int mode)
{
    return (mode >= 0 && mode < KEY_MODE_COUNT) ? MODE_NAMES[mode].tag : "";
}

const char* keyModeLabel(int mode)
{
    return (mode >= 0 && mode < KEY_MODE_COUNT) ? MODE_NAMES[mode].label : "";
}

int keyModeIndex(const std::string& tag)
{
    for (int i = 0; i < KEY_MODE_COUNT; ++i)
    {
        if (tag == MODE_NAMES[i].tag) return i;
    }
    return -1;
}

bool parseKeyBindings(const std::string& text, KeyBindingsDoc& doc, std::string* error)
{
    doc = KeyBindingsDoc();
    auto fail = [&](const std::string& why)
    {
        doc = KeyBindingsDoc();
        if (error) *error = why;
        return false;
    };
    if (text.size() > MAX_KEY_FILE_BYTES) return fail("the file is too large to be key bindings");
    if (text.size() > (size_t)INT_MAX) return fail("the file is too large to be key bindings");

    XML_Parser parser = XML_ParserCreate(nullptr);
    if (!parser) return fail("out of memory");
    ParseState st;
    st.parser = parser;
    st.text = text.data();
    st.doc = &doc;
    XML_SetUserData(parser, &st);
    XML_SetElementHandler(parser, onStart, onEnd);
    const XML_Status status = XML_Parse(parser, text.data(), (int)text.size(), XML_TRUE);
    std::string why;
    if (!st.error.empty())
    {
        why = st.error;
    }
    else if (status != XML_STATUS_OK)
    {
        why = std::string("not well-formed XML (") + XML_ErrorString(XML_GetErrorCode(parser)) + ", line "
            + std::to_string(lineNumber(parser)) + ")";
    }
    else if (!st.root_ok)
    {
        why = "no <keys> element";
    }
    XML_ParserFree(parser);
    if (!why.empty()) return fail(why);
    return true;
}

std::string writeKeyBindings(const KeyBindingsDoc& doc)
{
    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"utf-8\" standalone=\"yes\" ?>\n";
    // Keep a pre-LMB file's version (none) so LLViewerInput still adds its script-click bindings.
    if (doc.has_version && doc.version >= 1) o << "<keys xml_version=\"" << doc.version << "\">\n";
    else o << "<keys>\n";
    for (EKeyMode mode : WRITE_ORDER)
    {
        if (!doc.present[mode]) continue;
        const char* tag = keyModeTag(mode);
        o << "  <" << tag << ">\n";
        for (const KeyBindingLine& b : doc.modes[mode])
        {
            o << "    <binding key=\"" << xmlEscape(b.key) << "\" mask=\"" << xmlEscape(b.mask.empty() ? std::string("NONE") : b.mask) << "\"";
            if (!b.mouse.empty()) o << " mouse=\"" << xmlEscape(b.mouse) << "\"";
            if (!b.controller.empty()) o << " controller=\"" << xmlEscape(b.controller) << "\"";
            for (const auto& attr : b.other) o << " " << attr.first << "=\"" << xmlEscape(attr.second) << "\"";
            o << " command=\"" << xmlEscape(b.command) << "\"/>\n";
        }
        o << "  </" << tag << ">\n";
    }
    for (const std::string& element : doc.kept) o << "  " << element << "\n";
    o << "</keys>\n";
    return o.str();
}

int addMissingModes(KeyBindingsDoc& doc, const KeyBindingsDoc& defaults)
{
    int added = 0;
    for (int mode = 0; mode < KEY_MODE_COUNT; ++mode)
    {
        if (doc.present[mode] || !defaults.present[mode]) continue;
        doc.present[mode] = true;
        doc.modes[mode] = defaults.modes[mode];
        ++added;
    }
    return added;
}
}
