/**
 * @file slupdatepatch.cpp
 * @brief Delta patching engine: signed file-index parsing, ZIP range extraction, and
 *        bounded-RAM MZDIFF1 binary patch application.
 */

#include "slupdatepatch.h"

#include "slupdateverify.h"

#include <boost/json.hpp>
#include <openssl/evp.h>
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <set>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    struct FileCloser { void operator()(FILE* f) const { if (f) std::fclose(f); } };
    struct MdCtxDeleter { void operator()(EVP_MD_CTX* c) const { EVP_MD_CTX_free(c); } };

    using FilePtr = std::unique_ptr<FILE, FileCloser>;

    uint16_t read_u16le(const uint8_t* p)
    {
        return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    }

    uint32_t read_u32le(const uint8_t* p)
    {
        return (uint32_t)p[0]
             | ((uint32_t)p[1] << 8)
             | ((uint32_t)p[2] << 16)
             | ((uint32_t)p[3] << 24);
    }

    uint64_t read_u64le(const uint8_t* p)
    {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
        {
            v |= ((uint64_t)p[i]) << (8 * i);
        }
        return v;
    }

    int64_t read_i64le(const uint8_t* p)
    {
        uint64_t u = read_u64le(p);
        int64_t s = 0;
        std::memcpy(&s, &u, sizeof(s));
        return s;
    }

    bool is_hex_lower(const std::string& s)
    {
        if (s.size() != 64) return false;
        for (char c : s)
        {
            const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            if (!ok) return false;
        }
        return true;
    }

    bool seek64(FILE* f, uint64_t pos)
    {
#if defined(_WIN32)
        return _fseeki64(f, static_cast<long long>(pos), SEEK_SET) == 0;
#else
        return fseeko(f, static_cast<off_t>(pos), SEEK_SET) == 0;
#endif
    }

    bool file_size64(FILE* f, uint64_t& out)
    {
#if defined(_WIN32)
        if (_fseeki64(f, 0, SEEK_END) != 0) return false;
        long long sz = _ftelli64(f);
        if (sz < 0) return false;
        out = static_cast<uint64_t>(sz);
        return _fseeki64(f, 0, SEEK_SET) == 0;
#else
        if (fseeko(f, 0, SEEK_END) != 0) return false;
        off_t sz = ftello(f);
        if (sz < 0) return false;
        out = static_cast<uint64_t>(sz);
        return fseeko(f, 0, SEEK_SET) == 0;
#endif
    }

    std::string digest_to_hex(const unsigned char* md, unsigned int len)
    {
        static const char* digits = "0123456789abcdef";
        std::string hex;
        hex.reserve(len * 2);
        for (unsigned int i = 0; i < len; ++i)
        {
            hex.push_back(digits[md[i] >> 4]);
            hex.push_back(digits[md[i] & 15]);
        }
        return hex;
    }

    bool is_windows_reserved_name(const std::string& segment)
    {
        std::string stem = segment;
        const size_t dot = stem.find('.');
        if (dot != std::string::npos) stem.resize(dot);
        for (char& c : stem)
        {
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        }
        if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL") return true;
        if (stem.size() == 4
            && ((stem.compare(0, 3, "COM") == 0) || (stem.compare(0, 3, "LPT") == 0))
            && stem[3] >= '1' && stem[3] <= '9')
        {
            return true;
        }
        return false;
    }

    // Streaming zlib reader bounded to an exact [offset, offset + comp_size) slice of a file.
    class BoundedZlibReader
    {
    public:
        BoundedZlibReader() = default;
        ~BoundedZlibReader()
        {
            if (mInit) inflateEnd(&mZ);
        }

        BoundedZlibReader(const BoundedZlibReader&) = delete;
        BoundedZlibReader& operator=(const BoundedZlibReader&) = delete;

        bool open(const std::string& path, uint64_t offset, uint64_t comp_size, int window_bits, std::string& error)
        {
            mFile.reset(std::fopen(path.c_str(), "rb"));
            if (!mFile)
            {
                error = "cannot open compressed stream file";
                return false;
            }
            if (!seek64(mFile.get(), offset))
            {
                error = "cannot seek compressed stream";
                return false;
            }
            mRemaining = comp_size;
            std::memset(&mZ, 0, sizeof(mZ));
            if (inflateInit2(&mZ, window_bits) != Z_OK)
            {
                error = "inflateInit2 failed";
                return false;
            }
            mInit = true;
            mEof = false;
            return true;
        }

        // Reads exactly `want` decompressed bytes. Returns false if stream ends early or errors.
        bool readExact(uint8_t* dst, size_t want, std::string& error)
        {
            size_t got = 0;
            while (got < want)
            {
                if (mEof)
                {
                    error = "unexpected end of compressed stream";
                    return false;
                }
                if (mZ.avail_in == 0 && mRemaining > 0)
                {
                    const size_t chunk = (size_t)std::min<uint64_t>(mRemaining, sizeof(mInBuf));
                    const size_t n = std::fread(mInBuf, 1, chunk, mFile.get());
                    if (n != chunk)
                    {
                        error = "short read from compressed stream";
                        return false;
                    }
                    mRemaining -= n;
                    mZ.next_in = mInBuf;
                    mZ.avail_in = (uInt)n;
                }
                const size_t step = std::min<size_t>(want - got, 1u << 20);
                mZ.next_out = dst + got;
                mZ.avail_out = (uInt)step;
                const int rc = inflate(&mZ, Z_NO_FLUSH);
                const size_t produced = step - mZ.avail_out;
                got += produced;
                if (rc == Z_STREAM_END)
                {
                    mEof = true;
                    if (got < want)
                    {
                        error = "truncated compressed stream";
                        return false;
                    }
                    return true;
                }
                if (rc != Z_OK)
                {
                    error = "zlib inflate error";
                    return false;
                }
                if (produced == 0 && mZ.avail_in == 0 && mRemaining == 0)
                {
                    error = "incomplete compressed stream";
                    return false;
                }
            }
            return true;
        }

        // Ensures the stream hits Z_STREAM_END with no extra trailing uncompressed bytes.
        bool finish(std::string& error)
        {
            if (mEof) return true;
            uint8_t probe = 0;
            for (;;)
            {
                if (mZ.avail_in == 0 && mRemaining > 0)
                {
                    const size_t chunk = (size_t)std::min<uint64_t>(mRemaining, sizeof(mInBuf));
                    const size_t n = std::fread(mInBuf, 1, chunk, mFile.get());
                    if (n != chunk)
                    {
                        error = "short read finalizing compressed stream";
                        return false;
                    }
                    mRemaining -= n;
                    mZ.next_in = mInBuf;
                    mZ.avail_in = (uInt)n;
                }
                mZ.next_out = &probe;
                mZ.avail_out = 1;
                const int rc = inflate(&mZ, Z_NO_FLUSH);
                if (mZ.avail_out == 0)
                {
                    error = "unexpected trailing data in compressed stream";
                    return false;
                }
                if (rc == Z_STREAM_END)
                {
                    mEof = true;
                    return true;
                }
                if (rc != Z_OK || (mZ.avail_in == 0 && mRemaining == 0))
                {
                    error = "compressed stream did not reach Z_STREAM_END";
                    return false;
                }
            }
        }

    private:
        FilePtr  mFile;
        z_stream mZ{};
        bool     mInit = false;
        bool     mEof  = false;
        uint64_t mRemaining = 0;
        uint8_t  mInBuf[64 * 1024]{};
    };

    bool ensure_parent_dir(const std::string& path, std::string& error)
    {
        std::error_code ec;
        const fs::path p = fs::path(path).parent_path();
        if (!p.empty())
        {
            fs::create_directories(p, ec);
            if (ec)
            {
                error = "cannot create directory " + p.string() + ": " + ec.message();
                return false;
            }
        }
        return true;
    }

    bool atomic_move_in(const std::string& tmp_path, const std::string& out_path, std::string& error)
    {
        std::error_code ec;
        fs::remove(out_path, ec);
        ec.clear();
        fs::rename(tmp_path, out_path, ec);
        if (ec)
        {
            std::error_code rm_ec;
            fs::remove(tmp_path, rm_ec);
            error = "cannot finalize " + out_path + ": " + ec.message();
            return false;
        }
        return true;
    }

    bool parse_zip_local_header(const uint8_t* hdr, size_t avail, const SLUpdatePatch::FileEntry& entry,
                                size_t& data_offset_out, std::string& error)
    {
        if (avail < 30)
        {
            error = "ZIP local header truncated for " + entry.path;
            return false;
        }
        if (read_u32le(hdr) != 0x04034b50u)
        {
            error = "bad ZIP local header signature for " + entry.path;
            return false;
        }
        const uint16_t method    = read_u16le(hdr + 8);
        const uint16_t name_len  = read_u16le(hdr + 26);
        const uint16_t extra_len = read_u16le(hdr + 28);
        if ((int)method != entry.method || (method != 0 && method != 8))
        {
            error = "unexpected ZIP compression method for " + entry.path;
            return false;
        }
        const size_t data_off = 30u + (size_t)name_len + (size_t)extra_len;
        if (data_off > avail || entry.comp_size > avail - data_off)
        {
            error = "ZIP entry payload out of bounds for " + entry.path;
            return false;
        }
        data_offset_out = data_off;
        return true;
    }
}

