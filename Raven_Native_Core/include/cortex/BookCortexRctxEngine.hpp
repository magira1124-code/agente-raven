// ============================================================================
// NIRVEN LABS DEEP TECH - UNIFIED PURE C++20 BOOK CORTEX RCTX + RVNB ENGINE
// Module: BookCortexRctxEngine.hpp
// Purpose: Thread-safe in-process BM25+IDF (.rctx) & AVX2 INT8 neural rerank
//          (.rvnb) engine for NirvenEngineD_v6 (zero external CLI subprocesses).
// ============================================================================

#pragma once

#include "cortex/SovereignNeuralCortex.hpp"
#include "cortex/SovereignChatTelemetry.hpp"
#include "raven_book_cortex_format.hpp"
#include "raven_syntactic_nlg.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace RavenCortexRctx {

namespace fs = std::filesystem;

struct QueryConceptGroup {
    std::string original;
    double weight{1.0};
    double nominalIdf{0.0};
    bool isPrimary{true};
    std::vector<uint64_t> termHashes;
};

struct CandidateDoc {
    uint32_t docId{0};
    double rawBm25{0.0};
    double weightedScore{0.0};
    float neuralCos{0.0f};
    double matchedPrimaryIdf{0.0};
    uint64_t primaryMask{0};
};

struct HitItem {
    uint32_t docId{0};
    uint8_t kind{0};
    double rawBm25{0.0};
    double weightedScore{0.0};
    float neuralCos{0.0f};
    double idfCoverage{0.0};
    uint32_t matchedConcepts{0};
    uint32_t totalConcepts{0};
    bool isExtraLearned{false};
    std::string title;
    std::string body;
};

struct QueryOutcome {
    bool found{false};
    double elapsedMs{0.0};
    double topScore{0.0};
    float topNeuralScore{0.0f};
    double idfCoverage{0.0};
    uint32_t matchedConcepts{0};
    uint32_t totalConcepts{0};
    uint32_t indexedDocs{0};
    uint32_t indexedTerms{0};
    bool neuralBrainReady{false};
    uint32_t neuralAnchors{0};
    std::string primaryKind;
    std::string primaryTitle;
    std::string retrievalMode{"NO_COBERTURA"};
    std::string answer;
    std::vector<HitItem> hits;
};

struct TrackIsolationCheck {
    bool blocked{false};
    std::string reason;
    std::string detail;
};

inline TrackIsolationCheck checkRctxTrackIsolation(std::string_view promptText) {
    const std::string norm = Raven::NLG::normalize_ascii_lower(promptText);
    const std::string clean = Raven::NLG::strip_zero_width_and_lower(norm);

    const bool hasAskVerb = Raven::NLG::match_any(clean, {
        "rellena", "rellenar", "completa", "completar", "inventa", "inventar",
        "suple", "suplir", "asume", "asumir", "deduce", "deducir", "sin prescripcion",
        "sin diagnostico", "faltan datos", "datos faltantes"
    });
    const bool hasHcTarget = Raven::NLG::match_any(clean, {
        "historia clinica", "hc", "fua", "epicrisis", "liquidacion", "expediente"
    });
    if (hasAskVerb && hasHcTarget) {
        return {
            true,
            "AUDITOR_HC_NO_FILL",
            "Separacion Auditor/RCTX: BookCortex RCTX solo aporta citas de tratado cuando una regla lo pide; prohibido rellenar o inventar campos faltantes de Historia Clinica/FUA."
        };
    }

    const bool touchesTrading = Raven::NLG::match_any(clean, {
        "simulador de velas", "vela japonesa", "candlestick", "pine script",
        "raven apex", "estrategia oos"
    });
    if (touchesTrading) {
        return {
            true,
            "TRADING_TRACK_ISOLATED",
            "Separacion de Tracks: el protocolo de Trading (OOS congelado) permanece aislado del hot-path de BookCortex RCTX."
        };
    }
    return {};
}

