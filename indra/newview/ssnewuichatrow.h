// #703 A chat line as the documents show it (ssnewuichatfeeddocs.h's kLineBody), one row type for the stream
// over the world, camera mode's chat line and the lab's scenes. RmlUi registers a type once per context and
// both documents live in the new interface's: each host registers its own empty subclass of SSChatRow
// (ssRegisterChatRow<Row>), the members being SSChatRow's.
#pragma once

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

struct SSChatRow
{
    std::string who, sep, text, fold;
    std::string tag;                                // a message to you: "IM", the group's name (empty: nearby)
    std::string color = "#ffffffff", alpha = "1";   // (styles: never empty; a line is presented before it shows)
    bool        obj = false, tinted = false, fading = false, first = false, last = false;
    bool        im = false;                         // a message to you (the IM's tint)
    bool        lock = false;                       // a private one (the lock on its tag)
    bool        to = false;                         // its conversation is the one camera mode's line answers
    bool operator==(const SSChatRow& o) const
    {
        return who == o.who && sep == o.sep && text == o.text && fold == o.fold && tag == o.tag && color == o.color && alpha == o.alpha &&
               obj == o.obj && tinted == o.tinted && fading == o.fading && first == o.first && last == o.last && im == o.im &&
               lock == o.lock && to == o.to;
    }
    bool operator!=(const SSChatRow& o) const { return !(*this == o); }
};

// The rows' type and its array for a host's model (Row: the host's own subclass of SSChatRow).
template <class Row> void ssRegisterChatRow(Rml::DataModelConstructor& m)
{
    if (auto r = m.RegisterStruct<Row>())
    {
        r.template RegisterMember<std::string>("who", &SSChatRow::who);
        r.template RegisterMember<std::string>("sep", &SSChatRow::sep);
        r.template RegisterMember<std::string>("text", &SSChatRow::text);
        r.template RegisterMember<std::string>("fold", &SSChatRow::fold);
        r.template RegisterMember<std::string>("tag", &SSChatRow::tag);
        r.template RegisterMember<std::string>("color", &SSChatRow::color);
        r.template RegisterMember<std::string>("alpha", &SSChatRow::alpha);
        r.template RegisterMember<bool>("obj", &SSChatRow::obj);
        r.template RegisterMember<bool>("tinted", &SSChatRow::tinted);
        r.template RegisterMember<bool>("fading", &SSChatRow::fading);
        r.template RegisterMember<bool>("first", &SSChatRow::first);
        r.template RegisterMember<bool>("last", &SSChatRow::last);
        r.template RegisterMember<bool>("im", &SSChatRow::im);
        r.template RegisterMember<bool>("lock", &SSChatRow::lock);
        r.template RegisterMember<bool>("to", &SSChatRow::to);
    }
    m.RegisterArray<std::vector<Row>>();
}

// The host's rows from the feed's: true when they changed (the host dirties its variable).
template <class Row> bool ssAssignChatRows(std::vector<Row>& out, const std::vector<SSChatRow>& in)
{
    bool same = out.size() == in.size();
    for (std::size_t i = 0; same && i < in.size(); ++i)
        same = static_cast<const SSChatRow&>(out[i]) == in[i];
    if (same)
        return false;
    out.clear();
    out.reserve(in.size());
    for (const SSChatRow& r : in)
    {
        Row row;
        static_cast<SSChatRow&>(row) = r;
        out.push_back(std::move(row));
    }
    return true;
}
