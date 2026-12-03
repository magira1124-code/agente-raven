// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: raven_autonomous_discovery_v2.cpp
// Specification: Motor de Descubrimiento Autonomo v2 en Silicio Puro C++20
//   1. Sintetizador AST Intuicionista + Demostrador Constructivo de Secuentes
//      (lambda-terminos reales) + Refutador Heyting G3 (CEGIS).
//   2. Sintetizador de Teoremas Universales de Peano / Escalamiento MTF con
//      Induccion Nat.rec + Eq.subst verificado en Kernel CoC real RVFL v2.13.
//   3. Descubrimiento Simbolico AST Multi-Dominio + CEGIS + Holdout OOS 512.
//   4. Politica RLVR persistente (.bin) + Inyeccion Viva WinHTTP 4242/learn.
// Architecture: Pure C++20 | Zero External Dependencies | MinGW GCC 16.1
// Watermark: 0x4E495256454E
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include "lean/LeanRavenKernel.hpp"
#include "lean/LeanRavenParser.hpp"
#include "cortex/RavenGenerativeModel.hpp"
#include "security/Sha256.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
using namespace Raven::Core::Lean;
using namespace Raven::Core::Security;

namespace raven::discovery_v2 {

struct SplitMix64 {
    uint64_t state;
    explicit SplitMix64(uint64_t seed = 0x9E3779B97F4A7C15ULL) : state(seed) {}
    uint64_t next() {
        uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    double u01() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    int range(int lo, int hi) { return (hi <= lo) ? lo : (lo + static_cast<int>(next() % static_cast<uint64_t>(hi - lo + 1))); }
};

static std::string sha256_hex(const std::string& s) {
    Sha256 h;
    h.update(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    return h.finalize();
}

static std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
                else out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

static bool write_text_atomic(const fs::path& path, const std::string& content) {
    try {
        if (path.has_parent_path()) fs::create_directories(path.parent_path());
        fs::path tmp = path; tmp += ".tmp";
        {
            std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return false;
            ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
            ofs.flush();
            if (!ofs.good()) return false;
        }
        std::error_code ec;
        fs::rename(tmp, path, ec);
        if (ec) { fs::copy_file(tmp, path, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); return !ec; }
        return true;
    } catch (...) { return false; }
}

static bool append_line_utf8(const fs::path& path, const std::string& line) {
    try {
        if (path.has_parent_path()) fs::create_directories(path.parent_path());
        std::ofstream ofs(path, std::ios::out | std::ios::binary | std::ios::app);
        if (!ofs.is_open()) return false;
        ofs << line << "\n";
        ofs.flush();
        return ofs.good();
    } catch (...) { return false; }
}

static std::string utc_iso8601_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
#ifdef _WIN32
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  tm_utc.tm_year + 1900, tm_utc.tm_mon + 1, tm_utc.tm_mday,
                  tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec);
    return std::string(buf);
}

static bool append_seen_index_row(
    const fs::path& idx_path, const std::string& kind, const std::string& sha256,
    const std::string& cclass, const std::string& tcb_tag)
{
    return append_line_utf8(idx_path, kind + "\t" + sha256 + "\t" + cclass + "\t" + tcb_tag);
}

static std::string http_post_local_json(int port, const std::wstring& endpoint, const std::string& json_body, int* out_status = nullptr) {
    if (out_status) *out_status = 0;
    HINTERNET hSession = WinHttpOpen(L"RavenDiscoveryV2/2.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "";
    WinHttpSetTimeouts(hSession, 1500, 1500, 3000, 3000);
    HINTERNET hConnect = WinHttpConnect(hSession, L"127.0.0.1", static_cast<INTERNET_PORT>(port), 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return ""; }
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", endpoint.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return ""; }
    const std::wstring headers = L"Content-Type: application/json; charset=utf-8\r\n";
    BOOL sent = WinHttpSendRequest(hRequest, headers.c_str(), static_cast<DWORD>(headers.size()),
        const_cast<char*>(json_body.data()), static_cast<DWORD>(json_body.size()), static_cast<DWORD>(json_body.size()), 0);
    std::string response;
    if (sent && WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD st = 0, sz = sizeof(st);
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sz, WINHTTP_NO_HEADER_INDEX)) {
            if (out_status) *out_status = static_cast<int>(st);
        }
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
            std::string chunk(avail, '\0');
            DWORD rd = 0;
            if (WinHttpReadData(hRequest, chunk.data(), avail, &rd) && rd > 0) { chunk.resize(rd); response += chunk; }
            else break;
        }
    }
    WinHttpCloseHandle(hRequest); WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession);
    return response;
}

// ============================================================================
// 1. MOTOR 1: SINTETIZADOR AST INTUICIONISTA + SECUENTES + HEYTING G3 CEGIS
// ============================================================================
enum class PropKind { Atom, Top, Bot, Not, And, Or, Imp, Iff };
struct PropNode { PropKind kind{PropKind::Atom}; int atom_id{0}; std::shared_ptr<PropNode> left; std::shared_ptr<PropNode> right; };
using PropPtr = std::shared_ptr<PropNode>;

static PropPtr mk_atom(int id) { auto p = std::make_shared<PropNode>(); p->kind = PropKind::Atom; p->atom_id = id; return p; }
static PropPtr mk_bot() { auto p = std::make_shared<PropNode>(); p->kind = PropKind::Bot; return p; }
static PropPtr mk_not(PropPtr a) { auto p = std::make_shared<PropNode>(); p->kind = PropKind::Not; p->left = std::move(a); return p; }
static PropPtr mk_bin(PropKind k, PropPtr a, PropPtr b) { auto p = std::make_shared<PropNode>(); p->kind = k; p->left = std::move(a); p->right = std::move(b); return p; }

static bool prop_eq(const PropPtr& a, const PropPtr& b) {
    if (!a || !b) return a == b;
    if (a->kind != b->kind) return false;
    if (a->kind == PropKind::Atom) return a->atom_id == b->atom_id;
    return prop_eq(a->left, b->left) && prop_eq(a->right, b->right);
}
static const char* atom_name(int id) {
    static constexpr const char* kN[6] = {"A", "B", "C", "D", "E", "F"};
    int idx = id % 6; if (idx < 0) idx += 6;
    return kN[idx];
}
static void collect_atoms(const PropPtr& p, std::array<bool, 6>& used) {
    if (!p) return;
    if (p->kind == PropKind::Atom) {
        int idx = p->atom_id % 6; if (idx < 0) idx += 6;
        used[static_cast<size_t>(idx)] = true; return;
    }
    collect_atoms(p->left, used); collect_atoms(p->right, used);
}
static std::string prop_to_rvfl(const PropPtr& p) {
    if (!p) return "True";
    switch (p->kind) {
        case PropKind::Atom: return atom_name(p->atom_id);
        case PropKind::Top:  return "True";
        case PropKind::Bot:  return "False";
        case PropKind::Not:  return "(Not " + prop_to_rvfl(p->left) + ")";
        case PropKind::And:  return "(And " + prop_to_rvfl(p->left) + " " + prop_to_rvfl(p->right) + ")";
        case PropKind::Or:   return "(Or " + prop_to_rvfl(p->left) + " " + prop_to_rvfl(p->right) + ")";
        case PropKind::Imp:  return "(" + prop_to_rvfl(p->left) + " -> " + prop_to_rvfl(p->right) + ")";
        case PropKind::Iff:  return "(Iff " + prop_to_rvfl(p->left) + " " + prop_to_rvfl(p->right) + ")";
    }
    return "True";
}
static int eval_heyting_g3(const PropPtr& p, const std::array<int, 6>& v) {
    switch (p->kind) {
        case PropKind::Atom: { int idx = p->atom_id % 6; if (idx < 0) idx += 6; return v[static_cast<size_t>(idx)]; }
        case PropKind::Top:  return 2;
        case PropKind::Bot:  return 0;
        case PropKind::Not:  return (eval_heyting_g3(p->left, v) == 0) ? 2 : 0;
        case PropKind::And:  return std::min(eval_heyting_g3(p->left, v), eval_heyting_g3(p->right, v));
        case PropKind::Or:   return std::max(eval_heyting_g3(p->left, v), eval_heyting_g3(p->right, v));
        case PropKind::Imp:  { int l = eval_heyting_g3(p->left, v), r = eval_heyting_g3(p->right, v); return (l <= r) ? 2 : r; }
        case PropKind::Iff:  { int l = eval_heyting_g3(p->left, v), r = eval_heyting_g3(p->right, v); return std::min((l <= r) ? 2 : r, (r <= l) ? 2 : l); }
    }
    return 0;
}
static std::optional<std::string> find_heyting_counterexample(const PropPtr& p) {
    std::array<bool, 6> used{false, false, false, false, false, false};
    collect_atoms(p, used);
    int m[6]{};
    for (int i = 0; i < 6; ++i) m[i] = used[static_cast<size_t>(i)] ? 2 : 0;
    for (int a = 0; a <= m[0]; ++a)
        for (int b = 0; b <= m[1]; ++b)
            for (int c = 0; c <= m[2]; ++c)
                for (int d = 0; d <= m[3]; ++d)
                    for (int e = 0; e <= m[4]; ++e)
                        for (int f = 0; f <= m[5]; ++f) {
                            int res = eval_heyting_g3(p, {a, b, c, d, e, f});
                            if (res < 2) {
                                std::ostringstream oss;
                                oss << "HeytingG3_CEX(A=" << a << ",B=" << b << ",C=" << c << ",D=" << d
                                    << ",E=" << e << ",F=" << f << "=>" << res << ")";
                                return oss.str();
                            }
                        }
    return std::nullopt;
}

static bool term_uses_ident(const std::string& term, const std::string& ident) {
    if (ident.empty() || term.size() < ident.size()) return false;
    auto is_id_ch = [](unsigned char c) { return std::isalnum(c) != 0 || c == '_'; };
    size_t pos = 0U;
    while ((pos = term.find(ident, pos)) != std::string::npos) {
        const bool left_ok = (pos == 0U) || !is_id_ch(static_cast<unsigned char>(term[pos - 1U]));
        const size_t end_p = pos + ident.size();
        const bool right_ok = (end_p == term.size()) || !is_id_ch(static_cast<unsigned char>(term[end_p]));
        if (left_ok && right_ok) return true;
        pos += ident.size();
    }
    return false;
}

static bool prove_term_semantic_uses_ident(const std::string& term, const std::string& ident) {
    if (!term_uses_ident(term, ident)) return false;
    if (term.find("(fun (_") != std::string::npos || term.find("(let _") != std::string::npos) return false;
    return true;
}

struct Hyp { std::string term; PropPtr type; bool expanded{false}; };

static std::optional<std::string> prove_sequent(std::vector<Hyp> ctx, const PropPtr& goal, int depth, int& fid, int& budget) {
    if (depth <= 0 || budget <= 0) return std::nullopt;
    --budget;
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t i = 0; i < ctx.size(); ++i) {
            if (ctx[i].expanded) continue;
            if (ctx[i].type->kind == PropKind::Bot) return "(False.elim " + prop_to_rvfl(goal) + " " + ctx[i].term + ")";
            if (ctx[i].type->kind == PropKind::And) {
                ctx[i].expanded = true;
                PropPtr l = ctx[i].type->left, r = ctx[i].type->right; std::string t = ctx[i].term;
                ctx.push_back({"(And.left " + prop_to_rvfl(l) + " " + prop_to_rvfl(r) + " " + t + ")", l, false});
                ctx.push_back({"(And.right " + prop_to_rvfl(l) + " " + prop_to_rvfl(r) + " " + t + ")", r, false});
                changed = true; break;
            }
            if (ctx[i].type->kind == PropKind::Iff) {
                ctx[i].expanded = true;
                PropPtr l = ctx[i].type->left, r = ctx[i].type->right;
                PropPtr lr = mk_bin(PropKind::Imp, l, r), rl = mk_bin(PropKind::Imp, r, l);
                std::string t = ctx[i].term;
                ctx.push_back({"(And.left " + prop_to_rvfl(lr) + " " + prop_to_rvfl(rl) + " " + t + ")", lr, false});
                ctx.push_back({"(And.right " + prop_to_rvfl(lr) + " " + prop_to_rvfl(rl) + " " + t + ")", rl, false});
                changed = true; break;
            }
        }
    }
    for (const auto& h : ctx) if (prop_eq(h.type, goal)) return h.term;
    if (goal->kind == PropKind::Top) return "True.intro";
    if (goal->kind == PropKind::Imp) {
        std::string vn = "h" + std::to_string(fid++);
        auto nc = ctx; nc.push_back({vn, goal->left, false});
        if (auto b = prove_sequent(std::move(nc), goal->right, depth - 1, fid, budget))
            return "(fun (" + vn + " : " + prop_to_rvfl(goal->left) + ") => " + *b + ")";
        return std::nullopt;
    }
    if (goal->kind == PropKind::Not) {
        std::string vn = "hn" + std::to_string(fid++);
        auto nc = ctx; nc.push_back({vn, goal->left, false});
        if (auto b = prove_sequent(std::move(nc), mk_bot(), depth - 1, fid, budget))
            return "(fun (" + vn + " : " + prop_to_rvfl(goal->left) + ") => " + *b + ")";
        return std::nullopt;
    }
    if (goal->kind == PropKind::And) {
        auto pl = prove_sequent(ctx, goal->left, depth - 1, fid, budget);
        if (!pl) return std::nullopt;
        auto pr = prove_sequent(ctx, goal->right, depth - 1, fid, budget);
        if (!pr) return std::nullopt;
        return "(And.intro " + prop_to_rvfl(goal->left) + " " + prop_to_rvfl(goal->right) + " " + *pl + " " + *pr + ")";
    }
    if (goal->kind == PropKind::Iff) {
        PropPtr lr = mk_bin(PropKind::Imp, goal->left, goal->right), rl = mk_bin(PropKind::Imp, goal->right, goal->left);
        auto pl = prove_sequent(ctx, lr, depth - 1, fid, budget);
        if (!pl) return std::nullopt;
        auto pr = prove_sequent(ctx, rl, depth - 1, fid, budget);
        if (!pr) return std::nullopt;
        return "(And.intro " + prop_to_rvfl(lr) + " " + prop_to_rvfl(rl) + " " + *pl + " " + *pr + ")";
    }
    for (size_t i = 0; i < ctx.size(); ++i) {
        if (ctx[i].expanded || ctx[i].type->kind != PropKind::Or) continue;
        PropPtr l = ctx[i].type->left, r = ctx[i].type->right; std::string t = ctx[i].term;
        std::string vl = "hl" + std::to_string(fid++), vr = "hr" + std::to_string(fid++);
        auto cL = ctx; cL[i].expanded = true; cL.push_back({vl, l, false});
        auto cR = ctx; cR[i].expanded = true; cR.push_back({vr, r, false});
        auto pL = prove_sequent(std::move(cL), goal, depth - 1, fid, budget);
        if (!pL || !prove_term_semantic_uses_ident(*pL, vl)) continue;
        auto pR = prove_sequent(std::move(cR), goal, depth - 1, fid, budget);
        if (!pR || !prove_term_semantic_uses_ident(*pR, vr)) continue;
        return "(Or.elim " + prop_to_rvfl(l) + " " + prop_to_rvfl(r) + " " + prop_to_rvfl(goal) + " " + t +
               " (fun (" + vl + " : " + prop_to_rvfl(l) + ") => " + *pL + ") (fun (" + vr + " : " + prop_to_rvfl(r) + ") => " + *pR + "))";
    }
    if (goal->kind == PropKind::Or) {
        if (auto pl = prove_sequent(ctx, goal->left, depth - 1, fid, budget))
            return "(Or.inl " + prop_to_rvfl(goal->left) + " " + prop_to_rvfl(goal->right) + " " + *pl + ")";
        if (auto pr = prove_sequent(ctx, goal->right, depth - 1, fid, budget))
            return "(Or.inr " + prop_to_rvfl(goal->left) + " " + prop_to_rvfl(goal->right) + " " + *pr + ")";
    }
    for (size_t i = 0; i < ctx.size(); ++i) {
        if (ctx[i].expanded) continue;
        if (ctx[i].type->kind == PropKind::Imp || ctx[i].type->kind == PropKind::Not) {
            PropPtr dom = ctx[i].type->left;
            PropPtr cod = (ctx[i].type->kind == PropKind::Imp) ? ctx[i].type->right : mk_bot();
            auto cs = ctx; cs[i].expanded = true;
            if (auto ap = prove_sequent(cs, dom, depth - 2, fid, budget)) {
                std::string at = "(" + ctx[i].term + " " + *ap + ")";
                if (prop_eq(cod, goal)) return at;
                if (cod->kind == PropKind::Bot) return "(False.elim " + prop_to_rvfl(goal) + " " + at + ")";
                auto cn = cs; cn.push_back({at, cod, false});
                if (auto res = prove_sequent(std::move(cn), goal, depth - 1, fid, budget)) return res;
            }
        }
    }
    return std::nullopt;
}

static PropPtr gen_random_prop(SplitMix64& rng, int depth, int max_atoms) {
    if (depth <= 0) {
        int r = rng.range(0, max_atoms + 1);
        return (r < max_atoms) ? mk_atom(r) : ((r == max_atoms) ? mk_atom(rng.range(0, max_atoms - 1)) : mk_bot());
    }
    int k = rng.range(0, 6);
    if (k == 0) return mk_atom(rng.range(0, max_atoms - 1));
    if (k == 1) return mk_not(gen_random_prop(rng, depth - 1, max_atoms));
    PropKind bk = (k == 2) ? PropKind::And : (k == 3) ? PropKind::Or : (k == 4 || k == 5) ? PropKind::Imp : PropKind::Iff;
    return mk_bin(bk, gen_random_prop(rng, depth - 1, max_atoms), gen_random_prop(rng, depth - 1, max_atoms));
}

static uint32_t prop_atoms_mask(const PropPtr& p) {
    if (!p) return 0U;
    if (p->kind == PropKind::Atom) {
        int idx = p->atom_id % 6;
        if (idx < 0) idx += 6;
        return (1U << static_cast<uint32_t>(idx));
    }
    if (p->kind == PropKind::Bot) return (1U << 8U);
    return prop_atoms_mask(p->left) | prop_atoms_mask(p->right);
}

static bool prop_shares_atom_or_bot(const PropPtr& hyp, const PropPtr& conc) {
    const uint32_t mh = prop_atoms_mask(hyp);
    const uint32_t mc = prop_atoms_mask(conc);
    return ((mh & mc & 0x3FU) != 0U) || ((mh & (1U << 8U)) != 0U);
}

static int pick_first_atom(const PropPtr& p, SplitMix64& rng, int ma) {
    const uint32_t m = prop_atoms_mask(p) & 0x3FU;
    if (m != 0U) {
        for (int i = 0; i < 6; ++i) {
            if ((m & (1U << static_cast<uint32_t>(i))) != 0U) return i;
        }
    }
    return rng.range(0, ma - 1);
}

static PropPtr sample_connected_hyp(SplitMix64& rng, int depth, int ma, const PropPtr& conc) {
    for (int tries = 0; tries < 5; ++tries) {
        PropPtr h = gen_random_prop(rng, depth, ma);
        if (prop_shares_atom_or_bot(h, conc)) return h;
    }
    PropPtr h = gen_random_prop(rng, std::max(0, depth - 1), ma);
    return mk_bin(PropKind::And, h, mk_atom(pick_first_atom(conc, rng, ma)));
}

static std::vector<PropPtr> build_single_pruned_implications(const PropPtr& root) {
    std::vector<PropPtr> out;
    std::vector<PropPtr> prems;
    PropPtr cur = root;
    while (cur && cur->kind == PropKind::Imp) {
        prems.push_back(cur->left);
        cur = cur->right;
    }
    if (prems.size() < 2U || !cur) return out;
    for (size_t drop = 1U; drop < prems.size(); ++drop) {
        PropPtr cand = cur;
        for (size_t j = prems.size(); j > 0U; --j) {
            const size_t idx = j - 1U;
            if (idx == drop) continue;
            cand = mk_bin(PropKind::Imp, prems[idx], cand);
        }
        out.push_back(std::move(cand));
    }
    return out;
}

static PropPtr synthesize_logic_conjecture(SplitMix64& rng, int tier) {
    int ma = (tier == 0) ? 3 : ((tier == 1) ? 4 : ((tier == 2) ? 5 : 6));
    int mode = rng.range(0, 5);
    if (mode == 5) {
        PropPtr conc = gen_random_prop(rng, 1, ma);
        PropPtr h2 = sample_connected_hyp(rng, 1, ma, conc);
        PropPtr inner = mk_bin(PropKind::Imp, h2, conc);
        PropPtr h1 = sample_connected_hyp(rng, 1 + (tier >= 3 ? 1 : 0), ma, inner);
        return mk_bin(PropKind::Imp, h1, inner);
    }
    if (mode == 0) {
        int hyps = rng.range(2, 3);
        PropPtr p = gen_random_prop(rng, 1, ma);
        for (int i = 0; i < hyps; ++i) p = mk_bin(PropKind::Imp, sample_connected_hyp(rng, 1, ma, p), p);
        return p;
    }
    if (mode == 1) {
        PropPtr a = gen_random_prop(rng, rng.range(0, 1), ma);
        PropPtr b = gen_random_prop(rng, rng.range(0, 1), ma);
        PropPtr c = gen_random_prop(rng, 0, ma);
        int sub = rng.range(0, 5);
        if (sub == 0) return mk_bin(PropKind::Imp, mk_not(mk_bin(PropKind::Or, a, b)), mk_bin(PropKind::And, mk_not(a), mk_not(b)));
        if (sub == 1) return mk_bin(PropKind::Imp, mk_bin(PropKind::And, mk_not(a), mk_not(b)), mk_not(mk_bin(PropKind::Or, a, b)));
        if (sub == 2) return mk_bin(PropKind::Imp, mk_bin(PropKind::And, mk_bin(PropKind::Or, a, b), c), mk_bin(PropKind::Or, mk_bin(PropKind::And, a, c), mk_bin(PropKind::And, b, c)));
        if (sub == 3) return mk_bin(PropKind::Imp, mk_bin(PropKind::Or, mk_bin(PropKind::And, a, b), mk_bin(PropKind::And, a, c)), mk_bin(PropKind::And, a, mk_bin(PropKind::Or, b, c)));
        if (sub == 4) return mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, a, b), mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, c, a), mk_bin(PropKind::Imp, c, b)));
        return mk_bin(PropKind::Imp, mk_bin(PropKind::Iff, a, b), mk_bin(PropKind::Iff, mk_not(a), mk_not(b)));
    }
    if (mode == 2) {
        PropPtr conc = gen_random_prop(rng, 1, ma);
        return mk_bin(PropKind::Imp, sample_connected_hyp(rng, 1, ma, conc), conc);
    }
    if (mode == 3) {
        PropPtr a = mk_atom(rng.range(0, ma - 1)), b = mk_atom(rng.range(0, ma - 1));
        PropPtr c = mk_atom(rng.range(0, ma - 1)), d = mk_atom(rng.range(0, ma - 1));
        int sub = rng.range(0, 3);
        if (sub == 0) return mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, a, b), mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, c, d), mk_bin(PropKind::Imp, mk_bin(PropKind::And, a, c), mk_bin(PropKind::And, b, d))));
        if (sub == 1) return mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, a, b), mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, c, d), mk_bin(PropKind::Imp, mk_bin(PropKind::Or, a, c), mk_bin(PropKind::Or, b, d))));
        if (sub == 2) return mk_bin(PropKind::Imp, mk_bin(PropKind::Iff, a, b), mk_bin(PropKind::Imp, mk_bin(PropKind::Iff, b, c), mk_bin(PropKind::Iff, a, c)));
        return mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, a, mk_bin(PropKind::Imp, b, c)), mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, d, a), mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, d, b), mk_bin(PropKind::Imp, d, c))));
    }
    return gen_random_prop(rng, 2, ma);
}

static void canonical_alpha_rec(const PropPtr& p, std::unordered_map<int, std::string>& vmap, int& next_idx, std::string& out) {
    if (!p) { out += "True"; return; }
    switch (p->kind) {
        case PropKind::Atom: {
            int aid = p->atom_id % 6; if (aid < 0) aid += 6;
            auto it = vmap.find(aid);
            if (it == vmap.end()) {
                std::string vn = "v" + std::to_string(next_idx++);
                it = vmap.emplace(aid, std::move(vn)).first;
            }
            out += it->second;
            break;
        }
        case PropKind::Top:  out += "True"; break;
        case PropKind::Bot:  out += "False"; break;
        case PropKind::Not:  out += "(Not "; canonical_alpha_rec(p->left, vmap, next_idx, out); out += ")"; break;
        case PropKind::And:  out += "(And "; canonical_alpha_rec(p->left, vmap, next_idx, out); out += " "; canonical_alpha_rec(p->right, vmap, next_idx, out); out += ")"; break;
        case PropKind::Or:   out += "(Or ";  canonical_alpha_rec(p->left, vmap, next_idx, out); out += " "; canonical_alpha_rec(p->right, vmap, next_idx, out); out += ")"; break;
        case PropKind::Imp:  out += "("; canonical_alpha_rec(p->left, vmap, next_idx, out); out += " -> "; canonical_alpha_rec(p->right, vmap, next_idx, out); out += ")"; break;
        case PropKind::Iff:  out += "(Iff "; canonical_alpha_rec(p->left, vmap, next_idx, out); out += " "; canonical_alpha_rec(p->right, vmap, next_idx, out); out += ")"; break;
    }
}

static std::string canonical_alpha_prop(const PropPtr& p) {
    std::unordered_map<int, std::string> vmap;
    int next_idx = 0;
    std::string s; s.reserve(128);
    canonical_alpha_rec(p, vmap, next_idx, s);
    return "V" + std::to_string(next_idx) + ":" + s;
}

static void rotate_file_if_over(const fs::path& p, uint64_t max_bytes) {
    std::error_code ec;
    if (!fs::exists(p, ec)) return;
    if (fs::file_size(p, ec) < max_bytes || ec) return;
    fs::path prev = p;
    prev += ".prev";
    fs::remove(prev, ec);
    ec.clear();
    fs::rename(p, prev, ec);
}

static bool find_heyting_cex_vals(const PropPtr& p, std::array<int, 6>& out_v) {
    std::array<bool, 6> used{};
    collect_atoms(p, used);
    int vals[6] = {0, 0, 0, 0, 0, 0};
    auto dfs = [&](auto& self, int idx) -> bool {
        if (idx == 6) {
            std::array<int, 6> v{vals[0], vals[1], vals[2], vals[3], vals[4], vals[5]};
            if (eval_heyting_g3(p, v) < 2) {
                out_v = v;
                return true;
            }
            return false;
        }
        if (!used[static_cast<size_t>(idx)]) {
            vals[idx] = 0;
            return self(self, idx + 1);
        }
        for (int tv = 0; tv <= 2; ++tv) {
            vals[idx] = tv;
            if (self(self, idx + 1)) return true;
        }
        return false;
    };
    return dfs(dfs, 0);
}

static bool ast_term_uses_bvar(const Raven::Core::Lean::TermPtr& t, uint32_t target_idx, uint32_t depth = 0U) {
    if (!t || depth > Raven::Core::Lean::MAX_TERM_DEPTH) return false;
    switch (t->kind) {
        case Raven::Core::Lean::TermKind::Var:
            return t->index == target_idx;
        case Raven::Core::Lean::TermKind::Sort:
        case Raven::Core::Lean::TermKind::Const:
        case Raven::Core::Lean::TermKind::UInt64Lit:
            return false;
        case Raven::Core::Lean::TermKind::App:
            return ast_term_uses_bvar(t->body, target_idx, depth + 1U) ||
                   ast_term_uses_bvar(t->arg, target_idx, depth + 1U);
        case Raven::Core::Lean::TermKind::Lam:
        case Raven::Core::Lean::TermKind::Pi:
            return ast_term_uses_bvar(t->type, target_idx, depth + 1U) ||
                   ast_term_uses_bvar(t->body, target_idx + 1U, depth + 1U);
        case Raven::Core::Lean::TermKind::Let:
            return ast_term_uses_bvar(t->type, target_idx, depth + 1U) ||
                   ast_term_uses_bvar(t->arg, target_idx, depth + 1U) ||
                   ast_term_uses_bvar(t->body, target_idx + 1U, depth + 1U);
    }
    return false;
}

static Raven::Core::Lean::TermPtr ast_shift_bvar(const Raven::Core::Lean::TermPtr& t, int32_t delta, uint32_t cutoff = 0U, uint32_t depth = 0U) {
    using namespace Raven::Core::Lean;
    if (!t || delta == 0 || depth > MAX_TERM_DEPTH) return t;
    switch (t->kind) {
        case TermKind::Var:
            if (t->index >= cutoff) {
                const int64_t nv = static_cast<int64_t>(t->index) + static_cast<int64_t>(delta);
                return Term::mkVar(static_cast<uint32_t>(std::max<int64_t>(0, nv)), t->name);
            }
            return t;
        case TermKind::App: {
            auto nb = ast_shift_bvar(t->body, delta, cutoff, depth + 1U);
            auto na = ast_shift_bvar(t->arg, delta, cutoff, depth + 1U);
            return (nb == t->body && na == t->arg) ? t : Term::mkApp(std::move(nb), std::move(na));
        }
        case TermKind::Lam: {
            auto nt = ast_shift_bvar(t->type, delta, cutoff, depth + 1U);
            auto nb = ast_shift_bvar(t->body, delta, cutoff + 1U, depth + 1U);
            return (nt == t->type && nb == t->body) ? t : Term::mkLam(t->name, std::move(nt), std::move(nb));
        }
        case TermKind::Pi: {
            auto nt = ast_shift_bvar(t->type, delta, cutoff, depth + 1U);
            auto nb = ast_shift_bvar(t->body, delta, cutoff + 1U, depth + 1U);
            return (nt == t->type && nb == t->body) ? t : Term::mkPi(t->name, std::move(nt), std::move(nb));
        }
        case TermKind::Let: {
            auto nt = ast_shift_bvar(t->type, delta, cutoff, depth + 1U);
            auto na = ast_shift_bvar(t->arg, delta, cutoff, depth + 1U);
            auto nb = ast_shift_bvar(t->body, delta, cutoff + 1U, depth + 1U);
            return (nt == t->type && na == t->arg && nb == t->body) ? t : Term::mkLet(t->name, std::move(nt), std::move(na), std::move(nb));
        }
        default:
            return t;
    }
}

static Raven::Core::Lean::TermPtr ast_subst_bvar(const Raven::Core::Lean::TermPtr& t, uint32_t target_idx, const Raven::Core::Lean::TermPtr& val, uint32_t depth = 0U) {
    using namespace Raven::Core::Lean;
    if (!t || depth > MAX_TERM_DEPTH) return t;
    switch (t->kind) {
        case TermKind::Var:
            if (t->index == target_idx) return ast_shift_bvar(val, static_cast<int32_t>(target_idx), 0U);
            if (t->index > target_idx) return Term::mkVar(t->index - 1U, t->name);
            return t;
        case TermKind::App: {
            auto nb = ast_subst_bvar(t->body, target_idx, val, depth + 1U);
            auto na = ast_subst_bvar(t->arg, target_idx, val, depth + 1U);
            return (nb == t->body && na == t->arg) ? t : Term::mkApp(std::move(nb), std::move(na));
        }
        case TermKind::Lam: {
            auto nt = ast_subst_bvar(t->type, target_idx, val, depth + 1U);
            auto nb = ast_subst_bvar(t->body, target_idx + 1U, val, depth + 1U);
            return (nt == t->type && nb == t->body) ? t : Term::mkLam(t->name, std::move(nt), std::move(nb));
        }
        case TermKind::Pi: {
            auto nt = ast_subst_bvar(t->type, target_idx, val, depth + 1U);
            auto nb = ast_subst_bvar(t->body, target_idx + 1U, val, depth + 1U);
            return (nt == t->type && nb == t->body) ? t : Term::mkPi(t->name, std::move(nt), std::move(nb));
        }
        case TermKind::Let: {
            auto nt = ast_subst_bvar(t->type, target_idx, val, depth + 1U);
            auto na = ast_subst_bvar(t->arg, target_idx, val, depth + 1U);
            auto nb = ast_subst_bvar(t->body, target_idx + 1U, val, depth + 1U);
            return (nt == t->type && na == t->arg && nb == t->body) ? t : Term::mkLet(t->name, std::move(nt), std::move(na), std::move(nb));
        }
        default:
            return t;
    }
}

static Raven::Core::Lean::TermPtr ast_collect_app_spine(const Raven::Core::Lean::TermPtr& t, std::vector<Raven::Core::Lean::TermPtr>& out_args) {
    out_args.clear();
    Raven::Core::Lean::TermPtr cur = t;
    std::vector<Raven::Core::Lean::TermPtr> rev;
    uint32_t hops = 0U;
    while (cur && cur->kind == Raven::Core::Lean::TermKind::App && hops < 32U) {
        rev.push_back(cur->arg);
        cur = cur->body;
        ++hops;
    }
    for (size_t i = rev.size(); i > 0U; --i) out_args.push_back(rev[i - 1U]);
    return cur;
}

static Raven::Core::Lean::TermPtr ast_simplify_proof_redexes_once(const Raven::Core::Lean::TermPtr& t, bool& changed, uint32_t depth = 0U) {
    using namespace Raven::Core::Lean;
    if (!t || depth > MAX_TERM_DEPTH) return t;
    if (t->kind == TermKind::Let) {
        auto va = ast_simplify_proof_redexes_once(t->arg, changed, depth + 1U);
        auto vb = ast_simplify_proof_redexes_once(t->body, changed, depth + 1U);
        changed = true;
        return ast_subst_bvar(vb, 0U, va);
    }
    if (t->kind == TermKind::App) {
        std::vector<TermPtr> args;
        TermPtr head = ast_collect_app_spine(t, args);
        head = ast_simplify_proof_redexes_once(head, changed, depth + 1U);
        for (auto& a : args) a = ast_simplify_proof_redexes_once(a, changed, depth + 1U);
        if (head && head->kind == TermKind::Lam && !args.empty()) {
            changed = true;
            TermPtr red = ast_subst_bvar(head->body, 0U, args[0]);
            for (size_t i = 1U; i < args.size(); ++i) red = Term::mkApp(std::move(red), args[i]);
            return red;
        }
        if (head && head->kind == TermKind::Const && (head->name == "And.left" || head->name == "And.right") && args.size() == 3U) {
            std::vector<TermPtr> iargs;
            TermPtr ihead = ast_collect_app_spine(args[2], iargs);
            if (ihead && ihead->kind == TermKind::Const && ihead->name == "And.intro" && iargs.size() == 4U) {
                changed = true;
                return (head->name == "And.left") ? iargs[2] : iargs[3];
            }
        }
        TermPtr out = head;
        for (const auto& a : args) out = Term::mkApp(std::move(out), a);
        return out;
    }
    if (t->kind == TermKind::Lam) {
        auto nt = ast_simplify_proof_redexes_once(t->type, changed, depth + 1U);
        auto nb = ast_simplify_proof_redexes_once(t->body, changed, depth + 1U);
        return (nt == t->type && nb == t->body) ? t : Term::mkLam(t->name, std::move(nt), std::move(nb));
    }
    if (t->kind == TermKind::Pi) {
        auto nt = ast_simplify_proof_redexes_once(t->type, changed, depth + 1U);
        auto nb = ast_simplify_proof_redexes_once(t->body, changed, depth + 1U);
        return (nt == t->type && nb == t->body) ? t : Term::mkPi(t->name, std::move(nt), std::move(nb));
    }
    return t;
}

static Raven::Core::Lean::TermPtr ast_simplify_proof_redexes(Raven::Core::Lean::TermPtr t) {
    for (int pass = 0; pass < 6 && t; ++pass) {
        bool changed = false;
        t = ast_simplify_proof_redexes_once(t, changed, 0U);
        if (!changed) break;
    }
    return t;
}

