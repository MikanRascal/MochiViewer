// One presentation policy for resident names in the native kit, independent of name tags.
// String-only core is shared by software renders without linking viewer/name-cache code.
#pragma once
#include <string>
#include <string_view>
#include <algorithm>
#include <cctype>
#include <vector>
namespace ssnewui
{
inline std::string newuiAvatarName(std::string_view display, std::string_view account, bool defaultName, bool appendUsername)
{
    if (display.empty()) return "Loading...";
    const bool equal=display.size()==account.size() && std::equal(display.begin(),display.end(),account.begin(),
        [](unsigned char a,unsigned char b) { return std::tolower(a)==std::tolower(b); });
    if (!appendUsername || defaultName || account.empty() || equal) return std::string(display);
    return std::string(display) + " (" + std::string(account) + ")";
}
template<class Name> std::string newuiAvatarName(const Name& name, bool appendUsername)
{
    if (!name.isValidName()) return "Loading...";
    const auto account=name.getAccountName();
    return newuiAvatarName(name.getDisplayName(true), account.empty() ? name.getUserName(true) : account,
        name.isDisplayNameDefault(), appendUsername);
}
// The forms a classic message may carry a resident's name in (its complete name with and without the
// username, the username): to find the name in a message's text, never to show it.
template<class Name> std::vector<std::string> newuiAvatarMessageForms(const Name& name)
{
    return { name.getCompleteName(), name.getUserName(), name.getCompleteName(false) };
}
// The username alone (the person card's caption, beside the display name shown above it).
template<class Name> std::string newuiAvatarUserName(const Name& name)
{
    const auto account=name.getAccountName();
    return account.empty() ? name.getUserName(true) : account;
}
template<class Name> std::string newuiAvatarSearch(const Name& name)
{
    const auto account=name.getAccountName();
    return name.getDisplayName(true) + " " + (account.empty() ? name.getUserName(true) : account);
}
}
