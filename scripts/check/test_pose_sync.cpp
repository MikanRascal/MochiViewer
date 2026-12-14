// #1693/#1694: production parser + production receive transaction, no viewer.
#include "slposesyncparser.h"
#include <cassert>
#include <cstdint>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using U8 = std::uint8_t;
using U16 = std::uint16_t;
using U32 = std::uint32_t;
using S32 = std::int32_t;
using F32 = float;

struct LLUUID
{
    std::string value;
    std::string asString() const { return value; }
    bool operator==(const LLUUID& rhs) const { return value == rhs.value; }
    bool operator!=(const LLUUID& rhs) const { return !(*this == rhs); }
    bool operator<(const LLUUID& rhs) const { return value < rhs.value; }
    static bool parseUUID(const std::string& text, LLUUID* out)
    {
        if (text.empty()) return false;
        out->value = text;
        return true;
    }
};
std::ostream& operator<<(std::ostream& out, const LLUUID& id) { return out << id.value; }
const LLUUID gAgentID{"self"};
struct LLTimer
{
    static F32 now;
    F32 start = now;
    F32 getElapsedTimeF32() const { return now - start; }
    void reset() { start = now; }
};
F32 LLTimer::now = 0;
struct LLMuteList
{
    static LLMuteList* getInstance() { static LLMuteList instance; return &instance; }
    bool isMuted(const LLUUID&) const { return false; }
};
struct SLPoseLookAt
{
    static bool instanceExists() { return false; }
    static SLPoseLookAt& instance() { static SLPoseLookAt instance; return instance; }
    void onRemoteLine(const LLUUID&, const std::string&, const std::string&, const std::string&) {}
};
static std::ostringstream warning_log;
#define LL_WARNS(category) warning_log
#define LL_ENDL std::endl

// These are copied verbatim from production by pose_sync.py at fixture compile time.
#include "pose_sync_types.inc"

struct SLPoseSync
{
    using Remote = ProductionRemote;
    std::map<std::string, Remote> mRemotes;
    std::map<LLUUID, LLTimer> mMalformedFrom;
    unsigned starts = 0, applies = 0, stops = 0, changed = 0, requests = 0;
    bool application_allowed = true;
    std::map<std::string, std::map<U8, std::string>> displayed;
    int displayed_ease = -1;
    std::function<void()> mChangedSignal = [this] { ++changed; };
    bool isIgnored(const LLUUID&) const { return false; }
    bool isShowingOthers() const { return true; }
    bool hasVerifiedGrant(const LLUUID&, const LLUUID&) const { return true; }
    static std::string remoteKey(const LLUUID& sender, const LLUUID& target)
    { return sender.value + "|" + target.value; }
    void requestFull(Remote&) { ++requests; }
    void dropRemote(const std::string& key, bool)
    {
        const auto it = mRemotes.find(key);
        if (it == mRemotes.end()) return;
        if (it->second.mHasMotion) { ++stops; displayed.erase(key); }
        mRemotes.erase(it);
        ++changed;
    }
    bool applyRecords(Remote& remote, const SLPoseSyncParser::ParsedPose& pose, bool full)
    {
        if (!application_allowed) return false;
        const auto key = remoteKey(remote.mSender, remote.mTarget);
        if (!remote.mHasMotion) ++starts;
        ++applies;
        auto& bones = displayed[key];
        if (full) bones.clear();
        for (const auto& record : pose.records)
        {
            if (record.flags == SLPoseSyncParser::FLAG_RELEASED) bones.erase(record.index);
            else bones[record.index] = record.payload;
        }
        displayed_ease = pose.ease_ms;
        return true;
    }
    void handlePoseLine(const LLUUID&, const std::vector<std::string>&);
    void rejectPose(const LLUUID&);
};
#include "pose_sync_receive.inc"