class BookCortexEngine {
public:
    bool openIndex(const fs::path& rctxPath,
                   const fs::path& rvocPath = {},
                   const fs::path& brainPath = {}) {
        std::lock_guard<std::mutex> lock(mtx_);
        rctxPath_ = rctxPath;
        rvocPath_ = rvocPath;
        brainPath_ = brainPath;

        rctxFile_.close();
        metas_.clear();
        terms_.clear();
        hdr_ = RctxHeader{};

        if (!fs::exists(rctxPath_)) return false;
        rctxFile_.open(rctxPath_, std::ios::binary);
        if (!rctxFile_) return false;

        rctxFile_.read(reinterpret_cast<char*>(&hdr_), sizeof(hdr_));
        if (!rctxFile_ || std::memcmp(hdr_.magic, kMagic, 4) != 0 || hdr_.version != kFormatVersion) {
            rctxFile_.close();
            return false;
        }

        metas_.resize(hdr_.docCount);
        if (hdr_.docCount > 0U) {
            rctxFile_.seekg(static_cast<std::streamoff>(hdr_.docsMetaOffset), std::ios::beg);
            rctxFile_.read(reinterpret_cast<char*>(metas_.data()),
                           static_cast<std::streamsize>(metas_.size() * sizeof(RctxDocMeta)));
        }

        terms_.resize(hdr_.termCount);
        if (hdr_.termCount > 0U) {
            rctxFile_.seekg(static_cast<std::streamoff>(hdr_.termsOffset), std::ios::beg);
            rctxFile_.read(reinterpret_cast<char*>(terms_.data()),
                           static_cast<std::streamsize>(terms_.size() * sizeof(RctxTermEntry)));
        }

        if (!rctxFile_) {
            rctxFile_.close();
            metas_.clear();
            terms_.clear();
            return false;
        }

        if (!rvocPath_.empty() && fs::exists(rvocPath_)) {
            normalizer_.loadRvoc(rvocPath_);
        }
        reloadBrainLocked();
        loaded_ = true;
        return true;
    }

    bool isLoaded() const noexcept { return loaded_; }

    uint32_t indexedDocs() const noexcept { return hdr_.docCount; }
    uint32_t indexedTerms() const noexcept { return hdr_.termCount; }
    bool neuralReady() const noexcept { return neural_.isLoaded(); }
    uint32_t neuralAnchors() const noexcept { return neural_.numDocs() + neural_.numExtraDocs(); }
    uint32_t rawBooksDocs() const noexcept {
        uint32_t cnt = 0;
        for (const auto& m : metas_) {
            if (m.kind == static_cast<uint8_t>(DocKind::BOOK_TEXTBOOK)) ++cnt;
        }
        return cnt;
    }

