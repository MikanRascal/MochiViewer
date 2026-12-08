// #703 The one way a typed line leaves the new interface's chat surfaces (see ssnewuichatsend.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuichatsend.h"

#include "llagent.h"
#include "llchat.h"
#include "llfloaterimnearbychat.h"
#include "llfloaterimsession.h"
#include "llimview.h"
#include "ssnewuichatfeed.h"
#include "llkeyboard.h"
#include "llviewercontrol.h"
#include "slkeycommands.h"

void ssNewUIChatSendNearby(const std::string& text, MASK mask)
{
    // The chat bar's Enter keys: shout, whisper, out of character (each optional).
    static LLCachedControl<bool> use_ctrl_shout(gSavedSettings, "FSUseCtrlShout", true);
    static LLCachedControl<bool> use_shift_whisper(gSavedSettings, "FSUseShiftWhisper", true);
    static LLCachedControl<bool> use_alt_ooc(gSavedSettings, "FSUseAltOOC", false);
    SLKeyCommands& keys = SLKeyCommands::instance();
    EChatType      type = CHAT_TYPE_NORMAL;
    bool           ooc  = false;
    if (mask != MASK_NONE && keys.matches("chat_shout", KEY_RETURN, mask))
        type = use_ctrl_shout ? CHAT_TYPE_SHOUT : CHAT_TYPE_NORMAL;
    else if (mask != MASK_NONE && keys.matches("chat_whisper", KEY_RETURN, mask))
        type = use_shift_whisper ? CHAT_TYPE_WHISPER : CHAT_TYPE_NORMAL;
    else if (mask != MASK_NONE && use_alt_ooc && keys.matches("chat_ooc", KEY_RETURN, mask))
        ooc = true;
    LLFloaterIMNearbyChat::sendChatText(utf8str_to_wstring(text), type, ooc);
    gAgent.stopTyping();
}

bool ssNewUIChatSendIM(const LLUUID& session_id, const std::string& text, MASK mask, SSChatQueued& queue)
{
    LLIMModel::LLIMSession* session = LLIMModel::instance().findIMSession(session_id);
    if (!session)
        return false;
    static LLCachedControl<bool> use_alt_ooc(gSavedSettings, "FSUseAltOOC", false);
    const bool ooc = mask != MASK_NONE && use_alt_ooc && SLKeyCommands::instance().matches("chat_ooc", KEY_RETURN, mask);
    for (const std::string& piece : LLFloaterIMSession::composeIM(utf8str_to_wstring(text), ooc, nullptr))
    {
        const std::string filtered = LLFloaterIMSession::filterSendIM(session_id, session->mOtherParticipantID, piece);
        if (session->canSendText()) // #1675
            LLIMModel::sendMessage(filtered, session_id, session->mOtherParticipantID, session->mType);
        else if (queue.size() < 32)
            queue.push_back({ session_id, filtered }); // sent once the session is up
    }
    return true;
}

void ssNewUIChatFlushIM(SSChatQueued& queue)
{
    for (auto it = queue.begin(); it != queue.end();)
    {
        LLIMModel::LLIMSession* session = LLIMModel::instance().findIMSession(it->first);
        if (!session)
            it = queue.erase(it);
        else if (session->canSendText())
        {
            LLIMModel::sendMessage(it->second, it->first, session->mOtherParticipantID, session->mType);
            it = queue.erase(it);
        }
        else
            ++it;
    }
}

double ssNewUIChatLastWrote(const LLUUID& session)
{
    if (LLIMModel::LLIMSession* s = session.notNull() ? LLIMModel::instance().findIMSession(session) : nullptr)
        for (auto it = s->mMsgs.rbegin(); it != s->mMsgs.rend(); ++it)
            if (it->mFromID.notNull() && it->mFromID != gAgentID)
                return double(it->mTimestamp);
    return 0.0;
}

sschatfeed::Targets<LLUUID> ssNewUIChatRing()
{
    std::vector<sschatfeed::Wrote<LLUUID>> list;
    for (const auto& [id, session] : LLIMModel::instance().mId2SessionMap)
    {
        if (id.isNull() || !session)
            continue;
        std::string name = SSNewUIChatFeed::conversationName(id);
        if (name.empty())
            name = session->mName;
        list.push_back({ id, name, ssNewUIChatLastWrote(id) });
    }
    return sschatfeed::targetsOf(list);
}