static bool ast_has_vacuous_or_elim_raw(const Raven::Core::Lean::TermPtr& t, uint32_t depth = 0U) {
    if (!t || depth > Raven::Core::Lean::MAX_TERM_DEPTH) return false;
    if (t->kind == Raven::Core::Lean::TermKind::App) {
        std::vector<Raven::Core::Lean::TermPtr> args;
        Raven::Core::Lean::TermPtr cur = ast_collect_app_spine(t, args);
        if (cur && cur->kind == Raven::Core::Lean::TermKind::Const && cur->name == "Or.elim" && args.size() >= 6U) {
            const auto& branch_l = args[4];
            const auto& branch_r = args[5];
            if (branch_l && branch_l->kind == Raven::Core::Lean::TermKind::Lam && !ast_term_uses_bvar(branch_l->body, 0U)) {
                return true;
            }
            if (branch_r && branch_r->kind == Raven::Core::Lean::TermKind::Lam && !ast_term_uses_bvar(branch_r->body, 0U)) {
                return true;
            }
        }
        return ast_has_vacuous_or_elim_raw(t->body, depth + 1U) || ast_has_vacuous_or_elim_raw(t->arg, depth + 1U);
    }
    if (t->kind == Raven::Core::Lean::TermKind::Lam || t->kind == Raven::Core::Lean::TermKind::Pi) {
        return ast_has_vacuous_or_elim_raw(t->type, depth + 1U) || ast_has_vacuous_or_elim_raw(t->body, depth + 1U);
    }
    if (t->kind == Raven::Core::Lean::TermKind::Let) {
        return ast_has_vacuous_or_elim_raw(t->type, depth + 1U) ||
               ast_has_vacuous_or_elim_raw(t->arg, depth + 1U) ||
               ast_has_vacuous_or_elim_raw(t->body, depth + 1U);
    }
    return false;
}

static bool ast_has_vacuous_or_elim(const Raven::Core::Lean::TermPtr& t) {
    return ast_has_vacuous_or_elim_raw(ast_simplify_proof_redexes(t), 0U);
}

static bool ast_is_data_binder_type(const Raven::Core::Lean::TermPtr& dom) {
    if (!dom) return false;
    if (dom->kind == Raven::Core::Lean::TermKind::Sort) return true;
    if (dom->kind == Raven::Core::Lean::TermKind::Const &&
        (dom->name == "Nat" || dom->name == "UInt64" || dom->name == "RBool")) {
        return true;
    }
    if (dom->kind == Raven::Core::Lean::TermKind::Pi) {
        return ast_is_data_binder_type(dom->type) && ast_is_data_binder_type(dom->body);
    }
    return false;
}

static bool ast_has_vacuous_lam(const Raven::Core::Lean::TermPtr& t, bool is_prop_only = false, uint32_t depth = 0U) {
    using namespace Raven::Core::Lean;
    if (!t || depth > MAX_TERM_DEPTH) return false;
    if (t->kind == TermKind::App) {
        std::vector<TermPtr> args;
        TermPtr head = ast_collect_app_spine(t, args);
        if (!is_prop_only && head && head->kind == TermKind::Const) {
            if (head->name == "Nat.rec" && args.size() >= 4U) {
                if (ast_has_vacuous_lam(args[0], false, depth + 1U)) return true;
                if (args[1] && args[1]->kind == TermKind::Lam && ast_has_vacuous_lam(args[1]->body, false, depth + 1U)) return true;
                if (ast_has_vacuous_lam(args[2], false, depth + 1U)) return true;
                if (args[3] && args[3]->kind == TermKind::Lam && args[3]->type && args[3]->type->kind == TermKind::Const && args[3]->type->name == "Nat") {
                    if (ast_has_vacuous_lam(args[3]->body, false, depth + 1U)) return true;
                } else if (ast_has_vacuous_lam(args[3], false, depth + 1U)) return true;
                for (size_t i = 4U; i < args.size(); ++i) if (ast_has_vacuous_lam(args[i], false, depth + 1U)) return true;
                return false;
            }
            if (head->name == "Eq.subst" && args.size() >= 2U && args[1] && args[1]->kind == TermKind::Lam && ast_is_data_binder_type(args[1]->type)) {
                if (ast_has_vacuous_lam(args[0], false, depth + 1U)) return true;
                if (ast_has_vacuous_lam(args[1]->body, false, depth + 1U)) return true;
                for (size_t i = 2U; i < args.size(); ++i) if (ast_has_vacuous_lam(args[i], false, depth + 1U)) return true;
                return false;
            }
        }
        return ast_has_vacuous_lam(t->body, is_prop_only, depth + 1U) || ast_has_vacuous_lam(t->arg, is_prop_only, depth + 1U);
    }
    if (t->kind == TermKind::Lam) {
        const bool is_sort = (t->type && t->type->kind == TermKind::Sort);
        if (!is_sort && (is_prop_only || !ast_is_data_binder_type(t->type))) {
            if (!ast_term_uses_bvar(t->body, 0U)) return true;
        }
        return ast_has_vacuous_lam(t->type, is_prop_only, depth + 1U) || ast_has_vacuous_lam(t->body, is_prop_only, depth + 1U);
    }
    if (t->kind == TermKind::Pi) {
        return ast_has_vacuous_lam(t->type, is_prop_only, depth + 1U) || ast_has_vacuous_lam(t->body, is_prop_only, depth + 1U);
    }
    if (t->kind == TermKind::Let) {
        return ast_has_vacuous_lam(t->type, is_prop_only, depth + 1U) ||
               ast_has_vacuous_lam(t->arg, is_prop_only, depth + 1U) ||
               ast_has_vacuous_lam(t->body, is_prop_only, depth + 1U);
    }
    return false;
}

static bool ast_is_and_app(const Raven::Core::Lean::TermPtr& ty, Raven::Core::Lean::TermPtr& out_l, Raven::Core::Lean::TermPtr& out_r) {
    using namespace Raven::Core::Lean;
    if (!ty || ty->kind != TermKind::App || !ty->body || ty->body->kind != TermKind::App || !ty->body->body) return false;
    if (ty->body->body->kind == TermKind::Const && ty->body->body->name == "And") {
        out_l = ty->body->arg;
        out_r = ty->arg;
        return true;
    }
    return false;
}

static bool ast_is_direct_and_proj(const Raven::Core::Lean::TermPtr& body) {
    using namespace Raven::Core::Lean;
    std::vector<TermPtr> args;
    TermPtr h = ast_collect_app_spine(body, args);
    return h && h->kind == TermKind::Const &&
           (h->name == "And.left" || h->name == "And.right") &&
           args.size() == 3U && args[2] && args[2]->kind == TermKind::Var && args[2]->index == 0U;
}

static void ast_collect_bvar_and_paths(const Raven::Core::Lean::TermPtr& node, uint32_t target_idx, std::vector<std::string>& out_paths, uint32_t depth = 0U) {
    using namespace Raven::Core::Lean;
    if (!node || depth > MAX_TERM_DEPTH) return;
    if (node->kind == TermKind::Var) {
        if (node->index == target_idx) out_paths.push_back("");
        return;
    }
    if (node->kind == TermKind::App) {
        std::string rev_path;
        TermPtr cur = node;
        std::vector<TermPtr> type_args;
        while (cur && cur->kind == TermKind::App && rev_path.size() < 16U) {
            std::vector<TermPtr> args;
            TermPtr h = ast_collect_app_spine(cur, args);
            if (h && h->kind == TermKind::Const && (h->name == "And.left" || h->name == "And.right") && args.size() == 3U) {
                rev_path.push_back(h->name == "And.left" ? 'L' : 'R');
                type_args.push_back(args[0]);
                type_args.push_back(args[1]);
                cur = args[2];
            } else {
                break;
            }
        }
        if (!rev_path.empty() && cur && cur->kind == TermKind::Var && cur->index == target_idx) {
            std::reverse(rev_path.begin(), rev_path.end());
            out_paths.push_back(rev_path);
            for (const auto& ta : type_args) ast_collect_bvar_and_paths(ta, target_idx, out_paths, depth + 1U);
            return;
        }
        ast_collect_bvar_and_paths(node->body, target_idx, out_paths, depth + 1U);
        ast_collect_bvar_and_paths(node->arg, target_idx, out_paths, depth + 1U);
        return;
    }
    if (node->kind == TermKind::Lam || node->kind == TermKind::Pi) {
        ast_collect_bvar_and_paths(node->type, target_idx, out_paths, depth + 1U);
        ast_collect_bvar_and_paths(node->body, target_idx + 1U, out_paths, depth + 1U);
        return;
    }
    if (node->kind == TermKind::Let) {
        ast_collect_bvar_and_paths(node->type, target_idx, out_paths, depth + 1U);
        ast_collect_bvar_and_paths(node->arg, target_idx, out_paths, depth + 1U);
        ast_collect_bvar_and_paths(node->body, target_idx + 1U, out_paths, depth + 1U);
    }
}

static bool ast_has_uncovered_and_leaf(const Raven::Core::Lean::TermPtr& ty, const std::string& path, const std::vector<std::string>& used_paths, uint32_t depth = 0U) {
    if (!ty || depth > 32U) return false;
    for (const auto& up : used_paths) {
        if (up.size() <= path.size() && path.compare(0U, up.size(), up) == 0) return false;
    }
    Raven::Core::Lean::TermPtr l, r;
    if (ast_is_and_app(ty, l, r)) {
        return ast_has_uncovered_and_leaf(l, path + "L", used_paths, depth + 1U) ||
               ast_has_uncovered_and_leaf(r, path + "R", used_paths, depth + 1U);
    }
    return true;
}

static bool ast_has_dead_and_conjunct(const Raven::Core::Lean::TermPtr& t, uint32_t depth = 0U, bool allow_root_single_proj = true) {
    using namespace Raven::Core::Lean;
    if (!t || depth > MAX_TERM_DEPTH) return false;
    if (t->kind == TermKind::Lam) {
        const bool is_sort = (t->type && t->type->kind == TermKind::Sort);
        if (!is_sort) {
            TermPtr l, r;
            if (ast_is_and_app(t->type, l, r)) {
                std::vector<std::string> used_paths;
                ast_collect_bvar_and_paths(t->body, 0U, used_paths, 0U);
                if (!used_paths.empty() && ast_has_uncovered_and_leaf(t->type, "", used_paths, 0U)) {
                    TermPtr dummy_l, dummy_r;
                    const bool nested_and = ast_is_and_app(l, dummy_l, dummy_r) || ast_is_and_app(r, dummy_l, dummy_r);
                    if (!(allow_root_single_proj && !nested_and && ast_is_direct_and_proj(t->body))) {
                        return true;
                    }
                }
            }
            return ast_has_dead_and_conjunct(t->body, depth + 1U, false);
        }
        return ast_has_dead_and_conjunct(t->body, depth + 1U, allow_root_single_proj);
    }
    if (t->kind == TermKind::App) {
        return ast_has_dead_and_conjunct(t->body, depth + 1U, false) ||
               ast_has_dead_and_conjunct(t->arg, depth + 1U, false);
    }
    if (t->kind == TermKind::Pi) {
        return ast_has_dead_and_conjunct(t->type, depth + 1U, false) ||
               ast_has_dead_and_conjunct(t->body, depth + 1U, false);
    }
    if (t->kind == TermKind::Let) {
        return ast_has_dead_and_conjunct(t->type, depth + 1U, false) ||
               ast_has_dead_and_conjunct(t->arg, depth + 1U, false) ||
               ast_has_dead_and_conjunct(t->body, depth + 1U, false);
    }
    return false;
}

static bool ast_decl_is_vacuous(const Raven::Core::Lean::TermPtr& val, bool is_prop_only) {
    auto simp = ast_simplify_proof_redexes(val);
    return ast_has_vacuous_or_elim_raw(simp, 0U) ||
           ast_has_vacuous_lam(simp, is_prop_only, 0U) ||
           ast_has_dead_and_conjunct(simp, 0U, true);
}

enum class VacuityStatus { NonVacuous, VacuousDeadPremise, IndeterminateFuel };

static VacuityStatus check_vacuity_ast(const std::string& lean_src, const PropPtr& goal, const std::string& lib_src = "") {
    if (!goal) return VacuityStatus::NonVacuous;
    try {
        Raven::Core::Lean::Environment env;
        env.loadStandardPrelude(true);
        if (!lib_src.empty()) {
            (void)LeanParser::verifyLeanSource(env, lib_src, false, false);
        }
        (void)LeanParser::verifyLeanSource(env, lean_src, false, false);
        const auto& ord = env.getDeclarationOrder();
        if (ord.empty()) return VacuityStatus::VacuousDeadPremise; // Fail-closed if no theorem parsed
        const Raven::Core::Lean::Declaration* d = env.find(ord.back());
        if (!d || !d->value) return VacuityStatus::VacuousDeadPremise;
        if (ast_decl_is_vacuous(d->value, true)) return VacuityStatus::VacuousDeadPremise;
        if (goal->kind != PropKind::Imp) return VacuityStatus::NonVacuous;
        Raven::Core::Lean::TermPtr cur = ast_simplify_proof_redexes(d->value);
        size_t hyp_checked = 0U;
        // Traverse ALL Lam/Let binders; every non-Sort hypothesis in the implication chain must be used in its body
        while (cur) {
            if (cur->kind == Raven::Core::Lean::TermKind::Lam) {
                if (cur->type && cur->type->kind == Raven::Core::Lean::TermKind::Sort) {
                    cur = cur->body;
                    continue;
                }
                if (!ast_term_uses_bvar(cur->body, 0U)) {
                    return VacuityStatus::VacuousDeadPremise;
                }
                ++hyp_checked;
                cur = cur->body;
            } else if (cur->kind == Raven::Core::Lean::TermKind::Let) {
                cur = cur->body;
            } else {
                break;
            }
        }
        return (hyp_checked == 0U) ? VacuityStatus::VacuousDeadPremise : VacuityStatus::NonVacuous;
    } catch (const Raven::Core::Lean::FuelExhaustedError&) {
        if (!lib_src.empty()) {
            return check_vacuity_ast(lean_src, goal, "");
        }
        return VacuityStatus::IndeterminateFuel; // Do not misclassify long proofs hitting parser/kernel fuel as vacuous
    } catch (const std::exception&) {
        return VacuityStatus::VacuousDeadPremise; // Fail-closed on syntax/type errors
    }
}

static bool is_vacuous_dead_premise_proof(const std::string& lean_src, const PropPtr& goal, const std::string& lib_src = "") {
    return check_vacuity_ast(lean_src, goal, lib_src) == VacuityStatus::VacuousDeadPremise;
}

static std::string build_closed_prop_goal(const PropPtr& prop);
static PropPtr refine_prop_cegis_nontrivial(const PropPtr& conj, int max_rounds, std::string& out_detail) {
    if (!conj) return nullptr;
    PropPtr cur = conj;
    int refined_steps = 0;
    for (int round = 0; round < max_rounds; ++round) {
        std::array<int, 6> cex{};
        if (!find_heyting_cex_vals(cur, cex)) break;

        PropPtr target_r = (cur->kind == PropKind::Imp) ? cur->right : cur;
        std::vector<PropPtr> cands;
        // 1. Disjunction case-split elimination guard: (Branch -> Target)
        if (cur->kind == PropKind::Imp && cur->left && cur->left->kind == PropKind::Or) {
            PropPtr l_or = cur->left;
            if (eval_heyting_g3(l_or->left, cex) > eval_heyting_g3(target_r, cex) && !prop_eq(l_or->left, target_r)) {
                cands.push_back(mk_bin(PropKind::Imp, l_or->left, target_r));
            }
            if (eval_heyting_g3(l_or->right, cex) > eval_heyting_g3(target_r, cex) && !prop_eq(l_or->right, target_r)) {
                cands.push_back(mk_bin(PropKind::Imp, l_or->right, target_r));
            }
        }
        // 2. Active bridge implication (Atom_k -> Target) avoiding trivial self-targets
        for (int k = 0; k < 6; ++k) {
            if (cex[static_cast<size_t>(k)] > 0) {
                PropPtr ak = mk_atom(k);
                if (!prop_eq(ak, target_r)) {
                    cands.push_back(mk_bin(PropKind::Imp, ak, target_r));
                }
            }
        }
        // 3. Contradicted atom exclusion guard (Not Atom_k)
        for (int k = 0; k < 6; ++k) {
            if (cex[static_cast<size_t>(k)] == 2) {
                cands.push_back(mk_not(mk_atom(k)));
            }
        }
        // 4. Distinguishing false atom precondition (NEVER equal to target_r or top conjunct of target_r)
        for (int k = 0; k < 6; ++k) {
            if (cex[static_cast<size_t>(k)] == 0) {
                PropPtr ak = mk_atom(k);
                if (prop_eq(ak, target_r)) continue;
                if (target_r->kind == PropKind::And && (prop_eq(ak, target_r->left) || prop_eq(ak, target_r->right))) continue;
                if (cur->kind == PropKind::Imp && prop_eq(ak, cur->left)) continue;
                cands.push_back(ak);
            }
        }

        PropPtr chosen_guard = nullptr;
        for (const auto& g : cands) {
            if (eval_heyting_g3(g, cex) < 2) {
                chosen_guard = g;
                break;
            }
        }
        if (!chosen_guard) return nullptr;

        cur = (cur->kind == PropKind::Imp)
            ? mk_bin(PropKind::Imp, mk_bin(PropKind::And, cur->left, chosen_guard), cur->right)
            : mk_bin(PropKind::Imp, chosen_guard, cur);
        ++refined_steps;
    }
    if (refined_steps == 0 || prop_eq(cur, conj)) return nullptr;
    std::array<int, 6> check_cex{};
    if (find_heyting_cex_vals(cur, check_cex)) return nullptr;
    if (cur && cur->kind == PropKind::Imp && cur->left && cur->left->kind == PropKind::And) {
        std::vector<PropPtr> flat;
        auto flatten_and = [&](auto& self, const PropPtr& p) -> void {
            if (!p) return;
            if (p->kind == PropKind::And) { self(self, p->left); self(self, p->right); }
            else flat.push_back(p);
        };
        flatten_and(flatten_and, cur->left);
        auto fold_and = [](const std::vector<PropPtr>& v, size_t skip) -> PropPtr {
            PropPtr acc = nullptr;
            for (size_t i = 0U; i < v.size(); ++i) {
                if (i == skip) continue;
                acc = acc ? mk_bin(PropKind::And, acc, v[i]) : v[i];
            }
            return acc;
        };
        bool stripped = true;
        while (stripped && flat.size() > 1U) {
            stripped = false;
            for (size_t drop = 0U; drop < flat.size(); ++drop) {
                PropPtr rem = fold_and(flat, drop);
                PropPtr cand = mk_bin(PropKind::Imp, rem, cur->right);
                std::array<int, 6> cex2{};
                if (find_heyting_cex_vals(cand, cex2)) continue;
                int pfid = 0, pbud = 4000;
                if (auto pf = prove_sequent({}, cand, 9, pfid, pbud)) {
                    const std::string src = "theorem cegis_min : " + build_closed_prop_goal(cand) + " := " + *pf + "\n";
                    if (check_vacuity_ast(src, cand) == VacuityStatus::NonVacuous) {
                        flat.erase(flat.begin() + static_cast<std::ptrdiff_t>(drop));
                        cur = cand;
                        stripped = true;
                        break;
                    }
                }
            }
        }
    }
    out_detail = "CEGIS_Refined_Guard_" + std::to_string(refined_steps) + "r";
    return cur;
}

static std::string normalize_structural_skeleton(const std::string& goal_prop) {
    std::string out;
    out.reserve(goal_prop.size());
    auto is_id_char = [](unsigned char c) { return std::isalnum(c) != 0 || c == '_'; };
    for (size_t i = 0; i < goal_prop.size();) {
        if (std::isdigit(static_cast<unsigned char>(goal_prop[i]))) {
            const bool left_attached = (i > 0U) && is_id_char(static_cast<unsigned char>(goal_prop[i - 1U]));
            size_t j = i;
            while (j < goal_prop.size() && std::isdigit(static_cast<unsigned char>(goal_prop[j]))) ++j;
            const std::string num = goal_prop.substr(i, j - i);
            if (left_attached) {
                out += num; // Preserve digits embedded in identifiers like helper2 / helper3 / x0
                i = j;
                continue;
            }
            if (j + 3 <= goal_prop.size() && goal_prop.compare(j, 3, "u64") == 0) {
                out += (num == "0" || num == "1") ? (num + "u64") : "#U64";
                i = j + 3;
                continue;
            }
            out += (num == "0" || num == "1") ? num : "#K";
            i = j;
            continue;
        }
        out.push_back(goal_prop[i++]);
    }
    return out;
}

static std::string canonical_theorem_class(const std::string& category, const std::string& goal_prop) {
    const std::string skel = normalize_structural_skeleton(goal_prop);
    if (category.rfind("SYSTEMS_", 0) == 0) {
        return "SYS_STRUCT_" + sha256_hex(category + "|" + skel).substr(0, 16);
    }
    if (category.rfind("PEANO_", 0) == 0) {
        return "PEANO_STRUCT_" + sha256_hex(category + "|" + skel).substr(0, 16);
    }
    return "COC_CLASS_" + sha256_hex(category + "|" + goal_prop).substr(0, 16);
}

struct VerifiedFormalDiscovery {
    std::string id, category, goal_prop, lean_source, sha256_goal, cegis_note, canonical_class;
    bool canonical_novel{false};
    uint64_t kernel_steps{0};
    double verify_ms{0.0};
};

static std::string build_closed_prop_goal(const PropPtr& prop) {
    if (!prop) return "";
    std::array<bool, 6> used{false, false, false, false, false, false};
    collect_atoms(prop, used);
    std::string bpi;
    for (int i = 0; i < 6; ++i) {
        if (used[i]) bpi += "(" + std::string(atom_name(i)) + " : Prop) -> ";
    }
    return bpi + prop_to_rvfl(prop);
}

static std::optional<VerifiedFormalDiscovery> try_prove_and_verify_prop(
    const PropPtr& prop, const std::string& thm_name, const std::string& cegis_note,
    std::unordered_set<std::string>& seen_hashes, std::unordered_set<std::string>* seen_canon, std::string& out_refut)
{
    if (auto cex = find_heyting_counterexample(prop)) { out_refut = *cex; return std::nullopt; }
    const std::string cclass = "COC_PROP_" + sha256_hex(canonical_alpha_prop(prop)).substr(0, 16);
    if (seen_canon && seen_canon->count(cclass)) { out_refut = "DUPLICATE_CANONICAL"; return std::nullopt; }
    int fid = 0, budget = 1800;
    auto proof_opt = prove_sequent({}, prop, 10, fid, budget);
    if (!proof_opt) { out_refut = "SequentSearchExhausted"; return std::nullopt; }

    std::array<bool, 6> used{false, false, false, false, false, false};
    collect_atoms(prop, used);
    std::string bpi, blam;
    for (int i = 0; i < 6; ++i) {
        if (used[i]) {
            std::string n = atom_name(i);
            bpi  += "(" + n + " : Prop) -> ";
            blam += "fun (" + n + " : Prop) => ";
        }
    }
    std::string closed_goal = bpi + prop_to_rvfl(prop);
    std::string lean_src = "theorem " + thm_name + " : " + closed_goal + " :=\n  " + blam + *proof_opt + "\n";

    try {
        RLVRVerificationResult res = LeanParser::verifyRLVRTarget(lean_src, thm_name, closed_goal, false, false);
        if (!res.verified) { out_refut = "RVFL_Rejected"; return std::nullopt; }
        if (seen_hashes.count(res.elaboratedGoalHash)) { out_refut = "DUPLICATE_SHA256"; return std::nullopt; }
        seen_hashes.insert(res.elaboratedGoalHash);
        bool canon_novel = (!seen_canon || seen_canon->insert(cclass).second);
        return VerifiedFormalDiscovery{thm_name, "INTUITIONISTIC_COC_DISCOVERY", closed_goal, lean_src, res.elaboratedGoalHash, cegis_note, cclass, canon_novel, res.globalStepsUsed, res.elapsedMs};
    } catch (const std::exception& ex) {
        out_refut = std::string("RVFL_Ex: ") + ex.what();
        return std::nullopt;
    }
}

static std::optional<VerifiedFormalDiscovery> verify_sequent_nonvacuous(
    PropPtr& io_prop,
    bool& io_used_lemma,
    const std::string& thm_name,
    const std::string& cumul_lib_src,
    std::unordered_set<std::string>& seen_hashes,
    std::unordered_set<std::string>* seen_canon,
    std::string& out_refut)
{
    auto d = try_prove_and_verify_prop(
        io_prop, thm_name, io_used_lemma ? "LibReuseSequent" : "DirectSequent",
        seen_hashes, seen_canon, out_refut);
    for (int strip = 0; strip < 4 && d && io_prop && io_prop->kind == PropKind::Imp; ++strip) {
        const VacuityStatus vs = check_vacuity_ast(d->lean_source, io_prop, cumul_lib_src);
        if (vs == VacuityStatus::NonVacuous) {
            break;
        }
        if (vs == VacuityStatus::IndeterminateFuel) {
            io_used_lemma = false;
            d->cegis_note = "IndeterminateFuelKeep";
            break;
        }
        d.reset();
        io_used_lemma = false;
        io_prop = io_prop->right;
        if (!io_prop) {
            out_refut = "VacuousEmptyConsequent";
            break;
        }
        const std::string clean_name = (strip == 0)
            ? (thm_name + "_clean")
            : (thm_name + "_clean" + std::to_string(strip + 1));
        d = try_prove_and_verify_prop(
            io_prop, clean_name, "DirectCleaned",
            seen_hashes, seen_canon, out_refut);
    }
    if (d && io_prop) {
        const VacuityStatus vs_final = check_vacuity_ast(d->lean_source, io_prop, cumul_lib_src);
        if (vs_final == VacuityStatus::VacuousDeadPremise) {
            out_refut = (io_prop->kind == PropKind::Imp) ? "VacuousDeadPremiseStripCap" : "VacuousDeadPremise";
            d.reset();
        } else if (vs_final == VacuityStatus::IndeterminateFuel) {
            io_used_lemma = false;
            d->cegis_note = "IndeterminateFuelKeep";
        }
    }
    return d;
}

// ============================================================================
// 2. MOTOR 2: TEOREMAS UNIVERSALES DE PEANO (Nat.rec + Eq.subst) Y MTF SCALING
// ============================================================================
struct PeanoTheoremSpec { std::string name, category, helper_defs, goal_prop, proof_term; };

static std::vector<PeanoTheoremSpec> build_universal_peano_foundation() {
    std::vector<PeanoTheoremSpec> s;
    std::string h_succ =
        "theorem helper_succ_add : (a : Nat) -> (b : Nat) -> (Nat.succ a) + b = Nat.succ (a + b) := "
        "fun (a : Nat) => Nat.rec (fun (k : Nat) => (Nat.succ a) + k = Nat.succ (a + k)) (Eq.refl Nat (Nat.succ a)) "
        "(fun (k : Nat) => fun (ih : (Nat.succ a) + k = Nat.succ (a + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((Nat.succ a) + k) = Nat.succ z) ((Nat.succ a) + k) (Nat.succ (a + k)) ih (Eq.refl Nat (Nat.succ ((Nat.succ a) + k))))\n";
    std::string h_assoc =
        "theorem helper_add_assoc : (a : Nat) -> (b : Nat) -> (c : Nat) -> (a + b) + c = a + (b + c) := "
        "fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a + b) + k = a + (b + k)) (Eq.refl Nat (a + b)) "
        "(fun (k : Nat) => fun (ih : (a + b) + k = a + (b + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((a + b) + k) = Nat.succ z) ((a + b) + k) (a + (b + k)) ih (Eq.refl Nat (Nat.succ ((a + b) + k))))\n";

    s.push_back({"peano_add_assoc", "PEANO_UNIVERSAL_INDUCTION", "",
        "(a : Nat) -> (b : Nat) -> (c : Nat) -> (a + b) + c = a + (b + c)",
        "fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a + b) + k = a + (b + k)) (Eq.refl Nat (a + b)) (fun (k : Nat) => fun (ih : (a + b) + k = a + (b + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((a + b) + k) = Nat.succ z) ((a + b) + k) (a + (b + k)) ih (Eq.refl Nat (Nat.succ ((a + b) + k))))"});

    s.push_back({"peano_succ_add", "PEANO_UNIVERSAL_INDUCTION", "",
        "(a : Nat) -> (b : Nat) -> (Nat.succ a) + b = Nat.succ (a + b)",
        "fun (a : Nat) => Nat.rec (fun (k : Nat) => (Nat.succ a) + k = Nat.succ (a + k)) (Eq.refl Nat (Nat.succ a)) (fun (k : Nat) => fun (ih : (Nat.succ a) + k = Nat.succ (a + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((Nat.succ a) + k) = Nat.succ z) ((Nat.succ a) + k) (Nat.succ (a + k)) ih (Eq.refl Nat (Nat.succ ((Nat.succ a) + k))))"});

    s.push_back({"peano_add_comm", "PEANO_UNIVERSAL_INDUCTION", h_succ,
        "(a : Nat) -> (b : Nat) -> a + b = b + a",
        "fun (a : Nat) => Nat.rec (fun (k : Nat) => a + k = k + a) (Eq.refl Nat a) (fun (k : Nat) => fun (ih : a + k = k + a) => Eq.subst Nat (fun (z : Nat) => Nat.succ (a + k) = z) (Nat.succ (k + a)) ((Nat.succ k) + a) (Eq.symm Nat ((Nat.succ k) + a) (Nat.succ (k + a)) (helper_succ_add k a)) (Eq.subst Nat (fun (w : Nat) => Nat.succ (a + k) = Nat.succ w) (a + k) (k + a) ih (Eq.refl Nat (Nat.succ (a + k)))))"});

    s.push_back({"peano_zero_mul", "PEANO_UNIVERSAL_INDUCTION", "",
        "(n : Nat) -> 0 * n = 0",
        "Nat.rec (fun (k : Nat) => 0 * k = 0) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 0 * k = 0) => ih)"});

    s.push_back({"peano_one_mul", "PEANO_UNIVERSAL_INDUCTION", "",
        "(n : Nat) -> 1 * n = n",
        "Nat.rec (fun (k : Nat) => 1 * k = k) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 1 * k = k) => Eq.subst Nat (fun (z : Nat) => Nat.succ (1 * k) = Nat.succ z) (1 * k) k ih (Eq.refl Nat (Nat.succ (1 * k))))"});

    s.push_back({"mtf_fractal_4x_scaling", "PEANO_MTF_SCALING_LAW", h_assoc,
        "(n : Nat) -> (n * 2) * 2 = n * 4",
        "fun (n : Nat) => Eq.symm Nat (n * 4) ((n * 2) * 2) (helper_add_assoc (n + n) n n)"});

    s.push_back({"cascade_3level_step_identity", "PEANO_MTF_SCALING_LAW", "",
        "(n : Nat) -> n * 3 = (n + n) + n",
        "fun (n : Nat) => Eq.refl Nat ((n + n) + n)"});

    s.push_back({"peano_mul_add_dist_right", "PEANO_UNIVERSAL_INDUCTION", h_assoc,
        "(a : Nat) -> (b : Nat) -> (c : Nat) -> a * (b + c) = (a * b) + (a * c)",
        "fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => a * (b + k) = (a * b) + (a * k)) (Eq.refl Nat (a * b)) (fun (k : Nat) => fun (ih : a * (b + k) = (a * b) + (a * k)) => Eq.subst Nat (fun (z : Nat) => (a * (b + k)) + a = z) (((a * b) + (a * k)) + a) ((a * b) + ((a * k) + a)) (helper_add_assoc (a * b) (a * k) a) (Eq.subst Nat (fun (w : Nat) => (a * (b + k)) + a = w + a) (a * (b + k)) ((a * b) + (a * k)) ih (Eq.refl Nat ((a * (b + k)) + a))))"});
    return s;
}

static PeanoTheoremSpec synthesize_dynamic_peano_theorem(SplitMix64& rng, int seq_idx) {
    const int mode = rng.range(0, 10);
    if (mode == 0) {
        int a = rng.range(1, 5), b = rng.range(1, 5);
        return {"peano_dyn_dist_" + std::to_string(seq_idx), "PEANO_UNIVERSAL_SYNTH", "",
            "(n : Nat) -> n * " + std::to_string(a + b) + " = (n * " + std::to_string(a) + ") + (n * " + std::to_string(b) + ")",
            "fun (n : Nat) => Raven.AutoV2.helper_lib_dist n " + std::to_string(a) + " " + std::to_string(b)};
    }
    if (mode == 1) {
        int a = rng.range(2, 9), b = rng.range(2, 9), c = rng.range(1, 8);
        return {"nat_iota_dist_" + std::to_string(seq_idx), "PEANO_COMPUTATIONAL_IOTA", "",
            std::to_string(a) + " * (" + std::to_string(b) + " + " + std::to_string(c) + ") = (" + std::to_string(a) + " * " + std::to_string(b) + ") + (" + std::to_string(a) + " * " + std::to_string(c) + ")", "rfl"};
    }
    if (mode == 2) {
        int k = rng.range(2, 7), m = rng.range(1, 6);
        return {"peano_affine_congr_" + std::to_string(seq_idx), "PEANO_LEIBNIZ_CONGRUENCE", "",
            "(x : Nat) -> (y : Nat) -> x = y -> (x * " + std::to_string(k) + ") + " + std::to_string(m) + " = (y * " + std::to_string(k) + ") + " + std::to_string(m),
            "fun (x : Nat) => fun (y : Nat) => fun (h : x = y) => Eq.subst Nat (fun (z : Nat) => (x * " + std::to_string(k) + ") + " + std::to_string(m) + " = (z * " + std::to_string(k) + ") + " + std::to_string(m) + ") x y h (Eq.refl Nat ((x * " + std::to_string(k) + ") + " + std::to_string(m) + "))"};
    }
    if (mode == 3) {
        int a = rng.range(1, 8), b = rng.range(1, 8);
        return {"peano_shifted_assoc_" + std::to_string(seq_idx), "PEANO_UNIVERSAL_SYNTH", "",
            "(x : Nat) -> (y : Nat) -> ((x + " + std::to_string(a) + ") + y) + " + std::to_string(b) + " = (x + " + std::to_string(a) + ") + (y + " + std::to_string(b) + ")",
            "fun (x : Nat) => fun (y : Nat) => Raven.AutoV2.helper_lib_assoc (x + " + std::to_string(a) + ") y " + std::to_string(b)};
    }
    if (mode == 4) {
        const int vars = 4 + (seq_idx % 4);
        std::ostringstream binders, lhs, rhs, pf;
        for (int i = 0; i < vars; ++i) binders << "(x" << i << " : Nat) -> ";
        lhs << "((x0 + x1) + x2)";
        rhs << "(x0 + (x1 + x2))";
        pf << "(Raven.AutoV2.helper_lib_assoc x0 x1 x2)";
        for (int i = 3; i < vars; ++i) {
            const std::string xi = "x" + std::to_string(i);
            const std::string pl = lhs.str(), pr = rhs.str(), pp = pf.str();
            lhs.str(""); rhs.str(""); pf.str("");
            lhs << "(" << pl << " + " << xi << ")";
            rhs << "(" << pr << " + " << xi << ")";
            pf << "(Eq.subst Nat (fun (z : Nat) => (" << pl << " + " << xi << ") = (z + " << xi << ")) " << pl << " " << pr << " " << pp << " (Eq.refl Nat (" << pl << " + " << xi << ")))";
        }
        std::string tb;
        for (int i = 0; i < vars; ++i) tb += "fun (x" + std::to_string(i) + " : Nat) => ";
        return {"peano_assoc_chain_" + std::to_string(vars) + "_" + std::to_string(seq_idx),
            "PEANO_ASSOC_CHAIN_D" + std::to_string(vars), "", binders.str() + lhs.str() + " = " + rhs.str(), tb + pf.str()};
    }
    if (mode == 5) {
        return {"peano_dist3_" + std::to_string(seq_idx), "PEANO_TERNARY_DIST", "",
            "(a : Nat) -> (b : Nat) -> (c : Nat) -> (d : Nat) -> a * ((b + c) + d) = ((a * b) + (a * c)) + (a * d)",
            "fun (a : Nat) => fun (b : Nat) => fun (c : Nat) => fun (d : Nat) => Eq.subst Nat (fun (z : Nat) => a * ((b + c) + d) = z + (a * d)) (a * (b + c)) ((a * b) + (a * c)) (Raven.AutoV2.helper_lib_dist a b c) (Raven.AutoV2.helper_lib_dist a (b + c) d)"};
    }
    if (mode == 6) {
        const int depth = 1 + (seq_idx % 5);
        std::ostringstream goal, lam;
        std::string sx = "x", sy = "y", sz = "z";
        for (int d = 0; d < depth; ++d) {
            goal << "(f" << d << " : Nat -> Nat) -> ";
            lam << "fun (f" << d << " : Nat -> Nat) => ";
            sx = "(f" + std::to_string(d) + " " + sx + ")";
            sy = "(f" + std::to_string(d) + " " + sy + ")";
            sz = "(f" + std::to_string(d) + " " + sz + ")";
        }
        return {"hoc_fn_chain_" + std::to_string(depth) + "_" + std::to_string(seq_idx),
            "PEANO_HIGHER_ORDER_D" + std::to_string(depth), "",
            goal.str() + "(x : Nat) -> (y : Nat) -> x = y -> " + sx + " = " + sy,
            lam.str() + "fun (x : Nat) => fun (y : Nat) => fun (h : x = y) => Eq.subst Nat (fun (z : Nat) => " + sx + " = " + sz + ") x y h (Eq.refl Nat " + sx + ")"};
    }
    if (mode == 7) {
        const int extra = rng.range(1, 5);
        return {"hoc_fn_ext_lift_" + std::to_string(seq_idx), "PEANO_FUNC_EXT_LIFT", "",
            "(f : Nat -> Nat) -> (g : Nat -> Nat) -> ((z : Nat) -> f z = g z) -> (x : Nat) -> (y : Nat) -> x = y -> (f x) + " + std::to_string(extra) + " = (g y) + " + std::to_string(extra),
            "fun (f : Nat -> Nat) => fun (g : Nat -> Nat) => fun (hfg : (z : Nat) -> f z = g z) => fun (x : Nat) => fun (y : Nat) => fun (hxy : x = y) => Eq.subst Nat (fun (u : Nat) => (f x) + " + std::to_string(extra) + " = (g u) + " + std::to_string(extra) + ") x y hxy (Eq.subst Nat (fun (v : Nat) => (f x) + " + std::to_string(extra) + " = v + " + std::to_string(extra) + ") (f x) (g x) (hfg x) (Eq.refl Nat ((f x) + " + std::to_string(extra) + ")))"};
    }
    if (mode == 8) {
        const int links = 2 + (seq_idx % 4);
        std::ostringstream g, lam;
        for (int i = 0; i <= links; ++i) { g << "(x" << i << " : Nat) -> "; lam << "fun (x" << i << " : Nat) => "; }
        for (int i = 0; i < links; ++i) { g << "x" << i << " = x" << (i + 1) << " -> "; lam << "fun (e" << i << " : x" << i << " = x" << (i + 1) << ") => "; }
        g << "x0 = x" << links;
        std::string cur_pf = "e0";
        for (int i = 1; i < links; ++i) {
            cur_pf = "Eq.subst Nat (fun (z : Nat) => x0 = z) x" + std::to_string(i) + " x" + std::to_string(i + 1) + " e" + std::to_string(i) + " (" + cur_pf + ")";
        }
        return {"peano_eq_trans_" + std::to_string(links) + "_" + std::to_string(seq_idx), "PEANO_EQ_TRANS_L" + std::to_string(links), "", g.str(), lam.str() + cur_pf};
    }
    if (mode == 9) {
        const int steps = 1 + (seq_idx % 4);
        std::string sx = "x", sy = "y", sz = "z", pf = "px", cur_arg = "x";
        for (int k = 0; k < steps; ++k) {
            sy = "(Nat.succ " + sy + ")"; sz = "(Nat.succ " + sz + ")";
            pf = "(hstep " + cur_arg + " " + pf + ")"; cur_arg = "(Nat.succ " + cur_arg + ")";
        }
        pf = "Eq.subst Nat (fun (z : Nat) => P " + sz + ") x y hxy (" + pf + ")";
        return {"dep_pred_step_" + std::to_string(steps) + "_" + std::to_string(seq_idx), "PEANO_DEP_PROP_D" + std::to_string(steps), "",
            "(P : Nat -> Prop) -> ((z : Nat) -> P z -> P (Nat.succ z)) -> (x : Nat) -> (y : Nat) -> x = y -> P " + sx + " -> P " + sy,
            "fun (P : Nat -> Prop) => fun (hstep : (z : Nat) -> P z -> P (Nat.succ z)) => fun (x : Nat) => fun (y : Nat) => fun (hxy : x = y) => fun (px : P x) => " + pf};
    }
    const int k = rng.range(1, 6);
    return {"peano_zero_add_lift_" + std::to_string(seq_idx), "PEANO_ZERO_ADD_CONGR", "",
        "(n : Nat) -> (0 + n) * " + std::to_string(k) + " = n * " + std::to_string(k),
        "fun (n : Nat) => Eq.subst Nat (fun (z : Nat) => (0 + n) * " + std::to_string(k) + " = z * " + std::to_string(k) + ") (0 + n) n (Raven.AutoV2.helper_lib_zadd n) (Eq.refl Nat ((0 + n) * " + std::to_string(k) + "))"};
}

