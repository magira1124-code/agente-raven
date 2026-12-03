#pragma once
// ============================================================================
// RAVEN SOVEREIGN SUITE — PURE C++20 BOOK CORTEX & MULTI-TURN BM25 ENGINE
// ----------------------------------------------------------------------------
// Zero external dependencies (Pure ISO C++20 STL).
// Indexes full-text medical/scientific treatises (books_raw/*.txt),
// persisted causal invariants (raven_learned_knowledge.json), and the
// multidisciplinary Open Library catalog (raven_open_library_catalog.json).
// Provides bilingual ES<->EN semantic query expansion, BM25 passage ranking,
// and multi-turn conversational context resolution in < 2 ms.
// ============================================================================

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Raven::Cortex {

namespace fs = std::filesystem;

struct PassageChunk {
    uint16_t bookId = 0;
    uint32_t offset = 0;
    uint16_t length = 0;
    uint16_t tokenCount = 0;
};

struct LearnedInvariant {
    std::string id;
    std::string moduleName;
    std::string summary;
    std::string verdict;
    std::string codeFragment;
};

struct CatalogWork {
    std::string title;
    std::string creator;
    std::string year;
    std::string track;
    std::string url;
};

struct Posting {
    uint32_t docId;
    uint16_t tf;
};

struct CortexQueryResult {
    bool found = false;
    double elapsedMs = 0.0;
    size_t indexedPassages = 0;
    size_t indexedBooks = 0;
    size_t indexedInvariants = 0;
    size_t indexedCatalogWorks = 0;
    std::string synthesizedAnswer;
};

class BookCortexEngine {
private:
    std::vector<std::string> bookNames_;
    std::vector<std::string> bookContents_;
    std::vector<PassageChunk> chunks_;
    double avgChunkLen_ = 100.0;

    // Inverted index for textbook passages: fnv1a(token) -> postings
    std::unordered_map<uint64_t, std::vector<Posting>> passageIndex_;

    // Learned invariants (from raven_learned_knowledge.json)
    std::vector<LearnedInvariant> invariants_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> invariantIndex_;

    // Multidisciplinary catalog works (from raven_open_library_catalog.json)
    std::vector<CatalogWork> catalogWorks_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> catalogIndex_;

    bool initialized_ = false;

    static inline uint64_t fnv1a(const std::string& s) noexcept {
        uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return h;
    }

    static std::string normalizeAsciiLower(const std::string& in) {
        std::string out;
        out.reserve(in.size());
        for (size_t i = 0; i < in.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(in[i]);
            if (c == 0xC3 && i + 1 < in.size()) {
                unsigned char n = static_cast<unsigned char>(in[i + 1]);
                if (n == 0xA1 || n == 0x81) { out.push_back('a'); ++i; continue; }
                if (n == 0xA9 || n == 0x89) { out.push_back('e'); ++i; continue; }
                if (n == 0xAD || n == 0x8D) { out.push_back('i'); ++i; continue; }
                if (n == 0xB3 || n == 0x93) { out.push_back('o'); ++i; continue; }
                if (n == 0xBA || n == 0x9A || n == 0xBC || n == 0x9C) { out.push_back('u'); ++i; continue; }
                if (n == 0xB1 || n == 0x91) { out.push_back('n'); ++i; continue; }
            }
            if (c < 128) {
                out.push_back(static_cast<char>(std::tolower(c)));
            } else {
                out.push_back(' ');
            }
        }
        return out;
    }

    static bool isStopword(const std::string& w) {
        static const std::unordered_set<std::string> stops = {
            "el","la","los","las","de","del","en","con","para","por","que","un","una","unos","unas",
            "es","son","fue","ser","se","su","sus","al","lo","como","mas","pero","o","u","y","e",
            "cual","cuales","quien","donde","cuando","sobre","entre","hacia","desde","sin","mi","tu",
            "me","te","nos","les","ya","muy","hay","tiene","puede","segun","este","esta","esto","ese",
            "the","of","and","in","to","for","is","are","was","were","with","on","at","by","from",
            "as","or","an","be","this","that","these","those","it","its","can","may","not","have",
            "has","had","which","who","what","when","where","how","if","but","into","also","more"
        };
        return w.size() <= 2 || stops.find(w) != stops.end();
    }

    static std::vector<std::string> tokenize(const std::string& text) {
        std::string norm = normalizeAsciiLower(text);
        std::vector<std::string> tokens;
        std::string cur;
        for (char c : norm) {
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                cur.push_back(c);
            } else {
                if (!cur.empty()) {
                    if (!isStopword(cur)) tokens.push_back(cur);
                    cur.clear();
                }
            }
        }
        if (!cur.empty() && !isStopword(cur)) {
            tokens.push_back(cur);
        }
        return tokens;
    }

    static std::vector<std::string> expandBilingualTerms(const std::string& tok) {
        static const std::unordered_map<std::string, std::vector<std::string>> dict = {
            {"fiebre", {"fever", "febrile", "pyrexia"}},
            {"dolor", {"pain", "ache", "analgesia", "analgesic"}},
            {"sepsis", {"sepsis", "septic", "bacteremia", "shock"}},
            {"septico", {"septic", "sepsis"}},
            {"shock", {"shock", "hypotension", "perfusion", "hypovolemic"}},
            {"hemorragia", {"hemorrhage", "bleeding", "blood", "transfusion"}},
            {"hemorragico", {"hemorrhagic", "hemorrhage", "bleeding"}},
            {"embarazo", {"pregnancy", "pregnant", "gestation", "obstetric"}},
            {"preeclampsia", {"preeclampsia", "eclampsia", "magnesium", "hypertension"}},
            {"eclampsia", {"eclampsia", "preeclampsia", "magnesium", "seizure"}},
            {"parto", {"labor", "delivery", "parturition", "cesarean"}},
            {"cesarea", {"cesarean", "delivery"}},
            {"pediatria", {"pediatric", "pediatrics", "child", "children", "infant"}},
            {"pediatrico", {"pediatric", "child", "infant"}},
            {"nino", {"child", "children", "pediatric"}},
            {"ninos", {"children", "pediatric", "infant"}},
            {"neonatal", {"neonatal", "neonate", "newborn"}},
            {"neonato", {"neonate", "neonatal", "newborn"}},
            {"recien", {"newborn", "neonate"}},
            {"nacido", {"newborn", "neonate", "birth"}},
            {"cirugia", {"surgery", "surgical", "operative"}},
            {"quirurgico", {"surgical", "surgery", "operative"}},
            {"apendicitis", {"appendicitis", "appendix", "appendectomy"}},
            {"abdomen", {"abdomen", "abdominal", "peritonitis"}},
            {"anestesia", {"anesthesia", "anesthetic", "sedation", "intubation"}},
            {"intubacion", {"intubation", "airway", "laryngoscopy"}},
            {"via", {"airway", "route", "intravenous"}},
            {"aerea", {"airway", "tracheal"}},
            {"antibiotico", {"antibiotic", "antimicrobial", "therapy"}},
            {"antibioticos", {"antibiotics", "antimicrobial"}},
            {"infeccion", {"infection", "infectious", "bacterial", "sepsis"}},
            {"neumonia", {"pneumonia", "pulmonary", "respiratory"}},
            {"meningitis", {"meningitis", "cerebrospinal", "meningeal"}},
            {"dosis", {"dose", "dosage", "dosing", "regimen", "mg"}},
            {"tratamiento", {"treatment", "therapy", "management"}},
            {"manejo", {"management", "treatment", "protocol"}},
            {"diagnostico", {"diagnosis", "diagnostic", "criteria"}},
            {"farmaco", {"drug", "medication", "pharmacologic"}},
            {"medicamento", {"drug", "medication", "agent"}},
            {"hipertension", {"hypertension", "hypertensive", "blood"}},
            {"diabetes", {"diabetes", "diabetic", "insulin", "glucose"}},
            {"renal", {"renal", "kidney", "creatinine", "glomerular"}},
            {"rinon", {"kidney", "renal"}},
            {"hepatico", {"hepatic", "liver"}},
            {"higado", {"liver", "hepatic"}},
            {"cardiaco", {"cardiac", "heart", "myocardial"}},
            {"corazon", {"heart", "cardiac"}},
            {"infarto", {"infarction", "ischemia", "coronary"}},
            {"pulmon", {"lung", "pulmonary", "respiratory"}},
            {"pulmonar", {"pulmonary", "lung", "respiratory"}},
            {"vasculitis", {"vasculitis", "vascular", "purpura"}},
            {"trauma", {"trauma", "injury", "hemorrhage"}},
            {"fractura", {"fracture", "bone", "orthopedic"}},
            {"deshidratacion", {"dehydration", "fluid", "electrolyte", "rehydration"}},
            {"liquidos", {"fluids", "fluid", "crystalloid", "lactate"}},
            {"suero", {"saline", "fluid", "crystalloid", "serum"}},
            {"dengue", {"dengue", "hemorrhagic", "platelet", "nsaid"}},
            {"paracetamol", {"acetaminophen", "paracetamol"}},
            {"metamizol", {"metamizole", "dipyrone"}},
            {"amoxicilina", {"amoxicillin", "clavulanate"}},
            {"vancomicina", {"vancomycin", "mrsa", "trough"}},
            {"ceftriaxona", {"ceftriaxone", "cephalosporin"}},
            {"meropenem", {"meropenem", "carbapenem"}},
            {"magnesio", {"magnesium", "sulfate"}},
            {"adrenalina", {"epinephrine", "adrenaline"}},
            {"epinefrina", {"epinephrine"}},
            {"noradrenalina", {"norepinephrine", "vasopressor"}},
            {"insulina", {"insulin", "glucose", "ketoacidosis"}},
            {"cuantica", {"quantum", "qubit", "entanglement"}},
            {"cuantico", {"quantum", "qubit"}},
            {"trading", {"trading", "maker", "kalshi", "polymarket", "coupling", "market"}},
            {"mercado", {"market", "maker", "polymarket", "kalshi"}},
            {"criptografia", {"cryptography", "eip", "signature", "replay", "tls"}},
            {"contrato", {"contract", "solidity", "evm", "eip", "domain"}},
            {"contratos", {"contracts", "solidity", "evm", "eip"}}
        };

        std::vector<std::string> res;
        res.push_back(tok);
        auto it = dict.find(tok);
        if (it != dict.end()) {
            for (const auto& alt : it->second) {
                res.push_back(alt);
            }
        }
        // Lightweight Spanish-to-English cognate trimming
        if (tok.size() > 5 && tok.back() == 's') {
            res.push_back(tok.substr(0, tok.size() - 1));
        }
        if (tok.size() > 6 && tok.substr(tok.size() - 4) == "cion") {
            res.push_back(tok.substr(0, tok.size() - 4) + "tion");
        }
        if (tok.size() > 6 && tok.substr(tok.size() - 4) == "idad") {
            res.push_back(tok.substr(0, tok.size() - 4) + "ity");
        }
        return res;
    }

    static std::string cleanPassageText(const std::string& raw) {
        std::string out;
        out.reserve(raw.size());
        bool lastSpace = false;
        for (unsigned char c : raw) {
            if (c == '\r' || c == '\n' || c == '\t') {
                if (!lastSpace) { out.push_back(' '); lastSpace = true; }
            } else if (c >= 32 && c < 127) {
                if (c == ' ') {
                    if (!lastSpace) { out.push_back(' '); lastSpace = true; }
                } else {
                    out.push_back(static_cast<char>(c));
                    lastSpace = false;
                }
            }
        }
        // Trim edges
        size_t s = 0;
        while (s < out.size() && out[s] == ' ') ++s;
        size_t e = out.size();
        while (e > s && out[e - 1] == ' ') --e;
        if (e <= s) return "";
        std::string trimmed = out.substr(s, e - s);
        // Advance past broken leading fragment up to first sentence/word boundary if mid-sentence
        if (trimmed.size() > 80 && std::islower(static_cast<unsigned char>(trimmed[0]))) {
            size_t dot = trimmed.find(". ");
            if (dot != std::string::npos && dot < 120) {
                trimmed = trimmed.substr(dot + 2);
            }
        }
        if (trimmed.size() > 540) {
            size_t cut = trimmed.rfind('.', 540);
            if (cut == std::string::npos || cut < 260) cut = trimmed.rfind(' ', 540);
            if (cut == std::string::npos) cut = 540;
            trimmed = trimmed.substr(0, cut + 1);
        }
        return trimmed;
    }

    static std::string friendlyBookTitle(const std::string& filename) {
        std::string low = normalizeAsciiLower(filename);
        if (low.find("nelson") != std::string::npos) return "Nelson Textbook of Pediatrics (17th Ed)";
        if (low.find("schwartz") != std::string::npos) return "Schwartz's Principles of Surgery (11th Ed)";
        if (low.find("williams") != std::string::npos) return "Williams Obstetrics (26th Ed)";
        if (low.find("morgan") != std::string::npos) return "Morgan & Mikhail's Clinical Anesthesiology (7th Ed)";
        if (low.find("harrison") != std::string::npos) return "Harrison's Principles of Internal Medicine (20th Ed)";
        if (low.find("sanford") != std::string::npos) return "The Sanford Guide to Antimicrobial Therapy (2022)";
        if (low.find("katzung") != std::string::npos) return "Katzung Basic & Clinical Pharmacology (13th Ed)";
        if (low.find("guyton") != std::string::npos) return "Guyton & Hall Textbook of Medical Physiology";
        if (low.find("nielsen") != std::string::npos || low.find("quantum") != std::string::npos) return "Nielsen & Chuang: Quantum Computation & Quantum Information";
        if (low.find("goodman") != std::string::npos) return "Goodman & Gilman's Pharmacology";
        return filename;
    }

    static std::string extractJsonStringField(const std::string& block, const std::string& key) {
        std::string pat = "\"" + key + "\"";
        size_t p = block.find(pat);
        if (p == std::string::npos) return "";
        size_t colon = block.find(':', p + pat.size());
        if (colon == std::string::npos) return "";
        size_t q1 = block.find('"', colon + 1);
        if (q1 == std::string::npos) return "";
        std::string val;
        for (size_t i = q1 + 1; i < block.size(); ++i) {
            char c = block[i];
            if (c == '\\' && i + 1 < block.size()) {
                char n = block[++i];
                if (n == 'n') val.push_back(' ');
                else if (n == '"') val.push_back('"');
                else if (n == '\\') val.push_back('\\');
                else if (n == 'u' && i + 4 < block.size()) {
                    std::string hex = block.substr(i + 1, 4);
                    if (hex == "0026") val.push_back('&');
                    else if (hex == "003c" || hex == "003C") val.push_back('<');
                    else if (hex == "003e" || hex == "003E") val.push_back('>');
                    else if (hex == "0027") val.push_back('\'');
                    else val.push_back(' ');
                    i += 4;
                }
                else val.push_back(n);
            } else if (c == '"') {
                break;
            } else {
                val.push_back(c);
            }
        }
        return val;
    }

    void indexRawBooks(const std::string& booksDir) {
        if (!fs::exists(booksDir) || !fs::is_directory(booksDir)) return;

        std::vector<fs::path> txtFiles;
        for (const auto& entry : fs::directory_iterator(booksDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".txt") {
                if (entry.file_size() > 4096) {
                    txtFiles.push_back(entry.path());
                }
            }
        }
        std::sort(txtFiles.begin(), txtFiles.end());

        uint64_t totalChunkTokens = 0;

        for (const auto& path : txtFiles) {
            std::ifstream in(path, std::ios::binary | std::ios::ate);
            if (!in.is_open()) continue;
            auto sz = static_cast<size_t>(in.tellg());
            in.seekg(0);
            std::string content(sz, '\0');
            if (!in.read(content.data(), sz)) continue;

            uint16_t bookId = static_cast<uint16_t>(bookNames_.size());
            bookNames_.push_back(friendlyBookTitle(path.filename().string()));
            bookContents_.push_back(std::move(content));

            const std::string& txt = bookContents_[bookId];
            constexpr size_t CHUNK_SIZE = 950;
            constexpr size_t OVERLAP = 120;

            size_t pos = 0;
            while (pos < txt.size()) {
                size_t end = std::min(txt.size(), pos + CHUNK_SIZE);
                if (end < txt.size()) {
                    size_t nl = txt.find('\n', end);
                    if (nl != std::string::npos && nl - end < 160) end = nl;
                }
                size_t len = end - pos;

                // Filter low-quality OCR cover/diagram pages (< 55% alphabetic characters)
                size_t alphaCount = 0;
                for (size_t k = pos; k < end; ++k) {
                    unsigned char uc = static_cast<unsigned char>(txt[k]);
                    if ((uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z')) ++alphaCount;
                }

                if (len > 180 && (alphaCount * 100 / len) >= 52) {
                    std::string_view slice(txt.data() + pos, len);
                    auto toks = tokenize(std::string(slice));
                    if (toks.size() >= 18) {
                        uint32_t docId = static_cast<uint32_t>(chunks_.size());
                        PassageChunk pc;
                        pc.bookId = bookId;
                        pc.offset = static_cast<uint32_t>(pos);
                        pc.length = static_cast<uint16_t>(len);
                        pc.tokenCount = static_cast<uint16_t>(toks.size());
                        chunks_.push_back(pc);
                        totalChunkTokens += toks.size();

                        std::unordered_map<uint64_t, uint16_t> localTf;
                        localTf.reserve(toks.size());
                        for (const auto& t : toks) {
                            localTf[fnv1a(t)]++;
                        }
                        for (const auto& [h, tf] : localTf) {
                            passageIndex_[h].push_back({docId, tf});
                        }
                    }
                }

                if (end >= txt.size()) break;
                pos = (end > OVERLAP) ? (end - OVERLAP) : end;
            }
        }

        if (!chunks_.empty()) {
            avgChunkLen_ = static_cast<double>(totalChunkTokens) / static_cast<double>(chunks_.size());
        }
    }

    void indexLearnedKnowledge(const std::string& jsonPath) {
        std::ifstream in(jsonPath, std::ios::binary);
        if (!in.is_open()) return;
        std::stringstream ss;
        ss << in.rdbuf();
        std::string raw = ss.str();

        // Parse top-level objects cleanly respecting JSON string literals and nested braces
        size_t pos = 0;
        bool inRoot = false;
        while (pos < raw.size()) {
            size_t openBrace = raw.find('{', pos);
            if (openBrace == std::string::npos) break;
            if (!inRoot) {
                inRoot = true;
                pos = openBrace + 1;
                continue;
            }
            // Match balanced outer object brace respecting string escaping
            int depth = 1;
            bool inStr = false;
            size_t closeBrace = openBrace + 1;
            while (closeBrace < raw.size() && depth > 0) {
                char c = raw[closeBrace];
                if (inStr) {
                    if (c == '\\') {
                        closeBrace++; // skip escaped char
                    } else if (c == '"') {
                        inStr = false;
                    }
                } else {
                    if (c == '"') inStr = true;
                    else if (c == '{') depth++;
                    else if (c == '}') depth--;
                }
                if (depth > 0) closeBrace++;
            }
            if (closeBrace >= raw.size() || depth != 0) break;

            // Find object key before openBrace
            std::string entryKey = "invariant";
            size_t keyEndQuote = raw.rfind('"', openBrace);
            if (keyEndQuote != std::string::npos && keyEndQuote > 1) {
                size_t keyStartQuote = raw.rfind('"', keyEndQuote - 1);
                if (keyStartQuote != std::string::npos && openBrace - keyEndQuote < 12) {
                    entryKey = raw.substr(keyStartQuote + 1, keyEndQuote - keyStartQuote - 1);
                }
            }

            std::string block = raw.substr(openBrace, closeBrace - openBrace + 1);
            LearnedInvariant inv;
            inv.id = entryKey;
            inv.moduleName = extractJsonStringField(block, "modulo");
            inv.summary = extractJsonStringField(block, "resumen");
            inv.verdict = extractJsonStringField(block, "veredicto");
            inv.codeFragment = extractJsonStringField(block, "propuesta_fragment");

            if (inv.verdict.empty()) {
                inv.verdict = extractJsonStringField(block, "critic_feedback");
            }
            if (inv.codeFragment.empty()) {
                inv.codeFragment = extractJsonStringField(block, "solution");
            }
            if (inv.moduleName.empty()) {
                inv.moduleName = entryKey;
            }

            if (!inv.summary.empty() || !inv.verdict.empty()) {
                uint32_t idx = static_cast<uint32_t>(invariants_.size());
                std::string combined = inv.id + " " + inv.moduleName + " " + inv.summary + " " + inv.verdict + " " + inv.codeFragment;
                invariants_.push_back(std::move(inv));
                auto toks = tokenize(combined);
                std::unordered_set<uint64_t> uniq;
                for (const auto& t : toks) {
                    uint64_t h = fnv1a(t);
                    if (uniq.insert(h).second) {
                        invariantIndex_[h].push_back(idx);
                    }
                }
            }
            pos = closeBrace + 1;
        }
    }

    void indexCatalogWorks(const std::string& catalogPath) {
        std::ifstream in(catalogPath, std::ios::binary);
        if (!in.is_open()) return;
        std::stringstream ss;
        ss << in.rdbuf();
        std::string raw = ss.str();

        size_t pos = 0;
        while (true) {
            size_t tPos = raw.find("\"title\"", pos);
            if (tPos == std::string::npos) break;
            size_t startObj = raw.rfind('{', tPos);
            size_t endObj = raw.find('}', tPos);
            if (startObj != std::string::npos && endObj != std::string::npos && endObj > startObj) {
                std::string block = raw.substr(startObj, endObj - startObj + 1);
                CatalogWork w;
                w.title = extractJsonStringField(block, "title");
                w.creator = extractJsonStringField(block, "creator");
                w.year = extractJsonStringField(block, "year");
                w.track = extractJsonStringField(block, "track");
                w.url = extractJsonStringField(block, "archive_url");

                if (!w.title.empty()) {
                    uint32_t idx = static_cast<uint32_t>(catalogWorks_.size());
                    std::string combined = w.title + " " + w.track;
                    catalogWorks_.push_back(std::move(w));
                    auto toks = tokenize(combined);
                    std::unordered_set<uint64_t> uniq;
                    for (const auto& t : toks) {
                        uint64_t h = fnv1a(t);
                        if (uniq.insert(h).second) {
                            catalogIndex_[h].push_back(idx);
                        }
                    }
                }
                pos = endObj + 1;
            } else {
                pos = tPos + 7;
            }
        }
    }

public:
    void initialize(const std::string& dataEngineDir) {
        if (initialized_) return;
        indexRawBooks(dataEngineDir + "\\books_raw");
        indexLearnedKnowledge(dataEngineDir + "\\raven_learned_knowledge.json");
        indexCatalogWorks(dataEngineDir + "\\raven_open_library_catalog.json");
        initialized_ = true;
    }

    bool isInitialized() const noexcept { return initialized_; }
    size_t passageCount() const noexcept { return chunks_.size(); }
    size_t bookCount() const noexcept { return bookNames_.size(); }
    size_t invariantCount() const noexcept { return invariants_.size(); }
    size_t catalogCount() const noexcept { return catalogWorks_.size(); }

    CortexQueryResult query(const std::string& prompt,
                            const std::vector<std::string>& recentUserHistory = {}) const {
        auto t0 = std::chrono::steady_clock::now();
        CortexQueryResult out;
        out.indexedPassages = chunks_.size();
        out.indexedBooks = bookNames_.size();
        out.indexedInvariants = invariants_.size();
        out.indexedCatalogWorks = catalogWorks_.size();

        auto baseTokens = tokenize(prompt);

        // Multi-turn context fusion: ONLY if short prompt (<=2 tokens) or explicit anaphoric follow-up
        std::string normPrompt = normalizeAsciiLower(prompt);
        bool isFollowUp = (baseTokens.size() <= 2) ||
                          (normPrompt.rfind("y ", 0) == 0 && baseTokens.size() <= 4) ||
                          (normPrompt.find("profundiza") != std::string::npos) ||
                          (normPrompt.find("mas detalle") != std::string::npos) ||
                          (normPrompt.find("sobre eso") != std::string::npos) ||
                          (normPrompt.find("cual es la dosis") != std::string::npos) ||
                          (normPrompt.find("dame el codigo") != std::string::npos);

        std::vector<std::string> contextTokens;
        if (isFollowUp && !recentUserHistory.empty()) {
            // Take only the most recent prior user turn (exclude current if already saved in SQLite)
            for (size_t i = recentUserHistory.size(); i > 0; --i) {
                std::string prevNorm = normalizeAsciiLower(recentUserHistory[i - 1]);
                if (prevNorm == normPrompt) continue;
                auto prevToks = tokenize(recentUserHistory[i - 1]);
                for (const auto& pt : prevToks) {
                    contextTokens.push_back(pt);
                }
                break;
            }
        }

        // Book explicit hint boost (e.g. "segun nelson", "en harrison", "segun schwartz")
        int preferredBookHint = -1;
        for (size_t bk = 0; bk < bookNames_.size(); ++bk) {
            std::string bLow = normalizeAsciiLower(bookNames_[bk]);
            if ((normPrompt.find("nelson") != std::string::npos && bLow.find("nelson") != std::string::npos) ||
                (normPrompt.find("harrison") != std::string::npos && bLow.find("harrison") != std::string::npos) ||
                (normPrompt.find("schwartz") != std::string::npos && bLow.find("schwartz") != std::string::npos) ||
                (normPrompt.find("williams") != std::string::npos && bLow.find("williams") != std::string::npos) ||
                (normPrompt.find("sanford") != std::string::npos && bLow.find("sanford") != std::string::npos) ||
                (normPrompt.find("morgan") != std::string::npos && bLow.find("morgan") != std::string::npos) ||
                (normPrompt.find("katzung") != std::string::npos && bLow.find("katzung") != std::string::npos) ||
                (normPrompt.find("guyton") != std::string::npos && bLow.find("guyton") != std::string::npos) ||
                ((normPrompt.find("nielsen") != std::string::npos || normPrompt.find("qubit") != std::string::npos) && bLow.find("nielsen") != std::string::npos)) {
                preferredBookHint = static_cast<int>(bk);
                break;
            }
        }

        if (baseTokens.empty() && contextTokens.empty()) {
            return out;
        }

        // Build query groups (each original concept + bilingual expansions)
        struct TermGroup {
            double weight;
            std::vector<uint64_t> hashes;
        };
        std::vector<TermGroup> groups;
        for (const auto& bt : baseTokens) {
            TermGroup g;
            g.weight = 1.0;
            for (const auto& exp : expandBilingualTerms(bt)) {
                g.hashes.push_back(fnv1a(exp));
            }
            groups.push_back(std::move(g));
        }
        for (const auto& ct : contextTokens) {
            if (std::find(baseTokens.begin(), baseTokens.end(), ct) != baseTokens.end()) continue;
            TermGroup g;
            g.weight = 0.55;
            for (const auto& exp : expandBilingualTerms(ct)) {
                g.hashes.push_back(fnv1a(exp));
            }
            groups.push_back(std::move(g));
        }

        // 1. Score Learned Invariants (require multi-concept hit when query has >= 2 concepts)
        std::unordered_map<uint32_t, double> invScores;
        std::unordered_map<uint32_t, int> invHits;
        for (const auto& g : groups) {
            std::unordered_set<uint32_t> matchedForGroup;
            for (uint64_t h : g.hashes) {
                auto it = invariantIndex_.find(h);
                if (it != invariantIndex_.end()) {
                    for (uint32_t id : it->second) matchedForGroup.insert(id);
                }
            }
            for (uint32_t id : matchedForGroup) {
                invScores[id] += g.weight * 2.5;
                invHits[id]++;
            }
        }

        std::vector<std::pair<uint32_t, double>> topInvariants;
        for (const auto& [id, sc] : invScores) {
            if (baseTokens.size() >= 2 && invHits[id] < 2) continue;
            topInvariants.emplace_back(id, sc * (1.0 + 0.5 * (invHits[id] - 1)));
        }
        std::sort(topInvariants.begin(), topInvariants.end(),
                  [](const auto& a, const auto& b) { return a.second > b.second; });

        // 2. BM25 Scoring on Full-Text Book Passages
        std::unordered_map<uint32_t, double> docScores;
        std::unordered_map<uint32_t, uint16_t> docGroupHits;
        const double N = static_cast<double>(std::max<size_t>(1, chunks_.size()));
        constexpr double k1 = 1.5;
        constexpr double b = 0.75;

        for (const auto& g : groups) {
            // Find best IDF-weighted matches per document within this synonym group
            std::unordered_map<uint32_t, double> groupDocScore;
            for (uint64_t h : g.hashes) {
                auto it = passageIndex_.find(h);
                if (it == passageIndex_.end() || it->second.empty()) continue;
                double df = static_cast<double>(it->second.size());
                double idf = std::log((N - df + 0.5) / (df + 0.5) + 1.0);
                if (idf < 0.25) continue;

                for (const auto& post : it->second) {
                    const double dl = static_cast<double>(chunks_[post.docId].tokenCount);
                    const double tf = static_cast<double>(post.tf);
                    double bm25 = idf * (tf * (k1 + 1.0)) / (tf + k1 * (1.0 - b + b * (dl / avgChunkLen_)));
                    double weighted = bm25 * g.weight;
                    auto git = groupDocScore.find(post.docId);
                    if (git == groupDocScore.end() || weighted > git->second) {
                        groupDocScore[post.docId] = weighted;
                    }
                }
            }
            for (const auto& [docId, sc] : groupDocScore) {
                docScores[docId] += sc;
                docGroupHits[docId]++;
            }
        }

        // Apply strong multi-concept cluster coverage bonus, book preference boost, and bibliography penalty
        std::vector<std::pair<uint32_t, double>> topPassages;
        topPassages.reserve(docScores.size());
        for (auto& [docId, sc] : docScores) {
            uint16_t hits = docGroupHits[docId];
            if (groups.size() >= 2 && hits >= 2) {
                sc *= (1.0 + 1.15 * static_cast<double>(hits - 1));
            }
            const auto& pc = chunks_[docId];
            if (preferredBookHint >= 0 && pc.bookId == static_cast<uint16_t>(preferredBookHint)) {
                sc *= 2.8;
            }
            // Penalize pure bibliography / citation lists so clinical textbook prose wins
            std::string_view rawView(bookContents_[pc.bookId].data() + pc.offset, pc.length);
            int citationMarkers = 0;
            if (rawView.find("et al:") != std::string_view::npos || rawView.find("et al,") != std::string_view::npos) citationMarkers += 2;
            if (rawView.find("J Obstet") != std::string_view::npos || rawView.find("Am J ") != std::string_view::npos || rawView.find("N Engl J") != std::string_view::npos) citationMarkers += 2;
            if (rawView.find("Pediatrics ") != std::string_view::npos && rawView.find(": ") != std::string_view::npos) citationMarkers += 1;
            if (citationMarkers >= 2) {
                sc *= 0.28;
            }

            if (sc >= 3.2) {
                topPassages.emplace_back(docId, sc);
            }
        }
        std::sort(topPassages.begin(), topPassages.end(),
                  [](const auto& a, const auto& b) { return a.second > b.second; });

        // Select top diverse passages (max 2 per book)
        std::vector<std::pair<uint32_t, double>> selectedPassages;
        std::unordered_map<uint16_t, int> perBookCount;
        for (const auto& cand : topPassages) {
            uint16_t bk = chunks_[cand.first].bookId;
            if (perBookCount[bk] >= 2) continue;
            // Avoid overlapping offset from same book
            bool overlaps = false;
            for (const auto& prev : selectedPassages) {
                if (chunks_[prev.first].bookId == bk) {
                    uint32_t d = (chunks_[prev.first].offset > chunks_[cand.first].offset)
                                 ? (chunks_[prev.first].offset - chunks_[cand.first].offset)
                                 : (chunks_[cand.first].offset - chunks_[prev.first].offset);
                    if (d < 1200) { overlaps = true; break; }
                }
            }
            if (overlaps) continue;
            selectedPassages.push_back(cand);
            perBookCount[bk]++;
            if (selectedPassages.size() >= 3) break;
        }

        // 3. Score Open Library Catalog Works
        std::unordered_map<uint32_t, double> catScores;
        for (const auto& g : groups) {
            std::unordered_set<uint32_t> matched;
            for (uint64_t h : g.hashes) {
                auto it = catalogIndex_.find(h);
                if (it != catalogIndex_.end()) {
                    for (uint32_t id : it->second) matched.insert(id);
                }
            }
            for (uint32_t id : matched) {
                catScores[id] += g.weight;
            }
        }
        std::vector<std::pair<uint32_t, double>> topCatalog(catScores.begin(), catScores.end());
        std::sort(topCatalog.begin(), topCatalog.end(),
                  [](const auto& a, const auto& b) { return a.second > b.second; });

        auto t1 = std::chrono::steady_clock::now();
        out.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

        bool hasStrongInvariants = !topInvariants.empty() && topInvariants[0].second >= 3.5;
        bool hasStrongPassages = !selectedPassages.empty() && selectedPassages[0].second >= 5.5;
        bool hasStrongCatalog = !topCatalog.empty() && topCatalog[0].second >= 1.8;

        if (!hasStrongInvariants && !hasStrongPassages) {
            return out;
        }

        out.found = true;
        std::ostringstream ans;
        ans << "### Síntesis Cognitiva Raven (`" << chunks_.size() << "` pasajes • `"
            << catalogWorks_.size() << "` libros • `" << std::fixed;
        ans.precision(2);
        ans << out.elapsedMs << " ms`)\n\n";

        if (hasStrongInvariants) {
            ans << "**1. Invariantes Consolidados en Silicio:**\n";
            size_t shown = 0;
            for (const auto& [idx, sc] : topInvariants) {
                if (sc < 3.0 || shown >= 2) break;
                const auto& inv = invariants_[idx];
                ans << "• **`" << inv.moduleName << "`**: " << inv.verdict << "\n";
                if (!inv.summary.empty()) {
                    ans << "  *Síntesis:* " << inv.summary << "\n";
                }
                if (!inv.codeFragment.empty()) {
                    ans << "  ```cpp\n  " << inv.codeFragment << "\n  ```\n";
                }
                shown++;
            }
            ans << "\n";
        }

        if (hasStrongPassages) {
            ans << "**2. Fundamentación en Tratados Médicos y Científicos:**\n";
            for (const auto& [docId, sc] : selectedPassages) {
                const auto& pc = chunks_[docId];
                std::string snippet = cleanPassageText(
                    bookContents_[pc.bookId].substr(pc.offset, pc.length));
                if (snippet.empty()) continue;
                ans << "• **[" << bookNames_[pc.bookId] << "]** *(relevancia BM25: " << sc << ")*\n";
                ans << "  > " << snippet << "\n\n";
            }
        }

        if (hasStrongCatalog) {
            ans << "**3. Bibliografía Relacionada en Bóveda Multidisciplinaria:**\n";
            size_t shown = 0;
            for (const auto& [catId, sc] : topCatalog) {
                if (shown >= 3 || sc < 1.2) break;
                const auto& w = catalogWorks_[catId];
                ans << "• **" << w.title << "**";
                if (!w.creator.empty()) ans << " — *" << w.creator << "*";
                if (!w.year.empty()) ans << " (" << w.year << ")";
                ans << " `[" << w.track << "]`\n";
                shown++;
            }
        }

        out.synthesizedAnswer = ans.str();
        return out;
    }
};

} // namespace Raven::Cortex
