// Native chat previews reuse the viewer's URL, profile, parcel and texture paths.
#pragma once
#include "lluuid.h"
#include <string>

class LLChat;

namespace ssnewui
{
enum class ChatCardKind { None, Avatar, Place, Image, InventoryImage };
struct ChatCardRef
{
    ChatCardKind kind = ChatCardKind::None;
    LLUUID id;
    std::string url;
};
struct ChatCardView
{
    std::string title, text, pictureSource;
    F32 imageAspect = 0;
    bool keepPrevious = true;
};
ChatCardRef chatCardRef(const std::string& text);
ChatCardView chatCardView(const ChatCardRef& ref, const LLChat& chat, bool alreadyShown);
void openChatCard(const ChatCardRef& ref, const LLChat& chat);
void clearChatCards();
}
