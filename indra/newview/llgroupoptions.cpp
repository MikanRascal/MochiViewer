/**
 *
 * Copyright (c) 2012-2014, Kitty Barnett
 *
 * The source code in this file is provided to you under the terms of the
 * GNU Lesser General Public License, version 2.1, but WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
 * PARTICULAR PURPOSE. Terms of the LGPL can be found in doc/LGPL-licence.txt
 * in this distribution, or online at http://www.gnu.org/licenses/lgpl-2.1.txt
 *
 * By copying, modifying or distributing this software, you acknowledge that
 * you have read and understood your obligations described above, and agree to
 * abide by those obligations.
 *
 */

#include "llviewerprecompiledheaders.h"

#include "llagent.h"
#include "llgroupoptions.h"

#include "llmutelist.h"
#include "llsdserialize.h"

// ============================================================================
// LLGroupOptions
//

LLGroupOptions::LLGroupOptions(const LLUUID& idGroup)
	: mGroupId(idGroup)
	, mReceiveGroupChat(true)
{
}

LLGroupOptions::LLGroupOptions(const LLSD& sdData)
{
	mGroupId = (sdData.has("group_id")) ? sdData["group_id"].asUUID() : LLUUID::null;
	mReceiveGroupChat = (sdData.has("receive_chat")) ? sdData["receive_chat"].asBoolean() : true;
	mSnoozeOnClose = (sdData.has("snooze_chat")) ? sdData["snooze_chat"].asBoolean() : false;
	mSnoozeDuration = (sdData.has("snooze_chat_duration")) ? sdData["snooze_chat_duration"].asInteger() : -1;
}

bool LLGroupOptions::isValid() const
{
	return (mGroupId.notNull()) && (gAgent.isInGroup(mGroupId, true));
}

LLSD LLGroupOptions::toLLSD() const
{
	LLSD sdData;
	sdData["group_id"] = mGroupId;
	sdData["receive_chat"] = mReceiveGroupChat;
	sdData["snooze_chat"] = mSnoozeOnClose;
	sdData["snooze_chat_duration"] = mSnoozeDuration;
	return sdData;
}

// ============================================================================
// LLGroupOptionsMgr
//
// The one store of the per-group options (receive group chat, snooze on close) for the classic
// group panel, the native Group window and the incoming-chat checks: group_options.xml in the
// per-account directory.
//
// It is read on first use once that directory is known, not in the constructor. Reading in the
// constructor depended on when the singleton was first made: made before the account directory
// was set (LL_PATH_PER_SL_ACCOUNT is "" then), it read nothing, every group showed and acted as
// "receive", and the next change saved that near-empty map over the user's file. Now nothing is
// given out or written until the file has been read.
//

static const char* GROUP_OPTIONS_FILENAME = "group_options.xml";

LLGroupOptionsMgr::LLGroupOptionsMgr()
{
	// (no load here: see ensureLoaded)
}

bool LLGroupOptionsMgr::ensureLoaded()
{
	const std::string strFile = gDirUtilp->getExpandedFilename(LL_PATH_PER_SL_ACCOUNT, GROUP_OPTIONS_FILENAME);
	if (strFile.empty())
	{
		return false; // not logged in yet: no account, nothing to read or write
	}
	if (strFile != mFile)
	{
		// First use in this account (or another account): read its file
		mFile = strFile;
		mLoaded = load();
	}
	return mLoaded;
}

void LLGroupOptionsMgr::clearOptions(const LLUUID& idGroup)
{
	if (!ensureLoaded())
	{
		return;
	}
	options_map_t::iterator itOption = mGroupOptions.find(idGroup);
	if (mGroupOptions.end() != itOption)
	{
		mGroupOptions.erase(itOption);
		save();
	}
}

bool LLGroupOptionsMgr::receivesChat(const LLUUID& idGroup)
{
	const LLGroupOptions* pOptions = getOptions(idGroup);
	return !pOptions || pOptions->mReceiveGroupChat;
}

void LLGroupOptionsMgr::setOptionReceiveChat(const LLUUID& idGroup, bool fReceiveChat)
{
    // Original Catznip/Alchemy code also flipped a server-backed group mute
    // here (LLMuteList::addGroup/removeGroup). Those entry points were removed
    // from LLMuteList upstream; the local preference plus the decline path in
    // llimview.cpp is sufficient -- the server keeps sending invitations, we
    // just refuse them on receipt.
    if (LLGroupOptions* pOptions = getOptions(idGroup))
    {
        pOptions->mReceiveGroupChat = fReceiveChat;
        save();
    }
}

