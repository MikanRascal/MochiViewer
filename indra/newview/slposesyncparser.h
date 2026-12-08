/**
 * @file slposesyncparser.h
 * @brief CPU-only pose message validation and bounded assembly (#1693).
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

#ifndef SL_POSESYNCPARSER_H
#define SL_POSESYNCPARSER_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

// No viewer state is touched here. Only a complete, validated ParsedPose may reach
// the posing engine; incomplete messages live in a separate, bounded assembly.
namespace SLPoseSyncParser
{
constexpr size_t MAX_LINE_BYTES = 900;
constexpr size_t MAX_DATA_BYTES = 600;
constexpr unsigned MAX_PARTS = 16;
constexpr size_t MAX_DATA_CHARS = (MAX_DATA_BYTES * 4 + 2) / 3;
constexpr std::uint8_t FLAG_ROTATION = 1;
constexpr std::uint8_t FLAG_POSITION = 2;
constexpr std::uint8_t FLAG_SCALE = 4;
constexpr std::uint8_t FLAG_RELEASED = 8;
constexpr std::uint8_t META_INDEX = 255;
constexpr size_t META_PAYLOAD = 6;
constexpr std::uint8_t META_EASE = 'E';

struct Record
{
    std::uint8_t index = 0;
    std::uint8_t flags = 0;
    std::string payload;
};

struct ParsedPose
{
    std::vector<Record> records;
    int ease_ms = -1;
};

inline bool parseRecords(const std::string& data, ParsedPose& output)
{
    if (data.size() > MAX_DATA_BYTES)
        return false;
    ParsedPose parsed;
    size_t at = 0;
    while (at < data.size())
    {
        if (data.size() - at < 2)
            return false;
        Record record;
        record.index = static_cast<std::uint8_t>(data[at++]);
        record.flags = static_cast<std::uint8_t>(data[at++]);
        const unsigned flags = record.flags;
        // A release has no transforms. Unknown bits cannot be skipped safely.
        if (!flags || (flags & ~15u) || ((flags & FLAG_RELEASED) && flags != FLAG_RELEASED))
            return false;
        if (record.index == META_INDEX && flags != FLAG_POSITION)
            return false;
        const size_t bytes = 6 * (!!(flags & FLAG_ROTATION) + !!(flags & FLAG_POSITION) + !!(flags & FLAG_SCALE));
        if (data.size() - at < bytes)
            return false;
        if (record.index == META_INDEX)
        {
            const auto* p = reinterpret_cast<const std::uint8_t*>(data.data() + at);
            if (p[0] == META_EASE)
                parsed.ease_ms = (static_cast<unsigned>(p[1]) << 8) | p[2];
            // Unknown meta types and unknown bone indices retain v1 skip behavior.
        }
        else
        {
            record.payload = data.substr(at, bytes);
            parsed.records.push_back(std::move(record));
        }
        at += bytes;
    }
    output = std::move(parsed);
    return true;
}

inline bool parseNumber(const std::string& text, unsigned limit, unsigned& output)
{
    if (text.empty())
        return false;
    unsigned value = 0;
    for (char ch : text)
    {
        if (ch < '0' || ch > '9')
            return false;
        const unsigned digit = static_cast<unsigned>(ch - '0');
        if (digit > limit || value > (limit - digit) / 10)
            return false;
        value = value * 10 + digit;
    }
    output = value;
    return true;
}

struct ParsedLine
{
    char kind = 0;
    unsigned seq = 0;
    unsigned part = 0;
    unsigned total = 0;
    ParsedPose pose;
};

// Use the viewer's production base64 decoder, injected to keep this header CPU-only.
template<class Decode>
bool parseLine(const std::vector<std::string>& fields, Decode decode, ParsedLine& output)
{
    if (fields.size() != 6 || fields[0] != "P1")
        return false;
    size_t line_bytes = fields.size() - 1;
    for (const auto& field : fields)
    {
        if (field.size() > MAX_LINE_BYTES - line_bytes)
            return false;
        line_bytes += field.size();
    }
    if (fields[2] != "F" && fields[2] != "D" && fields[2] != "X")
        return false;
    ParsedLine parsed;
    parsed.kind = fields[2][0];
    const size_t slash = fields[3].find('/');
    if (!parseNumber(fields[1], 65535, parsed.seq) || slash == std::string::npos ||
        !parseNumber(fields[3].substr(0, slash), MAX_PARTS, parsed.part) ||
        !parseNumber(fields[3].substr(slash + 1), MAX_PARTS, parsed.total) ||
        parsed.part < 1 || parsed.part > parsed.total)
        return false;
    if (parsed.kind == 'X')
    {
        if (parsed.part != 1 || parsed.total != 1 || !fields[5].empty())
            return false;
    }
    else
    {
        std::string decoded;
        // A one-character tail is never an unpadded base64url encoding.
        if (fields[5].size() > MAX_DATA_CHARS || fields[5].size() % 4 == 1 ||
            !decode(fields[5], decoded) || !parseRecords(decoded, parsed.pose))
            return false;
    }
    output = std::move(parsed);
    return true;
}

// Sender sequences are global, so gaps are allowed. Exactly half a U16 turn is
// ambiguous and rejected, along with duplicates and older messages.
inline bool newer(unsigned incoming, unsigned previous)
{
    const auto distance = static_cast<std::uint16_t>(incoming - previous);
    return distance != 0 && distance < 32768;
}

enum class AssemblyResult { Pending, Complete, CompleteAfterGap, Invalid, Ignored };

class Assembly
{
public:
    AssemblyResult accept(const ParsedLine& line, ParsedPose& output)
    {
        if (line.kind != 'F' && line.kind != 'D')
            return AssemblyResult::Invalid;
        if (!mParts.empty())
        {
            if (mSeq == line.seq && (mTotal != line.total || mKind != line.kind))
                return AssemblyResult::Invalid;
            if (mSeq != line.seq && !newer(line.seq, mSeq))
                return AssemblyResult::Ignored;
            if (mSeq != line.seq && mKind == 'D')
                mInterrupted = true;
        }
        if (mParts.empty() || mSeq != line.seq)
        {
            mParts.clear();
            mSeq = line.seq;
            mTotal = line.total;
            mKind = line.kind;
        }
        mParts[line.part] = line.pose;
        if (mParts.size() != mTotal)
            return AssemblyResult::Pending;
        ParsedPose complete;
        for (const auto& entry : mParts)
        {
            const ParsedPose& chunk = entry.second;
            complete.records.insert(complete.records.end(), chunk.records.begin(), chunk.records.end());
            if (chunk.ease_ms >= 0)
                complete.ease_ms = chunk.ease_ms;
        }
        const bool interrupted = mInterrupted;
        clear();
        output = std::move(complete);
        return interrupted ? AssemblyResult::CompleteAfterGap : AssemblyResult::Complete;
    }

    bool pendingBefore(unsigned seq) const
    {
        return !mParts.empty() && newer(seq, mSeq);
    }

    void clear()
    {
        mParts.clear();
        mInterrupted = false;
    }

private:
    bool mInterrupted = false;
    unsigned mSeq = 0;
    unsigned mTotal = 0;
    char mKind = 0;
    std::map<unsigned, ParsedPose> mParts; // <= MAX_PARTS, each <= MAX_DATA_BYTES on wire
};
}

#endif // SL_POSESYNCPARSER_H
