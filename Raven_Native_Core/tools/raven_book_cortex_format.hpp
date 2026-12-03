#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include "../../01_Arena_y_Cerebro/raven_bilingual_terms.hpp"

namespace RavenCortexRctx {

static constexpr char kMagic[4] = {'R', 'C', 'T', 'X'};
static constexpr uint32_t kFormatVersion = 1;

enum class DocKind : uint8_t {
    BOOK_TEXTBOOK = 1,
    RLVR_INVARIANT = 2,
    SOVEREIGN_SKILL = 3,
    OP_DOMAIN_37K = 4,
    DATASET_QA = 5
};

#pragma pack(push, 1)
struct RctxHeader {
    char magic[4];
    uint32_t version;
    uint32_t docCount;
    uint32_t termCount;
    double avgDocLen;
    uint64_t docsMetaOffset;
    uint64_t termsOffset;
    uint64_t postingsOffset;
    uint64_t stringsOffset;
    uint8_t reserved[8];
};

struct RctxDocMeta {
    uint64_t payloadOffset;
    uint32_t payloadLen;
    uint16_t tokenCount;
    uint8_t kind;
    uint8_t flags;
};

struct RctxTermEntry {
    uint64_t hash;
    uint64_t postingsStartIdx;
    uint32_t df;
    uint32_t reserved;
};

struct RctxPosting {
    uint32_t docId;
    uint16_t tf;
    uint16_t flags;
};
#pragma pack(pop)

static_assert(sizeof(RctxHeader) == 64, "RctxHeader must be 64 bytes");
static_assert(sizeof(RctxDocMeta) == 16, "RctxDocMeta must be 16 bytes");
static_assert(sizeof(RctxTermEntry) == 24, "RctxTermEntry must be 24 bytes");
static_assert(sizeof(RctxPosting) == 8, "RctxPosting must be 8 bytes");

inline uint64_t fnv1a64(const std::string& s) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

inline std::string jsonEscape(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 16);
    for (unsigned char c : raw) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

inline const char* docKindLabel(uint8_t kind) {
    switch (static_cast<DocKind>(kind)) {
        case DocKind::BOOK_TEXTBOOK: return "BOOK_TEXTBOOK";
        case DocKind::RLVR_INVARIANT: return "RLVR_INVARIANT";
        case DocKind::SOVEREIGN_SKILL: return "SOVEREIGN_SKILL";
        case DocKind::OP_DOMAIN_37K: return "OP_DOMAIN_37K";
        case DocKind::DATASET_QA: return "DATASET_QA";
        default: return "UNKNOWN";
    }
}

// Sanitiza cadenas UTF-8 malformadas antes de serializar JSON
inline std::string sanitizeValidUtf8(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) {
            out.push_back(s[i]);
            out.push_back(s[i + 1]);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n &&
                   (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80 &&
                   (static_cast<unsigned char>(s[i + 2]) & 0xC0) == 0x80) {
            out.push_back(s[i]);
            out.push_back(s[i + 1]);
            out.push_back(s[i + 2]);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n &&
                   (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80 &&
                   (static_cast<unsigned char>(s[i + 2]) & 0xC0) == 0x80 &&
                   (static_cast<unsigned char>(s[i + 3]) & 0xC0) == 0x80) {
            out.push_back(s[i]);
            out.push_back(s[i + 1]);
            out.push_back(s[i + 2]);
            out.push_back(s[i + 3]);
            i += 4;
        } else {
            out.push_back(' ');
            ++i;
        }
    }
    return out;
}

} // namespace RavenCortexRctx