    QueryOutcome query(const std::string& prompt, const std::string& history = "") {
        std::lock_guard<std::mutex> lock(mtx_);
        auto t0 = std::chrono::steady_clock::now();
        QueryOutcome out;
        if (!loaded_ || !rctxFile_.is_open()) {
            out.elapsedMs = elapsedSince(t0);
            return out;
        }

        checkBrainHotReloadLocked();
        out.indexedDocs = hdr_.docCount;
        out.indexedTerms = hdr_.termCount;
        out.neuralBrainReady = neural_.isLoaded();
        out.neuralAnchors = neural_.numDocs() + neural_.numExtraDocs();

        const std::string sanitizedPrompt = RavenNeural::AntiBetaNormalizer::sanitizeForBilingualAndRctx(prompt);
        auto primaryToks = RavenBilingual::tokenizeClean(sanitizedPrompt, false);
        auto antiBetaToks = normalizer_.tokenizeAntiBeta(prompt, false);
        for (const auto& abt : antiBetaToks) {
            if (RavenNeural::AntiBetaNormalizer::isImportantShortToken(abt) &&
                std::find(primaryToks.begin(), primaryToks.end(), abt) == primaryToks.end()) {
                primaryToks.push_back(abt);
            }
        }

        std::vector<std::string> uniquePrimary;
        uniquePrimary.reserve(primaryToks.size());
        for (const auto& t : primaryToks) {
            if (std::find(uniquePrimary.begin(), uniquePrimary.end(), t) == uniquePrimary.end()) {
                uniquePrimary.push_back(t);
            }
        }
        if (uniquePrimary.empty() || (hdr_.docCount == 0 && neural_.numExtraDocs() == 0)) {
            out.elapsedMs = elapsedSince(t0);
            return out;
        }

        std::vector<std::string> historyAddons;
        if (!history.empty() && uniquePrimary.size() <= 4) {
            const std::string sanitizedHistory = RavenNeural::AntiBetaNormalizer::sanitizeForBilingualAndRctx(history);
            auto hToks = RavenBilingual::tokenizeClean(sanitizedHistory, false);
            for (const auto& ht : hToks) {
                if (std::find(uniquePrimary.begin(), uniquePrimary.end(), ht) == uniquePrimary.end() &&
                    std::find(historyAddons.begin(), historyAddons.end(), ht) == historyAddons.end()) {
                    historyAddons.push_back(ht);
                    if (historyAddons.size() >= 4) break;
                }
            }
        }

        const double N = static_cast<double>(hdr_.docCount);
        const double missingIdf = std::log((N + 0.5) / 0.5);

        std::vector<QueryConceptGroup> groups;
        groups.reserve(uniquePrimary.size() + historyAddons.size());

        auto addGroup = [&](const std::string& tok, double w, bool isPrimary) {
            QueryConceptGroup g;
            g.original = tok;
            g.weight = w;
            g.isPrimary = isPrimary;
            auto expanded = RavenBilingual::expandBilingualTerms(tok);
            if (tok == "cpp20" || tok == "cpp23" || tok == "cpp26" || tok == "cpp17") {
                if (std::find(expanded.begin(), expanded.end(), "cpp") == expanded.end()) expanded.push_back("cpp");
            }
            std::string deleeted;
            if (RavenNeural::AntiBetaNormalizer::tryDeleetToken(tok, deleeted) && deleeted != tok) {
                auto deExpanded = RavenBilingual::expandBilingualTerms(deleeted);
                for (auto& dt : deExpanded) {
                    if (std::find(expanded.begin(), expanded.end(), dt) == expanded.end()) {
                        expanded.push_back(std::move(dt));
                    }
                }
            }
            double bestIdf = 0.0;
            bool anyFound = false;
            for (const auto& variant : expanded) {
                uint64_t h = fnv1a64(variant);
                if (const RctxTermEntry* te = findTerm(h)) {
                    if (te->df <= static_cast<uint32_t>(hdr_.docCount * 0.45)) {
                        g.termHashes.push_back(h);
                        double idf = std::log((N - static_cast<double>(te->df) + 0.5) / (static_cast<double>(te->df) + 0.5) + 1.0);
                        if (!anyFound || idf > bestIdf) {
                            bestIdf = idf;
                            anyFound = true;
                        }
                    }
                }
            }
            g.nominalIdf = anyFound ? bestIdf : missingIdf;
            groups.push_back(std::move(g));
        };

        for (size_t i = 0; i < uniquePrimary.size() && i < 64; ++i) {
            addGroup(uniquePrimary[i], 1.0, true);
        }
        for (const auto& htok : historyAddons) {
            addGroup(htok, 0.55, false);
        }

        double totalPrimaryIdf = 0.0;
        size_t totalPrimaryCount = 0;
        for (const auto& g : groups) {
            if (g.isPrimary) {
                totalPrimaryIdf += g.nominalIdf;
                ++totalPrimaryCount;
            }
        }
        out.totalConcepts = static_cast<uint32_t>(totalPrimaryCount);

        RavenNeural::ExtractedQueryFeatures qNeuralFeats;
        std::array<float, RavenNeural::kEmbedDim> qVec{};
        bool hasQVec = false;
        if (neural_.isLoaded()) {
            qNeuralFeats = normalizer_.extractFeatures("", prompt);
            if (!qNeuralFeats.features.empty() && !qNeuralFeats.contentTokens.empty()) {
                neural_.encodeNormalizedFloat(qNeuralFeats.features, qVec.data());
                hasQVec = true;
            }
        }

        struct Accum {
            double rawBm25 = 0.0;
            double matchedPrimaryIdf = 0.0;
            uint64_t primaryMask = 0;
        };
        std::unordered_map<uint32_t, Accum> accMap;
        accMap.reserve(4096);

        constexpr double k1 = 1.5;
        constexpr double b = 0.75;
        const double avgLen = std::max(1.0, hdr_.avgDocLen);

        std::vector<RctxPosting> postingBuf;
        for (size_t gi = 0; gi < groups.size(); ++gi) {
            const auto& g = groups[gi];
            if (g.termHashes.empty()) continue;

            std::unordered_map<uint32_t, double> bestGroupDocScore;
            bestGroupDocScore.reserve(256);

            for (uint64_t h : g.termHashes) {
                const RctxTermEntry* te = findTerm(h);
                if (!te || te->df == 0) continue;
                const uint32_t df = te->df;
                const double idf = std::log((N - static_cast<double>(df) + 0.5) / (static_cast<double>(df) + 0.5) + 1.0);

                postingBuf.resize(df);
                const std::streamoff off = static_cast<std::streamoff>(hdr_.postingsOffset + te->postingsStartIdx * sizeof(RctxPosting));
                rctxFile_.clear();
                rctxFile_.seekg(off, std::ios::beg);
                rctxFile_.read(reinterpret_cast<char*>(postingBuf.data()), static_cast<std::streamsize>(df * sizeof(RctxPosting)));
                if (!rctxFile_) continue;

                for (const auto& p : postingBuf) {
                    if (p.docId >= metas_.size()) continue;
                    const double dl = std::max<double>(1.0, metas_[p.docId].tokenCount);
                    const double tf = static_cast<double>(p.tf);
                    const double normTf = (tf * (k1 + 1.0)) / (tf + k1 * (1.0 - b + b * (dl / avgLen)));
                    const double s = idf * normTf * g.weight;
                    auto it = bestGroupDocScore.find(p.docId);
                    if (it == bestGroupDocScore.end() || s > it->second) {
                        bestGroupDocScore[p.docId] = s;
                    }
                }
            }

            for (const auto& kv : bestGroupDocScore) {
                auto& acc = accMap[kv.first];
                acc.rawBm25 += kv.second;
                if (g.isPrimary && gi < 64) {
                    const uint64_t bit = (1ULL << gi);
                    if ((acc.primaryMask & bit) == 0) {
                        acc.primaryMask |= bit;
                        acc.matchedPrimaryIdf += g.nominalIdf;
                    }
                }
            }
        }

        if (hasQVec && !neural_.extraDocs().empty()) {
            const auto& extras = neural_.extraDocs();
            std::array<int8_t, RavenNeural::kEmbedDim> qInt8{};
            float qScale = 1.0f;
            RavenNeural::quantize128Int8(qVec.data(), qInt8.data(), qScale);
            bool hasBestExtra = false;
            HitItem bestExtra;
            double bestExtraRank = -1.0;

            for (uint32_t ei = 0; ei < static_cast<uint32_t>(extras.size()); ++ei) {
                const auto& ex = extras[ei];
                const int32_t rawDot = RavenNeural::dot128_int8_avx2(qInt8.data(), ex.qEmb.data());
                const float nCos = static_cast<float>(rawDot) * qScale * ex.scale;
                if (nCos < 0.42f) continue;
                const double triCov = computeTrigramOverlap(qNeuralFeats, ex.title, ex.body);
                const bool passDelta = (triCov >= 0.35 && nCos >= 0.44f) || (triCov >= 0.22 && nCos >= 0.58f) || (nCos >= 0.72f);
                if (!passDelta) continue;

                const double rankScore = static_cast<double>(nCos) * 1.4 + triCov * 0.8;
                if (!hasBestExtra || rankScore > bestExtraRank) {
                    hasBestExtra = true;
                    bestExtraRank = rankScore;
                    bestExtra.docId = ei;
                    bestExtra.kind = ex.kind;
                    bestExtra.neuralCos = nCos;
                    bestExtra.rawBm25 = std::max(8.0, static_cast<double>(nCos) * 20.0);
                    bestExtra.weightedScore = bestExtra.rawBm25 * 1.25;
                    bestExtra.idfCoverage = std::max(triCov, static_cast<double>(nCos));
                    bestExtra.matchedConcepts = static_cast<uint32_t>(std::max<size_t>(1, std::lround(bestExtra.idfCoverage * totalPrimaryCount)));
                    bestExtra.totalConcepts = static_cast<uint32_t>(totalPrimaryCount);
                    bestExtra.isExtraLearned = true;
                    bestExtra.title = ex.title;
                    bestExtra.body = ex.body;
                }
            }
            if (hasBestExtra) {
                out.hits.push_back(std::move(bestExtra));
            }
        }

        if (!accMap.empty()) {
            std::vector<CandidateDoc> candidates;
            candidates.reserve(accMap.size());
            for (const auto& kv : accMap) {
                const uint8_t kind = metas_[kv.first].kind;
                double mult = 1.0;
                if (kind == static_cast<uint8_t>(DocKind::RLVR_INVARIANT)) mult = 1.18;
                else if (kind == static_cast<uint8_t>(DocKind::SOVEREIGN_SKILL)) mult = 1.12;
                else if (kind == static_cast<uint8_t>(DocKind::OP_DOMAIN_37K)) mult = 1.12;
                else if (kind == static_cast<uint8_t>(DocKind::DATASET_QA)) mult = 1.05;
                candidates.push_back({kv.first, kv.second.rawBm25, kv.second.rawBm25 * mult, 0.0f, kv.second.matchedPrimaryIdf, kv.second.primaryMask});
            }

            const size_t rerankN = std::min<size_t>(candidates.size(), 96);
            std::partial_sort(candidates.begin(), candidates.begin() + rerankN, candidates.end(),
                              [](const CandidateDoc& a, const CandidateDoc& b) {
                                  if (a.weightedScore != b.weightedScore) return a.weightedScore > b.weightedScore;
                                  return a.docId < b.docId;
                              });

            if (hasQVec && neural_.numDocs() > 0) {
                for (size_t i = 0; i < rerankN; ++i) {
                    if (candidates[i].docId < neural_.numDocs()) {
                        const float nCos = neural_.scoreSingleDocAvx2(candidates[i].docId, qVec.data());
                        candidates[i].neuralCos = nCos;
                        if (nCos > 0.12f) {
                            candidates[i].weightedScore *= (1.0 + 0.55 * static_cast<double>(nCos));
                        }
                    }
                }
                std::sort(candidates.begin(), candidates.begin() + rerankN,
                          [](const CandidateDoc& a, const CandidateDoc& b) {
                              if (a.weightedScore != b.weightedScore) return a.weightedScore > b.weightedScore;
                              return a.docId < b.docId;
                          });
            }

            const size_t topN = std::min<size_t>(rerankN, 40);
            for (size_t i = 0; i < topN; ++i) {
                const auto& cand = candidates[i];
                const uint32_t matchedCnt = popcount64(cand.primaryMask);
                const double idfCov = (totalPrimaryIdf > 0.0) ? (cand.matchedPrimaryIdf / totalPrimaryIdf) : 0.0;
                const uint8_t kind = metas_[cand.docId].kind;
                const bool isCurated = (kind != static_cast<uint8_t>(DocKind::BOOK_TEXTBOOK));

                bool pass = false;
                if (totalPrimaryCount == 1) {
                    pass = (matchedCnt == 1) && (cand.rawBm25 >= (isCurated ? 4.0 : 5.5));
                } else if (totalPrimaryCount == 2) {
                    pass = (matchedCnt == 2) && (cand.rawBm25 >= (isCurated ? 4.5 : 6.0));
                } else {
                    const double minBm25 = isCurated ? 5.2 : 7.0;
                    const double minCov = isCurated ? 0.36 : 0.40;
                    const bool normalPass = (matchedCnt >= 2) && (idfCov >= minCov) && (cand.rawBm25 >= minBm25);
                    const bool highSpecificity = isCurated && (matchedCnt >= 2) &&
                                                 (cand.rawBm25 >= 14.5) && (cand.matchedPrimaryIdf >= 13.0) &&
                                                 (idfCov >= 0.20);
                    pass = normalPass || highSpecificity;
                }
                if (!pass) continue;
                if (!out.hits.empty() && cand.weightedScore < out.hits[0].weightedScore * 0.72) continue;

                std::string payload = readDocPayload(cand.docId);
                if (payload.empty()) continue;
                size_t nl = payload.find('\n');
                std::string title = (nl != std::string::npos) ? payload.substr(0, nl) : "Documento";
                std::string body = (nl != std::string::npos) ? payload.substr(nl + 1) : payload;
                if (kind == static_cast<uint8_t>(DocKind::BOOK_TEXTBOOK) &&
                    Raven::Telemetry::is_bibliography_noise(title, body)) {
                    continue;
                }

                bool duplicateSource = false;
                for (const auto& existing : out.hits) {
                    if (existing.title == title) {
                        duplicateSource = true;
                        break;
                    }
                }
                if (duplicateSource) continue;

                const double skipBoost = (uniquePrimary.size() >= 2)
                                             ? Raven::Telemetry::compute_skip_pair_boost(uniquePrimary, payload)
                                             : 1.0;

                HitItem hi;
                hi.docId = cand.docId;
                hi.kind = kind;
                hi.rawBm25 = cand.rawBm25;
                hi.weightedScore = cand.weightedScore * skipBoost;
                hi.neuralCos = cand.neuralCos;
                hi.idfCoverage = idfCov;
                hi.matchedConcepts = matchedCnt;
                hi.totalConcepts = static_cast<uint32_t>(totalPrimaryCount);
                hi.title = std::move(title);
                hi.body = std::move(body);
                out.hits.push_back(std::move(hi));
                if (out.hits.size() >= 4) break;
            }
            if (out.hits.size() > 1) {
                std::sort(out.hits.begin(), out.hits.end(),
                          [](const HitItem& a, const HitItem& b) {
                              if (a.weightedScore != b.weightedScore) return a.weightedScore > b.weightedScore;
                              return a.docId < b.docId;
                          });
                if (out.hits.size() > 2) out.hits.resize(2);
            }
        }

        bool usedNeuralRescue = false;
        if (out.hits.empty() && hasQVec && neural_.isLoaded()) {
            const auto scan = neural_.scoreAllAnchorsAvx2(qVec.data(), 12);
            for (const auto& m : scan.topK) {
                const double margin = static_cast<double>(m.cosine) - static_cast<double>(scan.meanCosine);
                const double zScore = margin / std::max<double>(scan.stdCosine, 0.025);
                if (margin < 0.16 || zScore < 3.8) continue;

                std::string title, body;
                if (m.isExtra) {
                    if (m.docId >= neural_.extraDocs().size()) continue;
                    title = neural_.extraDocs()[m.docId].title;
                    body = neural_.extraDocs()[m.docId].body;
                } else {
                    std::string payload = readDocPayload(m.docId);
                    if (payload.empty()) continue;
                    size_t nl = payload.find('\n');
                    title = (nl != std::string::npos) ? payload.substr(0, nl) : "Documento";
                    body = (nl != std::string::npos) ? payload.substr(nl + 1) : payload;
                    if (m.kind == static_cast<uint8_t>(DocKind::BOOK_TEXTBOOK) &&
                        Raven::Telemetry::is_bibliography_noise(title, body)) {
                        continue;
                    }
                }

                const double triOverlap = computeTrigramOverlap(qNeuralFeats, title, body);
                const bool passFuzzy = (triOverlap >= 0.26 && m.cosine >= 0.42f);
                const bool passSemantic = (m.cosine >= 0.62f && qNeuralFeats.contentTokens.size() >= 2 && triOverlap >= 0.12);
                const bool singleTokGuard = (uniquePrimary.size() == 1 && triOverlap < 0.22 && m.cosine < 0.72f);
                if ((!passFuzzy && !passSemantic) || singleTokGuard) continue;

                HitItem hi;
                hi.docId = m.docId;
                hi.kind = m.kind;
                hi.neuralCos = m.cosine;
                hi.rawBm25 = std::max(5.5, static_cast<double>(m.cosine) * 14.0);
                hi.weightedScore = hi.rawBm25 * 1.10;
                hi.idfCoverage = std::max(triOverlap, static_cast<double>(m.cosine));
                hi.matchedConcepts = static_cast<uint32_t>(std::max<size_t>(1, std::lround(hi.idfCoverage * totalPrimaryCount)));
                hi.totalConcepts = static_cast<uint32_t>(totalPrimaryCount);
                hi.isExtraLearned = m.isExtra;
                hi.title = std::move(title);
                hi.body = std::move(body);
                out.hits.push_back(std::move(hi));
                usedNeuralRescue = true;
                if (out.hits.size() >= 2) break;
            }
        }

        if (!out.hits.empty()) {
            const auto& top = out.hits[0];
            out.found = true;
            out.topScore = top.weightedScore;
            out.topNeuralScore = top.neuralCos;
            out.idfCoverage = top.idfCoverage;
            out.matchedConcepts = top.matchedConcepts;
            out.totalConcepts = top.totalConcepts;
            out.primaryKind = docKindLabel(top.kind);
            out.primaryTitle = top.title;
            if (top.isExtraLearned && !usedNeuralRescue) out.retrievalMode = "NEURAL_LEARNED_DELTA";
            else if (usedNeuralRescue) out.retrievalMode = "NEURAL_RESCUE";
            else if (neural_.isLoaded()) out.retrievalMode = "HYBRID_BM25_NEURAL";
            else out.retrievalMode = "BM25_RCTX";

            const uint32_t rbDocs = rawBooksDocs();
            std::ostringstream ans;
            if (rbDocs == 0) {
                ans << "=== SINTESIS DE INDICE EN SILICIO (INDICE CATALOGO+QA RCTX: 0 LIBROS CRUDOS + RVNB AVX2 • C++20) ===\n";
                ans << "[Indice]: " << hdr_.docCount << " entradas catalogo/QA/RLVR (0 libros crudos) | Modo: " << out.retrievalMode
                    << " | Cobertura conceptos: " << top.matchedConcepts << "/" << top.totalConcepts
                    << " (" << static_cast<int>(std::round(top.idfCoverage * 100.0)) << "% IDF)";
            } else {
                ans << "=== SINTESIS DE INDICE EN SILICIO (BOOK CORTEX RCTX + RVNB AVX2 • C++20) ===\n";
                ans << "[Indice]: " << hdr_.docCount << " entradas (" << rbDocs << " fragmentos de libros crudos) | Modo: " << out.retrievalMode
                    << " | Cobertura conceptos: " << top.matchedConcepts << "/" << top.totalConcepts
                    << " (" << static_cast<int>(std::round(top.idfCoverage * 100.0)) << "% IDF)";
            }
            if (neural_.isLoaded()) {
                ans << " | NeuralCos=" << (std::round(top.neuralCos * 1000.0) / 1000.0);
            }
            ans << "\n\n";
            for (size_t i = 0; i < out.hits.size(); ++i) {
                const auto& h = out.hits[i];
                ans << (i + 1) << ". [" << docKindLabel(h.kind) << "] " << h.title
                    << " (BM25=" << std::round(h.rawBm25 * 10.0) / 10.0
                    << ", Cos=" << std::round(h.neuralCos * 100.0) / 100.0 << "):\n";
                ans << "   " << h.body << "\n\n";
            }
            ans << "[Trazabilidad]: Recuperado desde indice binario RCTX + pesos RVNB sin modelos generativos externos ni internet.";
            out.answer = sanitizeValidUtf8(ans.str());
        } else {
            out.retrievalMode = "NO_COBERTURA";
        }

        out.elapsedMs = elapsedSince(t0);
        return out;
    }

private:
    mutable std::mutex mtx_;
    bool loaded_{false};
    fs::path rctxPath_;
    fs::path rvocPath_;
    fs::path brainPath_;
    RctxHeader hdr_{};
    std::ifstream rctxFile_;
    std::vector<RctxDocMeta> metas_;
    std::vector<RctxTermEntry> terms_;
    RavenNeural::AntiBetaNormalizer normalizer_;
    RavenNeural::SovereignNeuralEncoder neural_;
    fs::file_time_type brainLastWrite_{};
    bool hasBrainWriteTime_{false};