void LLGroupOptionsMgr::setOptionSnoozeOnClose(const LLUUID& idGroup, bool fSnoozeOnClose)
{
	if (LLGroupOptions* pOptions = getOptions(idGroup))
	{
		pOptions->mSnoozeOnClose = fSnoozeOnClose;
		save();
	}
}

void LLGroupOptionsMgr::setOptionSnoozeDuration(const LLUUID& idGroup, int nSnoozeDuration)
{
	if (LLGroupOptions* pOptions = getOptions(idGroup))
	{
		pOptions->mSnoozeDuration = nSnoozeDuration;
		save();
	}
}

LLGroupOptions* LLGroupOptionsMgr::getOptions(const LLUUID& idGroup)
{
	// Before the file is read there are no options to give (and none to change): callers show
	// the defaults and change nothing, so the file is never overwritten from an empty map.
	if (idGroup.isNull() || !ensureLoaded())
		return nullptr;

	options_map_t::iterator itOption = mGroupOptions.find(idGroup);
	if (mGroupOptions.end() != itOption)
		return itOption->second.get();

	if (gAgent.isInGroup(idGroup))
	{
		auto ret = mGroupOptions.emplace(idGroup, std::make_unique<LLGroupOptions>(idGroup));
		return ret.first->second.get();
	}
	return nullptr;
}

bool LLGroupOptionsMgr::load()
{
	mGroupOptions.clear();

	if (!LLFile::isfile(mFile))
	{
		LL_INFOS("GroupOptions") << "No group options file yet" << LL_ENDL;
		return true; // nothing saved for this account: an empty store is the truth
	}

	llifstream fileGroupOptions(mFile);
	if (!fileGroupOptions.is_open())
	{
		// Leave the file alone: saving now would replace it with an empty list
		LL_WARNS("GroupOptions") << "Can't open group options file; changes this session are not saved" << LL_ENDL;
		return false;
	}

	LLSD sdGroupOptions;
	const S32 nParsed = LLSDSerialize::fromXMLDocument(sdGroupOptions, fileGroupOptions);
	fileGroupOptions.close();
	if (LLSDParser::PARSE_FAILURE == nParsed || !(sdGroupOptions.isArray() || sdGroupOptions.isUndefined()))
	{
		LL_WARNS("GroupOptions") << "Can't parse group options file; changes this session are not saved" << LL_ENDL;
		return false;
	}

	S32 nNoChat = 0;
	for (LLSD::array_const_iterator itOption = sdGroupOptions.beginArray(), endOption = sdGroupOptions.endArray(); itOption != endOption; ++itOption)
	{
		std::unique_ptr<LLGroupOptions> pOptions = std::make_unique<LLGroupOptions>(*itOption);
		// Don't filter by isValid() here: group membership may not be known yet, so
		// isInGroup() could reject every entry and the next save would drop them all.
		// Stale group ids (groups since left) are kept and harmless. We do still require
		// a non-null group id.
		if (pOptions->mGroupId.isNull())
		{
			continue;
		}
		if (!pOptions->mReceiveGroupChat)
		{
			++nNoChat;
		}
		mGroupOptions[pOptions->mGroupId] = std::move(pOptions);
	}

	LL_INFOS("GroupOptions") << "Loaded options for " << mGroupOptions.size() << " groups (" << nNoChat
							 << " not receiving group chat)" << LL_ENDL;
	return true;
}

bool LLGroupOptionsMgr::save()
{
	if (!ensureLoaded())
	{
		// Never write a file we have not read (it would replace the user's choices with defaults)
		LL_WARNS("GroupOptions") << "Group options not loaded; not saving" << LL_ENDL;
		return false;
	}

	llofstream fileGroupOptions(mFile);
	if (!fileGroupOptions.is_open())
	{
		LL_WARNS("GroupOptions") << "Can't open group options file" << LL_ENDL;
		return false;
	}

	LLSD sdGroupOptions = LLSD::emptyArray();
	for (options_map_t::const_iterator itOption = mGroupOptions.begin(); itOption != mGroupOptions.end(); ++itOption)
	{
		sdGroupOptions.append(itOption->second->toLLSD());
	}
	LLSDSerialize::toPrettyXML(sdGroupOptions, fileGroupOptions);

	fileGroupOptions.close();
	return true;
}

// ============================================================================