using Fields = std::vector<std::string>;
static const LLUUID sender{"sender"};
static std::string record(U8 index, U8 flags, char byte = '\0')
{
    std::string data;
    data += static_cast<char>(index);
    data += static_cast<char>(flags);
    const unsigned components = !!(flags & 1) + !!(flags & 2) + !!(flags & 4);
    data.append(6 * components, byte);
    return data;
}
static Fields fields(char kind, unsigned seq, const std::string& data, unsigned part = 1,
                     unsigned total = 1, const std::string& target = "-")
{
    return {"P1", std::to_string(seq), std::string(1, kind),
            std::to_string(part) + "/" + std::to_string(total), target,
            SLPoseQuant::encode64(reinterpret_cast<const U8*>(data.data()), data.size())};
}
static std::string snapshot(const SLPoseSync& sync)
{
    // Exclude in-progress assembly and rejection logging; all pose-facing state is held.
    std::ostringstream out;
    out << sync.starts << ',' << sync.applies << ',' << sync.stops << ',' << sync.changed
        << ',' << sync.requests << ',' << sync.displayed_ease;
    for (const auto& entry : sync.mRemotes)
    {
        const auto& remote = entry.second;
        out << entry.first << remote.mHasBaseline << remote.mHasMotion << remote.mHasSequence
            << ',' << remote.mLastSeq << ',' << remote.mLastHeard.start;
    }
    for (const auto& stream : sync.displayed)
    {
        out << stream.first;
        for (const auto& bone : stream.second) out << unsigned(bone.first) << bone.second;
    }
    return out.str();
}
static void malformed(SLPoseSync& sync, const Fields& line)
{
    const auto before = snapshot(sync);
    SLPoseSyncParser::ParsedLine parsed;
    parsed.seq = 12345;
    assert(!SLPoseSyncParser::parseLine(line, SLPoseQuant::decode64, parsed));
    assert(parsed.seq == 12345); // no partially parsed output on rejection
    LLTimer::now += 1;
    sync.handlePoseLine(sender, line);
    assert(snapshot(sync) == before);
}
static void invalidCases(SLPoseSync& sync)
{
    const auto good = record(1, 7);
    for (char kind : {'F', 'D'})
    {
        malformed(sync, fields(kind, 100, std::string(1, '\1')));
        for (size_t bytes = 2; bytes < good.size(); ++bytes)
            malformed(sync, fields(kind, 100, good.substr(0, bytes)));
        malformed(sync, fields(kind, 100, good + std::string(1, '\1')));
        malformed(sync, fields(kind, 100, good + record(2, 0)));
        for (U8 flags : {16, 128, 255, 9, 10, 12})
            malformed(sync, fields(kind, 100, good + record(2, flags)));
        malformed(sync, fields(kind, 100, record(255, 1)));
        malformed(sync, fields(kind, 100, record(255, 2).substr(0, 7)));
        malformed(sync, fields(kind, 100, std::string(601, '\1')));
        malformed(sync, fields(kind, 100, good, 0, 2));
        malformed(sync, fields(kind, 100, good, 3, 2));
        malformed(sync, fields(kind, 100, good, 1, 17));
    }
    malformed(sync, fields('?', 100, good));
    malformed(sync, fields('X', 100, good));
    malformed(sync, fields('X', 100, "", 1, 2));
    malformed(sync, fields('F', 65536, good));
    auto line = fields('F', 100, good);
    line[1] = "1garbage"; malformed(sync, line);
    line[1] = "-1"; malformed(sync, line);
    line = fields('F', 100, good); line[3] = "1/2/3"; malformed(sync, line);
    line = fields('F', 100, good); line[5] = "A"; malformed(sync, line);
    line[5] = "AA!_"; malformed(sync, line);
    line = fields('F', 100, good); line[4].assign(901, 'a'); malformed(sync, line);
    line.pop_back(); malformed(sync, line);
}
int main()
{
    SLPoseSync fresh;
    invalidCases(fresh);
    assert(fresh.mRemotes.empty() && fresh.starts == 0);
    SLPoseSync sync;
    sync.handlePoseLine(sender, fields('F', 1, record(1, 7)));
    assert(sync.starts == 1 && sync.applies == 1 && sync.mRemotes.at("sender|sender").mHasBaseline);
    assert(sync.displayed.at("sender|sender").size() == 1);
    invalidCases(sync);

    // Partial full never starts motion or marks baseline; out-of-order parts commit once.
    SLPoseSync multi;
    multi.handlePoseLine(sender, fields('F', 10, record(2, 1), 2, 2));
    assert(multi.starts == 0 && !multi.mRemotes.at("sender|sender").mHasBaseline);
    const auto partial = snapshot(multi);
    LLTimer::now += 1;
    multi.handlePoseLine(sender, fields('F', 10, record(2, 1), 2, 2));
    assert(snapshot(multi) == partial);
    malformed(multi, fields('F', 10, record(1, 7).substr(0, 19), 1, 2));
    multi.handlePoseLine(sender, fields('F', 10, record(1, 7), 1, 2));
    assert(multi.starts == 1 && multi.applies == 1 && multi.displayed.at("sender|sender").size() == 2);
    auto before = snapshot(multi);
    LLTimer::now += 1;
    multi.handlePoseLine(sender, fields('F', 11, record(3, 1), 1, 2));
    assert(snapshot(multi) == before); // existing full remains exactly intact
    multi.handlePoseLine(sender, fields('F', 11, record(4, 1), 2, 3));
    assert(snapshot(multi) == before); // conflicting totals cannot replace assembly
    multi.handlePoseLine(sender, fields('F', 11, record(4, 1), 2, 2));
    assert(multi.displayed.at("sender|sender").count(1) == 0);

    // Ease carried in the first D part is committed only with the complete delta.
    const std::string ease = std::string("\xff\x02" "E\x01\x2c\0\0\0", 8);
    before = snapshot(multi);
    LLTimer::now += 1;
    multi.handlePoseLine(sender, fields('D', 20, ease + record(3, 8), 1, 2));
    assert(snapshot(multi) == before);
    multi.handlePoseLine(sender, fields('D', 20, record(5, 6), 2, 2));
    assert(multi.displayed_ease == 300 && multi.displayed.at("sender|sender").count(3) == 0);
    assert(multi.displayed.at("sender|sender").count(4) && multi.displayed.at("sender|sender").count(5));

    // Completed duplicates/stale F,D,X never apply, refresh, or signal.
    for (char kind : {'F', 'D', 'X'})
        for (unsigned seq : {19u, 20u, 32788u})
        {
            before = snapshot(multi);
            LLTimer::now += 1;
            multi.handlePoseLine(sender, fields(kind, seq, kind == 'X' ? "" : record(6, 1)));
            assert(snapshot(multi) == before);
        }
    multi.handlePoseLine(sender, fields('X', 21, ""));
    assert(multi.stops == 1 && !multi.mRemotes.at("sender|sender").mHasBaseline);
    before = snapshot(multi);
    multi.handlePoseLine(sender, fields('F', 20, record(6, 1)));
    multi.handlePoseLine(sender, fields('X', 21, ""));
    assert(snapshot(multi) == before); // stop tombstone rejects resurrection
    multi.handlePoseLine(sender, fields('F', 22, record(6, 1)));
    assert(multi.starts == 2);

    // Duplicate pending parts and stale partial messages never refresh the valid pose.
    // An older pending sequence cannot replace a newer pending assembly either.
    SLPoseSync partial_order;
    partial_order.handlePoseLine(sender, fields('F', 10, record(1, 1)));
    before = snapshot(partial_order);
    const std::vector<Fields> partial_lines = {
        fields('F', 12, record(2, 1), 1, 2),
        fields('F', 12, record(2, 1), 1, 2),
        fields('F', 11, record(9, 1), 2, 2),
        fields('F', 10, record(9, 1), 2, 2),
        fields('D', 10, record(9, 1), 1, 2),
        fields('D', 9, record(9, 1), 2, 2),
    };
    for (const auto& line : partial_lines)
    {
        LLTimer::now += 1;
        partial_order.handlePoseLine(sender, line);
        assert(snapshot(partial_order) == before);
    }
    partial_order.handlePoseLine(sender, fields('F', 12, record(3, 1), 2, 2));
    assert(partial_order.applies == 2 && partial_order.displayed.at("sender|sender").count(2));
    assert(partial_order.displayed.at("sender|sender").count(9) == 0);
    before = snapshot(partial_order);
    for (const auto& line : {fields('D', 13, record(2, 8), 1, 2),
                             fields('D', 13, record(2, 8), 1, 2),
                             fields('D', 12, record(9, 1), 2, 2)})
    {
        LLTimer::now += 1;
        partial_order.handlePoseLine(sender, line);
        assert(snapshot(partial_order) == before);
    }
    partial_order.handlePoseLine(sender, fields('D', 13, record(4, 1), 2, 2));
    assert(partial_order.applies == 3 && partial_order.displayed.at("sender|sender").count(2) == 0);

    // A global sender counter allows gaps and interleaved target streams, including wrap.
    SLPoseSync wrap;
    wrap.handlePoseLine(sender, fields('F', 65534, record(1, 1)));
    wrap.handlePoseLine(sender, fields('F', 65535, record(2, 1), 1, 2, "target"));
    wrap.handlePoseLine(sender, fields('D', 0, record(1, 2), 1, 2));
    wrap.handlePoseLine(sender, fields('F', 65535, record(3, 1), 2, 2, "target"));
    wrap.handlePoseLine(sender, fields('D', 0, record(4, 4), 2, 2));
    assert(wrap.applies == 3 && wrap.mRemotes.at("sender|sender").mLastSeq == 0);
    before = snapshot(wrap);
    wrap.handlePoseLine(sender, fields('D', 65535, record(9, 1)));
    assert(snapshot(wrap) == before);
    before = snapshot(wrap);
    wrap.handlePoseLine(sender, fields('L', 65535, ""));
    wrap.handlePoseLine(sender, fields('L', 1, ""));
    assert(snapshot(wrap) == before); // look-at has its own sequence namespace
    wrap.handlePoseLine(sender, fields('D', 5, record(5, 1)));
    assert(wrap.applies == 4 && wrap.mRemotes.at("sender|sender").mHasBaseline);

    // A newer completed D after a missing D part needs full; numeric gaps alone did not.
    before = snapshot(wrap);
    wrap.handlePoseLine(sender, fields('D', 6, record(1, 8), 1, 2));
    assert(snapshot(wrap) == before);
    const auto display = wrap.displayed;
    const auto heard = wrap.mRemotes.at("sender|sender").mLastHeard.start;
    wrap.handlePoseLine(sender, fields('D', 7, record(9, 1)));
    assert(!wrap.mRemotes.at("sender|sender").mHasBaseline && wrap.requests == 1);
    assert(wrap.displayed == display && wrap.applies == 4);
    assert(wrap.mRemotes.at("sender|sender").mLastHeard.start == heard);
    before = snapshot(wrap);
    wrap.handlePoseLine(sender, fields('D', 6, record(1, 8), 2, 2));
    assert(snapshot(wrap) == before);
    wrap.handlePoseLine(sender, fields('F', 8, record(8, 1)));
    assert(wrap.mRemotes.at("sender|sender").mHasBaseline && wrap.applies == 5);

    // Full completion repairs incomplete delta assembly; older pending parts cannot undo it.
    wrap.handlePoseLine(sender, fields('D', 9, record(8, 8), 1, 2));
    wrap.handlePoseLine(sender, fields('F', 10, "")); // empty full validly releases everything
    assert(wrap.displayed.at("sender|sender").empty());
    wrap.handlePoseLine(sender, fields('D', 15, record(1, 1)));
    assert(wrap.mRemotes.at("sender|sender").mHasBaseline && wrap.applies == 7);

    SLPoseSync failed;
    failed.application_allowed = false;
    failed.handlePoseLine(sender, fields('F', 1, record(1, 1)));
    assert(!failed.mRemotes.at("sender|sender").mHasBaseline && failed.applies == 0);

    // A delta without baseline requests full, without creating a motion or liveness.
    SLPoseSync unbased;
    unbased.handlePoseLine(sender, fields('D', 2, record(1, 1), 1, 2));
    assert(unbased.requests == 0 && unbased.starts == 0);
    const auto unbased_heard = unbased.mRemotes.at("sender|sender").mLastHeard.start;
    LLTimer::now += 1;
    unbased.handlePoseLine(sender, fields('D', 2, record(2, 1), 2, 2));
    assert(unbased.requests == 1 && unbased.starts == 0);
    assert(unbased.mRemotes.at("sender|sender").mLastHeard.start == unbased_heard);

    SLPoseSync stop_wrap;
    stop_wrap.handlePoseLine(sender, fields('F', 65535, record(1, 1)));
    stop_wrap.handlePoseLine(sender, fields('L', 30000, ""));
    stop_wrap.handlePoseLine(sender, fields('X', 0, ""));
    before = snapshot(stop_wrap);
    stop_wrap.handlePoseLine(sender, fields('F', 65535, record(1, 1)));
    assert(snapshot(stop_wrap) == before && stop_wrap.stops == 1);
    stop_wrap.handlePoseLine(sender, fields('L', 65535, ""));
    stop_wrap.handlePoseLine(sender, fields('F', 1, record(1, 1)));
    assert(stop_wrap.starts == 2);
    // Expiry/revocation drops the whole Remote (including ordering/assembly state).
    stop_wrap.dropRemote("sender|sender", true);
    stop_wrap.handlePoseLine(sender, fields('F', 0, record(1, 1)));
    assert(stop_wrap.starts == 3 && stop_wrap.mRemotes.at("sender|sender").mLastSeq == 0);

    // A D cannot safely build on an incomplete newer full either: that full may have
    // changed bones omitted by the D. Retain the last display and request another full.
    SLPoseSync lost_full;
    lost_full.handlePoseLine(sender, fields('F', 1, record(1, 1)));
    const auto full_display = lost_full.displayed;
    lost_full.handlePoseLine(sender, fields('F', 2, record(1, 8), 1, 2));
    const auto full_heard = lost_full.mRemotes.at("sender|sender").mLastHeard.start;
    lost_full.handlePoseLine(sender, fields('D', 3, record(2, 1)));
    assert(lost_full.requests == 1 && lost_full.applies == 1);
    assert(!lost_full.mRemotes.at("sender|sender").mHasBaseline && lost_full.displayed == full_display);
    assert(lost_full.mRemotes.at("sender|sender").mLastHeard.start == full_heard);
    before = snapshot(lost_full);
    lost_full.handlePoseLine(sender, fields('F', 2, record(2, 1), 2, 2));
    assert(snapshot(lost_full) == before);
    lost_full.handlePoseLine(sender, fields('F', 4, record(2, 1)));
    assert(lost_full.applies == 2 && lost_full.mRemotes.at("sender|sender").mHasBaseline);

    // A maximum-sized assembly is accepted; a malformed later part never partly applies.
    SLPoseSync maximum;
    std::string max_part;
    for (unsigned i = 0; i < 300; ++i) max_part += record(1, 8);
    for (unsigned part = 1; part < 16; ++part)
        maximum.handlePoseLine(sender, fields('F', 1, max_part, part, 16));
    assert(maximum.starts == 0);
    malformed(maximum, fields('F', 1, max_part + "x", 16, 16));
    maximum.handlePoseLine(sender, fields('F', 1, max_part, 16, 16));
    assert(maximum.starts == 1 && maximum.applies == 1);

    // Unknown meta type and unknown bone index preserve v1 forward compatibility.
    SLPoseSyncParser::ParsedPose parsed;
    assert(SLPoseSyncParser::parseRecords(record(255, 2, 'Z') + record(254, 1), parsed));
    assert(parsed.ease_ms == -1 && parsed.records.size() == 1 && parsed.records[0].index == 254);
    assert(SLPoseSyncParser::parseRecords(ease, parsed) && parsed.ease_ms == 300);
    for (U8 flags : {1, 2, 3, 4, 5, 6, 7, 8})
        assert(SLPoseSyncParser::parseRecords(record(1, flags), parsed));
    std::string limit;
    for (unsigned i = 0; i < 300; ++i) limit += record(1, 8);
    assert(SLPoseSyncParser::parseRecords(limit, parsed) && parsed.records.size() == 300);
    assert(!SLPoseSyncParser::parseRecords(limit + record(1, 8), parsed) && parsed.records.size() == 300);

    // At most 64 active/partial/stopped streams and 256 sender warnings.
    SLPoseSync bounded;
    for (unsigned i = 0; i < 1000; ++i)
    {
        const LLUUID from{"peer" + std::to_string(i)};
        bounded.handlePoseLine(from, fields('F', 1, record(1, 1), 1, 16));
        bounded.rejectPose(from);
    }
    assert(bounded.mRemotes.size() == MAX_REMOTES && bounded.mMalformedFrom.size() == MAX_RATE_ENTRIES);
    const auto log_size = warning_log.str().size();
    bounded.rejectPose(LLUUID{"peer0"});
    assert(warning_log.str().size() == log_size);
    LLTimer::now += MALFORMED_LOG_COOLDOWN;
    bounded.rejectPose(LLUUID{"peer0"});
    assert(bounded.mMalformedFrom.size() == 1 && warning_log.str().size() > log_size);
    std::cout << "pose-sync: production parser/receiver atomic rejection, multipart F/D, ordering/wrap, bounds PASS\n";
}