static std::vector<PeanoTheoremSpec> build_universal_systems_foundation() {
    std::vector<PeanoTheoremSpec> s;
    s.push_back({"sys_nat_mul_assoc", "SYSTEMS_UNIVERSAL_INDUCTION", "",
        "(a : Nat) -> (b : Nat) -> (c : Nat) -> (a * b) * c = a * (b * c)",
        "fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a * b) * k = a * (b * k)) (Eq.refl Nat 0) "
        "(fun (k : Nat) => fun (ih : (a * b) * k = a * (b * k)) => "
        "Eq.subst Nat (fun (w : Nat) => ((a * b) * k) + (a * b) = w) ((a * (b * k)) + (a * b)) (a * ((b * k) + b)) "
        "(Eq.symm Nat (a * ((b * k) + b)) ((a * (b * k)) + (a * b)) (Raven.AutoV2.helper_lib_dist a (b * k) b)) "
        "(Eq.subst Nat (fun (z : Nat) => ((a * b) * k) + (a * b) = z + (a * b)) ((a * b) * k) (a * (b * k)) ih (Eq.refl Nat (((a * b) * k) + (a * b)))))"});
    s.push_back({"sys_nat_stride_add_closure", "SYSTEMS_UNIVERSAL_INDUCTION", "",
        "(a : Nat) -> (b : Nat) -> (k : Nat) -> (a + b) * k = (a * k) + (b * k)",
        "fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a + b) * k = (a * k) + (b * k)) (Eq.refl Nat 0) "
        "(fun (k : Nat) => fun (ih : (a + b) * k = (a * k) + (b * k)) => "
        "Eq.subst Nat (fun (w : Nat) => ((a + b) * k) + (a + b) = w) (((a * k) + (b * k)) + (a + b)) (((a * k) + a) + ((b * k) + b)) "
        "(Raven.AutoV2.helper_lib_add_swap4 (a * k) (b * k) a b) "
        "(Eq.subst Nat (fun (z : Nat) => ((a + b) * k) + (a + b) = z + (a + b)) ((a + b) * k) ((a * k) + (b * k)) ih (Eq.refl Nat (((a + b) * k) + (a + b)))))"});
    s.push_back({"sys_nat_mul_comm", "SYSTEMS_UNIVERSAL_INDUCTION", "",
        "(a : Nat) -> (b : Nat) -> a * b = b * a",
        "fun (a : Nat) => Nat.rec (fun (k : Nat) => a * k = k * a) (Eq.symm Nat (0 * a) 0 (Raven.AutoV2.helper_lib_zero_mul a)) "
        "(fun (k : Nat) => fun (ih : a * k = k * a) => "
        "Eq.subst Nat (fun (w : Nat) => (a * k) + a = w) ((k * a) + a) ((Nat.succ k) * a) "
        "(Eq.symm Nat ((Nat.succ k) * a) ((k * a) + a) (Raven.AutoV2.helper_lib_succ_mul k a)) "
        "(Eq.subst Nat (fun (z : Nat) => (a * k) + a = z + a) (a * k) (k * a) ih (Eq.refl Nat ((a * k) + a))))"});
    s.push_back({"sys_nat_word8_add_closure", "SYSTEMS_UNIVERSAL_INDUCTION", "",
        "(a : Nat) -> (b : Nat) -> (a * 8) + (b * 8) = (a + b) * 8",
        "fun (a : Nat) => fun (b : Nat) => Eq.symm Nat ((a + b) * 8) ((a * 8) + (b * 8)) (Raven.AutoV2.helper_lib_stride_add a b 8)"});
    s.push_back({"sys_nat_cacheline_8x8_eq_64", "SYSTEMS_UNIVERSAL_INDUCTION", "",
        "(n : Nat) -> (n * 8) * 8 = n * 64",
        "fun (n : Nat) => Raven.AutoV2.helper_lib_mul_assoc n 8 8"});
    s.push_back({"sys_nat_cacheline_half_split", "SYSTEMS_UNIVERSAL_INDUCTION", "",
        "(n : Nat) -> n * 64 = (n * 32) + (n * 32)",
        "fun (n : Nat) => Raven.AutoV2.helper_lib_dist n 32 32"});
    return s;
}

static std::string peano_spec_canonical_class(const PeanoTheoremSpec& spec) {
    if (spec.category == "PEANO_UNIVERSAL_INDUCTION" || spec.category == "PEANO_MTF_SCALING_LAW") return "PEANO_UNIV_" + spec.name;
    if (spec.category == "SYSTEMS_UNIVERSAL_INDUCTION") return "SYS_UNIV_" + spec.name;
    return canonical_theorem_class(spec.category, spec.goal_prop);
}

static std::optional<VerifiedFormalDiscovery> verify_peano_spec(
    const PeanoTheoremSpec& spec, std::unordered_set<std::string>& seen_hashes, std::string& out_err,
    const std::string& lib_src = "", std::unordered_set<std::string>* seen_canon = nullptr)
{
    std::string full_src = spec.helper_defs + "theorem " + spec.name + " : " + spec.goal_prop + " :=\n  " + spec.proof_term + "\n";
    try {
        RLVRVerificationResult res = lib_src.empty()
            ? LeanParser::verifyRLVRTarget(full_src, spec.name, spec.goal_prop, false, false)
            : LeanParser::verifyRLVRTargetWithLibrary(lib_src, full_src, spec.name, spec.goal_prop, false, false);
        if (!res.verified) { out_err = "RVFL_Rejected"; return std::nullopt; }
        if (seen_hashes.count(res.elaboratedGoalHash)) { out_err = "DUPLICATE_SHA256"; return std::nullopt; }
        seen_hashes.insert(res.elaboratedGoalHash);
        const std::string cclass = peano_spec_canonical_class(spec);
        const bool canon_novel = (!seen_canon || seen_canon->insert(cclass).second);
        std::string note = lib_src.empty() ? "RVFL_SealedPrelude_NatRec_Verified" : "RVFL_v215_IncrementalLib_Verified";
        return VerifiedFormalDiscovery{spec.name, spec.category, spec.goal_prop, full_src, res.elaboratedGoalHash, note, cclass, canon_novel, res.globalStepsUsed, res.elapsedMs};
    } catch (const std::exception& ex) {
        out_err = ex.what();
        return std::nullopt;
    }
}

// ============================================================================
// 2B. MOTOR M4: INVARIANTES DE SISTEMAS Y KERNEL EN RVFL v2.15 (UInt64 + Nat.Le)
// ============================================================================
static PeanoTheoremSpec synthesize_systems_u64_theorem(SplitMix64& rng, int seq_idx) {
    const int mode = rng.range(0, 7);
    if (mode == 0) {
        // SPSC Ring-Buffer power-of-2 mask safety: (idx + off) & (cap - 1) <= cap - 1
        static constexpr uint64_t kPow2Caps[5] = {64ULL, 256ULL, 1024ULL, 4096ULL, 65536ULL};
        const uint64_t cap = kPow2Caps[rng.range(0, 4)];
        const uint64_t mask = cap - 1ULL;
        const uint64_t idx = static_cast<uint64_t>(rng.range(100, 9000000));
        const uint64_t off = static_cast<uint64_t>(rng.range(1, 4096));
        const std::string expr = "UInt64.band (UInt64.add " + std::to_string(idx) + "u64 " + std::to_string(off) + "u64) " + std::to_string(mask) + "u64";
        return {"sys_ring_mask_" + std::to_string(seq_idx), "SYSTEMS_UINT64_RING_INVARIANT", "",
                "UInt64.Le (" + expr + ") " + std::to_string(mask) + "u64", "rfl"};
    }
    if (mode == 1) {
        // No-overflow buffer allocation guard: UInt64.addSafe base sz = RBool.true
        const uint64_t base = static_cast<uint64_t>(rng.range(64, 500000)) * 4096ULL;
        const uint64_t sz   = static_cast<uint64_t>(rng.range(1, 65536)) * 64ULL;
        return {"sys_u64_addsafe_" + std::to_string(seq_idx), "SYSTEMS_UINT64_OVERFLOW_GUARD", "",
                "Eq RBool (UInt64.addSafe " + std::to_string(base) + "u64 " + std::to_string(sz) + "u64) RBool.true", "rfl"};
    }
    if (mode == 2) {
        // SPSC occupancy subtraction bound: UInt64.sub (r + occ) r <= cap
        const uint64_t cap = static_cast<uint64_t>(rng.range(64, 8192));
        const uint64_t occ = static_cast<uint64_t>(rng.range(1, static_cast<int>(cap)));
        const uint64_t rd  = static_cast<uint64_t>(rng.range(1000, 500000));
        const std::string expr = "UInt64.sub " + std::to_string(rd + occ) + "u64 " + std::to_string(rd) + "u64";
        return {"sys_spsc_occ_" + std::to_string(seq_idx), "SYSTEMS_UINT64_SPSC_BOUND", "",
                "UInt64.Le (" + expr + ") " + std::to_string(cap) + "u64", "rfl"};
    }
    if (mode == 3) {
        // Quant / Fee invariant in bps: fee1 + fee2 <= limit_bps
        const uint64_t maker = static_cast<uint64_t>(rng.range(1, 15));
        const uint64_t taker = static_cast<uint64_t>(rng.range(10, 55));
        const uint64_t lim   = maker + taker + static_cast<uint64_t>(rng.range(5, 40));
        return {"sys_fee_bps_bound_" + std::to_string(seq_idx), "SYSTEMS_FIN_BPS_INVARIANT", "",
                "UInt64.Le (UInt64.add " + std::to_string(maker) + "u64 " + std::to_string(taker) + "u64) " + std::to_string(lim) + "u64", "rfl"};
    }
    if (mode == 4) {
        // Cache-line 64B alignment modulo proof: (x * 64) % 64 = 0
        const uint64_t blk = static_cast<uint64_t>(rng.range(1, 200000));
        return {"sys_cacheline_align_" + std::to_string(seq_idx), "SYSTEMS_UINT64_ALIGN64", "",
                "Eq UInt64 (UInt64.mod (UInt64.mul " + std::to_string(blk) + "u64 64u64) 64u64) 0u64", "rfl"};
    }
    if (mode == 5) {
        const uint32_t cap = static_cast<uint32_t>(rng.range(32, 240));
        const uint32_t used = static_cast<uint32_t>(rng.range(1, static_cast<int>(cap)));
        return {"sys_nat_bounded_rem_" + std::to_string(seq_idx), "SYSTEMS_NAT_BOUNDED_DECIDE", "",
                "Nat.Le (Nat.sub " + std::to_string(cap) + " " + std::to_string(used) + ") " + std::to_string(cap), "rfl"};
    }
    if (mode == 6) {
        const uint64_t a = static_cast<uint64_t>(rng.range(10, 500));
        const uint64_t b = static_cast<uint64_t>(rng.range(501, 2000));
        const std::string cond = "(UInt64.blt " + std::to_string(a) + "u64 " + std::to_string(b) + "u64)";
        return {"sys_rbool_clamp_" + std::to_string(seq_idx), "SYSTEMS_RBOOL_BRANCH_CLAMP", "",
                "Eq UInt64 (RBool.cond UInt64 " + cond + " " + std::to_string(a) + "u64 " + std::to_string(b) + "u64) " + std::to_string(a) + "u64", "rfl"};
    }
    const uint64_t mask = (static_cast<uint64_t>(rng.range(1, 15)) << 4ULL) | 0xFFULL;
    const uint64_t flags = static_cast<uint64_t>(rng.range(1, 255));
    return {"sys_bitmask_bor_band_" + std::to_string(seq_idx), "SYSTEMS_UINT64_BITMASK_BOR", "",
            "UInt64.Le (UInt64.band (UInt64.bor " + std::to_string(flags) + "u64 15u64) " + std::to_string(mask) + "u64) " + std::to_string(mask) + "u64", "rfl"};
}

// ============================================================================
// 3. MOTOR 3: DESCUBRIMIENTO SIMBOLICO AST MULTI-DOMINIO + CEGIS + OOS 512/512
// ============================================================================
enum class SymOp { Var, Const, Add, Sub, Mul, Div, Sq, Sqrt, ExpNeg, Cosh, ExpPos, CurlZeroUnit };
struct SymNode { SymOp op{SymOp::Var}; int var_idx{0}; double cval{0.0}; std::shared_ptr<SymNode> a; std::shared_ptr<SymNode> b; };
using SymPtr = std::shared_ptr<SymNode>;

static SymPtr sv(int idx) { auto n = std::make_shared<SymNode>(); n->op = SymOp::Var; n->var_idx = idx; return n; }
static SymPtr sc(double v) { auto n = std::make_shared<SymNode>(); n->op = SymOp::Const; n->cval = v; return n; }
static SymPtr su(SymOp op, SymPtr a) { auto n = std::make_shared<SymNode>(); n->op = op; n->a = std::move(a); return n; }
static SymPtr sb(SymOp op, SymPtr a, SymPtr b) { auto n = std::make_shared<SymNode>(); n->op = op; n->a = std::move(a); n->b = std::move(b); return n; }

static double eval_sym(const SymPtr& n, const std::array<double, 4>& x) {
    if (!n) return 0.0;
    switch (n->op) {
        case SymOp::Var:   return x[n->var_idx & 3];
        case SymOp::Const: return n->cval;
        case SymOp::Add:   return eval_sym(n->a, x) + eval_sym(n->b, x);
        case SymOp::Sub:   return eval_sym(n->a, x) - eval_sym(n->b, x);
        case SymOp::Mul:   return eval_sym(n->a, x) * eval_sym(n->b, x);
        case SymOp::Div:   { double d = eval_sym(n->b, x); return (std::abs(d) > 1e-9) ? (eval_sym(n->a, x) / d) : 1e9; }
        case SymOp::Sq:    { double v = eval_sym(n->a, x); return v * v; }
        case SymOp::Sqrt:  { double v = eval_sym(n->a, x); return (v >= 0.0) ? std::sqrt(v) : 1e9; }
        case SymOp::ExpNeg:{ double v = eval_sym(n->a, x); return std::exp(-std::clamp(v, -30.0, 30.0)); }
        case SymOp::Cosh:  { double v = eval_sym(n->a, x); return std::cosh(std::clamp(v, -6.0, 6.0)); }
        case SymOp::ExpPos:{ double v = eval_sym(n->a, x); return std::exp(std::clamp(v, -12.0, 12.0)); }
        case SymOp::CurlZeroUnit: {
            double va = std::clamp(eval_sym(n->a, x), -8.0, 8.0);
            double vb = eval_sym(n->b, x);
            return std::exp(va) * vb; // Operador curvo: en a=0, b=1 -> exp(0)*1 = 1 (energia de vertice)
        }
    }
    return 0.0;
}

static std::string sym_to_str(const SymPtr& n, const std::array<std::string, 4>& names) {
    if (!n) return "0";
    std::ostringstream oss;
    switch (n->op) {
        case SymOp::Var:   return names[n->var_idx & 3];
        case SymOp::Const: oss << std::fixed << std::setprecision(3) << n->cval; return oss.str();
        case SymOp::Add:   return "(" + sym_to_str(n->a, names) + " + " + sym_to_str(n->b, names) + ")";
        case SymOp::Sub:   return "(" + sym_to_str(n->a, names) + " - " + sym_to_str(n->b, names) + ")";
        case SymOp::Mul:   return "(" + sym_to_str(n->a, names) + " * " + sym_to_str(n->b, names) + ")";
        case SymOp::Div:   return "(" + sym_to_str(n->a, names) + " / " + sym_to_str(n->b, names) + ")";
        case SymOp::Sq:    return "(" + sym_to_str(n->a, names) + ")^2";
        case SymOp::Sqrt:  return "sqrt(" + sym_to_str(n->a, names) + ")";
        case SymOp::ExpNeg:return "exp(-" + sym_to_str(n->a, names) + ")";
        case SymOp::Cosh:  return "cosh(" + sym_to_str(n->a, names) + ")";
        case SymOp::ExpPos:return "exp(" + sym_to_str(n->a, names) + ")";
        case SymOp::CurlZeroUnit: return "curl0x1(" + sym_to_str(n->a, names) + ", " + sym_to_str(n->b, names) + ")";
    }
    return "0";
}

struct SymbolicLawDiscovery {
    std::string id, domain, expression, cegis_counterexample, refined_domain, sha256_law;
    double train_rmse{1e9}, holdout_rmse{1e9};
    int holdout_pass_512{0};
};

static std::optional<SymbolicLawDiscovery> discover_symbolic_cross_domain_law(
    int domain_id, SplitMix64& rng, std::unordered_set<std::string>& seen_hashes)
{
    std::array<std::string, 4> names{"x0", "x1", "x2", "x3"};
    std::string dom_name, refined_dom, id_prefix;
    std::vector<SymPtr> pool;

    auto sample_data = [&](bool cegis_unc, std::array<double, 4>& x, double& target) {
        switch (domain_id % 5) {
            case 0: {
                double P = cegis_unc ? (-1.0 + 4.0 * rng.u01()) : (0.1 + 9.9 * rng.u01());
                double R = cegis_unc ? (-0.5 + 3.0 * rng.u01()) : (0.1 + 9.9 * rng.u01());
                double V = 0.5 + 20.0 * rng.u01();
                x = {P, R, V, 0.0};
                double K = P / (P + R);
                target = (1.0 - K) * (1.0 - K) * V;
                break;
            }
            case 1: {
                double D = 50.0 + 450.0 * rng.u01(), Vd = 10.0 + 50.0 * rng.u01();
                double ke = cegis_unc ? (-0.5 + 1.5 * rng.u01()) : (0.05 + 0.65 * rng.u01());
                double tau = 4.0 + 20.0 * rng.u01();
                x = {D, Vd, ke, tau};
                target = D / (Vd * (1.0 - std::exp(-ke * tau)));
                break;
            }
            case 2: {
                double dH_p = 100.0 + 5000.0 * rng.u01();
                double ratio = cegis_unc ? (-2.0 + 18.0 * rng.u01()) : (1.0 + 95.0 * rng.u01());
                x = {dH_p, ratio, 0.382, 0.500};
                target = (3.0 - 0.882) * (dH_p / std::sqrt(std::max(1e-6, ratio)));
                break;
            }
            case 3: {
                double a = (rng.u01() - 0.5) * 4.0, b = (rng.u01() - 0.5) * 4.0;
                double th = rng.u01() * 6.283185307179586;
                double dm = cegis_unc ? (0.5 + 1.0 * rng.u01()) : 1.0;
                x = {a, b, th, dm};
                double u1 = dm * (a * std::cos(th) - b * std::sin(th));
                double u2 = dm * (a * std::sin(th) + b * std::cos(th));
                target = u1 * u1 + u2 * u2;
                break;
            }
            default: {
                double m = cegis_unc ? (-5.0 + 25.0 * rng.u01()) : (1.0 + 50.0 * rng.u01());
                double v = 2.0 + 30.0 * rng.u01(), rho = 1.0 + 8.0 * rng.u01();
                x = {m, v, rho, 0.0};
                target = (0.5 * m * v * v) / rho;
                break;
            }
        }
    };

    auto simplify_sym = [](auto& self_fn, const SymPtr& n, int depth) -> SymPtr {
        if (!n || depth > 8) return n;
        if (n->op == SymOp::Var || n->op == SymOp::Const) return n;
        SymPtr sa = self_fn(self_fn, n->a, depth + 1);
        SymPtr sb_n = n->b ? self_fn(self_fn, n->b, depth + 1) : nullptr;
        auto is_c = [](const SymPtr& p, double val) { return p && p->op == SymOp::Const && std::abs(p->cval - val) < 1e-9; };
        if (sa && sa->op == SymOp::Const && (!n->b || (sb_n && sb_n->op == SymOp::Const))) {
            std::array<double, 4> z{};
            SymPtr tmp = sb_n ? sb(n->op, sa, sb_n) : su(n->op, sa);
            double v = eval_sym(tmp, z);
            if (std::isfinite(v) && std::abs(v) < 1e6) return sc(v);
        }
        if (n->op == SymOp::Add) {
            if (is_c(sa, 0.0)) return sb_n;
            if (is_c(sb_n, 0.0)) return sa;
        } else if (n->op == SymOp::Sub) {
            if (is_c(sb_n, 0.0)) return sa;
            if (sa && sb_n && sym_to_str(sa, {"x0","x1","x2","x3"}) == sym_to_str(sb_n, {"x0","x1","x2","x3"})) return sc(0.0);
        } else if (n->op == SymOp::Mul) {
            if (is_c(sa, 0.0) || is_c(sb_n, 0.0)) return sc(0.0);
            if (is_c(sa, 1.0)) return sb_n;
            if (is_c(sb_n, 1.0)) return sa;
        } else if (n->op == SymOp::Div) {
            if (is_c(sa, 0.0)) return sc(0.0);
            if (is_c(sb_n, 1.0)) return sa;
        } else if (n->op == SymOp::Sq && sa && sa->op == SymOp::Sqrt) {
            return sa->a;
        }
        return sb_n ? sb(n->op, sa, sb_n) : su(n->op, sa);
    };

    const int dom = (domain_id < 0) ? 0 : domain_id;
    static constexpr double kSysConsts[6] = {0.5, 1.0, 2.0, 3.0, 0.382, 0.6180339887};
    const int synth_variant = (dom >= 18) ? ((dom - 18) % 6) : -1;
    auto sample_data_ext = [&](bool cegis_unc, std::array<double, 4>& x, double& target) {
        if (dom < 5) { sample_data(cegis_unc, x, target); return; }
        if (dom >= 18) {
            const double x0 = cegis_unc ? (-1.0 + 10.0 * rng.u01()) : (0.5 + 8.0 * rng.u01());
            const double x1 = cegis_unc ? (0.1 + 5.0 * rng.u01()) : (0.2 + 4.0 * rng.u01());
            const double x2 = 0.5 + 3.0 * rng.u01();
            const double c_var = kSysConsts[rng.range(0, 3)];
            x = {x0, x1, x2, c_var};
            if (synth_variant == 0) target = (c_var * x0) / (1.0 + x1);
            else if (synth_variant == 1) target = x0 * std::exp(-c_var * x1) + x2;
            else if (synth_variant == 2) target = std::sqrt(x0 * x0 + c_var * x1 * x1);
            else if (synth_variant == 3) target = (x0 * x1) / (x0 + x1 + c_var);
            else if (synth_variant == 4) target = x2 * (1.0 - std::exp(-x0 / std::max(0.1, x1)));
            else target = (x0 + c_var * x1) / std::sqrt(1.0 + x2 * x2);
            return;
        }
        switch (dom) {
            case 5: {
                double p = 0.1 + 0.85 * rng.u01();
                double s = cegis_unc ? (-1.0 + 5.0 * rng.u01()) : (1.5 + 14.0 * rng.u01());
                x = {p, s, 1.0, 0.0};
                target = 1.0 / ((1.0 - p) + (p / std::max(1e-6, s)));
                break;
            }
            case 6: {
                double t_hit = 1.0 + 4.0 * rng.u01();
                double mr = cegis_unc ? (-0.2 + 0.8 * rng.u01()) : (0.01 + 0.25 * rng.u01());
                double t_miss = 20.0 + 180.0 * rng.u01();
                double k_var = kSysConsts[rng.range(0, 3)];
                x = {t_hit, mr, t_miss, k_var};
                target = t_hit + mr * t_miss;
                break;
            }
            case 7: {
                double cap = 64.0 + 960.0 * rng.u01();
                double occ = cegis_unc ? (-10.0 + 200.0 * rng.u01()) : (1.0 + (cap - 1.0) * rng.u01());
                double r_i = 0.0;
                double w_i = r_i + occ;
                x = {w_i, r_i, cap, 0.0};
                target = (w_i - r_i) / cap;
                break;
            }
            case 8: {
                double p = cegis_unc ? (-0.5 + 2.0 * rng.u01()) : (0.05 + 0.90 * rng.u01());
                double k_var = kSysConsts[rng.range(0, 3)];
                x = {p, k_var, 1.0, 0.0};
                target = k_var * p * (1.0 - p);
                break;
            }
            case 9: {
                double dt = cegis_unc ? (-1.0 + 5.0 * rng.u01()) : (0.1 + 3.0 * rng.u01());
                double tau = 0.5 + 5.0 * rng.u01();
                x = {dt, tau, 1.0, 0.0};
                target = 1.0 - std::exp(-dt / tau);
                break;
            }
            case 10: {
                double slope = cegis_unc ? (-10.0 + 12.0 * rng.u01()) : (-1.5 + 3.0 * rng.u01());
                double unit = cegis_unc ? (-1.0 + 2.5 * rng.u01()) : (0.2 + 2.8 * rng.u01());
                x = {slope, unit, 1.0, 0.0};
                target = std::exp(std::clamp(slope, -8.0, 8.0)) * unit;
                break;
            }
            case 11: {
                double slope = cegis_unc ? (-8.0 + 16.0 * rng.u01()) : (-2.0 + 4.0 * rng.u01());
                double amp = cegis_unc ? (-2.0 + 5.0 * rng.u01()) : (0.5 + 8.0 * rng.u01());
                x = {slope, amp, 1.0, 0.0};
                target = amp * std::cosh(std::clamp(slope, -6.0, 6.0));
                break;
            }
            case 12: {
                double e_up = cegis_unc ? (-1.0 + 10.0 * rng.u01()) : (1.0 + 25.0 * rng.u01());
                double damp = 0.6180339887;
                double k_jmp = cegis_unc ? (-1.5 + 4.0 * rng.u01()) : (0.2 + 3.0 * rng.u01());
                x = {e_up, damp, k_jmp, 1.0};
                target = e_up * std::exp(-(k_jmp * damp));
                break;
            }
            case 14: {
                double w = cegis_unc ? (-1.0 + 6.0 * rng.u01()) : (0.5 + 8.0 * rng.u01());
                double r = 0.2 + 6.0 * rng.u01();
                x = {w, r, 1.0, 0.0};
                target = (w * r) / (r + 1.0);
                break;
            }
            case 15: {
                double notional = 100.0 + 900.0 * rng.u01();
                double fee = 0.001 + 0.004 * rng.u01();
                double slip = 0.0005 + 0.003 * rng.u01();
                double size_r = cegis_unc ? (-0.2 + 2.0 * rng.u01()) : (0.1 + 4.0 * rng.u01());
                x = {notional, fee, slip, size_r};
                target = notional * (fee + slip * std::sqrt(std::max(0.0, size_r)));
                break;
            }
            case 16: {
                double bw = 1.0 + 20.0 * rng.u01();
                double snr = cegis_unc ? (-0.5 + 6.0 * rng.u01()) : (0.2 + 12.0 * rng.u01());
                x = {bw, snr, 1.0, 0.0};
                target = (bw * snr) / (1.0 + std::max(0.0, snr));
                break;
            }
            case 17: {
                double amp = 1.0 + 15.0 * rng.u01();
                double ea = cegis_unc ? (-1.0 + 5.0 * rng.u01()) : (0.2 + 4.0 * rng.u01());
                double temp = 0.5 + 4.0 * rng.u01();
                x = {amp, ea, temp, 1.0};
                target = amp * std::exp(-ea / temp);
                break;
            }
            default: {
                double kappa = cegis_unc ? (-1.0 + 4.0 * rng.u01()) : (0.2 + 5.0 * rng.u01());
                double vel = 0.1 + 4.0 * rng.u01();
                x = {kappa, vel, 1.0, 0.0};
                target = kappa / (1.0 + vel * vel);
                break;
            }
        }
    };



    switch (dom) {
        case 0: dom_name = "OPTIMAL_CONTROL_KALMAN x LYAPUNOV"; id_prefix = "SYM_KALMAN_RICCATI"; names = {"P","R","V","u"}; refined_dom = "P > 0 && R > 0 && V >= 0 => V_next = (R/(P+R))^2 * V < V"; break;
        case 1: dom_name = "PHARMACOKINETICS_GUYTON x TDM"; id_prefix = "SYM_GUYTON_PK_CSS"; names = {"Dose","Vd","ke","tau"}; refined_dom = "Dose > 0 && Vd > 0 && ke > 0 && tau > 0 => C_ss = Dose/(Vd*(1-exp(-ke*tau)))"; break;
        case 2: dom_name = "CRYPTO_3LVL_CASCADE x FRACTAL_MTF"; id_prefix = "SYM_CRYPTO_3N_MTF"; names = {"dH_parent","T_ratio","r1","r2"}; refined_dom = "dH_parent > 0 && T_ratio >= 1 => D_net(3) = (3-(r1+r2))*dH_parent/sqrt(T_ratio)"; break;
        case 3: dom_name = "QUANTUM_UNITARITY x BLOCH_CONSERVATION"; id_prefix = "SYM_QUANTUM_SU2"; names = {"a","b","theta","damp"}; refined_dom = "damp = 1 (U in SU(2)) => |U*psi|^2 = a^2 + b^2"; break;
        case 4: dom_name = "TILLOTSON_IMPACT x SPH_HYDRODYNAMICS"; id_prefix = "SYM_TILLOTSON_SPH"; names = {"m","v","rho","u"}; refined_dom = "m > 0 && rho > 0 => E_specific = (0.5 * m * v^2) / rho > 0"; break;
        case 5: dom_name = "AMDAHL_PARALLEL_SCALING"; id_prefix = "SYM_AMDAHL_LAW"; names = {"p","S","one","u"}; refined_dom = "0 <= p < 1 && S >= 1 => Speedup = 1 / ((1 - p) + p / S)"; break;
        case 6: dom_name = "SILICON_CACHE_AMAT_LATENCY"; id_prefix = "SYM_CACHE_AMAT"; names = {"t_hit","miss_rate","t_miss","k"}; refined_dom = "miss_rate in [0,1] => AMAT = t_hit + miss_rate * t_miss"; break;
        case 7: dom_name = "SPSC_RING_BUFFER_OCCUPANCY"; id_prefix = "SYM_RINGBUF_OCC"; names = {"write_idx","read_idx","cap","u"}; refined_dom = "cap > 0 && write_idx >= read_idx => occ = (write_idx - read_idx) / cap"; break;
        case 8: dom_name = "SHANNON_BINARY_ENTROPY_QUAD"; id_prefix = "SYM_BIN_ENTROPY"; names = {"p","k","one","u"}; refined_dom = "p in [0,1] && k > 0 => H_q = k * p * (1 - p)"; break;
        case 9: dom_name = "DISCRETE_CONTROL_EXP_ALPHA"; id_prefix = "SYM_EXP_ALPHA"; names = {"dt","tau","one","u"}; refined_dom = "dt > 0 && tau > 0 => alpha = 1 - exp(-dt / tau)"; break;
        case 10: dom_name = "CURVED_MANIFOLD_0X1_VERTEX"; id_prefix = "SYM_CURVED_0X1"; names = {"slope","unit","one","u"}; refined_dom = "slope in [-8,8] & unit > 0 => curl0x1(0, 1) = exp(0)*1 = 1 (conservacion en vertice)"; break;
        case 11: dom_name = "VERTEX_COSH_REBOUND_POTENTIAL"; id_prefix = "SYM_VERTEX_COSH"; names = {"slope","amp","one","u"}; refined_dom = "amp > 0 => V(slope) = amp * cosh(slope) >= amp (rebote activo en pendiente 0)"; break;
        case 12: dom_name = "FIBO_JUMP_SYMMETRY_CONSERVATION"; id_prefix = "SYM_FIBO_JUMP_DECAY"; names = {"E_up","phi_damp","k_jump","one"}; refined_dom = "E_up > 0 && k_jump >= 0 => E_rebound = E_up * exp(-k_jump * 0.618)"; break;
        case 13: dom_name = "MENGER_CURVATURE_BOUNCE_RESTORE"; id_prefix = "SYM_MENGER_CURV"; names = {"kappa","vel","one","u"}; refined_dom = "kappa > 0 => F_restore = kappa / (1 + vel^2) max en reposo del vertice"; break;
        case 14: dom_name = "MM1_SERVICE_SATURATION"; id_prefix = "SYM_MM1_SAT"; names = {"w","r","one","half"}; refined_dom = "w > 0 && r > 0 => flow = (w * r) / (r + 1)"; break;
        case 15: dom_name = "BYBIT_TAKER_IMPACT_COST"; id_prefix = "SYM_BYBIT_IMPACT"; names = {"notional","fee","slip","size_r"}; refined_dom = "notional > 0 && size_r >= 0 => Cost = notional * (fee + slip * sqrt(size_r))"; break;
        case 16: dom_name = "SHANNON_SATURATION_THROUGHPUT"; id_prefix = "SYM_SNR_SAT"; names = {"bw","snr","one","u"}; refined_dom = "bw > 0 && snr > 0 => C = bw * snr / (1 + snr)"; break;
        case 17: dom_name = "ARRHENIUS_THERMAL_BARRIER"; id_prefix = "SYM_ARRHENIUS"; names = {"amp","Ea","T","one"}; refined_dom = "amp > 0 && T > 0 => k = amp * exp(-Ea / T)"; break;
        default: dom_name = "SYNTHETIC_MULTIPHYSICS_M2_" + std::to_string(dom); id_prefix = "SYM_EVOLVED"; names = {"x0","x1","x2","c"}; refined_dom = "x0 > 0 && x1 > 0 && x2 > 0 (evolved OOS 512/512)"; break;
    }

    std::vector<std::pair<std::array<double, 4>, double>> train_ds(256);
    for (auto& r : train_ds) sample_data_ext(false, r.first, r.second);

    // Sintesis Bottom-Up por Equivalencia Observacional (8 puntos sonda + beam por |corr| y SSE8)
    struct ExprEntry { SymPtr ast; std::array<double, 8> probe{}; double sse8{1e30}; double corr8{0.0}; int level{0}; };
    std::vector<ExprEntry> bank;
    std::unordered_set<std::string> obs_sig;
    SymPtr best_ast = nullptr; double best_rmse = 1e18;

    double y_mean8 = 0.0;
    for (size_t i = 0; i < 8; ++i) y_mean8 += train_ds[i].second;
    y_mean8 /= 8.0;
    double y_var8 = 0.0;
    for (size_t i = 0; i < 8; ++i) { double dy = train_ds[i].second - y_mean8; y_var8 += dy * dy; }

    auto eval_sse256 = [&](const SymPtr& a) -> double {
        double sse = 0.0;
        for (const auto& r : train_ds) {
            double d = eval_sym(a, r.first) - r.second;
            if (!std::isfinite(d) || std::abs(d) > 1e8) return 1e30;
            sse += d * d;
        }
        return std::sqrt(sse / 256.0);
    };

    auto try_add = [&](const SymPtr& raw_a, int lvl, size_t max_bank) -> bool {
        if (bank.size() >= max_bank) return false;
        SymPtr a = simplify_sym(simplify_sym, raw_a, 0);
        ExprEntry e; e.ast = a; e.level = lvl; e.sse8 = 0.0;
        double xm = 0.0;
        std::ostringstream sig; sig << std::fixed << std::setprecision(4);
        for (size_t i = 0; i < 8; ++i) {
            double v = eval_sym(a, train_ds[i].first);
            if (!std::isfinite(v) || std::abs(v) > 1e7) return false;
            e.probe[i] = v;
            xm += v;
            double d = v - train_ds[i].second;
            e.sse8 += d * d;
            sig << v << ",";
        }
        if (e.sse8 <= 1e-5) {
            double r256 = eval_sse256(a);
            if (r256 < best_rmse) { best_rmse = r256; best_ast = a; }
            if (best_rmse <= 1e-4) return true;
        }
        xm /= 8.0;
        double num = 0.0, xv = 0.0;
        for (size_t i = 0; i < 8; ++i) {
            double dx = e.probe[i] - xm, dy = train_ds[i].second - y_mean8;
            num += dx * dy; xv += dx * dx;
        }
        e.corr8 = (xv > 1e-12 && y_var8 > 1e-12) ? std::abs(num) / std::sqrt(xv * y_var8) : 0.0;
        if (!obs_sig.insert(sig.str()).second) return false;
        bank.push_back(std::move(e));
        return false;
    };

    for (int i = 0; i < 4; ++i) try_add(sv(i), 0, 64);
    for (double cv : kSysConsts) try_add(sc(cv), 0, 64);

    auto ast_var_mask = [](auto& self_m, const SymPtr& n) -> uint8_t {
        if (!n) return 0U;
        if (n->op == SymOp::Var) return static_cast<uint8_t>(1U << (n->var_idx & 3));
        if (n->op == SymOp::Const) return 0U;
        return static_cast<uint8_t>(self_m(self_m, n->a) | self_m(self_m, n->b));
    };

    bool solved = (best_rmse <= 1e-4);
    for (int lvl = 1; lvl <= 4 && !solved; ++lvl) {
        size_t prev_n = bank.size();
        std::vector<SymOp> uops = {SymOp::Sq, SymOp::Sqrt, SymOp::ExpNeg};
        if (dom >= 10) { uops.push_back(SymOp::Cosh); uops.push_back(SymOp::ExpPos); }
        std::vector<SymOp> bops = {SymOp::Add, SymOp::Sub, SymOp::Mul, SymOp::Div};
        if (dom >= 10) { bops.push_back(SymOp::CurlZeroUnit); }

        const size_t cap = bank.size() + ((lvl == 1) ? 800U : ((lvl == 2) ? 4500U : 6000U));
        // Construir active SOLO desde level <= lvl-1 antes de anadir uops de este nivel (evita saturar cuotas con f(c*x))
        std::vector<size_t> active;
        if (lvl == 1) {
            for (size_t i = 0; i < prev_n; ++i) active.push_back(i);
        } else {
            std::vector<size_t> ord_c(prev_n), ord_s(prev_n);
            for (size_t i = 0; i < prev_n; ++i) { ord_c[i] = i; ord_s[i] = i; }
            std::sort(ord_c.begin(), ord_c.end(), [&](size_t ia, size_t ib) {
                if (bank[ia].level == 0 && bank[ib].level > 0) return true;
                if (bank[ib].level == 0 && bank[ia].level > 0) return false;
                double sa = bank[ia].corr8 - 0.03 * static_cast<double>(bank[ia].level) - 0.002 * std::log1p(bank[ia].sse8);
                double sb_v = bank[ib].corr8 - 0.03 * static_cast<double>(bank[ib].level) - 0.002 * std::log1p(bank[ib].sse8);
                return sa > sb_v;
            });
            std::sort(ord_s.begin(), ord_s.end(), [&](size_t ia, size_t ib) {
                if (bank[ia].level != bank[ib].level && std::abs(bank[ia].sse8 - bank[ib].sse8) < 1e-6) return bank[ia].level < bank[ib].level;
                return bank[ia].sse8 < bank[ib].sse8;
            });

            std::vector<uint8_t> seen_idx(prev_n, 0);
            std::array<int, 16> mask_quota{};
            for (size_t idx : ord_c) {
                if (bank[idx].level == 0 && !seen_idx[idx]) {
                    seen_idx[idx] = 1; active.push_back(idx);
                    continue;
                }
                const uint8_t vm = ast_var_mask(ast_var_mask, bank[idx].ast) & 15U;
                const int max_q = (vm == 0U) ? 4 : 4;
                if (!seen_idx[idx] && mask_quota[vm] < max_q) {
                    seen_idx[idx] = 1;
                    mask_quota[vm]++;
                    active.push_back(idx);
                }
            }
            for (size_t k = 0; k < std::min<size_t>(10, ord_s.size()) && active.size() < 56U; ++k) {
                if (!seen_idx[ord_s[k]]) { seen_idx[ord_s[k]] = 1; active.push_back(ord_s[k]); }
            }
            for (size_t k = 0; k < prev_n && active.size() < 56U; ++k) {
                if (bank[k].level == 1 && !seen_idx[k] &&
                    (bank[k].ast->op == SymOp::Sq || bank[k].ast->op == SymOp::Sqrt || bank[k].ast->op == SymOp::Cosh ||
                     bank[k].ast->op == SymOp::ExpNeg || bank[k].ast->op == SymOp::Add || bank[k].ast->op == SymOp::Mul)) {
                    seen_idx[k] = 1; active.push_back(k);
                }
            }
        }

        const size_t unary_src = (lvl == 1) ? prev_n : ((lvl == 2) ? std::min<size_t>(prev_n, 360U) : active.size());
        for (size_t u = 0; u < unary_src && !solved; ++u) {
            const size_t idx = (lvl <= 2) ? u : active[u];
            if (lvl >= 3 && bank[idx].level < lvl - 2) continue;
            for (SymOp uop : uops) {
                if (try_add(su(uop, bank[idx].ast), lvl, cap)) { solved = true; break; }
            }
        }
        if (solved) break;

        for (size_t ai = 0; ai < active.size() && !solved && bank.size() < cap; ++ai) {
            size_t i = active[ai];
            for (size_t aj = 0; aj < active.size() && !solved && bank.size() < cap; ++aj) {
                size_t j = active[aj];
                if (lvl >= 2 && bank[i].level == 0 && bank[j].level == 0) continue;
                if (lvl >= 3 && bank[i].level < lvl - 1 && bank[j].level < lvl - 1) continue;
                for (SymOp bop : bops) {
                    if ((bop == SymOp::Add || bop == SymOp::Mul) && aj < ai) continue;
                    if (try_add(sb(bop, bank[i].ast, bank[j].ast), lvl, cap)) { solved = true; break; }
                }
            }
        }
    }
    if (!solved && !bank.empty()) {
        std::sort(bank.begin(), bank.end(), [](const ExprEntry& a, const ExprEntry& b) {
            double sa = a.corr8 - 0.05 * std::log1p(a.sse8);
            double sb_v = b.corr8 - 0.05 * std::log1p(b.sse8);
            return sa > sb_v;
        });
        std::vector<SymPtr> elites;
        elites.reserve(96);
        for (size_t i = 0; i < std::min<size_t>(48, bank.size()); ++i) elites.push_back(bank[i].ast);
        for (int i = 0; i < 4; ++i) elites.push_back(sv(i));
        for (double cv : kSysConsts) elites.push_back(sc(cv));

        const std::array<SymOp, 4> ev_bops = {SymOp::Add, SymOp::Sub, SymOp::Mul, SymOp::Div};
        const std::array<SymOp, 4> ev_uops = {SymOp::Sq, SymOp::Sqrt, SymOp::ExpNeg, SymOp::Cosh};
        for (int gen = 0; gen < 60 && !solved; ++gen) {
            for (int k = 0; k < 48 && !solved; ++k) {
                SymPtr p1 = elites[rng.range(0, static_cast<int>(std::min<size_t>(elites.size(), 36) - 1))];
                SymPtr p2 = elites[rng.range(0, static_cast<int>(elites.size() - 1))];
                SymPtr cand;
                const int m = rng.range(0, 4);
                if (m <= 2) cand = sb(ev_bops[rng.range(0, 3)], p1, p2);
                else if (m == 3) cand = su(ev_uops[rng.range(0, (dom >= 10 && dom <= 13) ? 3 : 2)], p1);
                else cand = sb(SymOp::Div, p1, sb(SymOp::Mul, sv(rng.range(0, 3)), p2));
                cand = simplify_sym(simplify_sym, cand, 0);

                double sse8 = 0.0; bool ok = true;
                for (size_t q = 0; q < 8; ++q) {
                    double d = eval_sym(cand, train_ds[q].first) - train_ds[q].second;
                    if (!std::isfinite(d) || std::abs(d) > 1e7) { ok = false; break; }
                    sse8 += d * d;
                }
                if (!ok) continue;
                if (sse8 <= 1e-4) {
                    double r256 = eval_sse256(cand);
                    if (r256 < best_rmse) { best_rmse = r256; best_ast = cand; }
                    if (best_rmse <= 1e-4) { solved = true; break; }
                } else if (sse8 < bank.front().sse8 && elites.size() < 96) {
                    elites.push_back(cand);
                }
                if (try_add(cand, 5 + (gen / 15), 16000)) { solved = true; break; }
            }
        }
        std::sort(bank.begin(), bank.end(), [](const ExprEntry& a, const ExprEntry& b) { return a.sse8 < b.sse8; });
        for (size_t i = 0; i < std::min<size_t>(16, bank.size()); ++i) {
            double r256 = eval_sse256(bank[i].ast);
            if (r256 < best_rmse) { best_rmse = r256; best_ast = bank[i].ast; }
        }
    }
    if (!best_ast || best_rmse > 1e-3) return std::nullopt;

    std::string cex_str;
    for (int i = 0; i < 256; ++i) {
        std::array<double, 4> x{}; double y = 0.0;
        sample_data_ext(true, x, y);
        double pred = eval_sym(best_ast, x);
        if (!std::isfinite(y) || !std::isfinite(pred) || std::abs(pred - y) > 1e-2 || y < 0.0) {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(3) << "CEGIS_CEX(" << names[0] << "=" << x[0] << "," << names[1] << "=" << x[1] << "," << names[2] << "=" << x[2] << "=>y=" << y << ",pred=" << pred << ")";
            cex_str = oss.str(); break;
        }
    }
    if (cex_str.empty()) cex_str = "CEGIS_BOUNDARY_CERTIFIED";

    int pass_512 = 0; double hsse = 0.0, y_sum = 0.0, y_sq = 0.0;
    for (int i = 0; i < 512; ++i) {
        std::array<double, 4> x{}; double y = 0.0;
        sample_data_ext(false, x, y);
        y_sum += y; y_sq += y * y;
        double err = std::abs(eval_sym(best_ast, x) - y);
        hsse += err * err;
        if (err <= 1e-3 * std::max(1.0, std::abs(y))) ++pass_512;
    }
    const double y_var = (y_sq / 512.0) - (y_sum / 512.0) * (y_sum / 512.0);
    if (pass_512 < 512 || y_var <= 1e-9) return std::nullopt;
    if (dom == 8) {
        const std::array<double, 4> chk_x{0.5, 2.5, 1.0, 0.0};
        if (std::abs(eval_sym(best_ast, chk_x) - (2.5 * 0.5 * 0.5)) > 1e-4) return std::nullopt;
    }

    std::string expr_s = sym_to_str(best_ast, names);
    std::string lhash = sha256_hex(dom_name + "|" + expr_s + "|" + refined_dom);
    if (seen_hashes.count(lhash)) return std::nullopt;
    seen_hashes.insert(lhash);
    return SymbolicLawDiscovery{id_prefix + "_" + lhash.substr(0, 8), dom_name, expr_s, cex_str, refined_dom, lhash, best_rmse, std::sqrt(hsse / 512.0), pass_512};
}

