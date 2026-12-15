/**
 * @file slupdatepatch.h
 * @brief Delta patching engine for Mochi Viewer: signed file-index parsing, ZIP byte-range
 *        coalescing/extraction, and MZDIFF1 binary patch application.
 *
 * Free of viewer headers (std, zlib, OpenSSL, Boost.JSON) so it compiles directly into the
 * viewer, standalone Linux apply mode, and offline C++ regression tests.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Mochi Viewer Source Code
 * Copyright (C) 2026, Mochi Viewer contributors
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

#ifndef SL_SLUPDATEPATCH_H
#define SL_SLUPDATEPATCH_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace SLUpdatePatch
{
    // Wire format magic for binary deltas (header: 8B magic + 4x LE uint64 = 40 bytes).
    constexpr char MZDIFF_MAGIC[8] = { 'M', 'Z', 'D', 'I', 'F', 'F', '1', '\0' };
    constexpr unsigned long long MAX_PATCH_OUTPUT_BYTES = 2ull << 30;  // 2 GiB safety ceiling
    constexpr unsigned long long MAX_FILES_INDEX_BYTES  = 32ull << 20; // 32 MiB decompressed JSON ceiling

    // One file in a release tree, indexed into the release's non-solid ZIP archive.
    struct FileEntry
    {
        std::string        path;        // normalized forward-slash relative path
        std::string        sha256;      // 64 lowercase hex
        unsigned long long raw_size    = 0;
        unsigned long long zip_offset  = 0; // byte offset of ZIP Local File Header (PK\x03\x04)
        unsigned long long comp_size   = 0; // compressed payload bytes
        unsigned long long entry_bytes = 0; // total bytes from Local File Header to end of payload
        int                method      = 8; // 0 = STORE, 8 = DEFLATE
        unsigned int       mode        = 0644; // POSIX permission bits (Linux)
    };

    // Binary delta describing how to transform one local file (from_sha256) into to_sha256.
    struct DeltaEntry
    {
        std::string        path;
        std::string        from_sha256;
        std::string        to_sha256;
        std::string        url;
        std::string        sha256;
        unsigned long long size = 0;
    };

    // Coalesced HTTP Range batch covering one or more FileEntry records in a release ZIP.
    struct RangeBatch
    {
        unsigned long long     first_byte = 0; // inclusive
        unsigned long long     last_byte  = 0; // inclusive
        std::vector<FileEntry> entries;
    };

    // Strict relative-path validator: rejects empty paths, leading slashes, "..", ":",
    // backslashes, control characters, and Windows reserved device names.
    bool isSafeRelPath(const std::string& path);

    // Decompresses a gzip-encoded file index (.files.json.gz) and validates every entry.
    bool parseFilesIndexGz(const std::string& gz_path, std::vector<FileEntry>& out, std::string& error);

    // Parses an already-decompressed file index JSON string and validates every entry.
    bool parseFilesIndexJson(const std::string& json_text, std::vector<FileEntry>& out, std::string& error);

    // Groups FileEntries sorted by zip_offset into coalesced HTTP Range batches.
    // Large single entries (> max_batch) are emitted in their own dedicated batch.
    void coalesceZipRanges(const std::vector<FileEntry>& needed,
                           std::vector<RangeBatch>& out,
                           unsigned long long max_gap   = 64ull * 1024,
                           unsigned long long max_batch = 4ull * 1024 * 1024);

    // Extracts one ZIP entry from an in-memory HTTP Range response buffer, verifies
    // uncompressed size and SHA-256, and writes it atomically to out_path.
    bool extractZipEntryFromBuffer(const uint8_t* batch_buf,
                                   size_t batch_len,
                                   unsigned long long batch_start_offset,
                                   const FileEntry& entry,
                                   const std::string& out_path,
                                   std::string& error);

    // Extracts one ZIP entry from a downloaded slice file (starting at file_start_offset
    // in the remote ZIP), streaming inflate with bounded RAM and verifying SHA-256.
    bool extractZipEntryFromFile(const std::string& slice_path,
                                 unsigned long long file_start_offset,
                                 const FileEntry& entry,
                                 const std::string& out_path,
                                 std::string& error);

    // Applies a verified MZDIFF1 binary patch from old_path + patch_path -> out_path.
    // Streams all three zlib streams in bounded RAM, enforces exact output size and
    // expected_to_sha256, and removes out_path on any failure.
    bool applyBinaryPatch(const std::string& old_path,
                          const std::string& patch_path,
                          const std::string& out_path,
                          const std::string& expected_to_sha256,
                          unsigned long long expected_to_size,
                          std::string& error);
}

#endif // SL_SLUPDATEPATCH_H