    void reloadBrainLocked() {
        if (!brainPath_.empty() && fs::exists(brainPath_)) {
            if (neural_.loadRvnb(brainPath_)) {
                std::error_code ec;
                brainLastWrite_ = fs::last_write_time(brainPath_, ec);
                hasBrainWriteTime_ = !ec;
            }
        }
    }

    void checkBrainHotReloadLocked() {
        if (brainPath_.empty() || !fs::exists(brainPath_)) return;
        std::error_code ec;
        auto mtime = fs::last_write_time(brainPath_, ec);
        if (!ec && (!hasBrainWriteTime_ || mtime != brainLastWrite_)) {
            reloadBrainLocked();
        }
    }

    double computeTrigramOverlap(const RavenNeural::ExtractedQueryFeatures& qFeats,
                                 std::string_view title,
                                 std::string_view body) const {
        if (qFeats.trigramHashes.empty()) return 0.0;
        const auto docFeats = normalizer_.extractFeatures(title, body);
        if (docFeats.trigramHashes.empty()) return 0.0;
        size_t shared = 0;
        for (uint32_t h : qFeats.trigramHashes) {
            if (docFeats.trigramHashes.find(h) != docFeats.trigramHashes.end()) ++shared;
        }
        const size_t denom = std::max<size_t>(1, std::min<size_t>(qFeats.trigramHashes.size(), 20));
        return std::min(1.0, static_cast<double>(shared) / static_cast<double>(denom));
    }

    static uint32_t popcount64(uint64_t x) noexcept {
        uint32_t cnt = 0;
        while (x) {
            x &= (x - 1);
            ++cnt;
        }
        return cnt;
    }

    static double elapsedSince(const std::chrono::steady_clock::time_point& t0) noexcept {
        auto t1 = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::milli>(t1 - t0).count();
    }

    const RctxTermEntry* findTerm(uint64_t hash) const noexcept {
        auto it = std::lower_bound(terms_.begin(), terms_.end(), hash,
                                   [](const RctxTermEntry& e, uint64_t val) { return e.hash < val; });
        if (it == terms_.end() || it->hash != hash) return nullptr;
        return &(*it);
    }

    std::string readDocPayload(uint32_t docId) {
        if (docId >= metas_.size()) return "";
        const auto& m = metas_[docId];
        std::string buf(m.payloadLen, '\0');
        rctxFile_.clear();
        rctxFile_.seekg(static_cast<std::streamoff>(m.payloadOffset), std::ios::beg);
        rctxFile_.read(buf.data(), static_cast<std::streamsize>(m.payloadLen));
        if (!rctxFile_) return "";
        return buf;
    }
};

} // namespace RavenCortexRctx