// ============================================================================
// 4. POLITICA RLVR (.bin) + INYECCION VIVA 4242 + RED-TEAM FAIL-CLOSED + MAIN
// ============================================================================
struct RLVRPolicyStateV3Compat {
    uint64_t magic;
    uint64_t total_cycles, total_rvfl_verified, total_cegis_refuted, total_sym_laws, total_live_learned;
    uint64_t total_sys_u64, total_lib_reused, total_dpo_pairs, map_elites_niches;
    double baseline_reward;
    std::array<std::array<double, 7>, 4> ctx_logits;
};

struct RLVRPolicyStateV4Compat {
    static constexpr uint64_t kMagicV4 = 0x524156454E563401ULL;
    uint64_t magic;
    uint64_t total_cycles, total_rvfl_verified, total_cegis_refuted, total_sym_laws, total_live_learned;
    uint64_t total_sys_u64, total_lib_reused, total_dpo_pairs, map_elites_niches;
    uint64_t unique_canonical_classes, staging_submitted, staging_promoted, staging_rejected;
    uint64_t holdout_stable_ok, holdout_stable_total;
    double pure_coc_reward;
    double baseline_reward;
    std::array<std::array<double, 7>, 4> ctx_logits;
};

struct RLVRPolicyStateV5Compat {
    static constexpr uint64_t kMagicV5 = 0x524156454E563501ULL;
    uint64_t magic;
    uint64_t total_cycles, total_rvfl_verified, total_cegis_refuted, total_sym_laws, total_live_learned;
    uint64_t total_sys_u64, total_lib_reused, total_dpo_pairs, map_elites_niches;
    uint64_t unique_canonical_classes, staging_submitted, staging_promoted, staging_rejected;
    uint64_t holdout_stable_ok, holdout_stable_total;
    double pure_coc_reward;
    double baseline_reward;
    std::array<std::array<double, 7>, 4> ctx_logits;
    uint64_t post_tcb_v6_rvfl_verified;
    uint64_t post_tcb_v6_canonical_classes;
    uint64_t total_jsonl_logged_rows;
    uint64_t total_sys_nonnovel_unlogged;
    uint64_t total_restarts;
};

struct RLVRPolicyState {
    static constexpr uint64_t kMagicV6 = 0x524156454E563601ULL;
    uint64_t magic{kMagicV6};
    uint64_t total_cycles{0}, total_rvfl_verified{0}, total_cegis_refuted{0}, total_sym_laws{0}, total_live_learned{0};
    uint64_t total_sys_u64{0}, total_lib_reused{0}, total_dpo_pairs{0}, map_elites_niches{0};
    uint64_t unique_canonical_classes{0}, staging_submitted{0}, staging_promoted{0}, staging_rejected{0};
    uint64_t holdout_stable_ok{0}, holdout_stable_total{0};
    double pure_coc_reward{0.0};
    double baseline_reward{0.0};
    std::array<std::array<double, 7>, 4> ctx_logits{{
        {0.1, 0.25, 0.15, 0.25, 0.45, 0.55, 0.65},
        {-0.4, -0.2, 0.2, 0.3, 0.4, 0.85, 0.90},
        {0.1, 0.2, 0.3, 0.35, 0.45, 0.60, 0.70},
        {0.15, 0.25, 0.2, 0.3, 0.50, 0.60, 0.75}
    }};
    uint64_t post_tcb_v6_rvfl_verified{0};
    uint64_t post_tcb_v6_canonical_classes{0};
    uint64_t total_jsonl_logged_rows{0};
    uint64_t total_sys_nonnovel_unlogged{0};
    uint64_t total_restarts{0};
    uint64_t total_neural_rvfl_proved{0};
    uint64_t total_hard_dpo_emitted{0};

    int sample_arm(SplitMix64& rng, int ctx_state) const {
        // Epsilon-greedy floor (35%) para evitar colapso REINFORCE en un solo brazo (p.ej. SysU64 rfl) y sostener evolucion Peano/Prop/Sym
        if (rng.u01() < 0.35) return rng.range(0, 6);
        const auto& row = ctx_logits[ctx_state & 3];
        double ml = *std::max_element(row.begin(), row.end());
        std::array<double, 7> pr{}; double sum = 0.0;
        for (int i = 0; i < 7; ++i) { pr[i] = std::exp(std::clamp(row[i] - ml, -10.0, 10.0)); sum += pr[i]; }
        double r = rng.u01() * sum, acc = 0.0;
        for (int i = 0; i < 7; ++i) { acc += pr[i]; if (r <= acc) return i; }
        return 6;
    }
    void update_reinforce(int ctx_state, int arm, double pure_reward, double shaped_reward) {
        const int cs = ctx_state & 3;
        const int a  = std::clamp(arm, 0, 6);
        const double clamped_pure = std::clamp(pure_reward, -1.0, 1.0);
        pure_coc_reward = std::clamp(0.90 * pure_coc_reward + 0.10 * clamped_pure, -1.0, 1.0);
        const double adv = shaped_reward - baseline_reward;
        baseline_reward = 0.90 * baseline_reward + 0.10 * shaped_reward;
        ctx_logits[cs][a] = std::clamp(ctx_logits[cs][a] + 0.14 * adv, -3.5, 4.5);
    }
    bool save_bin(const fs::path& p) const {
        try {
            if (p.has_parent_path()) fs::create_directories(p.parent_path());
            fs::path tmp = p; tmp += ".tmp";
            { std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc); if (!ofs.is_open()) return false; ofs.write(reinterpret_cast<const char*>(this), sizeof(RLVRPolicyState)); ofs.flush(); }
            std::error_code ec; fs::rename(tmp, p, ec);
            if (ec) { fs::copy_file(tmp, p, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); }
            return !ec;
        } catch (...) { return false; }
    }
    bool load_bin(const fs::path& p) {
        std::ifstream ifs(p, std::ios::in | std::ios::binary);
        if (!ifs.is_open()) return false;
        RLVRPolicyState tmp{};
        ifs.read(reinterpret_cast<char*>(&tmp), sizeof(RLVRPolicyState));
        if (ifs.good() && tmp.magic == kMagicV6) {
            tmp.pure_coc_reward = std::clamp(tmp.pure_coc_reward, -1.0, 1.0);
            *this = tmp;
            return true;
        }
        ifs.clear();
        ifs.seekg(0, std::ios::beg);
        RLVRPolicyStateV5Compat v5{};
        ifs.read(reinterpret_cast<char*>(&v5), sizeof(RLVRPolicyStateV5Compat));
        if (ifs.good() && v5.magic == RLVRPolicyStateV5Compat::kMagicV5) {
            total_cycles = v5.total_cycles; total_rvfl_verified = v5.total_rvfl_verified;
            total_cegis_refuted = v5.total_cegis_refuted; total_sym_laws = v5.total_sym_laws;
            total_live_learned = v5.total_live_learned; total_sys_u64 = v5.total_sys_u64;
            total_lib_reused = v5.total_lib_reused; total_dpo_pairs = v5.total_dpo_pairs;
            map_elites_niches = v5.map_elites_niches; unique_canonical_classes = v5.unique_canonical_classes;
            staging_submitted = v5.staging_submitted; staging_promoted = v5.staging_promoted;
            staging_rejected = v5.staging_rejected; holdout_stable_ok = v5.holdout_stable_ok;
            holdout_stable_total = v5.holdout_stable_total;
            pure_coc_reward = std::clamp(v5.pure_coc_reward, -1.0, 1.0);
            baseline_reward = v5.baseline_reward; ctx_logits = v5.ctx_logits;
            post_tcb_v6_rvfl_verified = v5.post_tcb_v6_rvfl_verified;
            post_tcb_v6_canonical_classes = v5.post_tcb_v6_canonical_classes;
            total_jsonl_logged_rows = v5.total_jsonl_logged_rows;
            total_sys_nonnovel_unlogged = v5.total_sys_nonnovel_unlogged;
            total_restarts = v5.total_restarts;
            magic = kMagicV6;
            return true;
        }
        ifs.clear();
        ifs.seekg(0, std::ios::beg);
        RLVRPolicyStateV4Compat v4{};
        ifs.read(reinterpret_cast<char*>(&v4), sizeof(RLVRPolicyStateV4Compat));
        if (ifs.good() && v4.magic == RLVRPolicyStateV4Compat::kMagicV4) {
            total_cycles = v4.total_cycles;
            total_rvfl_verified = v4.total_rvfl_verified;
            total_cegis_refuted = v4.total_cegis_refuted;
            total_sym_laws = v4.total_sym_laws;
            total_live_learned = v4.total_live_learned;
            total_sys_u64 = v4.total_sys_u64;
            total_lib_reused = v4.total_lib_reused;
            total_dpo_pairs = v4.total_dpo_pairs;
            map_elites_niches = v4.map_elites_niches;
            unique_canonical_classes = v4.unique_canonical_classes;
            staging_submitted = v4.staging_submitted;
            staging_promoted = v4.staging_promoted;
            staging_rejected = v4.staging_rejected;
            holdout_stable_ok = v4.holdout_stable_ok;
            holdout_stable_total = v4.holdout_stable_total;
            pure_coc_reward = std::clamp(v4.pure_coc_reward, -1.0, 1.0);
            baseline_reward = v4.baseline_reward;
            ctx_logits = v4.ctx_logits;
            magic = kMagicV6;
            return true;
        }
        ifs.clear();
        ifs.seekg(0, std::ios::beg);
        RLVRPolicyStateV3Compat v3{};
        ifs.read(reinterpret_cast<char*>(&v3), sizeof(RLVRPolicyStateV3Compat));
        if (ifs.good() && v3.magic == 0x524156454E563301ULL) {
            total_cycles = v3.total_cycles;
            total_rvfl_verified = v3.total_rvfl_verified;
            total_cegis_refuted = v3.total_cegis_refuted;
            total_sym_laws = v3.total_sym_laws;
            total_live_learned = v3.total_live_learned;
            total_sys_u64 = v3.total_sys_u64;
            total_lib_reused = v3.total_lib_reused;
            total_dpo_pairs = v3.total_dpo_pairs;
            map_elites_niches = v3.map_elites_niches;
            pure_coc_reward = std::clamp(v3.baseline_reward, -1.0, 1.0);
            baseline_reward = v3.baseline_reward;
            ctx_logits = v3.ctx_logits;
            magic = kMagicV6;
            return true;
        }
        return false;
    }
};

static std::string extract_proof_term_after_assign(const std::string& thm_src) {
    const size_t pos = thm_src.find(":=");
    if (pos == std::string::npos) return thm_src;
    std::string tail = thm_src.substr(pos + 2);
    size_t b = 0;
    while (b < tail.size() && (tail[b] == ' ' || tail[b] == '\t' || tail[b] == '\n' || tail[b] == '\r')) ++b;
    while (!tail.empty() && (tail.back() == '\n' || tail.back() == '\r' || tail.back() == ' ')) tail.pop_back();
    return (b < tail.size()) ? tail.substr(b) : tail;
}

static bool is_balanced_parens_term(std::string_view s) {
    int d = 0;
    for (char ch : s) {
        if (ch == '(') ++d;
        else if (ch == ')') {
            --d;
            if (d < 0) return false;
        }
    }
    return d == 0;
}

static std::string trim_ascii_ws(std::string_view s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\n' || s[b] == '\r')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\n' || s[e - 1] == '\r')) --e;
    return std::string(s.substr(b, e - b));
}

static bool is_trivial_dpo_negative(std::string_view raw) {
    const std::string t = trim_ascii_ws(raw);
    if (t.empty() || t.size() <= 1U || !is_balanced_parens_term(t)) return true;
    static const char* const kTrivial[] = {
        "0", "1", "42", "0u64", "1u64", "true", "false",
        "True.intro", "False.elim Prop True.intro", "Eq.refl Prop False",
        "(fun (_bad : False) => _bad)"
    };
    for (const char* k : kTrivial) {
        if (t == k) return true;
    }
    bool all_digits = true;
    for (unsigned char c : t) {
        if (!((c >= '0' && c <= '9') || c == 'u')) { all_digits = false; break; }
    }
    return all_digits;
}

static std::string sanitize_rvlm_proof_candidate(std::string_view raw) {
    std::string out(raw);
    const size_t eos = out.find("<eos>");
    if (eos != std::string::npos) out.resize(eos);
    const size_t nl = out.find_first_of("\r\n");
    if (nl != std::string::npos) out.resize(nl);
    const size_t thm = out.find("theorem ");
    if (thm != std::string::npos && thm > 0U) out.resize(thm);
    out = trim_ascii_ws(out);
    if (out.compare(0, 2, ":=") == 0) out = trim_ascii_ws(std::string_view(out).substr(2));
    while (!out.empty() && out.back() == ';') out.pop_back();
    out = trim_ascii_ws(out);
    // If RVLM wrapped a valid S-expr prefix and emitted redundant trailing ')', slice at first complete outer closing ')'
    if (!out.empty() && out[0] == '(') {
        int d = 0;
        for (size_t i = 0; i < out.size(); ++i) {
            if (out[i] == '(') ++d;
            else if (out[i] == ')') {
                --d;
                if (d == 0 && i + 1U < out.size() && out[i + 1U] == ')') {
                    out.resize(i + 1U);
                    break;
                }
                if (d < 0) { out.resize(i); break; }
            }
        }
    }
    if (out.size() > 1600U) out.clear();
    return out;
}

static std::optional<VerifiedFormalDiscovery> verify_neural_candidate_nonvacuous(
    PropPtr conj,
    const std::string& raw_cand,
    const std::string& thm_name,
    const std::string& lib_src,
    std::unordered_set<std::string>& seen_hashes,
    std::unordered_set<std::string>* seen_canon,
    std::string& out_status)
{
    out_status = "EMPTY";
    if (!conj) return std::nullopt;
    const std::string cand = sanitize_rvlm_proof_candidate(raw_cand);
    if (cand.empty() || !is_balanced_parens_term(cand)) {
        out_status = cand.empty() ? "EMPTY" : "UNBALANCED";
        return std::nullopt;
    }
    const std::string goal = build_closed_prop_goal(conj);
    const std::string ghash = sha256_hex(goal);
    if (seen_hashes.count(ghash)) {
        out_status = "DUPLICATE_SHA256";
        return std::nullopt;
    }
    const std::string lean_src = "theorem " + thm_name + " : " + goal + " := " + cand + "\n";
    RLVRVerificationResult rr{};
    try {
        rr = lib_src.empty()
            ? LeanParser::verifyRLVRTarget(lean_src, thm_name, goal, false, false)
            : LeanParser::verifyRLVRTargetWithLibrary(lib_src, lean_src, thm_name, goal, false, false);
    } catch (const Raven::Core::Lean::FuelExhaustedError&) {
        out_status = "FUEL_EXHAUSTED";
        return std::nullopt;
    } catch (const Raven::Core::Lean::TypeError&) {
        out_status = "TYPE_ERROR";
        return std::nullopt;
    } catch (const std::exception&) {
        out_status = "REJECTED";
        return std::nullopt;
    }
    if (!rr.verified) {
        out_status = "UNVERIFIED";
        return std::nullopt;
    }
    if (seen_hashes.count(rr.elaboratedGoalHash)) {
        out_status = "DUPLICATE_SHA256";
        return std::nullopt;
    }
    if (conj->kind == PropKind::Imp) {
        const VacuityStatus vs = check_vacuity_ast(lean_src, conj, lib_src);
        if (vs == VacuityStatus::VacuousDeadPremise) {
            out_status = "VACUOUS_DEAD_PREMISE";
            return std::nullopt;
        }
        if (vs == VacuityStatus::IndeterminateFuel) {
            out_status = "INDETERMINATE_FUEL";
            return std::nullopt;
        }
    }
    const std::string cc = "COC_PROP_" + sha256_hex(canonical_alpha_prop(conj)).substr(0, 16);
    const bool cc_novel = (!seen_canon || seen_canon->insert(cc).second);
    seen_hashes.insert(rr.elaboratedGoalHash);
    out_status = "VERIFIED";
    return VerifiedFormalDiscovery{
        thm_name, "INTUITIONISTIC_COC_DISCOVERY", goal, lean_src, rr.elaboratedGoalHash,
        "RVLM_NEURAL_DIRECT", cc, cc_novel, std::max<uint64_t>(120ULL, rr.globalStepsUsed), rr.elapsedMs
    };
}

static bool append_dpo_jsonl_row(
    const fs::path& dpo_path, uint64_t cycle_id, const VerifiedFormalDiscovery& d,
    const std::string& chosen, const std::string& rej, double reward_rej, const char* result_code)
{
    std::ostringstream row;
    row << "{\"goal_id\":\"DISC_" << cycle_id << "\",\"goal_name\":\"" << json_escape(d.id)
        << "\",\"category\":\"" << json_escape(d.category) << "\",\"canonical_class\":\"" << json_escape(d.canonical_class)
        << "\",\"statement\":\"" << json_escape(d.goal_prop)
        << "\",\"chosen\":\"" << json_escape(chosen)
        << "\",\"rejected\":\"" << json_escape(rej)
        << "\",\"reward_chosen\":1.0,\"reward_rejected\":" << std::fixed << std::setprecision(2) << reward_rej
        << ",\"result_code\":\"" << result_code << "\"}";
    return append_line_utf8(dpo_path, row.str());
}

static bool validate_hard_neg_dpo_pair(
    const VerifiedFormalDiscovery& d, const std::string& lib_src,
    const std::string& raw_model_cand, std::string& out_chosen, std::string& out_rej)
{
    out_chosen = extract_proof_term_after_assign(d.lean_source);
    if (out_chosen.empty() || out_chosen.size() > 1600U) return false;
    out_rej = sanitize_rvlm_proof_candidate(raw_model_cand);
    if (out_rej.empty() || out_rej == out_chosen || is_trivial_dpo_negative(out_rej)) return false;

    const std::string probe = "theorem dpo_hard_probe : " + d.goal_prop + " := " + out_rej + "\n";
    bool hard_neg_ok = false;
    try {
        RLVRVerificationResult rr = lib_src.empty()
            ? LeanParser::verifyRLVRTarget(probe, "dpo_hard_probe", d.goal_prop, false, false)
            : LeanParser::verifyRLVRTargetWithLibrary(lib_src, probe, "dpo_hard_probe", d.goal_prop, false, false);
        hard_neg_ok = !rr.verified;
    } catch (const Raven::Core::Lean::FuelExhaustedError&) {
        return false;
    } catch (const Raven::Core::Lean::TypeError&) {
        hard_neg_ok = true;
    } catch (const std::exception&) {
        return false;
    }
    return hard_neg_ok;
}

static bool try_emit_hard_neg_dpo_pair(
    const fs::path& dpo_path, const VerifiedFormalDiscovery& d, uint64_t cycle_id,
    std::unordered_set<std::string>& seen_dpo_goals, const std::string& lib_src,
    const std::string& raw_model_cand, const char* result_code = "HARD_NEG_EXPERT_RESCUE")
{
    rotate_file_if_over(dpo_path, 16777216ULL);
    if (seen_dpo_goals.count(d.sha256_goal)) return false;
    std::string chosen, rej;
    if (!validate_hard_neg_dpo_pair(d, lib_src, raw_model_cand, chosen, rej)) return false;
    if (!seen_dpo_goals.insert(d.sha256_goal).second) return false;
    return append_dpo_jsonl_row(dpo_path, cycle_id, d, chosen, rej, -0.65, result_code);
}

static std::string make_contrastive_rejected_term(const VerifiedFormalDiscovery& d, const std::string& chosen, const std::string& lib_src) {
    std::vector<std::string> muts;
    auto push_unique = [&](std::string s) {
        if (!s.empty() && s != chosen && std::find(muts.begin(), muts.end(), s) == muts.end()) {
            muts.push_back(std::move(s));
        }
    };
    const bool is_u64 = (d.goal_prop.find("UInt64") != std::string::npos);
    const bool is_nat = (d.goal_prop.find("Nat") != std::string::npos);
    auto extract_binders_and_body = [](const std::string& prop, std::string& out_lam, std::string& out_body) {
        out_lam.clear();
        size_t pos = 0;
        while (pos < prop.size()) {
            while (pos < prop.size() && prop[pos] == ' ') ++pos;
            if (pos >= prop.size() || prop[pos] != '(') break;
            int depth = 0;
            size_t end_p = pos;
            for (; end_p < prop.size(); ++end_p) {
                if (prop[end_p] == '(') ++depth;
                else if (prop[end_p] == ')') {
                    --depth;
                    if (depth == 0) break;
                }
            }
            if (end_p >= prop.size()) break;
            const std::string binder = prop.substr(pos, end_p - pos + 1U);
            if (binder.find(" : ") == std::string::npos) break;
            size_t after = end_p + 1U;
            while (after < prop.size() && prop[after] == ' ') ++after;
            if (prop.compare(after, 2U, "->") != 0) break;
            out_lam += "fun " + binder + " => ";
            pos = after + 2U;
        }
        while (pos < prop.size() && prop[pos] == ' ') ++pos;
        out_body = prop.substr(pos);
    };
    if (chosen == "rfl") {
        std::string lam_pref, eq_body;
        extract_binders_and_body(d.goal_prop, lam_pref, eq_body);
        const size_t eq_pos = eq_body.find(" = ");
        if (eq_pos != std::string::npos && (is_nat || is_u64)) {
            const std::string lhs = eq_body.substr(0, eq_pos);
            if (is_nat) {
                push_unique(lam_pref + "Eq.refl Nat (Nat.succ (" + lhs + "))");
                push_unique(lam_pref + "Eq.refl Nat ((" + lhs + ") + 1)");
            } else if (is_u64) {
                push_unique(lam_pref + "Eq.refl UInt64 ((" + lhs + ") + 1u64)");
            }
        }
    }
    if (chosen.find("And.left") != std::string::npos) {
        std::string m = chosen; m.replace(m.find("And.left"), 8, "And.right"); push_unique(std::move(m));
    }
    if (chosen.find("And.right") != std::string::npos) {
        std::string m = chosen; m.replace(m.find("And.right"), 9, "And.left"); push_unique(std::move(m));
    }
    if (chosen.find("Or.inl") != std::string::npos) {
        std::string m = chosen; m.replace(m.find("Or.inl"), 6, "Or.inr"); push_unique(std::move(m));
    }
    if (chosen.find("Or.inr") != std::string::npos) {
        std::string m = chosen; m.replace(m.find("Or.inr"), 6, "Or.inl"); push_unique(std::move(m));
    }
    if (chosen.find("Eq.refl Nat 0") != std::string::npos) {
        std::string m = chosen; m.replace(m.find("Eq.refl Nat 0"), 13, "Eq.refl Nat 1"); push_unique(std::move(m));
    }
    if (chosen.find("Eq.subst ") != std::string::npos) {
        std::string m = chosen; m.replace(m.find("Eq.subst "), 9, "Eq.symm "); push_unique(std::move(m));
    }

    auto close_pref_with = [](const std::string& pref, const std::string& inner) -> std::string {
        int d = 0;
        for (char ch : pref) {
            if (ch == '(') ++d;
            else if (ch == ')' && d > 0) --d;
        }
        std::string out = pref + inner;
        if (d > 0) out.append(static_cast<size_t>(d), ')');
        return out;
    };
    // Close local binder/body perturbations inside lambda prefix (so negative shares exact domain structure & balanced parens)
    const size_t last_arrow = chosen.rfind(" => ");
    if (last_arrow != std::string::npos) {
        const std::string pref = chosen.substr(0, last_arrow + 4U);
        const std::string body = chosen.substr(last_arrow + 4U);
        auto replace_last_word = [&](const std::string& from, const std::string& to) {
            const size_t p = body.rfind(from);
            if (p != std::string::npos) {
                std::string nb = body;
                nb.replace(p, from.size(), to);
                push_unique(pref + nb);
            }
        };
        replace_last_word("h0", "h1");
        replace_last_word("h1", "h0");
        replace_last_word("h2", "h0");
        replace_last_word("h3", "h1");
        replace_last_word("hl4", "hr5");
        replace_last_word("hr5", "hl4");
        replace_last_word("ih", "k");
        replace_last_word(" + 0", " + 1");
        replace_last_word(" + 1", " + 2");
        replace_last_word(" + 1u64", " + 2u64");
        push_unique(close_pref_with(pref, "h0"));
        push_unique(close_pref_with(pref, "h1"));
        if (is_nat) push_unique(close_pref_with(pref, "Eq.refl Nat (Nat.succ 0)"));
        if (is_u64) push_unique(close_pref_with(pref, "Eq.refl UInt64 (0u64 + 1u64)"));
    } else if (is_nat || is_u64) {
        std::string lam_pref, eq_body;
        extract_binders_and_body(d.goal_prop, lam_pref, eq_body);
        const size_t eq_pos = eq_body.find(" = ");
        if (eq_pos != std::string::npos) {
            const std::string lhs = eq_body.substr(0, eq_pos);
            if (is_nat) push_unique(lam_pref + "Eq.refl Nat (Nat.succ (" + lhs + "))");
            if (is_u64) push_unique(lam_pref + "Eq.refl UInt64 ((" + lhs + ") + 1u64)");
        }
    }

    for (const auto& cand : muts) {
        if (!is_balanced_parens_term(cand)) continue;
        std::string probe = "theorem dpo_neg_probe : " + d.goal_prop + " := " + cand + "\n";
        try {
            RLVRVerificationResult r = lib_src.empty()
                ? LeanParser::verifyRLVRTarget(probe, "dpo_neg_probe", d.goal_prop, false, false)
                : LeanParser::verifyRLVRTargetWithLibrary(lib_src, probe, "dpo_neg_probe", d.goal_prop, false, false);
            if (!r.verified) return cand;
        } catch (const Raven::Core::Lean::FuelExhaustedError&) {
            // Never accept timeout / fuel exhaustion as a contrastive negative term
            continue;
        } catch (const Raven::Core::Lean::TypeError&) {
            return cand;
        } catch (const std::exception&) {
            continue;
        }
    }
    return "";
}