namespace SLUpdatePatch
{
    bool isSafeRelPath(const std::string& path)
    {
        if (path.empty() || path.size() > 512) return false;
        if (path.front() == '/' || path.back() == '/') return false;
        for (unsigned char c : path)
        {
            if (c < 0x20 || c == 0x7f || c == '\\' || c == ':' || c == '*' || c == '?'
                || c == '"' || c == '<' || c == '>' || c == '|')
            {
                return false;
            }
        }
        size_t pos = 0;
        while (pos < path.size())
        {
            size_t slash = path.find('/', pos);
            if (slash == std::string::npos) slash = path.size();
            const std::string seg = path.substr(pos, slash - pos);
            if (seg.empty() || seg == "." || seg == "..") return false;
            if (seg.back() == ' ' || seg.back() == '.') return false;
            if (is_windows_reserved_name(seg)) return false;
            pos = slash + 1;
        }
        return true;
    }

    bool parseFilesIndexJson(const std::string& json_text, std::vector<FileEntry>& out, std::string& error)
    {
        out.clear();
        if (json_text.empty() || json_text.size() > MAX_FILES_INDEX_BYTES)
        {
            error = "file index JSON size out of bounds";
            return false;
        }
        boost::system::error_code ec;
        const boost::json::value doc = boost::json::parse(json_text, ec);
        if (ec || !doc.is_object())
        {
            error = "file index is not a JSON object";
            return false;
        }
        const boost::json::object& root = doc.as_object();
        const boost::json::value* schema = root.if_contains("schema");
        if (!schema || !schema->is_int64() || schema->as_int64() != 1)
        {
            error = "unsupported file index schema";
            return false;
        }
        const boost::json::value* files = root.if_contains("files");
        if (!files || !files->is_array() || files->as_array().empty() || files->as_array().size() > 100000)
        {
            error = "file index has invalid files array";
            return false;
        }

        std::set<std::string> seen;
        out.reserve(files->as_array().size());
        for (const boost::json::value& item : files->as_array())
        {
            if (!item.is_object())
            {
                error = "file index entry is not an object";
                return false;
            }
            const boost::json::object& o = item.as_object();
            auto get_str = [&](const char* k) -> std::string {
                const boost::json::value* v = o.if_contains(k);
                return v && v->is_string() ? std::string(v->as_string()) : std::string();
            };
            auto get_u64 = [&](const char* k, unsigned long long& dst, bool required = true) -> bool {
                const boost::json::value* v = o.if_contains(k);
                if (!v) return !required;
                if (v->is_int64() && v->as_int64() >= 0) { dst = (unsigned long long)v->as_int64(); return true; }
                if (v->is_uint64()) { dst = (unsigned long long)v->as_uint64(); return true; }
                return false;
            };

            FileEntry e;
            e.path   = get_str("p");
            e.sha256 = get_str("h");
            unsigned long long method_u = 8, mode_u = 0644;
            if (!isSafeRelPath(e.path) || !seen.insert(e.path).second)
            {
                error = "invalid or duplicate path in file index: " + e.path;
                return false;
            }
            if (!is_hex_lower(e.sha256)
                || !get_u64("s", e.raw_size)
                || !get_u64("o", e.zip_offset)
                || !get_u64("c", e.comp_size)
                || !get_u64("e", e.entry_bytes)
                || !get_u64("m", method_u, false)
                || !get_u64("x", mode_u, false))
            {
                error = "malformed metadata for " + e.path;
                return false;
            }
            if ((method_u != 0 && method_u != 8)
                || e.raw_size > MAX_PATCH_OUTPUT_BYTES
                || e.entry_bytes < 30 + e.comp_size
                || e.zip_offset > (std::numeric_limits<unsigned long long>::max() - e.entry_bytes))
            {
                error = "invalid ZIP range bounds for " + e.path;
                return false;
            }
            e.method = (int)method_u;
            e.mode   = (unsigned int)(mode_u & 0777u);
            out.push_back(std::move(e));
        }
        return true;
    }

