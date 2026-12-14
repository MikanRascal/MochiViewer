#include "linden_common.h"
#include "ssnewuichatmarkup.h"
#include "llemojidictionary.h"
#include "ssnewuikitstyle.h"
#include "llurlentrylabel.h"
#include "lluri.h"

#include <algorithm>

namespace
{
// A character the classic chat draws with the emoji font (LLTextBase: the emoji dictionary's, else the
// genuine emoji range). Inter has plain glyphs of its own for some (U+2665, U+2764): those would be white.
bool chatEmoji(llwchar c)
{
    return LLEmojiDictionary::instanceExists() ? LLEmojiDictionary::getInstance()->isEmoji(c) : LLStringOps::isEmoji(c);
}

// Escaped text, each run of emoji (with its variation selectors and joiners) in a span of the emoji
// font, as classic's emoji segments: their colour glyphs, never the text font's.
std::string escapeChat(const std::string& text)
{
    if (std::none_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; }))
        return SSNewUIKit::escapeText(text);
    const LLWString wide = utf8str_to_wstring(text);
    std::string     result;
    LLWString       plain, emoji;
    auto flushPlain = [&] { if (!plain.empty()) { result += SSNewUIKit::escapeText(wstring_to_utf8str(plain)); plain.clear(); } };
    auto flushEmoji = [&] { if (!emoji.empty()) { result += "<span class=\"chatemo\">" + SSNewUIKit::escapeText(wstring_to_utf8str(emoji)) + "</span>"; emoji.clear(); } };
    for (const llwchar c : wide)
    {
        if (chatEmoji(c) || (!emoji.empty() && (c == 0xFE0F || c == 0x200D || (c >= 0x1F3FB && c <= 0x1F3FF))))
        {
            flushPlain();
            emoji.push_back(c);
        }
        else
        {
            flushEmoji();
            plain.push_back(c);
        }
    }
    flushPlain();
    flushEmoji();
    return result;
}

// The label a match shows: the registry's, or for a bare agent SLURL the person's name (never for an
// authored [url label] or an anonymised one).
std::string matchLabel(const std::string& rest, size_t first, const LLUrlMatch& match,
                       const std::function<std::string(const LLUUID&)>& avatarName)
{
    std::string display = match.getLabel();
    const auto& url = match.getUrl();
    if (avatarName && rest[first] != '[' &&
        (url.starts_with("secondlife:") || url.starts_with("x-grid-location-info:")))
    {
        const auto path = LLURI(url).path();
        const std::string prefix = "/app/agent/";
        if (path.starts_with(prefix))
        {
            const auto tail  = path.substr(prefix.size());
            const auto slash = tail.find('/');
            auto action      = slash == std::string::npos ? std::string() : tail.substr(slash + 1);
            LLStringUtil::toLower(action);
            LLUUID person;
            // Explicit anonymisation and authored labels are never de-anonymised.
            if (slash != std::string::npos && action != "rlvanonym" && person.set(tail.substr(0, slash), false) && person.notNull())
                display = localize_slapp_label(url, avatarName(person));
        }
    }
    return display;
}
} // namespace

std::string ssnewui::chatPlainText(const std::string& text, const LLUrlLabelCallback& changed,
    const std::function<std::string(const LLUUID&)>& avatarName)
{
    const size_t scan = LLUrlRegistry::getUrlScanLength(text);
    std::string rest = text.substr(0, scan), result;
    LLUrlSearchState state;
    LLUrlMatch match;
    unsigned count = 0;
    while (count++ < 100 && LLUrlRegistry::instance().findUrl(rest, match, changed, false, false, &state))
    {
        const size_t first = match.getStart(), end = size_t(match.getEnd()) + 1;
        if (first > rest.size() || end <= first || end > rest.size()) break;
        result += rest.substr(0, first) + matchLabel(rest, first, match, avatarName) + match.getQuery();
        rest.erase(0, end); state.advance(end);
    }
    return result + rest + text.substr(scan);
}

std::string ssnewui::chatMarkup(const std::string& text, const LLUrlLabelCallback& changed, const std::string& linkColor,
    const std::function<std::string(const LLUUID&)>& avatarName)
{
    const size_t scan = LLUrlRegistry::getUrlScanLength(text);
    std::string rest = text.substr(0, scan), result;
    LLUrlSearchState state;
    LLUrlMatch match;
    unsigned count = 0;
    while (count++ < 100 && LLUrlRegistry::instance().findUrl(rest, match, changed, false, false, &state))
    {
        const size_t first = match.getStart(), end = size_t(match.getEnd()) + 1;
        if (first > rest.size() || end <= first || end > rest.size()) break;
        result += escapeChat(rest.substr(0, first));
        const auto style = match.getStyle();
        const std::string display = matchLabel(rest, first, match, avatarName);
        // a web link's query ("?v=...") follows its label, greyed, as classic draws it (LLUrlEntryHTTP)
        const std::string query = match.getQuery().empty() ? std::string()
                                : "<span class=\"chatquery\">" + SSNewUIKit::escapeText(match.getQuery()) + "</span>";
        const std::string label = SSNewUIKit::escapeText(display);
        if (style.is_link.isProvided() && !style.is_link()) result += label + (query.empty() ? std::string() : SSNewUIKit::escapeText(match.getQuery()));
        else result += "<span class=\"chatlink\"" + (linkColor.empty() ? std::string() : " style=\"color: " + linkColor + ";\"") + " chat-url=\"" + SSNewUIKit::escapeText(match.getUrl()) + "\">" + label + query + "</span>";
        rest.erase(0, end); state.advance(end);
    }
    result += escapeChat(rest) + escapeChat(text.substr(scan));
    // A classic <icon>NAME</icon> (a teleport offer's maturity rating, LLTextBase draws it as the image):
    // the icon, by its UI image name; a name with anything but letters, digits and '_' stays text.
    static const std::string open = "&lt;icon&gt;", close = "&lt;/icon&gt;";
    for (size_t at = result.find(open); at != std::string::npos; at = result.find(open, at + 1))
    {
        const size_t name = at + open.size(), end = result.find(close, name);
        if (end == std::string::npos || end - name > 64) break;
        const std::string image = result.substr(name, end - name);
        if (image.empty() || image.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos)
            continue;
        const std::string icon = "<span class=\"chaticon\" style=\"decorator: llimage(" + image + ");\"></span>";
        result.replace(at, end + close.size() - at, icon);
    }
    return result;
}