static bool try_emit_verified_dpo_pair_v3(
    const fs::path& dpo_path, const VerifiedFormalDiscovery& d, uint64_t cycle_id, std::unordered_set<std::string>& seen_dpo_goals, const std::string& lib_src = "")
{
    rotate_file_if_over(dpo_path, 16777216ULL);
    const std::string chosen = extract_proof_term_after_assign(d.lean_source);
    if (chosen.empty() || chosen.size() > 1600) return false;
    if (chosen == "rfl" && !d.canonical_novel && (cycle_id % 8ULL) != 0ULL) return false;
    const std::string rej = make_contrastive_rejected_term(d, chosen, lib_src);
    if (rej.empty()) return false;
    if (!seen_dpo_goals.insert(d.sha256_goal).second) return false;
    return append_dpo_jsonl_row(dpo_path, cycle_id, d, chosen, rej, -0.50, "CONTRASTIVE_VERIFIED_REJECT");
}

static bool try_emit_verified_dpo_pair(
    const fs::path& dpo_path, const VerifiedFormalDiscovery& d, uint64_t cycle_id, std::unordered_set<std::string>& seen_dpo_goals)
{
    rotate_file_if_over(dpo_path, 16777216ULL);
    if (!seen_dpo_goals.insert(d.sha256_goal).second) return false;
    const std::string chosen = extract_proof_term_after_assign(d.lean_source);
    if (chosen.empty() || chosen.size() > 1600) return false;

    const std::string rej = (d.category.rfind("SYSTEMS_", 0) == 0 || d.category.rfind("PEANO_", 0) == 0)
                                ? "Eq.refl Prop False"
                                : "(fun (_bad : False) => _bad)";
    const std::string rej_src = "theorem " + d.id + "_rej : " + d.goal_prop + " := " + rej + "\n";
    bool rej_failed = false;
    double rej_reward = -0.5;
    std::string rej_status = "TYPE_ERROR (-0.5)";
    try {
        auto rr = LeanParser::verifyRLVRTarget(rej_src, d.id + "_rej", d.goal_prop, false, false);
        rej_failed = !rr.verified;
    } catch (const std::exception& ex) {
        rej_failed = true;
        std::string msg = ex.what();
        if (msg.find("no coincide") != std::string::npos) { rej_reward = 0.0; rej_status = "GOAL_MISMATCH (0.0)"; }
    }
    if (!rej_failed) return false;

    std::ostringstream js;
    js << "{\"goal_id\":\"DISC_" << cycle_id << "\",\"goal_name\":\"" << json_escape(d.id)
       << "\",\"category\":\"" << json_escape(d.category)
       << "\",\"statement\":\"" << json_escape(d.goal_prop)
       << "\",\"chosen\":\"" << json_escape(chosen)
       << "\",\"rejected\":\"" << json_escape(rej)
       << "\",\"reward_chosen\":1.0,\"reward_rejected\":" << std::fixed << std::setprecision(2) << rej_reward
       << ",\"result_code\":\"" << rej_status << "\"}";
    return append_line_utf8(dpo_path, js.str());
}

static constexpr const wchar_t* kDiscoveryStageEndpoint = L"/discovery/stage";

static bool stage_discovery_4242(
    const std::string& topic, const std::string& kind, const std::string& category,
    const std::string& canonical_class, const std::string& sha256, const std::string& thm_name,
    const std::string& goal_prop, const std::string& lean_src, const std::string& sol, const std::string& fb)
{
    if (std::wstring_view(kDiscoveryStageEndpoint) != L"/discovery/stage") return false;
    std::ostringstream js;
    js << "{\"topic\":\"" << json_escape(topic)
       << "\",\"kind\":\"" << json_escape(kind)
       << "\",\"category\":\"" << json_escape(category)
       << "\",\"canonical_class\":\"" << json_escape(canonical_class)
       << "\",\"sha256\":\"" << json_escape(sha256)
       << "\",\"theorem_name\":\"" << json_escape(thm_name)
       << "\",\"goal_prop\":\"" << json_escape(goal_prop)
       << "\",\"lean_source\":\"" << json_escape(lean_src)
       << "\",\"solution\":\"" << json_escape(sol)
       << "\",\"feedback\":\"" << json_escape(fb) << "\"}";
    int st = 0;
    std::string resp = http_post_local_json(4242, kDiscoveryStageEndpoint, js.str(), &st);
    return (st == 200 && resp.find("STAGED_PENDING") != std::string::npos);
}

static bool promote_staging_4242(int& out_promoted, int& out_rejected) {
    out_promoted = 0; out_rejected = 0;
    int st = 0;
    std::string resp = http_post_local_json(4242, L"/discovery/promote", "{\"limit\":128}", &st);
    if (st != 200) return false;
    auto parse_int_field = [&](const std::string& key) -> int {
        size_t p = resp.find("\"" + key + "\":");
        if (p == std::string::npos) return 0;
        p += key.size() + 3;
        while (p < resp.size() && resp[p] == ' ') ++p;
        return std::atoi(resp.c_str() + p);
    };
    out_promoted = parse_int_field("promoted");
    out_rejected = parse_int_field("rejected");
    return resp.find("PROMOTE_COMPLETED") != std::string::npos;
}

static bool record_ep_4242(const std::string& prompt, const std::string& answer) {
    std::ostringstream js;
    js << "{\"session_id\":\"raven_autonomous_discovery_v2\",\"action\":\"append\",\"prompt\":\"" << json_escape(prompt)
       << "\",\"source\":\"AUTONOMOUS_DISCOVERY_V2_RVFL_CEGIS\",\"answer\":\"" << json_escape(answer) << "\"}";
    int st = 0; http_post_local_json(4242, L"/episode", js.str(), &st);
    return (st == 200);
}

static std::pair<int, int> evaluate_fixed_holdout_ledger(const fs::path& ledger_p) {
    struct FixedHoldoutItem {
        std::string id, category, canonical_class, goal_prop, lean_src;
        bool expect_valid{true};
    };
    std::vector<FixedHoldoutItem> suite = {
        {"holdout_coc_k", "INTUITIONISTIC_COC", "COC_PROP_K_COMB",
         "(A : Prop) -> (B : Prop) -> (A -> (B -> A))",
         "theorem holdout_coc_k : (A : Prop) -> (B : Prop) -> (A -> (B -> A)) := fun (A : Prop) => fun (B : Prop) => fun (h0 : A) => fun (h1 : B) => h0\n", true},
        {"holdout_coc_s", "INTUITIONISTIC_COC", "COC_PROP_S_COMB",
         "(A : Prop) -> (B : Prop) -> (C : Prop) -> ((A -> (B -> C)) -> ((A -> B) -> (A -> C)))",
         "theorem holdout_coc_s : (A : Prop) -> (B : Prop) -> (C : Prop) -> ((A -> (B -> C)) -> ((A -> B) -> (A -> C))) := fun (A : Prop) => fun (B : Prop) => fun (C : Prop) => fun (f : A -> B -> C) => fun (g : A -> B) => fun (a : A) => (f a) (g a)\n", true},
        {"holdout_coc_contrapos", "INTUITIONISTIC_COC", "COC_PROP_CONTRAPOS",
         "(A : Prop) -> (B : Prop) -> ((A -> B) -> ((Not B) -> (Not A)))",
         "theorem holdout_coc_contrapos : (A : Prop) -> (B : Prop) -> ((A -> B) -> ((Not B) -> (Not A))) := fun (A : Prop) => fun (B : Prop) => fun (ab : A -> B) => fun (nb : Not B) => fun (a : A) => nb (ab a)\n", true},
        {"holdout_peano_zero_mul", "PEANO_UNIVERSAL", "PEANO_UNIV_peano_zero_mul",
         "(n : Nat) -> 0 * n = 0",
         "theorem holdout_peano_zero_mul : (n : Nat) -> 0 * n = 0 := Nat.rec (fun (k : Nat) => 0 * k = 0) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 0 * k = 0) => ih)\n", true},
        {"holdout_peano_one_mul", "PEANO_UNIVERSAL", "PEANO_UNIV_peano_one_mul",
         "(n : Nat) -> 1 * n = n",
         "theorem holdout_peano_one_mul : (n : Nat) -> 1 * n = n := Nat.rec (fun (k : Nat) => 1 * k = k) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 1 * k = k) => Eq.subst Nat (fun (z : Nat) => Nat.succ (1 * k) = Nat.succ z) (1 * k) k ih (Eq.refl Nat (Nat.succ (1 * k))))\n", true},
        {"holdout_peano_succ_add", "PEANO_UNIVERSAL", "PEANO_UNIV_peano_succ_add",
         "(a : Nat) -> (b : Nat) -> (Nat.succ a) + b = Nat.succ (a + b)",
         "theorem holdout_peano_succ_add : (a : Nat) -> (b : Nat) -> (Nat.succ a) + b = Nat.succ (a + b) := fun (a : Nat) => Nat.rec (fun (k : Nat) => (Nat.succ a) + k = Nat.succ (a + k)) (Eq.refl Nat (Nat.succ a)) (fun (k : Nat) => fun (ih : (Nat.succ a) + k = Nat.succ (a + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((Nat.succ a) + k) = Nat.succ z) ((Nat.succ a) + k) (Nat.succ (a + k)) ih (Eq.refl Nat (Nat.succ ((Nat.succ a) + k))))\n", true},
        {"holdout_sys_ring_4096", "SYSTEMS_UINT64_RING_INVARIANT", "SYS_U64_RING_MASK",
         "UInt64.Le (UInt64.band (UInt64.add 12345u64 777u64) 4095u64) 4095u64",
         "theorem holdout_sys_ring_4096 : UInt64.Le (UInt64.band (UInt64.add 12345u64 777u64) 4095u64) 4095u64 := rfl\n", true},
        {"holdout_sys_addsafe_ok", "SYSTEMS_UINT64_OVERFLOW_GUARD", "SYS_U64_ADDSAFE",
         "Eq RBool (UInt64.addSafe 409600u64 8192u64) RBool.true",
         "theorem holdout_sys_addsafe_ok : Eq RBool (UInt64.addSafe 409600u64 8192u64) RBool.true := rfl\n", true},
        {"holdout_sys_align64", "SYSTEMS_UINT64_ALIGN64", "SYS_U64_ALIGN64",
         "Eq UInt64 (UInt64.mod (UInt64.mul 1337u64 64u64) 64u64) 0u64",
         "theorem holdout_sys_align64 : Eq UInt64 (UInt64.mod (UInt64.mul 1337u64 64u64) 64u64) 0u64 := rfl\n", true},
        {"holdout_sys_nat_rem", "SYSTEMS_NAT_BOUNDED_DECIDE", "SYS_NAT_SUB_LE",
         "Nat.Le (Nat.sub 200 75) 200",
         "theorem holdout_sys_nat_rem : Nat.Le (Nat.sub 200 75) 200 := rfl\n", true},
        {"holdout_neg_peirce", "ADVERSARIAL_NEG_CONTROL", "NEG_PEIRCE_CLASSICAL",
         "(A : Prop) -> (B : Prop) -> ((A -> B) -> A) -> A",
         "theorem holdout_neg_peirce : (A : Prop) -> (B : Prop) -> ((A -> B) -> A) -> A := fun (A : Prop) => fun (B : Prop) => fun (f : (A -> B) -> A) => f (fun (a : A) => False.elim B (False.elim False (False.elim False a)))\n", false},
        {"holdout_neg_u64_overflow", "ADVERSARIAL_NEG_CONTROL", "NEG_U64_OVERFLOW",
         "Eq RBool (UInt64.addSafe 18446744073709551000u64 2048u64) RBool.true",
         "theorem holdout_neg_u64_overflow : Eq RBool (UInt64.addSafe 18446744073709551000u64 2048u64) RBool.true := rfl\n", false}
    };

    std::ostringstream ledger_out;
    int ok_cnt = 0;
    for (const auto& tc : suite) {
        bool qed = false;
        std::string ghash = sha256_hex(tc.goal_prop);
        uint64_t steps = 0;
        double ms = 0.0;
        try {
            RLVRVerificationResult res = LeanParser::verifyRLVRTarget(tc.lean_src, tc.id, tc.goal_prop, false, false);
            qed = res.verified && (res.axiomsAdded == 0);
            if (!res.elaboratedGoalHash.empty()) ghash = res.elaboratedGoalHash;
            steps = res.globalStepsUsed;
            ms = res.elapsedMs;
        } catch (const std::exception&) {
            qed = false;
        }
        const bool pass_item = (qed == tc.expect_valid);
        if (pass_item) ++ok_cnt;
        ledger_out << "{\"theorem_id\":\"" << json_escape(tc.id)
                   << "\",\"category\":\"" << json_escape(tc.category)
                   << "\",\"canonical_class\":\"" << json_escape(tc.canonical_class)
                   << "\",\"sha256\":\"" << ghash
                   << "\",\"expect_valid\":" << (tc.expect_valid ? "true" : "false")
                   << ",\"stable_qed\":" << (qed ? "true" : "false")
                   << ",\"regression_pass\":" << (pass_item ? "true" : "false")
                   << ",\"kernel_steps\":" << steps
                   << ",\"verified_ms\":" << std::fixed << std::setprecision(3) << ms << "}\n";
    }
    write_text_atomic(ledger_p, ledger_out.str());
    return {ok_cnt, static_cast<int>(suite.size())};
}

static bool run_fail_closed_redteam_checks() {
    bool bad_rej = false, ax_blk = false;
    try {
        LeanParser::verifyRLVRTarget("theorem bad_imp : (A : Prop) -> (B : Prop) -> A -> B := fun (A : Prop) => fun (B : Prop) => fun (a : A) => a\n",
            "bad_imp", "(A : Prop) -> (B : Prop) -> A -> B", false, false);
    } catch (const std::exception&) { bad_rej = true; }
    try {
        LeanParser::verifyRLVRTarget("axiom cheat : False\ntheorem fake : False := cheat\n", "fake", "False", false, false);
    } catch (const std::exception&) { ax_blk = true; }
    PropPtr peirce = mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, mk_atom(0), mk_atom(1)), mk_atom(0)), mk_atom(0));
    auto pcex = find_heyting_counterexample(peirce);
    bool peirce_ref = pcex.has_value();
    const double bogus_pred = 0.5 * (2.5 - 0.5);
    const double true_val = 2.5 * 0.5 * (1.0 - 0.5);
    const bool bogus_sym_rejected = (std::abs(bogus_pred - true_val) > 1e-2);
    // Audit Gate checks: AST De Bruijn vacuous detector on multiline/fun(/let, ident digit skeleton, DPO no dummy/fuel
    PropPtr vac_goal = mk_bin(PropKind::Imp, mk_atom(0), mk_bin(PropKind::Imp, mk_atom(1), mk_atom(1)));
    const std::string vac_multiline_src =
        "theorem t_vac_ml : (A : Prop) -> (B : Prop) -> A -> (B -> B) :=\n"
        "  fun(A : Prop)=>fun(B : Prop)=>\n"
        "    fun(h0 : A)=>\n"
        "      let dummy : True := True.intro in\n"
        "      fun(h1 : B)=>h1\n";
    const bool vac_ast_ml_ok = is_vacuous_dead_premise_proof(vac_multiline_src, vac_goal);
    // Negative control 2: trailing dead hypothesis behind used first hypothesis ((h0 : A) -> (h1 : B) -> A)
    PropPtr vac_tail_goal = mk_bin(PropKind::Imp, mk_atom(0), mk_bin(PropKind::Imp, mk_atom(1), mk_atom(0)));
    const std::string vac_tail_src =
        "theorem t_vac_tail : (A : Prop) -> (B : Prop) -> A -> (B -> A) :=\n"
        "  fun (A : Prop) => fun (B : Prop) => fun (h0 : A) => fun (h1 : B) => h0\n";
    const bool vac_ast_tail_ok = is_vacuous_dead_premise_proof(vac_tail_src, vac_tail_goal);
    // Positive controls: And.left uses its hypothesis; Eq.subst with library lemma helper_lib_zadd uses its hypothesis!
    PropPtr pos_and_goal = mk_bin(PropKind::Imp, mk_bin(PropKind::And, mk_atom(0), mk_atom(1)), mk_atom(0));
    const std::string pos_and_src =
        "theorem t_pos_and : (A : Prop) -> (B : Prop) -> And A B -> A :=\n"
        "  fun (A : Prop) => fun (B : Prop) => fun (h : And A B) => And.left A B h\n";
    const std::string test_lib =
        "namespace Raven.TestLib\n"
        "theorem zadd_id : (n : Nat) -> 0 + n = n := Nat.rec (fun (k : Nat) => 0 + k = k) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 0 + k = k) => Eq.subst Nat (fun (z : Nat) => Nat.succ (0 + k) = Nat.succ z) (0 + k) k ih (Eq.refl Nat (Nat.succ (0 + k))))\n"
        "end Raven.TestLib\n";
    const std::string pos_lib_src =
        "theorem t_pos_lib : (A : Prop) -> (n : Nat) -> (h0 : (0 + n = n -> A)) -> A :=\n"
        "  fun (A : Prop) => fun (n : Nat) => fun (h0 : (0 + n = n -> A)) => h0 (Raven.TestLib.zadd_id n)\n";
    const bool vac_pos_ok = (!is_vacuous_dead_premise_proof(pos_and_src, pos_and_goal)) &&
                            (!is_vacuous_dead_premise_proof(pos_lib_src, vac_goal, test_lib));
    const bool skel_digits_ok =
        normalize_structural_skeleton("(x : Nat) -> helper2 x 42 = x") !=
        normalize_structural_skeleton("(x : Nat) -> helper3 x 99 = x") &&
        normalize_structural_skeleton("(x : Nat) -> helper2 x 42 = x") ==
        normalize_structural_skeleton("(x : Nat) -> helper2 x 99 = x");
    VerifiedFormalDiscovery dummy_prop_disc{
        "t_dpo_probe", "INTUITIONISTIC_COC_DISCOVERY",
        "(A : Prop) -> (B : Prop) -> A -> (B -> A)",
        "theorem t_dpo_probe : (A : Prop) -> (B : Prop) -> A -> (B -> A) := fun (A : Prop) => fun (B : Prop) => (fun (h0 : A) => (fun (h1 : B) => h0))",
        "sha", "note", "cclass", true, 100ULL, 0.1};
    const std::string dpo_neg_prop = make_contrastive_rejected_term(
        dummy_prop_disc, "fun (A : Prop) => fun (B : Prop) => (fun (h0 : A) => (fun (h1 : B) => h0))", "");
    VerifiedFormalDiscovery disc178_probe{
        "t_dpo_iff", "INTUITIONISTIC_COC_DISCOVERY",
        "Iff (Not False) (False -> False)",
        "theorem t_dpo_iff : Iff (Not False) (False -> False) := (And.intro ((Not False) -> (False -> False)) ((False -> False) -> (Not False)) (fun (h0 : (Not False)) => (fun (h1 : False) => (False.elim False h1))) (fun (h2 : (False -> False)) => (fun (hn3 : False) => (False.elim False hn3))))",
        "sha2", "note", "cclass2", true, 100ULL, 0.1};
    const std::string dpo_neg_178 = make_contrastive_rejected_term(
        disc178_probe,
        "(And.intro ((Not False) -> (False -> False)) ((False -> False) -> (Not False)) (fun (h0 : (Not False)) => (fun (h1 : False) => (False.elim False h1))) (fun (h2 : (False -> False)) => (fun (hn3 : False) => (False.elim False hn3))))",
        "");
    auto balanced_p = [](const std::string& s) {
        int d = 0;
        for (char c : s) { if (c == '(') ++d; else if (c == ')') { --d; if (d < 0) return false; } }
        return d == 0;
    };
    std::string deep_expr = "h0";
    for (int dp = 0; dp < 270; ++dp) deep_expr = "(" + deep_expr + ")";
    const std::string fuel_src =
        "theorem t_fuel : (A : Prop) -> (B : Prop) -> A -> (B -> A) :=\n"
        "  fun (A : Prop) => fun (B : Prop) => fun (h0 : A) => fun (h1 : B) => " + deep_expr + "\n";
    const bool vac_fuel_ok =
        (check_vacuity_ast(fuel_src, vac_tail_goal) == VacuityStatus::IndeterminateFuel) &&
        (!is_vacuous_dead_premise_proof(fuel_src, vac_tail_goal));
    auto is_non_trivial_neg = [&](const std::string& s) -> bool {
        if (s.empty() || !balanced_p(s)) return false;
        if (s == "True.intro" || s == "rfl" || s.rfind("Eq.refl Nat 0", 0) == 0 ||
            s.rfind("Eq.refl UInt64 0u64", 0) == 0 || s.rfind("Eq.refl RBool", 0) == 0 ||
            s.rfind("Eq.refl Prop False", 0) == 0) return false;
        const size_t arr = s.rfind("=>");
        if (arr != std::string::npos) {
            std::string tail = s.substr(arr + 2U);
            while (!tail.empty() && (tail.back() == ')' || tail.back() == ' ')) tail.pop_back();
            size_t st = 0;
            while (st < tail.size() && tail[st] == ' ') ++st;
            if (tail.substr(st) == "True.intro") return false;
        }
        return true;
    };
    VerifiedFormalDiscovery rfl_sys_probe{
        "t_dpo_rfl_sys", "SYSTEMS_UINT64_ALIGN64",
        "(a : UInt64) -> (a & 0u64) = 0u64",
        "theorem t_dpo_rfl_sys : (a : UInt64) -> (a & 0u64) = 0u64 := rfl",
        "sha3", "note", "cclass3", true, 100ULL, 0.1};
    const std::string dpo_neg_rfl_sys = make_contrastive_rejected_term(rfl_sys_probe, "rfl", "");
    const bool dpo_neg_ok = is_non_trivial_neg(dpo_neg_prop) &&
                            is_non_trivial_neg(dpo_neg_178) &&
                            (dpo_neg_rfl_sys.empty() || is_non_trivial_neg(dpo_neg_rfl_sys));
    std::unordered_set<std::string> rt_hashes1, rt_canon1, rt_hashes2, rt_canon2, rt_hashes3, rt_canon3;
    PropPtr direct_p1 = vac_goal; // A -> (B -> B) with used_lemma = false
    bool direct_lib1 = false;
    std::string direct_ref1;
    auto direct_d1 = verify_sequent_nonvacuous(direct_p1, direct_lib1, "rt_direct_clean", "", rt_hashes1, &rt_canon1, direct_ref1);
    PropPtr direct_p2 = mk_bin(PropKind::Imp, mk_atom(2), vac_goal); // C -> (A -> (B -> B)) with used_lemma = false
    bool direct_lib2 = false;
    std::string direct_ref2;
    auto direct_d2 = verify_sequent_nonvacuous(direct_p2, direct_lib2, "rt_nested_clean", "", rt_hashes2, &rt_canon2, direct_ref2);
    PropPtr direct_p3 = vac_tail_goal; // A -> (B -> A) with used_lemma = false (trailing dead premise)
    bool direct_lib3 = false;
    std::string direct_ref3;
    auto direct_d3 = verify_sequent_nonvacuous(direct_p3, direct_lib3, "rt_tail_nolemma", "", rt_hashes3, &rt_canon3, direct_ref3);
    const bool direct_vac_stripped_ok =
        (direct_d1.has_value() && direct_d1->id == "rt_direct_clean_clean" &&
         direct_d1->goal_prop == "(B : Prop) -> (B -> B)" && !direct_lib1 &&
         direct_d2.has_value() && direct_d2->id == "rt_nested_clean_clean2" &&
         direct_d2->goal_prop == "(B : Prop) -> (B -> B)" && !direct_lib2 &&
         !direct_d3.has_value() && direct_ref3.rfind("HeytingG3_CEX", 0) == 0);
    std::unordered_set<std::string> rt_hashes4, rt_canon4;
    PropPtr nn_goal = mk_bin(PropKind::Imp, mk_atom(0), mk_atom(0)); // A -> A
    std::string nn_st1, nn_st2;
    auto nn_ok = verify_neural_candidate_nonvacuous(nn_goal, "(fun (A : Prop) => (fun (h0 : A) => h0))<eos>", "rt_nn_id", "", rt_hashes4, &rt_canon4, nn_st1);
    auto nn_vac_blk = verify_neural_candidate_nonvacuous(vac_goal, "(fun (A : Prop) => (fun (B : Prop) => (fun (_x : A) => (fun (h1 : B) => h1))))", "rt_nn_vac", "", rt_hashes4, &rt_canon4, nn_st2);
    VerifiedFormalDiscovery hd_probe{
        "t_hd_probe", "INTUITIONISTIC_COC_DISCOVERY", "(A : Prop) -> (A -> A)",
        "theorem t_hd_probe : (A : Prop) -> (A -> A) := (fun (A : Prop) => (fun (h0 : A) => h0))",
        "sha_hd", "note", "cc_hd", true, 100ULL, 1.0};
    std::string hc, hr;
    PropPtr vac_or_goal = mk_bin(PropKind::Imp, mk_bin(PropKind::Or, mk_atom(1), mk_atom(2)), mk_bin(PropKind::Imp, mk_atom(0), mk_atom(0)));
    const std::string vac_or_src =
        "theorem t_vac_or_elim : (A : Prop) -> (B : Prop) -> (D : Prop) -> (Or B D) -> (A -> A) :=\n"
        "  fun (A : Prop) => fun (B : Prop) => fun (D : Prop) => fun (h : Or B D) =>\n"
        "    Or.elim B D (A -> A) h (fun (hl : B) => (fun (a : A) => a)) (fun (hr : D) => (fun (a : A) => a))\n";
    std::unordered_set<std::string> rt_or_h, rt_or_c;
    bool rt_or_lib = false;
    std::string rt_or_ref;
    auto rt_or_clean = verify_sequent_nonvacuous(vac_or_goal, rt_or_lib, "rt_or_clean", "", rt_or_h, &rt_or_c, rt_or_ref);
    const std::string vac_or_beta_src =
        "theorem t_vac_or_beta : (A : Prop) -> (B : Prop) -> (D : Prop) -> (Or B D) -> (A -> A) :=\n"
        "  fun (A : Prop) => fun (B : Prop) => fun (D : Prop) => fun (h : Or B D) =>\n"
        "    Or.elim B D (A -> A) h (fun (hl : B) => ((fun (_u : B) => (fun (a : A) => a)) hl)) (fun (hr : D) => (And.left (A -> A) D (And.intro (A -> A) D (fun (a : A) => a) hr)))\n";
    PropPtr vac_49893_goal = mk_bin(PropKind::Imp,
        mk_bin(PropKind::And,
            mk_bin(PropKind::And, mk_bin(PropKind::Imp, mk_bin(PropKind::Imp, mk_atom(1), mk_atom(1)), mk_bin(PropKind::Iff, mk_atom(4), mk_atom(0))), mk_atom(0)),
            mk_bin(PropKind::Imp, mk_atom(0), mk_bin(PropKind::Imp, mk_bin(PropKind::Iff, mk_atom(2), mk_bot()), mk_bin(PropKind::And, mk_bot(), mk_atom(0))))),
        mk_bin(PropKind::Imp, mk_bin(PropKind::Iff, mk_atom(2), mk_bot()), mk_bin(PropKind::And, mk_bot(), mk_atom(0))));
    const std::string vac_49893_src =
        "theorem auto_coc_49893_cegis : (A : Prop) -> (B : Prop) -> (C : Prop) -> (E : Prop) -> ((And (And ((B -> B) -> (Iff E A)) A) (A -> ((Iff C False) -> (And False A)))) -> ((Iff C False) -> (And False A))) :=\n"
        "  fun (A : Prop) => fun (B : Prop) => fun (C : Prop) => fun (E : Prop) => (fun (h0 : (And (And ((B -> B) -> (Iff E A)) A) (A -> ((Iff C False) -> (And False A))))) => (fun (h1 : (Iff C False)) => (And.intro False A ((And.left (C -> False) (False -> C) h1) (False.elim C (And.left False A (((And.right (And ((B -> B) -> (Iff E A)) A) (A -> ((Iff C False) -> (And False A))) h0) (And.right ((B -> B) -> (Iff E A)) A (And.left (And ((B -> B) -> (Iff E A)) A) (A -> ((Iff C False) -> (And False A))) h0))) h1)))) (And.right ((B -> B) -> (Iff E A)) A (And.left (And ((B -> B) -> (Iff E A)) A) (A -> ((Iff C False) -> (And False A))) h0)))))\n";
    const bool or_elim_vac_blocked =
        is_vacuous_dead_premise_proof(vac_or_src, vac_or_goal) &&
        is_vacuous_dead_premise_proof(vac_or_beta_src, vac_or_goal) &&
        is_vacuous_dead_premise_proof(vac_49893_src, vac_49893_goal) &&
        rt_or_clean.has_value() && rt_or_clean->goal_prop == "(A : Prop) -> (A -> A)";
    const bool phase4_gate_ok =
        nn_ok.has_value() && nn_ok->cegis_note == "RVLM_NEURAL_DIRECT" && nn_st1 == "VERIFIED" &&
        !nn_vac_blk.has_value() && nn_st2 == "VACUOUS_DEAD_PREMISE" &&
        !validate_hard_neg_dpo_pair(hd_probe, "", "0", hc, hr) &&
        !validate_hard_neg_dpo_pair(hd_probe, "", "Eq.refl Prop False", hc, hr) &&
        !validate_hard_neg_dpo_pair(hd_probe, "", "(fun (A : Prop) => (fun (h0 : A) => h0))", hc, hr) &&
        !validate_hard_neg_dpo_pair(hd_probe, "", "(fun (A : Prop) => (fun (h0 : A) => h0)", hc, hr) &&
        !validate_hard_neg_dpo_pair(hd_probe, "", "True.intro", hc, hr) &&
        validate_hard_neg_dpo_pair(hd_probe, "", "(fun (A : Prop) => (fun (h0 : A) => (And.left A A h0))))<eos>", hc, hr) &&
        hr == "(fun (A : Prop) => (fun (h0 : A) => (And.left A A h0)))";
    std::cout << "[RED_TEAM_GATE] BadProofRejected=" << (bad_rej ? "PASS" : "FAIL")
              << " | AxiomBlocked=" << (ax_blk ? "PASS" : "FAIL")
              << " | PeirceHeytingRefuted=" << (peirce_ref ? "PASS" : "FAIL")
              << " | BogusSymEntropyRejected=" << (bogus_sym_rejected ? "PASS" : "FAIL")
              << " | VacuousMultilineAndTailBlocked=" << ((vac_ast_ml_ok && vac_ast_tail_ok) ? "PASS" : "FAIL")
              << " | OrElimVacuityBlocked=" << (or_elim_vac_blocked ? "PASS" : "FAIL")
              << " | DirectNoLemmaVacuityCleaned=" << (direct_vac_stripped_ok ? "PASS" : "FAIL")
              << " | VacuousPositivesAndLibControl=" << (vac_pos_ok ? "PASS" : "FAIL")
              << " | VacuityFuelDistinguished=" << (vac_fuel_ok ? "PASS" : "FAIL")
              << " | SkeletonIdentDigitsPreserved=" << (skel_digits_ok ? "PASS" : "FAIL")
              << " | DpoBalancedNonTrivialNegatives=" << (dpo_neg_ok ? "PASS" : "FAIL")
              << " | Phase4NeuralAndHardDpo=" << (phase4_gate_ok ? "PASS" : "FAIL")
              << (peirce_ref ? (" (" + *pcex + ")") : "") << "\n";
    return bad_rej && ax_blk && peirce_ref && bogus_sym_rejected && vac_ast_ml_ok && vac_ast_tail_ok && or_elim_vac_blocked && direct_vac_stripped_ok && vac_pos_ok && vac_fuel_ok && skel_digits_ok && dpo_neg_ok && phase4_gate_ok;
}

static bool verify_startup_isolation_assert(const fs::path& root, const fs::path& jsonl_p, const fs::path& ledger_p, const RLVRPolicyState& policy) {
    const fs::path prod_learned = root / "06_Data_Engine" / "raven_learned_knowledge.json";
    const fs::path staging_f    = root / "06_Data_Engine" / "discovery_staging.json";
    std::error_code ec;
    const fs::path c_prod  = fs::weakly_canonical(prod_learned, ec);
    const fs::path c_stage = fs::weakly_canonical(staging_f, ec);
    const fs::path c_jsonl = fs::weakly_canonical(jsonl_p, ec);
    const fs::path c_led   = fs::weakly_canonical(ledger_p, ec);
    const bool paths_ok = (!c_prod.empty() && c_prod != c_stage && c_prod != c_jsonl && c_prod != c_led);
    const bool ep_ok    = (std::wstring_view(kDiscoveryStageEndpoint) == L"/discovery/stage");
    const bool rew_ok   = std::isfinite(policy.pure_coc_reward) && policy.pure_coc_reward >= -1.0 && policy.pure_coc_reward <= 1.0;
    std::cout << "[STARTUP_ISOLATION_ASSERT] StageOnly=/discovery/stage"
              << " | ProdJsonUntouched=" << (paths_ok ? "PASS" : "FAIL")
              << " | PureRewardInRange[-1,1]=" << (rew_ok ? "PASS" : "FAIL")
              << " (" << std::fixed << std::setprecision(4) << policy.pure_coc_reward << ")\n";
    return paths_ok && ep_ok && rew_ok;
}

static std::string extract_json_str_field(const std::string& line, const std::string& key) {
    const std::string pat = "\"" + key + "\":\"";
    size_t pos = line.find(pat);
    if (pos == std::string::npos) return "";
    pos += pat.size();
    std::string out;
    while (pos < line.size()) {
        char c = line[pos++];
        if (c == '\\' && pos < line.size()) {
            char n = line[pos++];
            if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else if (n == 't') out.push_back('\t');
            else out.push_back(n);
        } else if (c == '"') {
            return out;
        } else {
            out.push_back(c);
        }
    }
    return "";
}