    bool parseFilesIndexGz(const std::string& gz_path, std::vector<FileEntry>& out, std::string& error)
    {
        FilePtr f(std::fopen(gz_path.c_str(), "rb"));
        if (!f)
        {
            error = "cannot open file index " + gz_path;
            return false;
        }
        z_stream zs{};
        if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK)
        {
            error = "inflateInit2 failed for gzip index";
            return false;
        }
        struct ZGuard { z_stream* z; ~ZGuard() { inflateEnd(z); } } guard{ &zs };

        std::string json_text;
        uint8_t in_buf[32 * 1024];
        uint8_t out_buf[64 * 1024];
        int rc = Z_OK;
        while (rc != Z_STREAM_END)
        {
            if (zs.avail_in == 0)
            {
                const size_t n = std::fread(in_buf, 1, sizeof(in_buf), f.get());
                if (n == 0)
                {
                    if (std::ferror(f.get())) { error = "read error on gzip index"; return false; }
                    error = "truncated gzip file index";
                    return false;
                }
                zs.next_in = in_buf;
                zs.avail_in = (uInt)n;
            }
            zs.next_out = out_buf;
            zs.avail_out = sizeof(out_buf);
            rc = inflate(&zs, Z_NO_FLUSH);
            if (rc != Z_OK && rc != Z_STREAM_END)
            {
                error = "gzip decompression failed for file index";
                return false;
            }
            const size_t produced = sizeof(out_buf) - zs.avail_out;
            if (json_text.size() + produced > MAX_FILES_INDEX_BYTES)
            {
                error = "decompressed file index exceeds size limit";
                return false;
            }
            json_text.append(reinterpret_cast<const char*>(out_buf), produced);
        }
        return parseFilesIndexJson(json_text, out, error);
    }

    void coalesceZipRanges(const std::vector<FileEntry>& needed,
                           std::vector<RangeBatch>& out,
                           unsigned long long max_gap,
                           unsigned long long max_batch)
    {
        out.clear();
        if (needed.empty()) return;
        std::vector<FileEntry> sorted = needed;
        std::sort(sorted.begin(), sorted.end(), [](const FileEntry& a, const FileEntry& b) {
            return a.zip_offset < b.zip_offset;
        });

        for (const FileEntry& e : sorted)
        {
            const unsigned long long e_first = e.zip_offset;
            const unsigned long long e_last  = e.zip_offset + e.entry_bytes - 1;
            if (!out.empty())
            {
                RangeBatch& cur = out.back();
                const unsigned long long gap = (e_first > cur.last_byte + 1) ? (e_first - (cur.last_byte + 1)) : 0;
                const unsigned long long new_last = std::max(cur.last_byte, e_last);
                const unsigned long long merged_len = (new_last - cur.first_byte) + 1;
                if (gap <= max_gap && merged_len <= max_batch)
                {
                    cur.last_byte = new_last;
                    cur.entries.push_back(e);
                    continue;
                }
            }
            RangeBatch b;
            b.first_byte = e_first;
            b.last_byte  = e_last;
            b.entries.push_back(e);
            out.push_back(std::move(b));
        }
    }

    bool extractZipEntryFromBuffer(const uint8_t* batch_buf,
                                   size_t batch_len,
                                   unsigned long long batch_start_offset,
                                   const FileEntry& entry,
                                   const std::string& out_path,
                                   std::string& error)
    {
        if (!batch_buf || entry.zip_offset < batch_start_offset)
        {
            error = "ZIP entry offset before batch start for " + entry.path;
            return false;
        }
        const unsigned long long rel = entry.zip_offset - batch_start_offset;
        if (rel >= batch_len || entry.entry_bytes > batch_len - rel)
        {
            error = "ZIP entry outside batch buffer for " + entry.path;
            return false;
        }
        size_t data_off = 0;
        if (!parse_zip_local_header(batch_buf + rel, (size_t)entry.entry_bytes, entry, data_off, error))
        {
            return false;
        }
        if (!ensure_parent_dir(out_path, error)) return false;

        const std::string tmp_path = out_path + ".tmp";
        FilePtr out(std::fopen(tmp_path.c_str(), "wb"));
        if (!out)
        {
            error = "cannot create " + tmp_path;
            return false;
        }
        auto fail = [&](const std::string& msg) {
            out.reset();
            std::error_code ec;
            fs::remove(tmp_path, ec);
            error = msg;
            return false;
        };

        std::unique_ptr<EVP_MD_CTX, MdCtxDeleter> md(EVP_MD_CTX_new());
        if (!md || EVP_DigestInit_ex(md.get(), EVP_sha256(), nullptr) != 1)
        {
            return fail("OpenSSL SHA-256 init failed");
        }

        const uint8_t* payload = batch_buf + rel + data_off;
        unsigned long long written = 0;
        if (entry.method == 0)
        {
            if (entry.comp_size != entry.raw_size)
            {
                return fail("STORE entry size mismatch for " + entry.path);
            }
            if (entry.raw_size > 0)
            {
                if (std::fwrite(payload, 1, (size_t)entry.raw_size, out.get()) != (size_t)entry.raw_size
                    || EVP_DigestUpdate(md.get(), payload, (size_t)entry.raw_size) != 1)
                {
                    return fail("write/hash failed for " + entry.path);
                }
                written = entry.raw_size;
            }
        }
        else
        {
            z_stream zs{};
            if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)
            {
                return fail("inflateInit2 failed for " + entry.path);
            }
            struct ZGuard { z_stream* z; ~ZGuard() { inflateEnd(z); } } guard{ &zs };

            const uint8_t* in_ptr = payload;
            unsigned long long in_rem = entry.comp_size;
            uint8_t out_buf[64 * 1024];
            int rc = Z_OK;
            while (rc != Z_STREAM_END)
            {
                if (zs.avail_in == 0 && in_rem > 0)
                {
                    const uInt feed = (uInt)std::min<unsigned long long>(in_rem, 1u << 20);
                    zs.next_in = const_cast<Bytef*>(in_ptr);
                    zs.avail_in = feed;
                    in_ptr += feed;
                    in_rem -= feed;
                }
                zs.next_out = out_buf;
                zs.avail_out = sizeof(out_buf);
                rc = inflate(&zs, Z_NO_FLUSH);
                if (rc != Z_OK && rc != Z_STREAM_END)
                {
                    return fail("DEFLATE inflate failed for " + entry.path);
                }
                const size_t produced = sizeof(out_buf) - zs.avail_out;
                if (produced > 0)
                {
                    if (written + produced > entry.raw_size)
                    {
                        return fail("decompressed size exceeds manifest for " + entry.path);
                    }
                    if (std::fwrite(out_buf, 1, produced, out.get()) != produced
                        || EVP_DigestUpdate(md.get(), out_buf, produced) != 1)
                    {
                        return fail("write/hash failed for " + entry.path);
                    }
                    written += produced;
                }
                else if (rc != Z_STREAM_END && zs.avail_in == 0 && in_rem == 0)
                {
                    return fail("truncated DEFLATE stream for " + entry.path);
                }
            }
        }

        if (std::fflush(out.get()) != 0 || std::ferror(out.get()))
        {
            return fail("flush failed for " + entry.path);
        }
        out.reset();

        unsigned char digest_raw[EVP_MAX_MD_SIZE];
        unsigned int digest_len = 0;
        if (EVP_DigestFinal_ex(md.get(), digest_raw, &digest_len) != 1)
        {
            return fail("SHA-256 finalize failed");
        }
        const std::string got_hex = digest_to_hex(digest_raw, digest_len);
        if (written != entry.raw_size || !SLUpdateVerify::sameDigest(got_hex, entry.sha256))
        {
            return fail("SHA-256/size mismatch after extracting " + entry.path);
        }
        return atomic_move_in(tmp_path, out_path, error);
    }

    bool extractZipEntryFromFile(const std::string& slice_path,
                                 unsigned long long file_start_offset,
                                 const FileEntry& entry,
                                 const std::string& out_path,
                                 std::string& error)
    {
        if (entry.zip_offset < file_start_offset)
        {
            error = "ZIP entry offset precedes slice file start for " + entry.path;
            return false;
        }
        FilePtr in(std::fopen(slice_path.c_str(), "rb"));
        if (!in)
        {
            error = "cannot open slice file " + slice_path;
            return false;
        }
        uint64_t slice_size = 0;
        if (!file_size64(in.get(), slice_size))
        {
            error = "cannot stat slice file " + slice_path;
            return false;
        }
        const uint64_t rel = entry.zip_offset - file_start_offset;
        if (rel >= slice_size || entry.entry_bytes > slice_size - rel || !seek64(in.get(), rel))
        {
            error = "ZIP entry out of range in slice file for " + entry.path;
            return false;
        }
        uint8_t hdr[30];
        if (std::fread(hdr, 1, sizeof(hdr), in.get()) != sizeof(hdr))
        {
            error = "short read on ZIP header for " + entry.path;
            return false;
        }
        size_t data_off = 0;
        if (!parse_zip_local_header(hdr, (size_t)entry.entry_bytes, entry, data_off, error))
        {
            return false;
        }
        if (!seek64(in.get(), rel + data_off))
        {
            error = "cannot seek to ZIP payload for " + entry.path;
            return false;
        }
        if (!ensure_parent_dir(out_path, error)) return false;

        const std::string tmp_path = out_path + ".tmp";
        FilePtr out(std::fopen(tmp_path.c_str(), "wb"));
        if (!out)
        {
            error = "cannot create " + tmp_path;
            return false;
        }
        auto fail = [&](const std::string& msg) {
            out.reset();
            std::error_code ec;
            fs::remove(tmp_path, ec);
            error = msg;
            return false;
        };

        std::unique_ptr<EVP_MD_CTX, MdCtxDeleter> md(EVP_MD_CTX_new());
        if (!md || EVP_DigestInit_ex(md.get(), EVP_sha256(), nullptr) != 1)
        {
            return fail("OpenSSL SHA-256 init failed");
        }

        uint8_t in_buf[64 * 1024];
        uint8_t out_buf[64 * 1024];
        unsigned long long written = 0;

        if (entry.method == 0)
        {
            if (entry.comp_size != entry.raw_size) return fail("STORE size mismatch for " + entry.path);
            unsigned long long rem = entry.raw_size;
            while (rem > 0)
            {
                const size_t chunk = (size_t)std::min<unsigned long long>(rem, sizeof(in_buf));
                if (std::fread(in_buf, 1, chunk, in.get()) != chunk
                    || std::fwrite(in_buf, 1, chunk, out.get()) != chunk
                    || EVP_DigestUpdate(md.get(), in_buf, chunk) != 1)
                {
                    return fail("copy/hash failed for " + entry.path);
                }
                rem -= chunk;
                written += chunk;
            }
        }
        else
        {
            z_stream zs{};
            if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return fail("inflateInit2 failed for " + entry.path);
            struct ZGuard { z_stream* z; ~ZGuard() { inflateEnd(z); } } guard{ &zs };

            unsigned long long in_rem = entry.comp_size;
            int rc = Z_OK;
            while (rc != Z_STREAM_END)
            {
                if (zs.avail_in == 0 && in_rem > 0)
                {
                    const size_t chunk = (size_t)std::min<unsigned long long>(in_rem, sizeof(in_buf));
                    if (std::fread(in_buf, 1, chunk, in.get()) != chunk)
                    {
                        return fail("short read on DEFLATE payload for " + entry.path);
                    }
                    in_rem -= chunk;
                    zs.next_in = in_buf;
                    zs.avail_in = (uInt)chunk;
                }
                zs.next_out = out_buf;
                zs.avail_out = sizeof(out_buf);
                rc = inflate(&zs, Z_NO_FLUSH);
                if (rc != Z_OK && rc != Z_STREAM_END)
                {
                    return fail("DEFLATE inflate error for " + entry.path);
                }
                const size_t produced = sizeof(out_buf) - zs.avail_out;
                if (produced > 0)
                {
                    if (written + produced > entry.raw_size)
                    {
                        return fail("decompressed size exceeds manifest for " + entry.path);
                    }
                    if (std::fwrite(out_buf, 1, produced, out.get()) != produced
                        || EVP_DigestUpdate(md.get(), out_buf, produced) != 1)
                    {
                        return fail("write/hash failed for " + entry.path);
                    }
                    written += produced;
                }
                else if (rc != Z_STREAM_END && zs.avail_in == 0 && in_rem == 0)
                {
                    return fail("truncated DEFLATE stream for " + entry.path);
                }
            }
        }

        if (std::fflush(out.get()) != 0 || std::ferror(out.get()))
        {
            return fail("flush failed for " + entry.path);
        }
        out.reset();

        unsigned char digest_raw[EVP_MAX_MD_SIZE];
        unsigned int digest_len = 0;
        if (EVP_DigestFinal_ex(md.get(), digest_raw, &digest_len) != 1)
        {
            return fail("SHA-256 finalize failed");
        }
        const std::string got_hex = digest_to_hex(digest_raw, digest_len);
        if (written != entry.raw_size || !SLUpdateVerify::sameDigest(got_hex, entry.sha256))
        {
            return fail("SHA-256/size mismatch after extracting " + entry.path);
        }
        return atomic_move_in(tmp_path, out_path, error);
    }

    bool applyBinaryPatch(const std::string& old_path,
                          const std::string& patch_path,
                          const std::string& out_path,
                          const std::string& expected_to_sha256,
                          unsigned long long expected_to_size,
                          std::string& error)
    {
        if (!is_hex_lower(expected_to_sha256) || expected_to_size > MAX_PATCH_OUTPUT_BYTES)
        {
            error = "invalid expected patch output metadata";
            return false;
        }
        FilePtr old_f(std::fopen(old_path.c_str(), "rb"));
        if (!old_f)
        {
            error = "cannot open base file " + old_path;
            return false;
        }
        uint64_t old_size = 0;
        if (!file_size64(old_f.get(), old_size))
        {
            error = "cannot stat base file " + old_path;
            return false;
        }

        FilePtr patch_f(std::fopen(patch_path.c_str(), "rb"));
        if (!patch_f)
        {
            error = "cannot open patch file " + patch_path;
            return false;
        }
        uint64_t patch_size = 0;
        if (!file_size64(patch_f.get(), patch_size) || patch_size < 40)
        {
            error = "patch file too small";
            return false;
        }
        uint8_t hdr[40];
        if (std::fread(hdr, 1, sizeof(hdr), patch_f.get()) != sizeof(hdr))
        {
            error = "cannot read patch header";
            return false;
        }
        patch_f.reset();

        if (std::memcmp(hdr, MZDIFF_MAGIC, 8) != 0)
        {
            error = "invalid MZDIFF1 patch magic";
            return false;
        }
        const uint64_t new_size   = read_u64le(hdr + 8);
        const uint64_t ctrl_len   = read_u64le(hdr + 16);
        const uint64_t diff_len   = read_u64le(hdr + 24);
        const uint64_t extra_len  = read_u64le(hdr + 32);

        if (new_size != expected_to_size || new_size > MAX_PATCH_OUTPUT_BYTES)
        {
            error = "patch output size does not match signed manifest";
            return false;
        }
        if (ctrl_len > patch_size - 40
            || diff_len > patch_size - 40 - ctrl_len
            || extra_len != patch_size - 40 - ctrl_len - diff_len)
        {
            error = "patch stream lengths do not match patch file size";
            return false;
        }

        BoundedZlibReader ctrl_r, diff_r, extra_r;
        if (!ctrl_r.open(patch_path, 40, ctrl_len, MAX_WBITS, error)
            || !diff_r.open(patch_path, 40 + ctrl_len, diff_len, MAX_WBITS, error)
            || !extra_r.open(patch_path, 40 + ctrl_len + diff_len, extra_len, MAX_WBITS, error))
        {
            return false;
        }

        if (!ensure_parent_dir(out_path, error)) return false;
        const std::string tmp_path = out_path + ".tmp";
        FilePtr out_f(std::fopen(tmp_path.c_str(), "wb"));
        if (!out_f)
        {
            error = "cannot create patch output " + tmp_path;
            return false;
        }
        auto fail = [&](const std::string& msg) {
            out_f.reset();
            std::error_code ec;
            fs::remove(tmp_path, ec);
            error = msg;
            return false;
        };

        std::unique_ptr<EVP_MD_CTX, MdCtxDeleter> md(EVP_MD_CTX_new());
        if (!md || EVP_DigestInit_ex(md.get(), EVP_sha256(), nullptr) != 1)
        {
            return fail("OpenSSL SHA-256 init failed");
        }

        constexpr size_t IO_CHUNK = 64 * 1024;
        std::vector<uint8_t> old_buf(IO_CHUNK);
        std::vector<uint8_t> diff_buf(IO_CHUNK);

        uint64_t new_pos = 0;
        int64_t  old_pos = 0;

        while (new_pos < new_size)
        {
            uint8_t triple[24];
            if (!ctrl_r.readExact(triple, sizeof(triple), error))
            {
                return fail("ctrl stream: " + error);
            }
            const uint64_t add_len  = read_u64le(triple);
            const uint64_t copy_len = read_u64le(triple + 8);
            const int64_t  seek_adj = read_i64le(triple + 16);

            if (add_len > new_size - new_pos || copy_len > new_size - new_pos - add_len)
            {
                return fail("patch control lengths exceed target size");
            }

            if (add_len > 0)
            {
                if (old_pos < 0 || (uint64_t)old_pos > old_size || add_len > old_size - (uint64_t)old_pos)
                {
                    return fail("patch add range out of bounds of base file");
                }
                if (!seek64(old_f.get(), (uint64_t)old_pos))
                {
                    return fail("cannot seek base file");
                }
                uint64_t rem = add_len;
                while (rem > 0)
                {
                    const size_t n = (size_t)std::min<uint64_t>(rem, IO_CHUNK);
                    if (std::fread(old_buf.data(), 1, n, old_f.get()) != n)
                    {
                        return fail("short read from base file");
                    }
                    if (!diff_r.readExact(diff_buf.data(), n, error))
                    {
                        return fail("diff stream: " + error);
                    }
                    for (size_t i = 0; i < n; ++i)
                    {
                        diff_buf[i] = (uint8_t)(diff_buf[i] + old_buf[i]);
                    }
                    if (std::fwrite(diff_buf.data(), 1, n, out_f.get()) != n
                        || EVP_DigestUpdate(md.get(), diff_buf.data(), n) != 1)
                    {
                        return fail("write/hash failed during add");
                    }
                    rem -= n;
                }
                new_pos += add_len;
                old_pos += (int64_t)add_len;
            }

            if (copy_len > 0)
            {
                uint64_t rem = copy_len;
                while (rem > 0)
                {
                    const size_t n = (size_t)std::min<uint64_t>(rem, IO_CHUNK);
                    if (!extra_r.readExact(diff_buf.data(), n, error))
                    {
                        return fail("extra stream: " + error);
                    }
                    if (std::fwrite(diff_buf.data(), 1, n, out_f.get()) != n
                        || EVP_DigestUpdate(md.get(), diff_buf.data(), n) != 1)
                    {
                        return fail("write/hash failed during copy");
                    }
                    rem -= n;
                }
                new_pos += copy_len;
            }

            // Checked signed addition to avoid UB on malformed patches.
            if ((seek_adj > 0 && old_pos > std::numeric_limits<int64_t>::max() - seek_adj)
                || (seek_adj < 0 && old_pos < std::numeric_limits<int64_t>::min() - seek_adj))
            {
                return fail("patch seek offset overflow");
            }
            old_pos += seek_adj;
        }

        if (!ctrl_r.finish(error) || !diff_r.finish(error) || !extra_r.finish(error))
        {
            return fail("patch stream finalize: " + error);
        }
        if (std::fflush(out_f.get()) != 0 || std::ferror(out_f.get()))
        {
            return fail("flush failed on patched output");
        }
        out_f.reset();

        unsigned char digest_raw[EVP_MAX_MD_SIZE];
        unsigned int digest_len = 0;
        if (EVP_DigestFinal_ex(md.get(), digest_raw, &digest_len) != 1)
        {
            return fail("SHA-256 finalize failed");
        }
        const std::string got_hex = digest_to_hex(digest_raw, digest_len);
        if (!SLUpdateVerify::sameDigest(got_hex, expected_to_sha256))
        {
            return fail("patched file SHA-256 mismatch (got " + got_hex + ")");
        }
        return atomic_move_in(tmp_path, out_path, error);
    }
}
