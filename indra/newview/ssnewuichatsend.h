// #703 The one way a typed line leaves the new interface's chat surfaces: the Chat panel's field
// (ssnewuichat.cpp) and camera mode's chat line (sscameraview.cpp) send through here, so RLVa, channels,
// gestures, the auto split and the Enter keys' shout / whisper / out of character behave the same in both.
//  - nearby chat: LLFloaterIMNearbyChat::sendChatText (the chat bar's own path: RLVa's @sendchat /
//    @redirchat, "/N" channels, gestures, chat commands, the auto split);
//  - a conversation: LLFloaterIMSession::composeIM / filterSendIM (the classic conversation's path: RLVa's
//    IM restrictions, OOC, poses, the auto split), then LLIMModel::sendMessage, or held until the session
//    can take text.
#pragma once

#include "lluuid.h"
#include "sschatfeed.h"
#include "stdtypes.h"

#include <string>
#include <utility>
#include <vector>

// A piece of a line held until its conversation can take text (sent by ssNewUIChatFlushIM).
using SSChatQueued = std::vector<std::pair<LLUUID, std::string>>;

// Nearby chat, with the Enter key's modifiers (`mask`): Ctrl shouts, Shift whispers, Alt out of character, each
// as its key command and setting allow. Stops the typing animation.
void ssNewUIChatSendNearby(const std::string& text, MASK mask);
// A conversation (`session`): every piece filtered and sent, or held in `queue` (at most 32) while the session
// cannot take text yet. False when there is no such conversation (nothing sent).
bool ssNewUIChatSendIM(const LLUUID& session, const std::string& text, MASK mask, SSChatQueued& queue);
// What waits in `queue`: sent where its session can take text now, dropped where the session is gone.
void ssNewUIChatFlushIM(SSChatQueued& queue);

// When a conversation last wrote to you (its newest line from someone else, seconds; 0: not yet).
double ssNewUIChatLastWrote(const LLUUID& session);
// The conversations a chat line's Tab / Shift+Tab walk (camera mode's line, the stream's): every open
// conversation (IM, conference, group), the one that wrote last first (sschatfeed::targetsOf, the Chat panel's
// ring), named as the lines name it. Nearby chat is never in it (it is the ring's start).
sschatfeed::Targets<LLUUID> ssNewUIChatRing();