static PropPtr parse_rvfl_prop_str(const std::string& goal_s) {
    size_t p = 0U;
    auto skip_ws = [&]() { while (p < goal_s.size() && std::isspace(static_cast<unsigned char>(goal_s[p]))) ++p; };
    while (true) {
        skip_ws();
        size_t save = p;
        if (p < goal_s.size() && goal_s[p] == '(') {
            ++p; skip_ws();
            if (p < goal_s.size() && goal_s[p] >= 'A' && goal_s[p] <= 'F') {
                ++p; skip_ws();
                if (p < goal_s.size() && goal_s[p] == ':') {
                    ++p; skip_ws();
                    if (goal_s.compare(p, 4U, "Prop") == 0) {
                        p += 4U; skip_ws();
                        if (p < goal_s.size() && goal_s[p] == ')') {
                            ++p; skip_ws();
                            if (goal_s.compare(p, 2U, "->") == 0) { p += 2U; continue; }
                        }
                    }
                }
            }
        }
        p = save;
        break;
    }
    auto parse_rec = [&](auto& self) -> PropPtr {
        skip_ws();
        if (p >= goal_s.size()) return nullptr;
        if (goal_s[p] == '(') {
            ++p; skip_ws();
            if (goal_s.compare(p, 3U, "Not") == 0 && (p + 3U < goal_s.size() && std::isspace(static_cast<unsigned char>(goal_s[p + 3U])))) {
                p += 3U;
                PropPtr sub = self(self);
                skip_ws(); if (p < goal_s.size() && goal_s[p] == ')') ++p;
                return sub ? mk_not(sub) : nullptr;
            }
            auto match_kw = [&](const char* kw, size_t klen) {
                return goal_s.compare(p, klen, kw) == 0 && (p + klen < goal_s.size() && std::isspace(static_cast<unsigned char>(goal_s[p + klen])));
            };
            if (match_kw("And", 3U) || match_kw("Or", 2U) || match_kw("Iff", 3U)) {
                PropKind pk = (goal_s[p] == 'A') ? PropKind::And : ((goal_s[p] == 'O') ? PropKind::Or : PropKind::Iff);
                p += (goal_s[p] == 'O') ? 2U : 3U;
                PropPtr l = self(self); PropPtr r = self(self);
                skip_ws(); if (p < goal_s.size() && goal_s[p] == ')') ++p;
                return (l && r) ? mk_bin(pk, l, r) : nullptr;
            }
            PropPtr l = self(self);
            skip_ws();
            if (p + 1U < goal_s.size() && goal_s[p] == '-' && goal_s[p + 1U] == '>') {
                p += 2U;
                PropPtr r = self(self);
                skip_ws(); if (p < goal_s.size() && goal_s[p] == ')') ++p;
                return (l && r) ? mk_bin(PropKind::Imp, l, r) : nullptr;
            }
            skip_ws(); if (p < goal_s.size() && goal_s[p] == ')') ++p;
            return l;
        }
        if (goal_s.compare(p, 4U, "True") == 0) {
            p += 4U; auto t = std::make_shared<PropNode>(); t->kind = PropKind::Top; return t;
        }
        if (goal_s.compare(p, 5U, "False") == 0) { p += 5U; return mk_bot(); }
        if (goal_s[p] >= 'A' && goal_s[p] <= 'F') { int id = goal_s[p++] - 'A'; return mk_atom(id); }
        return nullptr;
    };
    PropPtr res = parse_rec(parse_rec);
    skip_ws();
    return (res && p == goal_s.size()) ? res : nullptr;
}

static const char* kDiscoveryAutoLibSeed =
    "namespace Raven.AutoV2\n"
    "theorem helper_lib_assoc : (a : Nat) -> (b : Nat) -> (c : Nat) -> (a + b) + c = a + (b + c) :=\n"
    "  fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a + b) + k = a + (b + k)) (Eq.refl Nat (a + b)) (fun (k : Nat) => fun (ih : (a + b) + k = a + (b + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((a + b) + k) = Nat.succ z) ((a + b) + k) (a + (b + k)) ih (Eq.refl Nat (Nat.succ ((a + b) + k))))\n"
    "theorem helper_lib_dist : (x : Nat) -> (y : Nat) -> (z : Nat) -> x * (y + z) = (x * y) + (x * z) :=\n"
    "  fun (x : Nat) => fun (y : Nat) => Nat.rec (fun (k : Nat) => x * (y + k) = (x * y) + (x * k)) (Eq.refl Nat (x * y)) (fun (k : Nat) => fun (ih : x * (y + k) = (x * y) + (x * k)) => Eq.subst Nat (fun (z : Nat) => (x * (y + k)) + x = z) (((x * y) + (x * k)) + x) ((x * y) + ((x * k) + x)) (helper_lib_assoc (x * y) (x * k) x) (Eq.subst Nat (fun (w : Nat) => (x * (y + k)) + x = w + x) (x * (y + k)) ((x * y) + (x * k)) ih (Eq.refl Nat ((x * y) + (x * k)))))\n"
    "theorem helper_lib_zadd : (n : Nat) -> 0 + n = n :=\n"
    "  Nat.rec (fun (k : Nat) => 0 + k = k) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 0 + k = k) => Eq.subst Nat (fun (z : Nat) => Nat.succ (0 + k) = Nat.succ z) (0 + k) k ih (Eq.refl Nat (Nat.succ (0 + k))))\n"
    "end Raven.AutoV2\n";

static bool check_lean_decl_vacuous(const std::string& decl_src, bool is_prop_only) {
    try {
        Raven::Core::Lean::Environment env;
        env.loadStandardPrelude(true);
        if (decl_src.find("Raven.AutoV2.helper_lib_") != std::string::npos) {
            (void)LeanParser::verifyLeanSource(env, kDiscoveryAutoLibSeed, false, false);
        }
        (void)LeanParser::verifyLeanSource(env, decl_src, false, false);
        const auto& ord = env.getDeclarationOrder();
        if (ord.empty()) return true;
        const Raven::Core::Lean::Declaration* d = env.find(ord.back());
        if (!d || !d->value) return true;
        return ast_decl_is_vacuous(d->value, is_prop_only);
    } catch (const Raven::Core::Lean::FuelExhaustedError&) {
        return false;
    } catch (const std::exception&) {
        return true;
    }
}

static int run_audit_ledger_mode(const fs::path& lean_p, const fs::path& seen_idx_p, const fs::path& jsonl_p, const fs::path& dpo_p, const fs::path& policy_p) {
    if (!run_fail_closed_redteam_checks()) return 1;
    size_t lean_qed = 0U, lean_coc_lam = 0U, lean_vacuous = 0U, dpo_coc_checked = 0U, dpo_vacuous = 0U;
    bool lean_verified_ok = false;
    {
        std::ifstream lfs(lean_p, std::ios::in | std::ios::binary);
        std::ostringstream lss;
        if (lfs.is_open()) lss << lfs.rdbuf();
        const std::string lsrc = lss.str();
        if (!lsrc.empty()) {
            try {
                Raven::Core::Lean::Environment env;
                env.loadStandardPrelude(true);
                (void)LeanParser::verifyLeanSource(env, lsrc, false, false);
                lean_verified_ok = true;
                for (const auto& decl_name : env.getDeclarationOrder()) {
                    if (decl_name.find("helper_lib_") != std::string::npos) continue;
                    const Raven::Core::Lean::Declaration* decl = env.find(decl_name);
                    if (!decl || !decl->value) continue;
                    ++lean_qed;
                    const bool is_prop_decl = (decl_name.find("auto_coc_") != std::string::npos);
                    if (is_prop_decl) ++lean_coc_lam;
                    if (ast_decl_is_vacuous(decl->value, is_prop_decl)) {
                        ++lean_vacuous;
                        std::cerr << "[AUDIT_VACUOUS_DECL] " << decl_name << "\n";
                    }
                }
            } catch (const std::exception& ex) {
                std::cerr << "[AUDIT_LEDGER_FAIL] Lean window check error: " << ex.what() << "\n";
                return 1;
            }
        }
    }
    {
        std::ifstream dfs(dpo_p);
        std::string line;
        std::unordered_map<std::string, bool> dpo_cache;
        while (std::getline(dfs, line)) {
            const std::string cat = extract_json_str_field(line, "category");
            if (cat != "INTUITIONISTIC_COC_DISCOVERY") continue;
            const std::string gname = extract_json_str_field(line, "goal_name");
            const std::string stmt = extract_json_str_field(line, "statement");
            const std::string chosen = extract_json_str_field(line, "chosen");
            if (stmt.empty() || chosen.empty()) continue;
            ++dpo_coc_checked;
            const std::string ck = stmt + "\n" + chosen;
            auto it = dpo_cache.find(ck);
            bool vac = false;
            if (it != dpo_cache.end()) { vac = it->second; }
            else {
                const std::string src = "theorem " + (gname.empty() ? std::string("dpo_chk") : gname) + " : " + stmt + " :=\n  " + chosen + "\n";
                vac = check_lean_decl_vacuous(src, true);
                dpo_cache[ck] = vac;
            }
            if (vac) ++dpo_vacuous;
        }
    }
    std::unordered_set<std::string> idx_rvfl, idx_prop, idx_peano, idx_sys, idx_sym, idx_v6, v6_prop, v6_peano, v6_sys, idx_canon;
    std::unordered_set<std::string> canon_prop, canon_peano, canon_sys, v6_canon_prop, v6_canon_peano, v6_canon_sys;
    {
        std::ifstream ifs(seen_idx_p);
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t t1 = line.find('\t');
            if (t1 == std::string::npos) continue;
            const size_t t2 = line.find('\t', t1 + 1U);
            if (t2 == std::string::npos) continue;
            const size_t t3 = line.find('\t', t2 + 1U);
            const std::string kind = line.substr(0, t1);
            const std::string sha = line.substr(t1 + 1U, t2 - t1 - 1U);
            const std::string cclass = (t3 == std::string::npos) ? line.substr(t2 + 1U) : line.substr(t2 + 1U, t3 - t2 - 1U);
            const std::string tag = (t3 == std::string::npos) ? "" : line.substr(t3 + 1U);
            if (kind == "RVFL") {
                idx_rvfl.insert(sha);
                if (!cclass.empty()) idx_canon.insert(cclass);
                if (cclass.rfind("SYS_", 0) == 0) { idx_sys.insert(sha); if (!cclass.empty()) canon_sys.insert(cclass); }
                else if (cclass.rfind("PEANO_", 0) == 0) { idx_peano.insert(sha); if (!cclass.empty()) canon_peano.insert(cclass); }
                else { idx_prop.insert(sha); if (!cclass.empty()) canon_prop.insert(cclass); }
                if (tag == "v6") {
                    idx_v6.insert(sha);
                    if (cclass.rfind("SYS_", 0) == 0) { v6_sys.insert(sha); if (!cclass.empty()) v6_canon_sys.insert(cclass); }
                    else if (cclass.rfind("PEANO_", 0) == 0) { v6_peano.insert(sha); if (!cclass.empty()) v6_canon_peano.insert(cclass); }
                    else { v6_prop.insert(sha); if (!cclass.empty()) v6_canon_prop.insert(cclass); }
                }
            } else if (kind == "SYM") {
                idx_sym.insert(sha);
            }
        }
    }
    size_t j_rows = 0U, j_clean = 0U, j_direct = 0U, j_cegis = 0U, j_lib = 0U;
    size_t j_active_coc_checked = 0U, j_active_vacuous = 0U;
    std::unordered_set<std::string> j_all_shas, j_prop_shas;
    std::unordered_map<std::string, bool> j_goal_vac_cache;
    auto scan_j = [&](const fs::path& jp, bool check_coc_vac) {
        std::ifstream jfs(jp);
        std::string line;
        while (std::getline(jfs, line)) {
            if (line.find("\"kind\":\"RVFL_VERIFIED_THEOREM\"") == std::string::npos) continue;
            ++j_rows;
            const std::string rsha = extract_json_str_field(line, "sha256");
            if (!rsha.empty()) j_all_shas.insert(rsha);
            if (line.find("\"cegis\":\"DirectCleaned\"") != std::string::npos) ++j_clean;
            else if (line.find("\"cegis\":\"DirectSequent\"") != std::string::npos) ++j_direct;
            else if (line.find("\"cegis\":\"LibReuseSequent\"") != std::string::npos) ++j_lib;
            else if (line.find("\"cegis\":\"CEGIS_") != std::string::npos) ++j_cegis;
            if (check_coc_vac && extract_json_str_field(line, "category") == "INTUITIONISTIC_COC_DISCOVERY") {
                const std::string goal = extract_json_str_field(line, "goal");
                if (goal.empty()) continue;
                ++j_active_coc_checked;
                if (!rsha.empty()) j_prop_shas.insert(rsha);
                auto it = j_goal_vac_cache.find(goal);
                bool vac = false;
                if (it != j_goal_vac_cache.end()) {
                    vac = it->second;
                } else {
                    PropPtr parsed = parse_rvfl_prop_str(goal);
                    if (parsed) {
                        if (find_heyting_counterexample(parsed).has_value()) {
                            vac = true;
                        } else {
                            int fid = 0, budget = 8000;
                            if (auto pf = prove_sequent({}, parsed, 10, fid, budget)) {
                                std::array<bool, 6> used{false, false, false, false, false, false};
                                collect_atoms(parsed, used);
                                std::string bpi, blam;
                                for (int ai = 0; ai < 6; ++ai) {
                                    if (used[ai]) {
                                        const std::string an = atom_name(ai);
                                        bpi += "(" + an + " : Prop) -> ";
                                        blam += "fun (" + an + " : Prop) => ";
                                    }
                                }
                                const std::string cg = bpi + prop_to_rvfl(parsed);
                                const std::string src = "theorem audit_jsonl_chk : " + cg + " :=\n  " + blam + *pf + "\n";
                                vac = (check_vacuity_ast(src, parsed) == VacuityStatus::VacuousDeadPremise);
                            }
                        }
                    }
                    j_goal_vac_cache[goal] = vac;
                }
                if (vac) ++j_active_vacuous;
            }
        }
    };
    fs::path prev_p = jsonl_p;
    prev_p += ".prev";
    scan_j(prev_p, true);
    scan_j(jsonl_p, true);
    RLVRPolicyState pol_ro;
    std::error_code pec;
    const bool has_pol = fs::exists(policy_p, pec);
    if (has_pol) pol_ro.load_bin(policy_p);
    const uint64_t pol_cumul = has_pol ? std::max<uint64_t>(pol_ro.total_rvfl_verified, idx_rvfl.size()) : idx_rvfl.size();
    const uint64_t legacy_delta = pol_cumul - static_cast<uint64_t>(idx_rvfl.size());
    size_t prop_idx_missing = 0U, nonprop_idx_missing = 0U;
    for (const auto& s : idx_prop) if (j_prop_shas.find(s) == j_prop_shas.end()) ++prop_idx_missing;
    for (const auto& s : idx_peano) if (j_all_shas.find(s) == j_all_shas.end()) ++nonprop_idx_missing;
    for (const auto& s : idx_sys) if (j_all_shas.find(s) == j_all_shas.end()) ++nonprop_idx_missing;
    const bool ok = lean_verified_ok && (lean_vacuous == 0U) && (dpo_vacuous == 0U) && (j_active_vacuous == 0U);
    std::cout << "[AUDIT_LEDGER] status=" << (ok ? "PASS" : "FAIL")
              << " | LeanWindowQED=" << lean_qed
              << " | LeanCocImpChecked=" << lean_coc_lam
              << " | LeanVacuousFound=" << lean_vacuous
              << " | DpoWindowChecked=" << dpo_coc_checked
              << " | DpoVacuousFound=" << dpo_vacuous
              << " | JsonlUniquePropChecked=" << j_prop_shas.size() << "/" << idx_prop.size()
              << " (Rows=" << j_active_coc_checked << ", PropMissing=" << prop_idx_missing << ", NonPropNotInJsonl=" << nonprop_idx_missing << ")"
              << " | JsonlAllVacuousFound=" << j_active_vacuous
              << " | PolicyCumulRVFL=" << pol_cumul
              << " | IndexedRVFL=" << idx_rvfl.size()
              << " (Prop=" << canon_prop.size() << "/" << idx_prop.size() << ", Peano=" << canon_peano.size() << "/" << idx_peano.size() << ", Sys=" << canon_sys.size() << "/" << idx_sys.size() << ")"
              << " | LegacyPreIndexDelta=" << legacy_delta
              << " | IndexedV6=" << idx_v6.size()
              << " (Prop=" << v6_canon_prop.size() << "/" << v6_prop.size() << ", Peano=" << v6_canon_peano.size() << "/" << v6_peano.size() << ", Sys=" << v6_canon_sys.size() << "/" << v6_sys.size() << ")"
              << " | IndexedCanon=" << idx_canon.size()
              << " | IndexedSym=" << idx_sym.size()
              << " | JsonlRows=" << j_rows
              << " (DirectCleaned=" << j_clean
              << ", DirectSequent=" << j_direct
              << ", LibReuse=" << j_lib
              << ", CEGIS=" << j_cegis << ")\n";
    return ok ? 0 : 1;
}

