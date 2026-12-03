#pragma once
// ============================================================================
// RAVEN SOVEREIGN SUITE — ARCHIVE.ORG CURRICULUM ENGINE (C++20 PURE)
// ----------------------------------------------------------------------------
// Zero-dependency native Windows WinHTTP client for searching, indexing, and
// curating open-access computer science, hacking, compilers, cryptography,
// and systems literature from Archive.org.
//
// Complies with Sovereign Directives:
//   - ISO C++20 STL + WinHTTP (no curl, no Boost, no Python/Node.js)
//   - Self-contained JSON parsing for Archive.org Advanced Search API
//   - Zero telemetry or private inference emitted outward.
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace raven::curriculum {

struct ArchiveBook {
    std::string identifier;
    std::string title;
    std::string creator;
    std::string year;
    int downloads = 0;
    std::string topic;
};

struct CurriculumTrack {
    std::string priority_name;
    std::string query;
    std::vector<ArchiveBook> books;
};

class ArchiveOrgCurriculumEngine {
public:
    static std::string urlEncode(const std::string& value) {
        std::ostringstream escaped;
        escaped.fill('0');
        escaped << std::hex;

        for (unsigned char c : value) {
            if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                escaped << c;
            } else if (c == ' ') {
                escaped << '+';
            } else {
                escaped << '%' << std::setw(2) << std::uppercase << static_cast<int>(c);
            }
        }
        return escaped.str();
    }

    static std::string unescapeJson(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) {
                char next = s[++i];
                if (next == '"') out += '"';
                else if (next == '\\') out += '\\';
                else if (next == '/') out += '/';
                else if (next == 'n') out += '\n';
                else if (next == 'r') out += '\r';
                else if (next == 't') out += '\t';
                else out += next;
            } else {
                out += s[i];
            }
        }
        return out;
    }

    static std::string extractField(const std::string& obj, const std::string& field) {
        std::string key = "\"" + field + "\":";
        std::size_t pos = obj.find(key);
        if (pos == std::string::npos) return "";
        pos += key.size();
        while (pos < obj.size() && (obj[pos] == ' ' || obj[pos] == '\t')) ++pos;
        if (pos >= obj.size()) return "";

        if (obj[pos] == '"') {
            ++pos;
            std::size_t endPos = pos;
            while (endPos < obj.size()) {
                if (obj[endPos] == '"' && obj[endPos - 1] != '\\') break;
                ++endPos;
            }
            return unescapeJson(obj.substr(pos, endPos - pos));
        } else {
            // number or raw value
            std::size_t endPos = pos;
            while (endPos < obj.size() && obj[endPos] != ',' && obj[endPos] != '}' && obj[endPos] != '\n') {
                ++endPos;
            }
            std::string val = obj.substr(pos, endPos - pos);
            // trim whitespace
            val.erase(std::remove_if(val.begin(), val.end(), [](unsigned char c) { return std::isspace(c); }), val.end());
            return val;
        }
    }

    static std::string sanitizeArchiveQuery(const std::string& raw) {
        std::string cleaned = raw;
        // remove surrounding quotes
        while (!cleaned.empty() && (cleaned.front() == '"' || cleaned.front() == '\'' || cleaned.front() == ' ')) cleaned.erase(cleaned.begin());
        while (!cleaned.empty() && (cleaned.back() == '"' || cleaned.back() == '\'' || cleaned.back() == ' ')) cleaned.pop_back();

        // If query already has mediatype:texts, leave as is
        if (cleaned.find("mediatype:") != std::string::npos) {
            return cleaned;
        }

        std::string lower;
        for (char c : cleaned) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        if (lower.find("sistema") != std::string::npos || lower.find("operativo") != std::string::npos || 
            lower.find("kernel") != std::string::npos || lower.find("operating") != std::string::npos) {
            return "title:(\"operating systems\" OR \"operating system\" OR kernel OR \"sistemas operativos\") AND mediatype:texts";
        } else if (lower.find("compilad") != std::string::npos || lower.find("compiler") != std::string::npos || 
                   lower.find("parser") != std::string::npos || lower.find("lenguaje") != std::string::npos) {
            return "title:(compilers OR \"compiler design\" OR \"engineering a compiler\" OR compiladores) AND mediatype:texts";
        } else if (lower.find("cripto") != std::string::npos || lower.find("crypto") != std::string::npos || 
                   lower.find("cifrad") != std::string::npos || lower.find("seguridad") != std::string::npos) {
            return "title:(cryptography OR \"applied cryptography\" OR \"computer security\" OR criptografia) AND mediatype:texts";
        } else if (lower.find("hack") != std::string::npos || lower.find("invers") != std::string::npos || 
                   lower.find("revers") != std::string::npos || lower.find("exploit") != std::string::npos || 
                   lower.find("malware") != std::string::npos || lower.find("disassembl") != std::string::npos) {
            return "title:(\"reverse engineering\" OR \"binary exploitation\" OR \"malware analysis\" OR hacking) AND mediatype:texts";
        } else if (lower.find("algorit") != std::string::npos || lower.find("algorithm") != std::string::npos || 
                   lower.find("knuth") != std::string::npos || lower.find("estructura") != std::string::npos) {
            return "title:(\"art of computer programming\" OR algorithms OR \"data structures\") AND mediatype:texts";
        } else {
            return "title:(" + cleaned + ") AND mediatype:texts";
        }
    }

    static std::vector<ArchiveBook> searchBooks(const std::string& query, const std::string& topic, int maxRows = 4, int page = 1) {
        std::string effectiveQuery = sanitizeArchiveQuery(query);
        std::vector<ArchiveBook> results;

        HINTERNET hSession = WinHttpOpen(L"RavenSovereignCurriculum/1.0",
                                         WINHTTP_ACCESS_TYPE_NO_PROXY,
                                         WINHTTP_NO_PROXY_NAME,
                                         WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return results;
        WinHttpSetTimeouts(hSession, 5000, 5000, 10000, 15000);

        HINTERNET hConnect = WinHttpConnect(hSession, L"archive.org", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) {
            WinHttpCloseHandle(hSession);
            return results;
        }

        std::string path = "/advancedsearch.php?q=" + urlEncode(effectiveQuery) +
                           "&fl[]=identifier,title,creator,year,downloads" +
                           "&sort[]=downloads+desc&rows=" + std::to_string(maxRows) +
                           "&page=" + std::to_string(page) + "&output=json";

        std::wstring wPath(path.begin(), path.end());
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wPath.c_str(),
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
        if (!hRequest) {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return results;
        }

        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {

            DWORD statusCode = 0;
            DWORD statusSize = sizeof(statusCode);
            WinHttpQueryHeaders(hRequest,
                                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX,
                                &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

            if (statusCode == 200) {
                std::string rawJson;
                DWORD avail = 0;
                do {
                    avail = 0;
                    if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
                    std::vector<char> buf(avail);
                    DWORD readBytes = 0;
                    if (WinHttpReadData(hRequest, buf.data(), avail, &readBytes) && readBytes > 0) {
                        rawJson.append(buf.data(), readBytes);
                    }
                } while (avail > 0);

                // Parse "docs": [ { ... }, { ... } ]
                std::string docsKey = "\"docs\":[";
                std::size_t docsPos = rawJson.find(docsKey);
                if (docsPos != std::string::npos) {
                    docsPos += docsKey.size();
                    std::size_t cur = docsPos;
                    while (cur < rawJson.size()) {
                        std::size_t objStart = rawJson.find('{', cur);
                        if (objStart == std::string::npos) break;
                        std::size_t objEnd = rawJson.find('}', objStart);
                        if (objEnd == std::string::npos) break;

                        std::string docObj = rawJson.substr(objStart, objEnd - objStart + 1);
                        ArchiveBook book;
                        book.identifier = extractField(docObj, "identifier");
                        book.title = extractField(docObj, "title");
                        book.creator = extractField(docObj, "creator");
                        book.year = extractField(docObj, "year");
                        book.topic = topic;

                        std::string dlStr = extractField(docObj, "downloads");
                        if (!dlStr.empty()) {
                            try { book.downloads = std::stoi(dlStr); } catch (...) {}
                        }

                        if (!book.title.empty() && !book.identifier.empty()) {
                            results.push_back(book);
                        }

                        cur = objEnd + 1;
                        if (rawJson[cur] == ']') break;
                    }
                }
            }
        }

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return results;
    }

    static std::vector<CurriculumTrack> buildCurriculumMatrix() {
        std::vector<CurriculumTrack> tracks;

        // Track 1: Hacking e Ingeniería Inversa
        CurriculumTrack t1;
        t1.priority_name = "1. Hacking, Reversing & Binary Exploitation";
        t1.query = "title:(\"reverse engineering\" OR \"binary exploitation\" OR \"malware analysis\") AND mediatype:texts";
        t1.books = searchBooks(t1.query, "Reverse Engineering & Exploitation", 4);
        tracks.push_back(t1);

        // Track 2: Criptografía y Seguridad en Silicio
        CurriculumTrack t2;
        t2.priority_name = "2. Cryptography, Protocols & Silicon Security";
        t2.query = "title:(\"applied cryptography\" OR \"cryptography theory\" OR \"schneier\") AND mediatype:texts";
        t2.books = searchBooks(t2.query, "Cryptography", 4);
        tracks.push_back(t2);

        // Track 3: Compiladores, Parsers y Semántica de Lenguajes
        CurriculumTrack t3;
        t3.priority_name = "3. Compilers, AST & Language Engineering";
        t3.query = "title:(\"compiler design\" OR \"engineering a compiler\" OR \"parsing techniques\") AND mediatype:texts";
        t3.books = searchBooks(t3.query, "Compilers & Languages", 4);
        tracks.push_back(t3);

        // Track 4: Algoritmos Fundamentales y Sistemas Operativos
        CurriculumTrack t4;
        t4.priority_name = "4. Fundamental Algorithms & Operating Systems";
        t4.query = "title:(\"art of computer programming\" OR \"modern operating systems\") AND mediatype:texts";
        t4.books = searchBooks(t4.query, "Algorithms & OS", 4);
        tracks.push_back(t4);

        return tracks;
    }
};

} // namespace raven::curriculum
