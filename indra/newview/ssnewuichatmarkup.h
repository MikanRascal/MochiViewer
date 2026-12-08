// Native chat is another view over the classic URL registry, never an HTML parser.
#pragma once
#include "llurlregistry.h"
#include <string>
#include <functional>
#include "lluuid.h"
namespace ssnewui
{
std::string chatMarkup(const std::string& text, const LLUrlLabelCallback& changed = &LLUrlRegistryNullCallback,
                       const std::string& linkColor = {},
                       const std::function<std::string(const LLUUID&)>& avatarName = {});
// The same text with every URL the registry finds as the label chatMarkup draws for it (an agent link:
// the person's name), unescaped plain text: for views that show text, not markup (the stream).
std::string chatPlainText(const std::string& text, const LLUrlLabelCallback& changed = &LLUrlRegistryNullCallback,
                          const std::function<std::string(const LLUUID&)>& avatarName = {});
}