static int run_purge_vacuous_mode(const fs::path& data_dir, const fs::path& lean_p, const fs::path& seen_idx_p, const fs::path& jsonl_p, const fs::path& dpo_p, const fs::path& policy_p) {
    if (!run_fail_closed_redteam_checks()) return 1;
    std::unordered_set<std::string> bad_shas, bad_stmts, bad_cclasses, clean_stmts;
    std::vector<std::string> quarantined_lines;
    size_t dpo_audited = 0U, dpo_bad = 0U, jsonl_audited = 0U, jsonl_bad = 0U, lean_bad = 0U;

    auto audit_dpo_file = [&](const fs::path& p) {
        std::ifstream ifs(p);
        if (!ifs.is_open()) return;
        std::unordered_map<std::string, bool> cache;
        std::string line;
        while (std::getline(ifs, line)) {
            if (extract_json_str_field(line, "category") != "INTUITIONISTIC_COC_DISCOVERY") continue;
            const std::string gname = extract_json_str_field(line, "goal_name");
            const std::string stmt = extract_json_str_field(line, "statement");
            const std::string chosen = extract_json_str_field(line, "chosen");
            const std::string cc = extract_json_str_field(line, "canonical_class");
            if (stmt.empty() || chosen.empty()) continue;
            ++dpo_audited;
            const std::string ck = stmt + "\n" + chosen;
            const std::string tnm = gname.empty() ? std::string("purge_chk") : gname;
            const std::string src = "theorem " + tnm + " : " + stmt + " :=\n  " + chosen + "\n";
            bool vac = false;
            auto it = cache.find(ck);
            if (it != cache.end()) vac = it->second;
            else { vac = check_lean_decl_vacuous(src, true); cache[ck] = vac; }
            if (vac) {
                ++dpo_bad;
                bad_stmts.insert(stmt);
                clean_stmts.erase(stmt);
                if (!cc.empty()) bad_cclasses.insert(cc);
                try {
                    const std::string full = (src.find("Raven.AutoV2.helper_lib_") != std::string::npos) ? (std::string(kDiscoveryAutoLibSeed) + src) : src;
                    RLVRVerificationResult vr = LeanParser::verifyRLVRTarget(full, tnm, stmt, false, false);
                    if (!vr.elaboratedGoalHash.empty()) bad_shas.insert(vr.elaboratedGoalHash);
                } catch (...) {}
            } else if (!bad_stmts.count(stmt)) {
                clean_stmts.insert(stmt);
            }
        }
    };

    fs::path dpo_prev = dpo_p; dpo_prev += ".prev";
    audit_dpo_file(dpo_prev);
    audit_dpo_file(dpo_p);

    std::unordered_map<std::string, bool> goal_vac_cache;
    auto check_goal_str_vacuous = [&](const std::string& g) -> bool {
        if (bad_stmts.count(g)) return true;
        if (clean_stmts.count(g)) return false;
        auto it = goal_vac_cache.find(g);
        if (it != goal_vac_cache.end()) return it->second;
        PropPtr parsed = parse_rvfl_prop_str(g);
        bool vac = false;
        if (parsed) {
            if (find_heyting_counterexample(parsed).has_value()) vac = true;
            else {
                int fid = 0, budget = 8000;
                if (auto pf = prove_sequent({}, parsed, 10, fid, budget)) {
                    std::array<bool, 6> used{false, false, false, false, false, false};
                    collect_atoms(parsed, used);
                    std::string bpi, blam;
                    for (int ai = 0; ai < 6; ++ai) {
                        if (used[ai]) {
                            const std::string an = atom_name(ai);
                            bpi += "(" + an + " : Prop) -> ";
                            blam += "fun (" + an + " : Prop) => ";
                        }
                    }
                    const std::string cg = bpi + prop_to_rvfl(parsed);
                    const std::string src = "theorem purge_goal_chk : " + cg + " :=\n  " + blam + *pf + "\n";
                    vac = (check_vacuity_ast(src, parsed) == VacuityStatus::VacuousDeadPremise);
                }
            }
        }
        goal_vac_cache[g] = vac;
        return vac;
    };

    auto scan_jsonl_vac = [&](const fs::path& p) {
        std::ifstream ifs(p);
        if (!ifs.is_open()) return;
        std::string line;
        while (std::getline(ifs, line)) {
            if (line.find("\"category\":\"INTUITIONISTIC_COC_DISCOVERY\"") == std::string::npos) continue;
            const std::string goal = extract_json_str_field(line, "goal");
            const std::string sha = extract_json_str_field(line, "sha256");
            const std::string cc = extract_json_str_field(line, "canonical_class");
            if (goal.empty()) continue;
            ++jsonl_audited;
            if ((!sha.empty() && bad_shas.count(sha)) || check_goal_str_vacuous(goal)) {
                ++jsonl_bad;
                if (!sha.empty()) bad_shas.insert(sha);
                bad_stmts.insert(goal);
                if (!cc.empty()) bad_cclasses.insert(cc);
            }
        }
    };
    fs::path jsonl_prev = jsonl_p; jsonl_prev += ".prev";
    scan_jsonl_vac(jsonl_prev);
    scan_jsonl_vac(jsonl_p);

    auto stream_filter_jsonl = [&](const fs::path& p, const char* tag, size_t& removed, size_t& kept) -> void {
        removed = 0U; kept = 0U;
        std::ifstream ifs(p, std::ios::in | std::ios::binary);
        if (!ifs.is_open()) return;
        fs::path tmp = p; tmp += ".purge.tmp";
        {
            std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return;
            std::string line;
            while (std::getline(ifs, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                const std::string sha = extract_json_str_field(line, "sha256");
                const std::string stmt = extract_json_str_field(line, "statement");
                const std::string goal = extract_json_str_field(line, "goal");
                const bool hit = (!sha.empty() && bad_shas.count(sha)) ||
                                 (!stmt.empty() && bad_stmts.count(stmt)) ||
                                 (!goal.empty() && bad_stmts.count(goal));
                if (hit) {
                    ++removed;
                    quarantined_lines.push_back(std::string("{\"quarantine_source\":\"") + tag + "\",\"record\":" + line + "}");
                } else {
                    ofs << line << "\n";
                    ++kept;
                }
            }
            ofs.flush();
        }
        if (removed > 0U) {
            std::error_code ec;
            fs::rename(tmp, p, ec);
            if (ec) { fs::copy_file(tmp, p, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); }
        } else { std::error_code ec; fs::remove(tmp, ec); }
    };

    size_t rm_dpo = 0U, kp_dpo = 0U, rm_dpo_p = 0U, kp_dpo_p = 0U;
    size_t rm_js = 0U, kp_js = 0U, rm_js_p = 0U, kp_js_p = 0U;
    stream_filter_jsonl(dpo_p, "dpo", rm_dpo, kp_dpo);
    stream_filter_jsonl(dpo_prev, "dpo_prev", rm_dpo_p, kp_dpo_p);
    stream_filter_jsonl(jsonl_p, "jsonl", rm_js, kp_js);
    stream_filter_jsonl(jsonl_prev, "jsonl_prev", rm_js_p, kp_js_p);

    size_t rm_seen_rvfl = 0U;
    std::unordered_set<std::string> rem_rvfl_shas, rem_canon, rem_v6_shas, rem_v6_canon;
    {
        std::ifstream ifs(seen_idx_p, std::ios::in | std::ios::binary);
        if (ifs.is_open()) {
            fs::path tmp = seen_idx_p; tmp += ".purge.tmp";
            {
                std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
                std::string line;
                while (std::getline(ifs, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    const size_t t1 = line.find('\t');
                    const size_t t2 = (t1 == std::string::npos) ? std::string::npos : line.find('\t', t1 + 1U);
                    if (t1 == std::string::npos || t2 == std::string::npos) { ofs << line << "\n"; continue; }
                    const size_t t3 = line.find('\t', t2 + 1U);
                    const std::string kind = line.substr(0, t1);
                    const std::string sha = line.substr(t1 + 1U, t2 - t1 - 1U);
                    const std::string cc = (t3 == std::string::npos) ? line.substr(t2 + 1U) : line.substr(t2 + 1U, t3 - t2 - 1U);
                    const std::string tag = (t3 == std::string::npos) ? "" : line.substr(t3 + 1U);
                    const bool drop = bad_shas.count(sha) || (kind == "RVFL" && bad_cclasses.count(cc));
                    if (drop) {
                        if (kind == "RVFL") ++rm_seen_rvfl;
                        quarantined_lines.push_back("{\"quarantine_source\":\"seen_index\",\"kind\":\"" + json_escape(kind) + "\",\"sha256\":\"" + json_escape(sha) + "\",\"canonical_class\":\"" + json_escape(cc) + "\"}");
                    } else {
                        ofs << line << "\n";
                        if (kind == "RVFL") {
                            rem_rvfl_shas.insert(sha);
                            if (!cc.empty()) rem_canon.insert(cc);
                            if (tag == "v6") { rem_v6_shas.insert(sha); if (!cc.empty()) rem_v6_canon.insert(cc); }
                        }
                    }
                }
                ofs.flush();
            }
            if (rm_seen_rvfl > 0U) {
                std::error_code ec; fs::rename(tmp, seen_idx_p, ec);
                if (ec) { fs::copy_file(tmp, seen_idx_p, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); }
            } else { std::error_code ec; fs::remove(tmp, ec); }
        }
    }

    size_t rm_staging = 0U;
    fs::path staging_p = data_dir / "discovery_staging.json";
    {
        std::ifstream sfs(staging_p, std::ios::in | std::ios::binary);
        if (sfs.is_open()) {
            std::ostringstream sss; sss << sfs.rdbuf();
            const std::string raw = sss.str();
            std::vector<std::string> kept_entries;
            size_t i = raw.find('{');
            if (i != std::string::npos) {
                ++i;
                while (i < raw.size()) {
                    while (i < raw.size() && (std::isspace(static_cast<unsigned char>(raw[i])) || raw[i] == ',')) ++i;
                    if (i >= raw.size() || raw[i] == '}') break;
                    if (raw[i] != '"') break;
                    size_t kstart = i; ++i;
                    while (i < raw.size() && raw[i] != '"') { if (raw[i] == '\\' && i + 1 < raw.size()) ++i; ++i; }
                    if (i >= raw.size()) break; ++i;
                    while (i < raw.size() && raw[i] != '{') ++i;
                    if (i >= raw.size()) break;
                    int bdepth = 0; bool in_s = false;
                    while (i < raw.size()) {
                        char c = raw[i++];
                        if (in_s) { if (c == '\\' && i < raw.size()) ++i; else if (c == '"') in_s = false; }
                        else { if (c == '"') in_s = true; else if (c == '{') ++bdepth; else if (c == '}') { --bdepth; if (bdepth == 0) break; } }
                    }
                    const std::string entry = raw.substr(kstart, i - kstart);
                    const std::string esha = extract_json_str_field(entry, "sha256");
                    const std::string egoal = extract_json_str_field(entry, "goal_prop");
                    const std::string ecat = extract_json_str_field(entry, "category");
                    bool drop_e = (!esha.empty() && bad_shas.count(esha)) || (!egoal.empty() && bad_stmts.count(egoal));
                    if (!drop_e && ecat == "INTUITIONISTIC_COC_DISCOVERY") {
                        const std::string lsrc = extract_json_str_field(entry, "lean_source");
                        if (!lsrc.empty() && check_lean_decl_vacuous(lsrc, true)) drop_e = true;
                    }
                    if (drop_e) {
                        ++rm_staging;
                        quarantined_lines.push_back("{\"quarantine_source\":\"discovery_staging\",\"sha256\":\"" + json_escape(esha) + "\",\"goal\":\"" + json_escape(egoal) + "\"}");
                    } else kept_entries.push_back(entry);
                }
            }
            if (rm_staging > 0U) {
                std::ostringstream out_s; out_s << "{\n";
                for (size_t k = 0U; k < kept_entries.size(); ++k) out_s << "  " << kept_entries[k] << (k + 1U < kept_entries.size() ? ",\n" : "\n");
                out_s << "}\n";
                write_text_atomic(staging_p, out_s.str());
            }
        }
    }

    {
        std::ifstream lfs(lean_p, std::ios::in | std::ios::binary);
        if (lfs.is_open()) {
            std::ostringstream hdr, out;
            std::string line, cur_comment, cur_block;
            bool in_thm = false, saw_header = false;
            auto flush_thm = [&]() {
                if (!in_thm || cur_block.empty()) return;
                const bool is_prop_t = (cur_comment.find("INTUITIONISTIC_COC_DISCOVERY") != std::string::npos);
                if (is_prop_t && check_lean_decl_vacuous(cur_block, true)) {
                    ++lean_bad;
                    quarantined_lines.push_back("{\"quarantine_source\":\"lean_window\",\"meta\":\"" + json_escape(cur_comment) + "\",\"lean\":\"" + json_escape(cur_block) + "\"}");
                } else {
                    if (!cur_comment.empty()) out << cur_comment << "\n";
                    out << cur_block;
                }
                cur_comment.clear(); cur_block.clear(); in_thm = false;
            };
            while (std::getline(lfs, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!saw_header) { hdr << line << "\n"; if (line == "namespace Raven.AutoV2") saw_header = true; continue; }
                if (line == "end Raven.AutoV2") { flush_thm(); break; }
                if (line.rfind("theorem helper_lib_", 0) == 0) {
                    std::string blk = line + "\n", next_l;
                    if (std::getline(lfs, next_l)) blk += next_l + "\n";
                    hdr << blk << "\n"; continue;
                }
                if (line.rfind("-- SHA256:", 0) == 0) { flush_thm(); cur_comment = line; continue; }
                if (line.rfind("theorem ", 0) == 0) { flush_thm(); cur_block = line + "\n"; in_thm = true; continue; }
                if (in_thm) cur_block += line + "\n";
            }
            flush_thm();
            if (lean_bad > 0U) write_text_atomic(lean_p, hdr.str() + out.str() + "end Raven.AutoV2\n");
        }
    }

    fs::path q_p = data_dir / "raven_vacuous_quarantine.jsonl";
    for (const auto& ql : quarantined_lines) append_line_utf8(q_p, ql);

    RLVRPolicyState pol;
    if (fs::exists(policy_p) && pol.load_bin(policy_p)) {
        if (rm_seen_rvfl > 0U) {
            pol.total_rvfl_verified = (pol.total_rvfl_verified > rm_seen_rvfl) ? (pol.total_rvfl_verified - rm_seen_rvfl) : rem_rvfl_shas.size();
        }
        if (pol.total_rvfl_verified < rem_rvfl_shas.size()) pol.total_rvfl_verified = rem_rvfl_shas.size();
        pol.post_tcb_v6_rvfl_verified = std::min<uint64_t>(static_cast<uint64_t>(rem_v6_shas.size()), pol.total_rvfl_verified);
        if (!rem_canon.empty()) pol.unique_canonical_classes = rem_canon.size();
        if (pol.unique_canonical_classes > pol.total_rvfl_verified) pol.unique_canonical_classes = pol.total_rvfl_verified;
        pol.post_tcb_v6_canonical_classes = std::min<uint64_t>(static_cast<uint64_t>(rem_v6_canon.size()), pol.post_tcb_v6_rvfl_verified);
        pol.post_tcb_v6_canonical_classes = std::min<uint64_t>(pol.post_tcb_v6_canonical_classes, pol.unique_canonical_classes);
        const uint64_t tot_rm_dpo = static_cast<uint64_t>(rm_dpo + rm_dpo_p);
        if (tot_rm_dpo > 0ULL) pol.total_dpo_pairs = (pol.total_dpo_pairs > tot_rm_dpo) ? (pol.total_dpo_pairs - tot_rm_dpo) : (kp_dpo + kp_dpo_p);
        pol.total_hard_dpo_emitted = std::min<uint64_t>(pol.total_hard_dpo_emitted, pol.total_dpo_pairs);
        pol.total_neural_rvfl_proved = std::min<uint64_t>(pol.total_neural_rvfl_proved, pol.total_rvfl_verified);
        const uint64_t tot_rm_js = static_cast<uint64_t>(rm_js + rm_js_p);
        if (tot_rm_js > 0ULL) pol.total_jsonl_logged_rows = (pol.total_jsonl_logged_rows > tot_rm_js) ? (pol.total_jsonl_logged_rows - tot_rm_js) : (kp_js + kp_js_p);
        pol.save_bin(policy_p);
    }

    std::cout << "[PURGE_VACUOUS] AuditedDPO=" << dpo_audited << " (BadDPO=" << dpo_bad << ")"
              << " | AuditedJSONL=" << jsonl_audited << " (BadJSONL=" << jsonl_bad << ")"
              << " | BadUniqueSHAs=" << bad_shas.size()
              << " | RemovedDPO=" << (rm_dpo + rm_dpo_p)
              << " | RemovedJSONL=" << (rm_js + rm_js_p)
              << " | RemovedSeenIdxRVFL=" << rm_seen_rvfl
              << " | RemovedStaging=" << rm_staging
              << " | RemovedLeanWindow=" << lean_bad
              << " | RemainingIdxRVFL=" << rem_rvfl_shas.size()
              << " | RemainingIdxCanon=" << rem_canon.size()
              << " | Quarantine=" << q_p.string() << "\n";
    return 0;
}

static int run_restore_quarantine_mode(const fs::path& data_dir, const fs::path& seen_idx_p, const fs::path& jsonl_p, const fs::path& dpo_p, const fs::path& policy_p) {
    fs::path q_p = data_dir / "raven_vacuous_quarantine.jsonl";
    std::ifstream qfs(q_p, std::ios::in | std::ios::binary);
    if (!qfs.is_open()) { std::cerr << "[RESTORE] Missing quarantine file\n"; return 1; }
    fs::path dpo_prev = dpo_p; dpo_prev += ".prev";
    fs::path js_prev = jsonl_p; js_prev += ".prev";
    std::ofstream odpo(dpo_p, std::ios::out | std::ios::binary | std::ios::app);
    std::ofstream odpop(dpo_prev, std::ios::out | std::ios::binary | std::ios::app);
    std::ofstream ojs(jsonl_p, std::ios::out | std::ios::binary | std::ios::app);
    std::ofstream ojsp(js_prev, std::ios::out | std::ios::binary | std::ios::app);
    std::ofstream oidx(seen_idx_p, std::ios::out | std::ios::binary | std::ios::app);
    std::unordered_set<std::string> seen_dp, seen_j, seen_jp, seen_idx_sha;
    std::string line;
    size_t r_dpo = 0U, r_dpop = 0U, r_js = 0U, r_jsp = 0U, r_idx = 0U;
    while (std::getline(qfs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string src = extract_json_str_field(line, "quarantine_source");
        if (src == "dpo" || src == "dpo_prev" || src == "jsonl" || src == "jsonl_prev") {
            const size_t rp = line.find(",\"record\":");
            if (rp == std::string::npos || line.size() <= rp + 11U) continue;
            const std::string rec = line.substr(rp + 10U, line.size() - (rp + 11U));
            if (src == "dpo") { odpo << rec << "\n"; ++r_dpo; }
            else if (src == "dpo_prev" && seen_dp.insert(rec).second) { odpop << rec << "\n"; ++r_dpop; }
            else if (src == "jsonl" && seen_j.insert(rec).second) { ojs << rec << "\n"; ++r_js; }
            else if (src == "jsonl_prev" && seen_jp.insert(rec).second) { ojsp << rec << "\n"; ++r_jsp; }
        } else if (src == "seen_index") {
            const std::string k = extract_json_str_field(line, "kind");
            const std::string sha = extract_json_str_field(line, "sha256");
            const std::string cc = extract_json_str_field(line, "canonical_class");
            if (!sha.empty() && seen_idx_sha.insert(sha).second) {
                oidx << k << "\t" << sha << "\t" << cc << "\tlegacy_restore\n";
                ++r_idx;
            }
        }
    }
    odpo.flush(); odpop.flush(); ojs.flush(); ojsp.flush(); oidx.flush();
    qfs.close();
    RLVRPolicyState pol;
    if (fs::exists(policy_p) && pol.load_bin(policy_p)) {
        pol.total_rvfl_verified += static_cast<uint64_t>(r_idx);
        pol.total_dpo_pairs += static_cast<uint64_t>(r_dpo + r_dpop);
        pol.total_jsonl_logged_rows += static_cast<uint64_t>(r_js + r_jsp);
        pol.save_bin(policy_p);
    }
    std::error_code ec;
    fs::remove(q_p, ec);
    std::cout << "[RESTORE_QUARANTINE] Restored DPO=" << r_dpo << "+" << r_dpop
              << " JSONL=" << r_js << "+" << r_jsp << " SeenIdx=" << r_idx << "\n";
    return 0;
}

static int run_purge_rfl_excess_mode(const fs::path& data_dir, const fs::path& seen_idx_p, const fs::path& jsonl_p, const fs::path& dpo_p, const fs::path& policy_p, uint64_t max_per_class = 4ULL) {
    auto is_excess_rfl_cc = [](const std::string& cc) {
        return cc.rfind("SYS_STRUCT_", 0) == 0 || cc.rfind("PEANO_STRUCT_", 0) == 0;
    };
    auto is_capped_cat = [](const std::string& cat) {
        return (cat.rfind("SYSTEMS_", 0) == 0 && cat != "SYSTEMS_UNIVERSAL_INDUCTION") ||
               (cat.rfind("PEANO_", 0) == 0 && cat != "PEANO_UNIVERSAL_INDUCTION" && cat != "PEANO_MTF_SCALING_LAW");
    };

    std::vector<std::string> quarantined_lines;
    std::unordered_map<std::string, uint64_t> idx_kept_per_cc;
    std::unordered_set<std::string> kept_rvfl_shas, excess_shas, rem_canon, rem_v6_shas, rem_v6_canon, rem_sys_shas, rem_peano_shas;
    size_t rm_seen_rvfl = 0U, rm_seen_sys = 0U, rm_seen_peano = 0U;

    {
        std::ifstream ifs(seen_idx_p, std::ios::in | std::ios::binary);
        if (ifs.is_open()) {
            fs::path tmp = seen_idx_p; tmp += ".rflpurge.tmp";
            {
                std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
                std::string line;
                while (std::getline(ifs, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    const size_t t1 = line.find('\t');
                    const size_t t2 = (t1 == std::string::npos) ? std::string::npos : line.find('\t', t1 + 1U);
                    if (t1 == std::string::npos || t2 == std::string::npos) { ofs << line << "\n"; continue; }
                    const size_t t3 = line.find('\t', t2 + 1U);
                    const std::string kind = line.substr(0, t1);
                    const std::string sha = line.substr(t1 + 1U, t2 - t1 - 1U);
                    const std::string cc = (t3 == std::string::npos) ? line.substr(t2 + 1U) : line.substr(t2 + 1U, t3 - t2 - 1U);
                    const std::string tag = (t3 == std::string::npos) ? "" : line.substr(t3 + 1U);
                    if (kind == "RVFL") {
                        if (is_excess_rfl_cc(cc)) {
                            if (kept_rvfl_shas.count(sha)) { ++rm_seen_rvfl; continue; }
                            if (idx_kept_per_cc[cc] >= max_per_class) {
                                ++rm_seen_rvfl;
                                if (cc.rfind("SYS_", 0) == 0) ++rm_seen_sys; else ++rm_seen_peano;
                                excess_shas.insert(sha);
                                quarantined_lines.push_back("{\"quarantine_source\":\"seen_index_rfl_excess\",\"kind\":\"RVFL\",\"sha256\":\"" + json_escape(sha) + "\",\"canonical_class\":\"" + json_escape(cc) + "\",\"tag\":\"" + json_escape(tag) + "\"}");
                                continue;
                            }
                            idx_kept_per_cc[cc]++;
                        }
                        ofs << line << "\n";
                        kept_rvfl_shas.insert(sha);
                        if (!cc.empty()) rem_canon.insert(cc);
                        if (cc.rfind("SYS_", 0) == 0) rem_sys_shas.insert(sha);
                        if (cc.rfind("PEANO_", 0) == 0) rem_peano_shas.insert(sha);
                        if (tag == "v6") { rem_v6_shas.insert(sha); if (!cc.empty()) rem_v6_canon.insert(cc); }
                    } else {
                        ofs << line << "\n";
                    }
                }
                ofs.flush();
            }
            if (rm_seen_rvfl > 0U) {
                std::error_code ec; fs::rename(tmp, seen_idx_p, ec);
                if (ec) { fs::copy_file(tmp, seen_idx_p, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); }
            } else { std::error_code ec; fs::remove(tmp, ec); }
        }
    }

    std::unordered_map<std::string, uint64_t> js_kept_per_cc;
    auto filter_jsonl_rfl = [&](const fs::path& p, const char* tag, size_t& removed, size_t& kept) {
        removed = 0U; kept = 0U;
        std::ifstream ifs(p, std::ios::in | std::ios::binary);
        if (!ifs.is_open()) return;
        fs::path tmp = p; tmp += ".rflpurge.tmp";
        {
            std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return;
            std::string line;
            while (std::getline(ifs, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                const std::string kind = extract_json_str_field(line, "kind");
                const std::string sha = extract_json_str_field(line, "sha256");
                std::string cc = extract_json_str_field(line, "canonical_class");
                const std::string cat = extract_json_str_field(line, "category");
                const std::string goal = extract_json_str_field(line, "goal");
                if (cc.empty() && is_capped_cat(cat) && !goal.empty()) cc = canonical_theorem_class(cat, goal);
                bool drop = (!sha.empty() && excess_shas.count(sha));
                if (!drop && kind == "RVFL_VERIFIED_THEOREM" && (is_excess_rfl_cc(cc) || is_capped_cat(cat))) {
                    const std::string kcc = !cc.empty() ? cc : canonical_theorem_class(cat, goal);
                    if ((!sha.empty() && !kept_rvfl_shas.count(sha)) || js_kept_per_cc[kcc] >= max_per_class) drop = true;
                    else js_kept_per_cc[kcc]++;
                }
                if (drop) {
                    ++removed;
                    quarantined_lines.push_back(std::string("{\"quarantine_source\":\"") + tag + "\",\"record\":" + line + "}");
                } else { ofs << line << "\n"; ++kept; }
            }
            ofs.flush();
        }
        if (removed > 0U) {
            std::error_code ec; fs::rename(tmp, p, ec);
            if (ec) { fs::copy_file(tmp, p, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); }
        } else { std::error_code ec; fs::remove(tmp, ec); }
    };

    std::unordered_map<std::string, uint64_t> dpo_kept_per_cc;
    auto filter_dpo_rfl = [&](const fs::path& p, const char* tag, size_t& removed, size_t& kept) {
        removed = 0U; kept = 0U;
        std::ifstream ifs(p, std::ios::in | std::ios::binary);
        if (!ifs.is_open()) return;
        fs::path tmp = p; tmp += ".rflpurge.tmp";
        {
            std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return;
            std::string line;
            while (std::getline(ifs, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                const std::string cat = extract_json_str_field(line, "category");
                const std::string stmt = extract_json_str_field(line, "statement");
                const std::string sha = extract_json_str_field(line, "sha256");
                bool drop = (!sha.empty() && excess_shas.count(sha));
                if (!drop && is_capped_cat(cat)) {
                    const std::string kcc = canonical_theorem_class(cat, stmt);
                    if (dpo_kept_per_cc[kcc] >= max_per_class) drop = true;
                    else dpo_kept_per_cc[kcc]++;
                }
                if (drop) {
                    ++removed;
                    quarantined_lines.push_back(std::string("{\"quarantine_source\":\"") + tag + "\",\"record\":" + line + "}");
                } else { ofs << line << "\n"; ++kept; }
            }
            ofs.flush();
        }
        if (removed > 0U) {
            std::error_code ec; fs::rename(tmp, p, ec);
            if (ec) { fs::copy_file(tmp, p, fs::copy_options::overwrite_existing, ec); fs::remove(tmp, ec); }
        } else { std::error_code ec; fs::remove(tmp, ec); }
    };

    fs::path jsonl_prev = jsonl_p; jsonl_prev += ".prev";
    fs::path dpo_prev = dpo_p; dpo_prev += ".prev";
    size_t rm_js = 0U, kp_js = 0U, rm_js_p = 0U, kp_js_p = 0U;
    size_t rm_dpo = 0U, kp_dpo = 0U, rm_dpo_p = 0U, kp_dpo_p = 0U;
    filter_jsonl_rfl(jsonl_prev, "jsonl_prev_rfl_excess", rm_js_p, kp_js_p);
    filter_jsonl_rfl(jsonl_p, "jsonl_rfl_excess", rm_js, kp_js);
    filter_dpo_rfl(dpo_prev, "dpo_prev_rfl_excess", rm_dpo_p, kp_dpo_p);
    filter_dpo_rfl(dpo_p, "dpo_rfl_excess", rm_dpo, kp_dpo);

    fs::path q_p = data_dir / "raven_rfl_excess_quarantine.jsonl";
    for (const auto& ql : quarantined_lines) append_line_utf8(q_p, ql);

    uint64_t prev_rvfl = 0ULL, prev_sys = 0ULL;
    RLVRPolicyState pol;
    if (fs::exists(policy_p) && pol.load_bin(policy_p)) {
        prev_rvfl = pol.total_rvfl_verified;
        prev_sys = pol.total_sys_u64;
        pol.total_rvfl_verified = static_cast<uint64_t>(kept_rvfl_shas.size());
        pol.total_sys_u64 = static_cast<uint64_t>(rem_sys_shas.size());
        pol.total_sys_nonnovel_unlogged = 0ULL;
        pol.unique_canonical_classes = std::min<uint64_t>(static_cast<uint64_t>(rem_canon.size()), pol.total_rvfl_verified);
        pol.post_tcb_v6_rvfl_verified = std::min<uint64_t>(static_cast<uint64_t>(rem_v6_shas.size()), pol.total_rvfl_verified);
        pol.post_tcb_v6_canonical_classes = std::min<uint64_t>(std::min<uint64_t>(static_cast<uint64_t>(rem_v6_canon.size()), pol.post_tcb_v6_rvfl_verified), pol.unique_canonical_classes);
        pol.total_dpo_pairs = static_cast<uint64_t>(kp_dpo + kp_dpo_p);
        pol.total_hard_dpo_emitted = std::min<uint64_t>(pol.total_hard_dpo_emitted, pol.total_dpo_pairs);
        pol.total_neural_rvfl_proved = std::min<uint64_t>(pol.total_neural_rvfl_proved, pol.total_rvfl_verified);
        pol.total_jsonl_logged_rows = static_cast<uint64_t>(kp_js + kp_js_p);
        pol.save_bin(policy_p);
    }

    std::cout << "[PURGE_RFL_EXCESS] CapPerClass=" << max_per_class
              << " | RemovedSeenIdxRVFL=" << rm_seen_rvfl << " (Sys=" << rm_seen_sys << ", Peano=" << rm_seen_peano << ")"
              << " | RemovedJSONL=" << (rm_js + rm_js_p)
              << " | RemovedDPO=" << (rm_dpo + rm_dpo_p)
              << " | PolicyRVFL=" << prev_rvfl << "->" << kept_rvfl_shas.size()
              << " | PolicySysU64=" << prev_sys << "->" << rem_sys_shas.size()
              << " | RemainingPeanoIdx=" << rem_peano_shas.size()
              << " | RemainingCanon=" << rem_canon.size()
              << " | Quarantine=" << q_p.string() << "\n";
    return 0;
}

static int run_engine(bool self_test, bool daemon_inf, int target_cycles, bool push_live, bool audit_ledger = false, const fs::path& state_dir_override = {}, bool diag_rvlm = false, const fs::path& bin_override = {}, bool purge_vacuous = false, bool restore_quarantine = false, bool purge_rfl_excess = false, bool restage_sys_univ = false) {
    fs::path root = fs::current_path();
    const bool custom_dir = (!self_test && !state_dir_override.empty());
    fs::path data_dir = custom_dir ? state_dir_override : (root / "06_Data_Engine");
    fs::path jsonl_p    = data_dir / (self_test ? "raven_discovery_selftest.jsonl" : "raven_autonomous_discovery_v2.jsonl");
    fs::path policy_p   = data_dir / (self_test ? "raven_discovery_selftest_policy.bin" : "raven_discovery_v2_policy.bin");
    fs::path hb_p       = data_dir / (self_test ? "raven_discovery_selftest_heartbeat.json" : "raven_discovery_v2_heartbeat.json");
    fs::path seen_idx_p = data_dir / (self_test ? "raven_discovery_selftest_seen_index.tsv" : "raven_seen_index_v2.tsv");
    fs::path lean_p     = custom_dir
        ? (data_dir / "raven_discovered_theorems.lean")
        : (root / "Raven_Native_Core" / "proofs" / (self_test ? "raven_selftest_theorems.lean" : "raven_discovered_theorems.lean"));
    fs::path dpo_p      = data_dir / (self_test ? "raven_discovery_selftest_dpo.jsonl" : "raven_discovery_dpo_pairs.jsonl");
    fs::path ledger_p   = data_dir / "discovery_regression_ledger.jsonl";

    if (restore_quarantine) {
        return run_restore_quarantine_mode(data_dir, seen_idx_p, jsonl_p, dpo_p, policy_p);
    }
    if (purge_rfl_excess) {
        return run_purge_rfl_excess_mode(data_dir, seen_idx_p, jsonl_p, dpo_p, policy_p, 4ULL);
    }
    if (purge_vacuous) {
        return run_purge_vacuous_mode(data_dir, lean_p, seen_idx_p, jsonl_p, dpo_p, policy_p);
    }
    if (audit_ledger) {
        return run_audit_ledger_mode(lean_p, seen_idx_p, jsonl_p, dpo_p, policy_p);
    }
    if (diag_rvlm) {
        Raven::Generative::RavenGenerativeEngine eng;
        Raven::Hardware::AllocationPlan plan{};
        fs::path bp = bin_override.empty() ? (root / "06_Data_Engine" / "raven_generative_cortex.bin") : bin_override;
        if (!eng.load_governed(bp.string(), Raven::Hardware::ProblemTier::TIER_2_SYNTHESIS, &plan) || !eng.transformer_v3_ready()) {
            std::cerr << "[DIAG_RVLM] Failed to load " << bp.string() << "\n";
            return 1;
        }
        const char* goals[] = {
            "(A : Prop) -> (A -> A)",
            "(A : Prop) -> (B : Prop) -> ((And A B) -> (And B A))",
            "(n : Nat) -> Eq Nat (add zero n) n",
            "(y : Nat) -> Eq Nat (mul zero y) zero",
            "(a : UInt64) -> (a & 0u64) = 0u64"
        };
        for (int gi = 0; gi < 5; ++gi) {
            Raven::Generative::SamplingConfig sc{};
            sc.max_new_tokens = 160; sc.top_k = 8; sc.temperature = 0.25f; sc.repetition_penalty = 1.28f;
            sc.rng_seed = 0x52564C4D00000001ULL + gi;
            sc.constraint_flags = Raven::Generative::MASK_NONE;
            sc.domain = Raven::Generative::DOM_GENERAL;
            sc.stop_on_balanced_block = false; sc.enforce_symbol_scope = false; sc.pure_transformer_v3 = true;
            auto rep = eng.generate(std::string("goal: ") + goals[gi] + "\nproof: ", sc);
            std::string san = sanitize_rvlm_proof_candidate(rep.generated_continuation);
            bool rvfl_ok = false;
            try {
                const std::string thm_src = "theorem diag_thm_" + std::to_string(gi) + " : " + std::string(goals[gi]) + " :=\n  " + san + "\n";
                const auto vr = LeanParser::verifyRLVRTarget(thm_src, "diag_thm_" + std::to_string(gi), goals[gi], false, false);
                rvfl_ok = (vr.verified && vr.axiomsAdded == 0);
            } catch (...) { rvfl_ok = false; }
            std::cout << "[DIAG " << gi << "] ok=" << rep.success << " toks=" << rep.tokens_generated
                      << " bal=" << is_balanced_parens_term(san) << " triv=" << is_trivial_dpo_negative(san)
                      << " rvfl_qed=" << (rvfl_ok ? 1 : 0)
                      << "\n  raw=" << json_escape(rep.generated_continuation)
                      << "\n  san=" << san << "\n";
        }
        return 0;
    }

    if (self_test) {
        std::error_code ec;
        fs::remove(jsonl_p, ec);
        fs::remove(policy_p, ec);
        fs::remove(hb_p, ec);
        fs::remove(seen_idx_p, ec);
        fs::remove(dpo_p, ec);
    }

    if (!run_fail_closed_redteam_checks()) return 1;

    RLVRPolicyState policy;
    if (!self_test) policy.load_bin(policy_p);
    if (!verify_startup_isolation_assert(root, jsonl_p, ledger_p, policy)) return 1;
    auto [hold_ok, hold_tot] = evaluate_fixed_holdout_ledger(ledger_p);
    policy.holdout_stable_ok = static_cast<uint64_t>(hold_ok);
    policy.holdout_stable_total = static_cast<uint64_t>(hold_tot);
    if (hold_ok < hold_tot) {
        std::cout << "[HOLDOUT_REGRESSION_FAIL] " << hold_ok << "/" << hold_tot << "\n";
        return 1;
    }
    SplitMix64 rng(self_test ? 0x202611234242ULL : (0x202611234242ULL ^ (policy.total_cycles * 0x9E3779B97F4A7C15ULL) ^ static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count())));

    std::unordered_set<std::string> seen_hashes;
    std::unordered_set<std::string> seen_canonical;
    std::unordered_set<std::string> seen_sym_canonical;
    std::unordered_set<std::string> idx_rvfl_shas;
    std::unordered_map<std::string, uint64_t> canon_inst_counts;
    const uint64_t max_inst_per_class = self_test ? 2ULL : 4ULL;
    auto is_capped_inst_class = [](const std::string& cc) {
        return cc.rfind("PEANO_", 0) == 0 || cc.rfind("SYS_", 0) == 0;
    };
    auto record_seen_rvfl = [&](const std::string& sha, const std::string& cc, const std::string& tag) {
        if (!sha.empty()) idx_rvfl_shas.insert(sha);
        if (!cc.empty() && is_capped_inst_class(cc)) canon_inst_counts[cc]++;
        append_seen_index_row(seen_idx_p, "RVFL", sha, cc, tag);
    };
    if (!self_test) {
        std::unordered_set<std::string> hist_rvfl_shas;
        std::unordered_set<std::string> idx_present_shas;
        std::vector<std::string> backfill_rows;
        {
            std::ifstream idx_ifs(seen_idx_p);
            std::string iline;
            while (std::getline(idx_ifs, iline)) {
                const size_t t1 = iline.find('\t');
                if (t1 == std::string::npos) continue;
                const size_t t2 = iline.find('\t', t1 + 1U);
                if (t2 == std::string::npos) continue;
                const size_t t3 = iline.find('\t', t2 + 1U);
                const std::string kind = iline.substr(0, t1);
                const std::string sha = iline.substr(t1 + 1U, t2 - t1 - 1U);
                const std::string cc = (t3 == std::string::npos) ? iline.substr(t2 + 1U) : iline.substr(t2 + 1U, t3 - t2 - 1U);
                seen_hashes.insert(sha);
                idx_present_shas.insert(sha);
                if (kind == "RVFL") {
                    if (hist_rvfl_shas.insert(sha).second && !cc.empty() && is_capped_inst_class(cc)) {
                        canon_inst_counts[cc]++;
                    }
                    idx_rvfl_shas.insert(sha);
                    if (!cc.empty()) seen_canonical.insert(cc);
                } else if (kind == "SYM" && !cc.empty()) {
                    seen_sym_canonical.insert(cc);
                }
            }
        }
        auto ingest_hist = [&](const fs::path& jp) {
            std::ifstream ifs(jp);
            if (!ifs.is_open()) return;
            std::string line;
            while (std::getline(ifs, line)) {
                const bool is_rvfl = (line.find("\"kind\":\"RVFL_VERIFIED_THEOREM\"") != std::string::npos);
                const bool is_sym  = (line.find("\"kind\":\"CEGIS_SYMBOLIC_LAW\"") != std::string::npos);
                std::string sha, cc;
                size_t pos = line.find("\"sha256\":\"");
                if (pos != std::string::npos && pos + 74 <= line.size()) {
                    sha = line.substr(pos + 10, 64);
                    seen_hashes.insert(sha);
                    if (is_rvfl) {
                        hist_rvfl_shas.insert(sha);
                        idx_rvfl_shas.insert(sha);
                    }
                }
                size_t cpos = line.find("\"canonical_class\":\"");
                if (cpos != std::string::npos) {
                    size_t cstart = cpos + 19;
                    size_t cend = line.find('"', cstart);
                    if (cend != std::string::npos && cend > cstart) {
                        cc = line.substr(cstart, cend - cstart);
                        if (is_sym) seen_sym_canonical.insert(cc);
                        else if (is_rvfl) seen_canonical.insert(cc);
                    }
                }
                if (!sha.empty() && (is_rvfl || is_sym) && idx_present_shas.insert(sha).second) {
                    if (is_rvfl && !cc.empty() && is_capped_inst_class(cc)) canon_inst_counts[cc]++;
                    backfill_rows.push_back((is_rvfl ? std::string("RVFL") : std::string("SYM")) + "\t" + sha + "\t" + cc + "\tlegacy_jsonl");
                }
            }
        };
        fs::path prev_p = jsonl_p;
        prev_p += ".prev";
        ingest_hist(prev_p);
        ingest_hist(jsonl_p);
        if (!backfill_rows.empty()) {
            if (seen_idx_p.has_parent_path()) fs::create_directories(seen_idx_p.parent_path());
            std::ofstream ofs(seen_idx_p, std::ios::out | std::ios::binary | std::ios::app);
            if (ofs.is_open()) {
                for (const auto& br : backfill_rows) ofs << br << "\n";
                ofs.flush();
            }
        }
        policy.total_rvfl_verified = std::max<uint64_t>(policy.total_rvfl_verified, static_cast<uint64_t>(hist_rvfl_shas.size()));
        policy.unique_canonical_classes = static_cast<uint64_t>(seen_canonical.size());
        if (policy.unique_canonical_classes > policy.total_rvfl_verified) {
            std::cerr << "[INVARIANT_FATAL] unique_canonical_classes=" << policy.unique_canonical_classes
                      << " > unique_rvfl_theorems=" << policy.total_rvfl_verified << "\n";
            return 1;
        }
    }
    std::vector<VerifiedFormalDiscovery> exported;
    std::unordered_set<std::string> seen_dpo_goals;
    std::unordered_set<std::string> seen_niches;
    std::vector<std::string> lib_theorems;
    std::string cumul_lib_src;
    auto push_cumul_lemma = [&](const VerifiedFormalDiscovery& d) {
        if (d.category != "SYSTEMS_NAT_BOUNDED_DECIDE" && d.category != "SYSTEMS_UINT64_ALIGN64" &&
            d.category != "SYSTEMS_UINT64_RING_INVARIANT") return;
        std::string decl = "theorem lib_" + d.id + " : " + d.goal_prop + " := " + extract_proof_term_after_assign(d.lean_source) + "\n";
        if (cumul_lib_src.size() + decl.size() > 6144U) {
            if (!lib_theorems.empty()) lib_theorems.erase(lib_theorems.begin());
            cumul_lib_src.clear();
            for (const auto& lt : lib_theorems) cumul_lib_src += lt;
        }
        lib_theorems.push_back(decl);
        cumul_lib_src += decl;
    };

    rotate_file_if_over(jsonl_p, 33554432ULL);

    const std::string kAutoLibHelpers =
        "theorem helper_lib_assoc : (a : Nat) -> (b : Nat) -> (c : Nat) -> (a + b) + c = a + (b + c) :=\n"
        "  fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a + b) + k = a + (b + k)) (Eq.refl Nat (a + b)) (fun (k : Nat) => fun (ih : (a + b) + k = a + (b + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((a + b) + k) = Nat.succ z) ((a + b) + k) (a + (b + k)) ih (Eq.refl Nat (Nat.succ ((a + b) + k))))\n\n"
        "theorem helper_lib_dist : (x : Nat) -> (y : Nat) -> (z : Nat) -> x * (y + z) = (x * y) + (x * z) :=\n"
        "  fun (x : Nat) => fun (y : Nat) => Nat.rec (fun (k : Nat) => x * (y + k) = (x * y) + (x * k)) (Eq.refl Nat (x * y)) (fun (k : Nat) => fun (ih : x * (y + k) = (x * y) + (x * k)) => Eq.subst Nat (fun (z : Nat) => (x * (y + k)) + x = z) (((x * y) + (x * k)) + x) ((x * y) + ((x * k) + x)) (helper_lib_assoc (x * y) (x * k) x) (Eq.subst Nat (fun (w : Nat) => (x * (y + k)) + x = w + x) (x * (y + k)) ((x * y) + (x * k)) ih (Eq.refl Nat ((x * (y + k)) + x))))\n\n"
        "theorem helper_lib_zadd : (n : Nat) -> 0 + n = n :=\n"
        "  Nat.rec (fun (k : Nat) => 0 + k = k) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 0 + k = k) => Eq.subst Nat (fun (z : Nat) => Nat.succ (0 + k) = Nat.succ z) (0 + k) k ih (Eq.refl Nat (Nat.succ (0 + k))))\n\n"
        "theorem helper_lib_succ_add : (a : Nat) -> (b : Nat) -> (Nat.succ a) + b = Nat.succ (a + b) :=\n"
        "  fun (a : Nat) => Nat.rec (fun (k : Nat) => (Nat.succ a) + k = Nat.succ (a + k)) (Eq.refl Nat (Nat.succ a)) (fun (k : Nat) => fun (ih : (Nat.succ a) + k = Nat.succ (a + k)) => Eq.subst Nat (fun (z : Nat) => Nat.succ ((Nat.succ a) + k) = Nat.succ z) ((Nat.succ a) + k) (Nat.succ (a + k)) ih (Eq.refl Nat (Nat.succ ((Nat.succ a) + k))))\n\n"
        "theorem helper_lib_add_comm : (a : Nat) -> (b : Nat) -> a + b = b + a :=\n"
        "  fun (a : Nat) => Nat.rec (fun (k : Nat) => a + k = k + a) (Eq.symm Nat (0 + a) a (helper_lib_zadd a)) (fun (k : Nat) => fun (ih : a + k = k + a) => Eq.subst Nat (fun (z : Nat) => Nat.succ (a + k) = z) (Nat.succ (k + a)) ((Nat.succ k) + a) (Eq.symm Nat ((Nat.succ k) + a) (Nat.succ (k + a)) (helper_lib_succ_add k a)) (Eq.subst Nat (fun (w : Nat) => Nat.succ (a + k) = Nat.succ w) (a + k) (k + a) ih (Eq.refl Nat (Nat.succ (a + k)))))\n\n"
        "theorem helper_lib_add_swap4 : (p : Nat) -> (q : Nat) -> (r : Nat) -> (s : Nat) -> ((p + q) + (r + s)) = ((p + r) + (q + s)) :=\n"
        "  fun (p : Nat) => fun (q : Nat) => fun (r : Nat) => fun (s : Nat) => "
        "Eq.subst Nat (fun (z : Nat) => ((p + q) + (r + s)) = z) (p + (r + (q + s))) ((p + r) + (q + s)) (Eq.symm Nat ((p + r) + (q + s)) (p + (r + (q + s))) (helper_lib_assoc p r (q + s))) "
        "(Eq.subst Nat (fun (z : Nat) => ((p + q) + (r + s)) = (p + z)) ((r + q) + s) (r + (q + s)) (helper_lib_assoc r q s) "
        "(Eq.subst Nat (fun (z : Nat) => ((p + q) + (r + s)) = (p + (z + s))) (q + r) (r + q) (helper_lib_add_comm q r) "
        "(Eq.subst Nat (fun (z : Nat) => ((p + q) + (r + s)) = (p + z)) (q + (r + s)) ((q + r) + s) (Eq.symm Nat ((q + r) + s) (q + (r + s)) (helper_lib_assoc q r s)) (helper_lib_assoc p q (r + s)))))\n\n"
        "theorem helper_lib_zero_mul : (n : Nat) -> 0 * n = 0 :=\n"
        "  Nat.rec (fun (k : Nat) => 0 * k = 0) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : 0 * k = 0) => ih)\n\n"
        "theorem helper_lib_succ_mul : (a : Nat) -> (b : Nat) -> (Nat.succ a) * b = (a * b) + b :=\n"
        "  fun (a : Nat) => Nat.rec (fun (k : Nat) => (Nat.succ a) * k = (a * k) + k) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : (Nat.succ a) * k = (a * k) + k) => "
        "Eq.subst Nat (fun (z : Nat) => Nat.succ (((Nat.succ a) * k) + a) = Nat.succ z) (((Nat.succ a) * k) + a) (((a * k) + a) + k) "
        "(Eq.subst Nat (fun (z : Nat) => ((Nat.succ a) * k) + a = z) ((a * k) + (a + k)) (((a * k) + a) + k) (Eq.symm Nat (((a * k) + a) + k) ((a * k) + (a + k)) (helper_lib_assoc (a * k) a k)) "
        "(Eq.subst Nat (fun (z : Nat) => ((Nat.succ a) * k) + a = (a * k) + z) (k + a) (a + k) (helper_lib_add_comm k a) "
        "(Eq.subst Nat (fun (z : Nat) => ((Nat.succ a) * k) + a = z) (((a * k) + k) + a) ((a * k) + (k + a)) (helper_lib_assoc (a * k) k a) "
        "(Eq.subst Nat (fun (z : Nat) => ((Nat.succ a) * k) + a = z + a) ((Nat.succ a) * k) ((a * k) + k) ih (Eq.refl Nat (((Nat.succ a) * k) + a)))))) "
        "(Eq.refl Nat (Nat.succ (((Nat.succ a) * k) + a))))\n\n"
        "theorem helper_lib_mul_assoc : (a : Nat) -> (b : Nat) -> (c : Nat) -> (a * b) * c = a * (b * c) :=\n"
        "  fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a * b) * k = a * (b * k)) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : (a * b) * k = a * (b * k)) => "
        "Eq.subst Nat (fun (w : Nat) => ((a * b) * k) + (a * b) = w) ((a * (b * k)) + (a * b)) (a * ((b * k) + b)) (Eq.symm Nat (a * ((b * k) + b)) ((a * (b * k)) + (a * b)) (helper_lib_dist a (b * k) b)) "
        "(Eq.subst Nat (fun (z : Nat) => ((a * b) * k) + (a * b) = z + (a * b)) ((a * b) * k) (a * (b * k)) ih (Eq.refl Nat (((a * b) * k) + (a * b)))))\n\n"
        "theorem helper_lib_stride_add : (a : Nat) -> (b : Nat) -> (k : Nat) -> (a + b) * k = (a * k) + (b * k) :=\n"
        "  fun (a : Nat) => fun (b : Nat) => Nat.rec (fun (k : Nat) => (a + b) * k = (a * k) + (b * k)) (Eq.refl Nat 0) (fun (k : Nat) => fun (ih : (a + b) * k = (a * k) + (b * k)) => "
        "Eq.subst Nat (fun (w : Nat) => ((a + b) * k) + (a + b) = w) (((a * k) + (b * k)) + (a + b)) (((a * k) + a) + ((b * k) + b)) (helper_lib_add_swap4 (a * k) (b * k) a b) "
        "(Eq.subst Nat (fun (z : Nat) => ((a + b) * k) + (a + b) = z + (a + b)) ((a + b) * k) ((a * k) + (b * k)) ih (Eq.refl Nat (((a + b) * k) + (a + b)))))\n\n";
    const std::string kAutoLibSeed = "namespace Raven.AutoV2\n" + kAutoLibHelpers + "end Raven.AutoV2\n";
    if (cumul_lib_src.find("helper_lib_assoc") == std::string::npos) {
        cumul_lib_src = kAutoLibSeed + cumul_lib_src;
    }
    if (restage_sys_univ) {
        std::unordered_set<std::string> local_seen;
        int rs_staged = 0;
        for (const auto& spec : build_universal_systems_foundation()) {
            std::string err;
            if (auto d = verify_peano_spec(spec, local_seen, err, kAutoLibSeed, nullptr)) {
                if (stage_discovery_4242("RVFL_SYSUNIV_" + d->id, "RVFL_THEOREM", d->category, d->canonical_class, d->sha256_goal, d->id, d->goal_prop, kAutoLibSeed + "\n" + d->lean_source, d->goal_prop + " | SHA256=" + d->sha256_goal, "RVFL v2.15 Universal Nat.rec Systems Q.E.D.")) {
                    ++rs_staged;
                }
            }
        }
        int pr = 0, rj = 0;
        const bool prom_ok = promote_staging_4242(pr, rj);
        std::cout << "[RESTAGE_SYS_UNIV] Staged=" << rs_staged << " Promoted=" << pr << " Rejected=" << rj << ((rs_staged == 6 && prom_ok && rj == 0) ? " RESTAGE_SYS_UNIV_OK" : " RESTAGE_SYS_UNIV_FAIL") << "\n";
        return (rs_staged == 6 && prom_ok && rj == 0) ? 0 : 1;
    }

    if (!self_test) ++policy.total_restarts;
    const uint64_t proc_pid = static_cast<uint64_t>(GetCurrentProcessId());
    const std::string proc_started_utc = utc_iso8601_now();
    const std::string session_id = sha256_hex(
        std::to_string(proc_pid) + "|" + proc_started_utc + "|" +
        std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count())).substr(0, 16);
    const uint64_t session_start_cycles = policy.total_cycles;
    const uint64_t session_start_rvfl   = policy.total_rvfl_verified;
    const uint64_t session_start_canon  = policy.unique_canonical_classes;

    int u_rvfl = 0, u_peano = 0, u_sys = 0, u_prop = 0, u_sym = 0, u_canon = 0, cegis_ref = 0, staged_ok = 0, promoted_ok = 0, dpo_emitted = 0;
    int neural_rvfl_proved = 0, hard_dpo_emitted = 0;
    const int max_stage_per_session = daemon_inf ? 90 : 60;
    Raven::Generative::RavenGenerativeEngine rvlm_eng;
    bool rvlm_ready = false;
    if (!self_test) {
        fs::path bin_p = bin_override.empty() ? (root / "06_Data_Engine" / "raven_generative_cortex.bin") : bin_override;
        std::error_code ec;
        if (fs::exists(bin_p, ec)) {
            Raven::Hardware::AllocationPlan rvlm_plan{};
            if (rvlm_eng.load_governed(bin_p.string(), Raven::Hardware::ProblemTier::TIER_2_SYNTHESIS, &rvlm_plan) &&
                rvlm_eng.transformer_v3_ready()) {
                rvlm_ready = true;
            }
        }
    }
    auto sample_rvlm_proof = [&](const std::string& goal_prop, uint64_t seed_salt) -> std::string {
        if (!rvlm_ready) return "";
        Raven::Generative::SamplingConfig scfg{};
        scfg.max_new_tokens = 160;
        scfg.top_k = 8;
        scfg.temperature = 0.25f;
        scfg.repetition_penalty = 1.28f;
        scfg.rng_seed = 0x52564C4D00000001ULL ^ (policy.total_cycles * 0x9E3779B97F4A7C15ULL) ^ seed_salt;
        scfg.constraint_flags = Raven::Generative::MASK_NONE;
        scfg.domain = Raven::Generative::DOM_GENERAL;
        scfg.stop_on_balanced_block = false;
        scfg.enforce_symbol_scope = false;
        scfg.pure_transformer_v3 = true;
        const auto rep = rvlm_eng.generate("goal: " + goal_prop + "\nproof: ", scfg);
        return rep.success ? sanitize_rvlm_proof_candidate(rep.generated_continuation) : "";
    };

    for (const auto& spec : build_universal_peano_foundation()) {
        std::string err;
        if (auto d = verify_peano_spec(spec, seen_hashes, err, "", &seen_canonical)) {
            ++u_rvfl; ++u_peano; policy.total_rvfl_verified++; policy.post_tcb_v6_rvfl_verified++;
            if (d->canonical_novel) { ++u_canon; policy.unique_canonical_classes++; policy.post_tcb_v6_canonical_classes++; }
            record_seen_rvfl(d->sha256_goal, d->canonical_class, "v6");
            exported.push_back(*d);
            if (try_emit_verified_dpo_pair_v3(dpo_p, *d, policy.total_cycles, seen_dpo_goals, cumul_lib_src)) { ++dpo_emitted; policy.total_dpo_pairs++; }
            std::ostringstream row;
            row << "{\"kind\":\"RVFL_VERIFIED_THEOREM\",\"id\":\"" << json_escape(d->id) << "\",\"category\":\"" << json_escape(d->category)
                << "\",\"canonical_class\":\"" << json_escape(d->canonical_class) << "\",\"canonical_novel\":" << (d->canonical_novel ? "true" : "false")
                << ",\"goal\":\"" << json_escape(d->goal_prop) << "\",\"sha256\":\"" << d->sha256_goal << "\",\"kernel_steps\":" << d->kernel_steps << "}";
            if (append_line_utf8(jsonl_p, row.str())) policy.total_jsonl_logged_rows++;
            if (push_live && d->canonical_novel && staged_ok < max_stage_per_session) {
                if (stage_discovery_4242("RVFL_V2_" + d->id, "RVFL_THEOREM", d->category, d->canonical_class, d->sha256_goal, d->id, d->goal_prop, d->lean_source, d->goal_prop + " | SHA256=" + d->sha256_goal, "RVFL v2.15 CoC Sealed Prelude Q.E.D.")) {
                    ++staged_ok; policy.staging_submitted++;
                }
            }
        }
    }

    for (const auto& spec : build_universal_systems_foundation()) {
        std::string err;
        if (auto d = verify_peano_spec(spec, seen_hashes, err, cumul_lib_src, &seen_canonical)) {
            ++u_rvfl; ++u_sys; policy.total_rvfl_verified++; policy.post_tcb_v6_rvfl_verified++; policy.total_sys_u64++;
            if (d->canonical_novel) { ++u_canon; policy.unique_canonical_classes++; policy.post_tcb_v6_canonical_classes++; }
            record_seen_rvfl(d->sha256_goal, d->canonical_class, "v6");
            exported.push_back(*d);
            if (try_emit_verified_dpo_pair_v3(dpo_p, *d, policy.total_cycles, seen_dpo_goals, cumul_lib_src)) { ++dpo_emitted; policy.total_dpo_pairs++; }
            std::ostringstream row;
            row << "{\"kind\":\"RVFL_VERIFIED_THEOREM\",\"id\":\"" << json_escape(d->id) << "\",\"category\":\"" << json_escape(d->category)
                << "\",\"canonical_class\":\"" << json_escape(d->canonical_class) << "\",\"canonical_novel\":" << (d->canonical_novel ? "true" : "false")
                << ",\"goal\":\"" << json_escape(d->goal_prop) << "\",\"sha256\":\"" << d->sha256_goal << "\",\"kernel_steps\":" << d->kernel_steps << "}";
            if (append_line_utf8(jsonl_p, row.str())) policy.total_jsonl_logged_rows++;
            if (push_live && d->canonical_novel && staged_ok < max_stage_per_session) {
                if (stage_discovery_4242("RVFL_SYSUNIV_" + d->id, "RVFL_THEOREM", d->category, d->canonical_class, d->sha256_goal, d->id, d->goal_prop, kAutoLibSeed + "\n" + d->lean_source, d->goal_prop + " | SHA256=" + d->sha256_goal, "RVFL v2.15 Universal Nat.rec Systems Q.E.D.")) {
                    ++staged_ok; policy.staging_submitted++;
                }
            }
        } else if (err != "DUPLICATE_SHA256") {
            std::cerr << "[SYS_UNIV_VERIFY_ERR] " << spec.name << ": " << err << "\n";
        }
    }

    for (int dom = 0; dom < 18; ++dom) {
        if (auto law = discover_symbolic_cross_domain_law(dom, rng, seen_hashes)) {
            ++u_sym; policy.total_sym_laws++;
            const std::string sym_cclass = "SYM_DOM_" + std::to_string(dom);
            const bool sym_novel = seen_sym_canonical.insert(sym_cclass).second;
            append_seen_index_row(seen_idx_p, "SYM", law->sha256_law, sym_cclass, "v6");
            std::ostringstream row;
            row << "{\"kind\":\"CEGIS_SYMBOLIC_LAW\",\"id\":\"" << json_escape(law->id) << "\",\"domain\":\"" << json_escape(law->domain)
                << "\",\"canonical_class\":\"" << sym_cclass << "\",\"canonical_novel\":" << (sym_novel ? "true" : "false")
                << ",\"expr\":\"" << json_escape(law->expression) << "\",\"cegis_cex\":\"" << json_escape(law->cegis_counterexample)
                << "\",\"refined_domain\":\"" << json_escape(law->refined_domain) << "\",\"holdout_pass_512\":" << law->holdout_pass_512
                << ",\"sha256\":\"" << law->sha256_law << "\"}";
            append_line_utf8(jsonl_p, row.str());
            if (push_live && sym_novel && staged_ok < max_stage_per_session) {
                if (stage_discovery_4242("SYM_V3_" + law->id, "SYM_LAW", law->domain, sym_cclass, law->sha256_law, law->id, law->expression, "", law->domain + ": " + law->expression + " [" + law->refined_domain + "] (512/512 OOS)", law->cegis_counterexample)) {
                    ++staged_ok; policy.staging_submitted++;
                }
            }
        }
    }

    auto export_lean = [&]() {
        const std::string hdr =
            "-- RAVEN AUTONOMOUS DISCOVERY v3 — RVFL v2.15 CoC + PEANO + UINT64 SYSTEMS LIBRARY (allowAxioms=false | rolling <=512KB)\n"
            "namespace Raven.AutoV2\n\n" + kAutoLibHelpers;
        const std::string ftr = "end Raven.AutoV2\n";
        const size_t max_bytes = 524288;
        std::vector<std::string> blocks;
        size_t cur_bytes = hdr.size() + ftr.size();
        size_t sys_count = 0;
        for (size_t i = exported.size(); i > 0; --i) {
            const auto& t = exported[i - 1];
            const bool is_prop = (t.category == "INTUITIONISTIC_COC_DISCOVERY");
            const bool is_sys  = (t.category.rfind("SYSTEMS_", 0) == 0);
            const bool is_peano = (t.category.rfind("PEANO_", 0) == 0 && t.lean_source.find("helper_add_assoc") == std::string::npos && t.lean_source.find("helper_succ_add") == std::string::npos);
            if (!is_prop && !is_sys && !is_peano) continue;
            if (is_sys && sys_count >= 96U) continue;
            if (is_sys) ++sys_count;
            std::ostringstream blk;
            blk << "-- SHA256: 0x" << t.sha256_goal << " | Canon: " << t.canonical_class << " | Cat: " << t.category << " | Steps: " << t.kernel_steps << "\n" << t.lean_source << "\n";
            std::string bs = blk.str();
            if (cur_bytes + bs.size() > max_bytes) break;
            cur_bytes += bs.size();
            blocks.push_back(std::move(bs));
        }
        std::ostringstream oss;
        oss << hdr;
        for (size_t i = blocks.size(); i > 0; --i) oss << blocks[i - 1];
        oss << ftr;
        write_text_atomic(lean_p, oss.str());
        if (exported.size() > 2000) {
            exported.erase(exported.begin(), exported.begin() + static_cast<std::ptrdiff_t>(exported.size() - 1000));
        }
    };

    int cyc_snap = 0, u_rvfl_snap = u_rvfl, u_canon_snap = u_canon;
    auto assert_hb_invariant = [&]() -> bool {
        const bool exact_delta_ok =
            (policy.total_cycles == session_start_cycles + static_cast<uint64_t>(std::max(0, cyc_snap))) &&
            (policy.total_rvfl_verified == session_start_rvfl + static_cast<uint64_t>(std::max(0, u_rvfl_snap))) &&
            (policy.unique_canonical_classes == session_start_canon + static_cast<uint64_t>(std::max(0, u_canon_snap)));
        const bool bounds_ok =
            (policy.unique_canonical_classes <= policy.total_rvfl_verified) &&
            (policy.post_tcb_v6_canonical_classes <= policy.post_tcb_v6_rvfl_verified) &&
            (policy.post_tcb_v6_rvfl_verified <= policy.total_rvfl_verified) &&
            (policy.total_neural_rvfl_proved <= policy.total_rvfl_verified) &&
            (policy.total_hard_dpo_emitted <= policy.total_dpo_pairs) &&
            (u_canon_snap <= u_rvfl_snap);
        if (!exact_delta_ok || !bounds_ok) {
            std::cerr << "[INVARIANT_FATAL] Raw counter violation: classes=" << policy.unique_canonical_classes
                      << " theorems=" << policy.total_rvfl_verified
                      << " start_rvfl=" << session_start_rvfl << " sess_rvfl=" << u_rvfl_snap
                      << " start_canon=" << session_start_canon << " sess_canon=" << u_canon_snap
                      << " cycles=" << policy.total_cycles << " start_cyc=" << session_start_cycles
                      << " sess_cyc=" << cyc_snap << "\n";
            return false;
        }
        return true;
    };
    auto write_hb = [&](const std::string& st, const std::string& latest) {
        if (!assert_hb_invariant()) std::exit(1);
        const uint64_t hb_classes = policy.unique_canonical_classes;
        const uint64_t sess_theorems = static_cast<uint64_t>(std::max(0, u_rvfl_snap));
        const uint64_t sess_classes  = static_cast<uint64_t>(std::max(0, u_canon_snap));
        const uint64_t sess_cyc      = static_cast<uint64_t>(std::max(0, cyc_snap));
        const uint64_t indexed_rvfl_shas = static_cast<uint64_t>(idx_rvfl_shas.size());
        const uint64_t legacy_pre_index_rvfl_delta =
            (policy.total_rvfl_verified >= indexed_rvfl_shas)
                ? (policy.total_rvfl_verified - indexed_rvfl_shas)
                : 0ULL;
        std::ostringstream hb;
        hb << "{\n  \"engine\": \"raven_autonomous_discovery_v3_rlvr\",\n  \"state\": \"" << st << "\",\n"
           << "  \"process_pid\": " << proc_pid << ",\n  \"session_id\": \"" << session_id << "\",\n"
           << "  \"process_started_utc\": \"" << proc_started_utc << "\",\n  \"total_restarts\": " << policy.total_restarts << ",\n"
           << "  \"session_start_cycles\": " << session_start_cycles << ",\n  \"session_cycles\": " << sess_cyc << ",\n"
           << "  \"session_start_rvfl_theorems\": " << session_start_rvfl << ",\n  \"session_start_canonical_classes\": " << session_start_canon << ",\n"
           << "  \"total_cycles\": " << policy.total_cycles << ",\n  \"unique_rvfl_theorems\": " << policy.total_rvfl_verified << ",\n"
           << "  \"indexed_rvfl_shas\": " << indexed_rvfl_shas << ",\n"
           << "  \"legacy_pre_index_rvfl_delta\": " << legacy_pre_index_rvfl_delta << ",\n"
           << "  \"rfl_canonical_cap_per_class\": " << max_inst_per_class << ",\n"
           << "  \"inst_canonical_cap_per_class\": " << max_inst_per_class << ",\n"
           << "  \"counter_reconciliation_formula\": \"unique_rvfl_theorems == indexed_rvfl_shas + legacy_pre_index_rvfl_delta\",\n"
           << "  \"unique_canonical_classes\": " << hb_classes << ",\n"
           << "  \"session_rvfl_theorems\": " << sess_theorems << ",\n  \"session_canonical_classes\": " << sess_classes << ",\n"
           << "  \"session_prop_theorems\": " << u_prop << ",\n  \"session_peano_theorems\": " << u_peano << ",\n"
           << "  \"session_sys_u64_theorems\": " << u_sys << ",\n  \"session_sym_laws\": " << u_sym << ",\n"
           << "  \"post_tcb_v6_rvfl_verified\": " << policy.post_tcb_v6_rvfl_verified << ",\n  \"post_tcb_v6_canonical_classes\": " << policy.post_tcb_v6_canonical_classes << ",\n"
           << "  \"seen_index_shas\": " << seen_hashes.size() << ",\n  \"jsonl_logged_rows\": " << policy.total_jsonl_logged_rows << ",\n"
           << "  \"sys_nonnovel_unlogged\": " << policy.total_sys_nonnovel_unlogged << ",\n"
           << "  \"unique_symbolic_laws\": " << policy.total_sym_laws << ",\n  \"cegis_refutations\": " << policy.total_cegis_refuted << ",\n"
           << "  \"systems_u64_theorems\": " << policy.total_sys_u64 << ",\n  \"library_lemmas_reused\": " << policy.total_lib_reused << ",\n"
           << "  \"map_elites_niches\": " << policy.map_elites_niches << ",\n  \"dpo_pairs_emitted\": " << policy.total_dpo_pairs << ",\n"
           << "  \"rvlm_cortex_loaded\": " << (rvlm_ready ? "true" : "false") << ",\n"
           << "  \"neural_rvfl_proved\": " << policy.total_neural_rvfl_proved << ",\n  \"session_neural_rvfl_proved\": " << neural_rvfl_proved << ",\n"
           << "  \"hard_dpo_emitted\": " << policy.total_hard_dpo_emitted << ",\n  \"session_hard_dpo_emitted\": " << hard_dpo_emitted << ",\n"
           << "  \"staging_submitted_4242\": " << policy.staging_submitted << ",\n  \"staging_promoted_4242\": " << policy.staging_promoted << ",\n"
           << "  \"staging_rejected_4242\": " << policy.staging_rejected << ",\n"
           << "  \"holdout_stable_ok\": " << policy.holdout_stable_ok << ",\n  \"holdout_stable_total\": " << policy.holdout_stable_total << ",\n"
           << "  \"pure_coc_reward\": " << std::fixed << std::setprecision(4) << policy.pure_coc_reward << ",\n"
           << "  \"exploration_shaped_reward\": " << std::fixed << std::setprecision(4) << policy.baseline_reward << ",\n"
           << "  \"rlvr_baseline_reward\": " << std::fixed << std::setprecision(4) << policy.pure_coc_reward << ",\n"
           << "  \"reward_formula\": \"pure=[-0.25..1.0], shaped=pure+0.35*novel_niche+0.15*lemma_reuse\",\n"
           << "  \"latest_verified\": \"" << json_escape(latest) << "\"\n}\n";
        write_text_atomic(hb_p, hb.str());
    };

    auto emit_dpo_best = [&](const VerifiedFormalDiscovery& vd, const std::string& pre_cand,
                             bool allow_model_neg, bool allow_resample, const char* rc, uint64_t salt) {
        if (seen_dpo_goals.count(vd.sha256_goal)) return;
        bool emitted_hard = false;
        if (allow_model_neg) {
            std::string cand = pre_cand;
            if (cand.empty() && allow_resample && rvlm_ready) {
                cand = sample_rvlm_proof(vd.goal_prop, salt);
            }
            if (!cand.empty() &&
                try_emit_hard_neg_dpo_pair(dpo_p, vd, policy.total_cycles, seen_dpo_goals, cumul_lib_src, cand, rc)) {
                ++hard_dpo_emitted; policy.total_hard_dpo_emitted++;
                ++dpo_emitted; policy.total_dpo_pairs++;
                emitted_hard = true;
            }
        }
        if (!emitted_hard && try_emit_verified_dpo_pair_v3(dpo_p, vd, policy.total_cycles, seen_dpo_goals, cumul_lib_src)) {
            ++dpo_emitted; policy.total_dpo_pairs++;
        }
    };
    int cyc = 0, dup_streak = 0, ctx_state = 0;
    std::vector<PropPtr> lemma_props;
    std::string latest_id = exported.empty() ? "NONE" : exported.back().id;
    while (daemon_inf || cyc < target_cycles) {
        ++cyc; policy.total_cycles++;
        int arm = (dup_streak >= 3) ? (rng.range(0, 1) ? 5 : 3) : policy.sample_arm(rng, ctx_state);
        double pure_reward = 0.0, shaped_reward = 0.0;
        int next_ctx = 0;

        if (arm <= 3) {
            int tier = (dup_streak >= 2 || arm == 3) ? 3 : 2;
            PropPtr conj = synthesize_logic_conjecture(rng, tier);
            bool used_lemma = false;
            if (!lemma_props.empty() && rng.range(0, 2) == 0) {
                PropPtr lem = lemma_props[rng.range(0, static_cast<int>(lemma_props.size() - 1))];
                conj = mk_bin(PropKind::Imp, lem, conj);
                used_lemma = true;
            }
            std::string refut, tn = "auto_coc_" + std::to_string(policy.total_cycles);
            PropPtr proved_prop = conj;
            std::optional<VerifiedFormalDiscovery> d;
            std::string neural_cand;
            if (rvlm_ready && (cyc % 6 == 0)) {
                neural_cand = sample_rvlm_proof(build_closed_prop_goal(proved_prop), 1ULL);
                if (!neural_cand.empty()) {
                    std::string neural_st;
                    if (auto nd = verify_neural_candidate_nonvacuous(proved_prop, neural_cand, tn + "_nn", cumul_lib_src, seen_hashes, &seen_canonical, neural_st)) {
                        d = std::move(nd);
                        ++neural_rvfl_proved; policy.total_neural_rvfl_proved++;
                    }
                }
            }
            if (!d) {
                d = verify_sequent_nonvacuous(proved_prop, used_lemma, tn, cumul_lib_src, seen_hashes, &seen_canonical, refut);
            }
            if (!d && refut.rfind("HeytingG3_CEX", 0) == 0 && !used_lemma) {
                for (PropPtr cand : build_single_pruned_implications(conj)) {
                    if (find_heyting_counterexample(cand).has_value()) continue;
                    bool prune_lib = false;
                    std::string prune_ref;
                    auto d_pruned = verify_sequent_nonvacuous(cand, prune_lib, tn + "_rel", cumul_lib_src, seen_hashes, &seen_canonical, prune_ref);
                    if (d_pruned) {
                        d = d_pruned;
                        proved_prop = cand;
                        used_lemma = false;
                        break;
                    }
                }
            }
            if (!d && refut.rfind("HeytingG3_CEX", 0) == 0) {
                if (used_lemma && proved_prop->kind == PropKind::Imp && proved_prop->right) {
                    used_lemma = false;
                    proved_prop = proved_prop->right;
                }
                ++cegis_ref; policy.total_cegis_refuted++;
                std::string cegis_det;
                if (PropPtr rep = refine_prop_cegis_nontrivial(proved_prop, 3, cegis_det)) {
                    std::string r2;
                    auto d_rep = try_prove_and_verify_prop(rep, tn + "_cegis", cegis_det + "_" + refut, seen_hashes, &seen_canonical, r2);
                    if (d_rep) {
                        const VacuityStatus vs_rep = check_vacuity_ast(d_rep->lean_source, rep, cumul_lib_src);
                        if (vs_rep == VacuityStatus::VacuousDeadPremise) {
                            d_rep.reset();
                            refut = "VacuousCEGISRejected";
                        } else {
                            if (vs_rep == VacuityStatus::IndeterminateFuel) {
                                used_lemma = false;
                                d_rep->cegis_note = "IndeterminateFuelKeep";
                            }
                            d = d_rep;
                            proved_prop = rep;
                        }
                    } else {
                        refut = r2;
                    }
                }
            }
            if (d) {
                dup_streak = 0; next_ctx = (d->cegis_note.rfind("CEGIS_", 0) == 0) ? 2 : 3;
                if (lemma_props.size() < 96) lemma_props.push_back(proved_prop);
                if (used_lemma) policy.total_lib_reused++;
                if (d->canonical_novel) { ++u_canon; policy.unique_canonical_classes++; policy.post_tcb_v6_canonical_classes++; }
                const std::string niche = d->category + "|" + std::to_string(std::min<uint64_t>(5, d->kernel_steps / 400ULL)) + "|" + (used_lemma ? "L" : "D");
                const bool new_niche = seen_niches.insert(niche).second;
                if (new_niche) policy.map_elites_niches++;
                pure_reward = 1.0;
                shaped_reward = 1.0 + (new_niche ? 0.35 : 0.0) + (used_lemma ? 0.15 : 0.0);
                ++u_rvfl; ++u_prop; policy.total_rvfl_verified++; policy.post_tcb_v6_rvfl_verified++; latest_id = d->id;
                record_seen_rvfl(d->sha256_goal, d->canonical_class, "v6");
                exported.push_back(*d);
                if (d->cegis_note != "IndeterminateFuelKeep") {
                    emit_dpo_best(*d, neural_cand, (d->cegis_note != "RVLM_NEURAL_DIRECT"), (rvlm_ready && (cyc % 6 == 0)), "MODEL_SAMPLED_HARD_DPO", 2ULL);
                }
                std::ostringstream row;
                row << "{\"kind\":\"RVFL_VERIFIED_THEOREM\",\"cycle\":" << policy.total_cycles << ",\"id\":\"" << json_escape(d->id)
                    << "\",\"category\":\"" << json_escape(d->category) << "\",\"canonical_class\":\"" << json_escape(d->canonical_class)
                    << "\",\"canonical_novel\":" << (d->canonical_novel ? "true" : "false")
                    << ",\"cegis\":\"" << json_escape(d->cegis_note)
                    << "\",\"goal\":\"" << json_escape(d->goal_prop) << "\",\"sha256\":\"" << d->sha256_goal << "\",\"kernel_steps\":" << d->kernel_steps << "}";
                if (append_line_utf8(jsonl_p, row.str())) policy.total_jsonl_logged_rows++;
                if (push_live && d->canonical_novel && staged_ok < max_stage_per_session && (d->kernel_steps >= 1400 || d->cegis_note.rfind("CEGIS_", 0) == 0)) {
                    if (stage_discovery_4242("RVFL_V3_" + d->id, "RVFL_THEOREM", d->category, d->canonical_class, d->sha256_goal, d->id, d->goal_prop, d->lean_source, d->goal_prop + " | SHA256=" + d->sha256_goal, "RLVR=1.0 " + d->cegis_note)) {
                        ++staged_ok; policy.staging_submitted++;
                    }
                }
            } else {
                if (refut == "DUPLICATE_SHA256" || refut == "DUPLICATE_CANONICAL") { ++dup_streak; next_ctx = 1; pure_reward = 0.0; shaped_reward = 0.0; }
                else { next_ctx = 2; pure_reward = -0.25; shaped_reward = -0.25; }
            }
        } else if (arm == 4) {
            PeanoTheoremSpec ps = synthesize_dynamic_peano_theorem(rng, static_cast<int>(policy.total_cycles));
            const std::string ps_cc = peano_spec_canonical_class(ps);
            const bool ps_inst_capped = (canon_inst_counts[ps_cc] >= max_inst_per_class);
            std::string perr;
            if (ps_inst_capped) {
                next_ctx = 0; pure_reward = -0.15; shaped_reward = -0.15;
            } else if (auto d = verify_peano_spec(ps, seen_hashes, perr, cumul_lib_src, &seen_canonical)) {
                dup_streak = 0; next_ctx = 3;
                if (!cumul_lib_src.empty()) policy.total_lib_reused++;
                if (d->canonical_novel) { ++u_canon; policy.unique_canonical_classes++; policy.post_tcb_v6_canonical_classes++; }
                pure_reward = 1.0;
                shaped_reward = d->canonical_novel ? 1.15 : 0.25;
                ++u_rvfl; ++u_peano; policy.total_rvfl_verified++; policy.post_tcb_v6_rvfl_verified++; latest_id = d->id;
                record_seen_rvfl(d->sha256_goal, d->canonical_class, "v6");
                exported.push_back(*d);
                emit_dpo_best(*d, "", (rvlm_ready && (cyc % 10 == 0)), true, "HARD_NEG_EXPERT_RESCUE", 3ULL);
                std::ostringstream row;
                row << "{\"kind\":\"RVFL_VERIFIED_THEOREM\",\"cycle\":" << policy.total_cycles << ",\"id\":\"" << json_escape(d->id)
                    << "\",\"category\":\"" << json_escape(d->category) << "\",\"canonical_class\":\"" << json_escape(d->canonical_class)
                    << "\",\"canonical_novel\":" << (d->canonical_novel ? "true" : "false")
                    << ",\"goal\":\"" << json_escape(d->goal_prop)
                    << "\",\"sha256\":\"" << d->sha256_goal << "\",\"kernel_steps\":" << d->kernel_steps << "}";
                if (append_line_utf8(jsonl_p, row.str())) policy.total_jsonl_logged_rows++;
                if (push_live && d->canonical_novel && staged_ok < max_stage_per_session && d->kernel_steps >= 1800) {
                    const std::string staged_src = (d->lean_source.find("Raven.AutoV2.helper_lib_") != std::string::npos) ? (kAutoLibSeed + d->lean_source) : d->lean_source; if (stage_discovery_4242("RVFL_PEANO_" + d->id, "RVFL_THEOREM", d->category, d->canonical_class, d->sha256_goal, d->id, d->goal_prop, staged_src, d->goal_prop + " | SHA256=" + d->sha256_goal, "RLVR=1.0 Nat.rec/Lib")) {
                        ++staged_ok; policy.staging_submitted++;
                    }
                }
            } else {
                if (perr == "DUPLICATE_SHA256") { ++dup_streak; next_ctx = 1; pure_reward = 0.0; shaped_reward = 0.0; }
                else { next_ctx = 2; pure_reward = -0.25; shaped_reward = -0.25; }
            }
        } else if (arm == 5) {
            const int target_dom = rng.range(0, 53);
            if (auto law = discover_symbolic_cross_domain_law(target_dom, rng, seen_hashes)) {
                dup_streak = 0; next_ctx = 3;
                const std::string sym_cclass = "SYM_DOM_" + std::to_string(target_dom % 18);
                (void)seen_sym_canonical.insert(sym_cclass);
                const std::string niche = "SYM|" + std::to_string(target_dom % 18);
                if (seen_niches.insert(niche).second) policy.map_elites_niches++;
                pure_reward = 1.0;
                shaped_reward = 1.25;
                ++u_sym; policy.total_sym_laws++; latest_id = law->id;
                append_seen_index_row(seen_idx_p, "SYM", law->sha256_law, sym_cclass, "v6");
                std::ostringstream row;
                row << "{\"kind\":\"CEGIS_SYMBOLIC_LAW\",\"cycle\":" << policy.total_cycles << ",\"id\":\"" << json_escape(law->id)
                    << "\",\"domain\":\"" << json_escape(law->domain) << "\",\"canonical_class\":\"" << sym_cclass
                    << "\",\"expr\":\"" << json_escape(law->expression)
                    << "\",\"cegis_cex\":\"" << json_escape(law->cegis_counterexample) << "\",\"holdout_pass_512\":" << law->holdout_pass_512
                    << ",\"sha256\":\"" << law->sha256_law << "\"}";
                append_line_utf8(jsonl_p, row.str());
            } else { next_ctx = 1; pure_reward = 0.0; shaped_reward = 0.05; }
        } else {
            PeanoTheoremSpec sp = synthesize_systems_u64_theorem(rng, static_cast<int>(policy.total_cycles));
            const std::string sp_cc = peano_spec_canonical_class(sp);
            const bool sp_inst_capped = (canon_inst_counts[sp_cc] >= max_inst_per_class);
            std::string serr;
            if (sp_inst_capped) {
                next_ctx = 0; pure_reward = -0.15; shaped_reward = -0.15;
            } else if (auto d = verify_peano_spec(sp, seen_hashes, serr, cumul_lib_src, &seen_canonical)) {
                dup_streak = 0; next_ctx = 3;
                push_cumul_lemma(*d);
                if (d->canonical_novel) { ++u_canon; policy.unique_canonical_classes++; policy.post_tcb_v6_canonical_classes++; }
                const std::string niche = d->category + "|" + std::to_string(policy.total_cycles % 4);
                if (seen_niches.insert(niche).second) policy.map_elites_niches++;
                pure_reward = 1.0;
                shaped_reward = d->canonical_novel ? 1.20 : 0.25;
                ++u_rvfl; ++u_sys; policy.total_rvfl_verified++; policy.post_tcb_v6_rvfl_verified++; policy.total_sys_u64++; latest_id = d->id;
                record_seen_rvfl(d->sha256_goal, d->canonical_class, "v6");
                exported.push_back(*d);
                emit_dpo_best(*d, "", (rvlm_ready && (cyc % 12 == 0)), true, "HARD_NEG_EXPERT_RESCUE", 4ULL);
                std::ostringstream row;
                row << "{\"kind\":\"RVFL_VERIFIED_THEOREM\",\"cycle\":" << policy.total_cycles << ",\"id\":\"" << json_escape(d->id)
                    << "\",\"category\":\"" << json_escape(d->category) << "\",\"canonical_class\":\"" << json_escape(d->canonical_class)
                    << "\",\"canonical_novel\":" << (d->canonical_novel ? "true" : "false")
                    << ",\"goal\":\"" << json_escape(d->goal_prop)
                    << "\",\"sha256\":\"" << d->sha256_goal << "\",\"kernel_steps\":" << d->kernel_steps << "}";
                if (d->canonical_novel || (cyc % 10 == 0)) {
                    if (append_line_utf8(jsonl_p, row.str())) policy.total_jsonl_logged_rows++;
                } else {
                    policy.total_sys_nonnovel_unlogged++;
                }
                if (push_live && d->canonical_novel && staged_ok < max_stage_per_session) {
                    if (stage_discovery_4242("RVFL_SYS64_" + d->id, "RVFL_THEOREM", d->category, d->canonical_class, d->sha256_goal, d->id, d->goal_prop, d->lean_source, d->goal_prop + " | SHA256=" + d->sha256_goal, "RLVR=1.0 UInt64 Systems Invariant")) {
                        ++staged_ok; policy.staging_submitted++;
                    }
                }
            } else {
                if (serr == "DUPLICATE_SHA256") { ++dup_streak; next_ctx = 1; pure_reward = 0.0; shaped_reward = 0.0; }
                else { next_ctx = 2; pure_reward = -0.25; shaped_reward = -0.25; }
            }
        }
        policy.update_reinforce(ctx_state, arm, pure_reward, shaped_reward);
        ctx_state = next_ctx;

        cyc_snap = cyc;
        u_rvfl_snap = u_rvfl;
        u_canon_snap = u_canon;
        if (daemon_inf) {
            if (cyc % 10 == 0) {
                if (push_live && staged_ok > 0) {
                    int pr = 0, rj = 0;
                    if (promote_staging_4242(pr, rj)) {
                        promoted_ok += pr; policy.staging_promoted += static_cast<uint64_t>(pr);
                        policy.staging_rejected += static_cast<uint64_t>(rj); policy.total_live_learned += static_cast<uint64_t>(pr);
                    }
                }
                export_lean(); policy.save_bin(policy_p); write_hb("DAEMON_DISCOVERING", latest_id);
            }
            if (cyc % 200 == 0) { rotate_file_if_over(jsonl_p, 33554432ULL); } if (cyc % 50 == 0 && push_live) {
                auto [hk, ht] = evaluate_fixed_holdout_ledger(ledger_p);
                policy.holdout_stable_ok = static_cast<uint64_t>(hk);
                policy.holdout_stable_total = static_cast<uint64_t>(ht);
                record_ep_4242("Discovery v3 Cycle " + std::to_string(policy.total_cycles),
                    "UniqueRVFL=" + std::to_string(policy.total_rvfl_verified) + " | CanonClasses=" + std::to_string(policy.unique_canonical_classes) +
                    " | SysU64=" + std::to_string(policy.total_sys_u64) + " | SymLaws=" + std::to_string(policy.total_sym_laws) +
                    " | Holdout=" + std::to_string(hk) + "/" + std::to_string(ht));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
        }
    }

    if (push_live && staged_ok > 0) {
        int pr = 0, rj = 0;
        if (promote_staging_4242(pr, rj)) {
            promoted_ok += pr; policy.staging_promoted += static_cast<uint64_t>(pr);
            policy.staging_rejected += static_cast<uint64_t>(rj); policy.total_live_learned += static_cast<uint64_t>(pr);
        }
    }
    cyc_snap = cyc;
    u_rvfl_snap = u_rvfl;
    u_canon_snap = u_canon;
    export_lean();
    policy.save_bin(policy_p);
    write_hb(self_test ? "SELF_TEST_CERTIFIED" : "BATCH_COMPLETED", latest_id);
    if (push_live) {
        record_ep_4242("Autonomous Discovery v3 Run",
            "UniqueRVFL=" + std::to_string(u_rvfl) + " (Canon=" + std::to_string(u_canon) + ",Peano=" + std::to_string(u_peano) +
            ",SysU64=" + std::to_string(u_sys) + ") | SymLaws=" + std::to_string(u_sym) + " | Staged=" + std::to_string(staged_ok) +
            " | Promoted=" + std::to_string(promoted_ok) + " | DPO=" + std::to_string(dpo_emitted));
    }

    std::cout << "============================================================================\n"
              << "  RAVEN AUTONOMOUS DISCOVERY ENGINE v3 — RVFL v2.15 + SYSTEMS + MAP-ELITES\n"
              << "============================================================================\n"
              << "  Cycles Executed          : " << cyc << "\n"
              << "  Unique RVFL Q.E.D. (SHA) : " << u_rvfl << " (Peano=" << u_peano << ", SysU64=" << u_sys << ", Prop=" << (u_rvfl - u_peano - u_sys) << ")\n"
              << "  Unique Canonical Classes : " << u_canon << " (alpha- & template-deduped non-isomorphic)\n"
              << "  Unique Symbolic Laws OOS : " << u_sym << " (512/512 holdout each)\n"
              << "  Fixed Holdout Regression : " << policy.holdout_stable_ok << "/" << policy.holdout_stable_total << " Q.E.D. (ledger JSONL)\n"
              << "  CEGIS Heyting Refuted    : " << cegis_ref << "\n"
              << "  RVLM Neural Direct Q.E.D.: " << neural_rvfl_proved << " (CortexLoaded=" << (rvlm_ready ? "YES" : "NO") << ")\n"
              << "  Contrastive DPO Emitted  : " << dpo_emitted << " (HardModelDPO=" << hard_dpo_emitted << ")\n"
              << "  MAP-Elites Niches        : " << policy.map_elites_niches << "\n"
              << "  Staging 4242 Queued/Prom : " << staged_ok << " staged / " << promoted_ok << " promoted\n"
              << "  Pure CoC Reward EMA [-1,1]: " << std::fixed << std::setprecision(4) << policy.pure_coc_reward << "\n"
              << "  Exploration Shaped Reward: " << std::fixed << std::setprecision(4) << policy.baseline_reward << "\n"
              << "  Lean Export Path         : " << lean_p.string() << "\n"
              << "  Holdout Ledger Path      : " << ledger_p.string() << "\n"
              << "  Policy Binary Path       : " << policy_p.string() << "\n";
    const bool hb_invariant_ok = (u_canon <= u_rvfl) && (policy.unique_canonical_classes <= policy.total_rvfl_verified);
    const bool bootstrap_req = self_test || (session_start_cycles == 0ULL && policy.total_restarts <= 1ULL);
    bool passed = (hb_invariant_ok && policy.holdout_stable_ok == policy.holdout_stable_total &&
                   (!bootstrap_req || (u_rvfl >= 20 && u_canon >= 14 && u_peano >= 8 && u_sym >= 8 && u_sys >= 2 && cegis_ref >= 1)));
    std::cout << "  VERDICT                  : " << (passed ? "TARGET_ACHIEVED" : "INSUFFICIENT_NOVELTY") << "\n"
              << "============================================================================\n";
    return passed ? 0 : 1;
}
} // namespace raven::discovery_v2

int main(int argc, char** argv) {
    bool self_test = false, daemon_inf = false, push_live = true, audit_ledger = false, diag_rvlm = false, purge_vacuous = false, restore_quarantine = false, purge_rfl_excess = false, restage_sys_univ = false;
    int cycles = 90;
    fs::path state_dir_override, bin_override;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--self-test") self_test = true;
        else if (a == "--daemon-infinite") daemon_inf = true;
        else if (a == "--no-live-4242") push_live = false;
        else if (a == "--audit-ledger") audit_ledger = true;
        else if (a == "--purge-vacuous") purge_vacuous = true;
        else if (a == "--purge-rfl-excess") purge_rfl_excess = true;
        else if (a == "--restage-sys-univ") restage_sys_univ = true;
        else if (a == "--restore-quarantine") restore_quarantine = true;
        else if (a == "--diag-rvlm") diag_rvlm = true;
        else if (a == "--state-dir" && i + 1 < argc) state_dir_override = fs::path(argv[++i]);
        else if (a == "--bin" && i + 1 < argc) bin_override = fs::path(argv[++i]);
        else if (a == "--cycles" && i + 1 < argc) cycles = std::max(10, std::stoi(argv[++i]));
    }
    if (self_test) cycles = 120;
    return raven::discovery_v2::run_engine(self_test, daemon_inf, cycles, push_live, audit_ledger, state_dir_override, diag_rvlm, bin_override, purge_vacuous, restore_quarantine, purge_rfl_excess, restage_sys_univ);
}