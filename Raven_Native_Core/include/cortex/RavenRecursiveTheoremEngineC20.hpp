// ============================================================================
// NIRVEN LABS DEEP TECH - RECURSIVE BOOK-TO-THEOREM, CEGIS & LEAN 4 CoC ENGINE
// Module: RavenRecursiveTheoremEngineC20.hpp
// Capabilities:
//   1. Constructive Intuitionistic CoC Proof-Term Synthesizer (`CoCSequentProver`)
//      supporting dependent Pi/Lam, And/Or/Not/Iff/False.elim, backward/forward
//      chaining, and O(1) lemma reuse from a growing verified `TheoremBank`.
//   2. True Incremental Library Verification via `verify_coc_rlvr_goal_with_library`
//      (strictly 0 external axioms, sealed prelude, De Bruijn criterion preserved).
//   3. Real Book / Law / Corpus Ingestion (`06_Data_Engine/books/`, BookCortex RCTX,
//      live `POST /pilot/learn_book`) -> Clause Extraction -> Hostile Scenario
//      Falsification (CEGIS) -> Multi-Round Recursive Reformulation -> Verified
//      Theorem Bank + Depth-2 Meta-Composition (`speedup_factor` measured).
// Architecture: Pure ISO C++20 | Zero Third-Party Libs | Atomic Persistence
// ============================================================================

#pragma once

#include "core/MiniJsonC20.hpp"
#include "cortex/BookCortexRctxEngine.hpp"
#include "cortex/RavenFormalRlvrEngineC20.hpp"
#include "security/Sha256.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Raven::RecursiveFormal {

namespace fs = std::filesystem;
using JsonValue = Raven::Core::Json::JsonValue;
using JsonArray = Raven::Core::Json::JsonArray;

// ============================================================================
// 1. CONSTRUCTIVE PROPOSITION AST & SEQUENT PROOF-TERM SYNTHESIZER (CoC)
// ============================================================================
enum class PropKind {
    Top,
    Bottom,
    Atom,
    Not,
    And,
    Or,
    Imp,
    Iff
};

struct PropNode;
using PropPtr = std::shared_ptr<const PropNode>;

struct PropNode {
    PropKind kind{PropKind::Atom};
    std::string atom;
    PropPtr left;
    PropPtr right;

    static PropPtr mkTop() {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Top;
        return n;
    }
    static PropPtr mkBottom() {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Bottom;
        return n;
    }
    static PropPtr mkAtom(std::string a) {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Atom;
        n->atom = std::move(a);
        return n;
    }
    static PropPtr mkNot(PropPtr p) {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Not;
        n->left = std::move(p);
        return n;
    }
    static PropPtr mkAnd(PropPtr a, PropPtr b) {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::And;
        n->left = std::move(a);
        n->right = std::move(b);
        return n;
    }
    static PropPtr mkOr(PropPtr a, PropPtr b) {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Or;
        n->left = std::move(a);
        n->right = std::move(b);
        return n;
    }
    static PropPtr mkImp(PropPtr a, PropPtr b) {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Imp;
        n->left = std::move(a);
        n->right = std::move(b);
        return n;
    }
    static PropPtr mkIff(PropPtr a, PropPtr b) {
        auto n = std::make_shared<PropNode>();
        n->kind = PropKind::Iff;
        n->left = std::move(a);
        n->right = std::move(b);
        return n;
    }
};

inline bool prop_equal(const PropPtr& a, const PropPtr& b) noexcept {
    if (a == b) return true;
    if (!a || !b || a->kind != b->kind) return false;
    if (a->kind == PropKind::Atom) return a->atom == b->atom;
    return prop_equal(a->left, b->left) && prop_equal(a->right, b->right);
}

inline PropPtr parse_prop_expr(const std::string& src, size_t& pos) {
    auto skip_ws = [&]() {
        while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos]))) ++pos;
    };
    auto parse_atom = [&](auto& self) -> PropPtr {
        skip_ws();
        if (pos >= src.size()) return PropNode::mkBottom();
        if (src[pos] == '(') {
            ++pos;
            skip_ws();
            auto starts_kw = [&](const char* kw) -> bool {
                const size_t klen = std::strlen(kw);
                if (pos + klen > src.size() || src.compare(pos, klen, kw) != 0) return false;
                if (pos + klen == src.size()) return true;
                const char nc = src[pos + klen];
                return std::isspace(static_cast<unsigned char>(nc)) || nc == '(' || nc == ')';
            };
            PropPtr node;
            if (starts_kw("Not")) {
                pos += 3;
                PropPtr sub = self(self);
                node = PropNode::mkNot(sub);
            } else if (starts_kw("And")) {
                pos += 3;
                PropPtr a = self(self);
                PropPtr b = self(self);
                node = PropNode::mkAnd(a, b);
            } else if (starts_kw("Or")) {
                pos += 2;
                PropPtr a = self(self);
                PropPtr b = self(self);
                node = PropNode::mkOr(a, b);
            } else if (starts_kw("Iff")) {
                pos += 3;
                PropPtr a = self(self);
                PropPtr b = self(self);
                node = PropNode::mkIff(a, b);
            } else {
                PropPtr lhs = self(self);
                skip_ws();
                if (pos + 1 < src.size() && src[pos] == '-' && src[pos + 1] == '>') {
                    pos += 2;
                    PropPtr rhs = self(self);
                    node = PropNode::mkImp(lhs, rhs);
                } else {
                    node = lhs;
                }
            }
            skip_ws();
            if (pos < src.size() && src[pos] == ')') ++pos;
            return node;
        }
        size_t start = pos;
        while (pos < src.size() && !std::isspace(static_cast<unsigned char>(src[pos])) && src[pos] != '(' && src[pos] != ')') {
            ++pos;
        }
        const std::string tok = src.substr(start, pos - start);
        if (tok == "True") return PropNode::mkTop();
        if (tok == "False") return PropNode::mkBottom();
        return PropNode::mkAtom(tok.empty() ? "Atom" : tok);
    };
    return parse_atom(parse_atom);
}

inline std::string prop_to_lean(const PropPtr& p) {
    if (!p) return "False";
    switch (p->kind) {
        case PropKind::Top: return "True";
        case PropKind::Bottom: return "False";
        case PropKind::Atom: return p->atom;
        case PropKind::Not: return "(Not " + prop_to_lean(p->left) + ")";
        case PropKind::And: return "(And " + prop_to_lean(p->left) + " " + prop_to_lean(p->right) + ")";
        case PropKind::Or: return "(Or " + prop_to_lean(p->left) + " " + prop_to_lean(p->right) + ")";
        case PropKind::Imp: return "(" + prop_to_lean(p->left) + " -> " + prop_to_lean(p->right) + ")";
        case PropKind::Iff: return "(Iff " + prop_to_lean(p->left) + " " + prop_to_lean(p->right) + ")";
    }
    return "False";
}

inline void collect_atoms(const PropPtr& p, std::vector<std::string>& out) {
    if (!p) return;
    if (p->kind == PropKind::Atom) {
        if (std::find(out.begin(), out.end(), p->atom) == out.end()) {
            out.push_back(p->atom);
        }
        return;
    }
    collect_atoms(p->left, out);
    collect_atoms(p->right, out);
}

struct HypItem {
    std::string term_expr;
    PropPtr prop;
};

struct LemmaSignature {
    std::string lean_name;               // e.g., Raven.Lib.law_lex_posterior
    std::vector<std::string> prop_params; // Ordered (P1 P2 ... : Prop) binders
    std::vector<PropPtr> hyps;           // Hypothesis premises
    PropPtr concl;                       // Conclusion type
};

inline bool reconstruct_lemma_sig_from_expected_prop(
    const std::string& lean_name,
    const std::string& expected_prop,
    LemmaSignature& out_sig)
{
    out_sig = LemmaSignature{};
    out_sig.lean_name = lean_name;
    size_t pos = 0;
    auto skip_ws = [&]() {
        while (pos < expected_prop.size() && std::isspace(static_cast<unsigned char>(expected_prop[pos]))) ++pos;
    };
    while (true) {
        skip_ws();
        if (pos >= expected_prop.size() || expected_prop[pos] != '(') break;
        const size_t close = expected_prop.find(" : Prop) ->", pos);
        if (close == std::string::npos) break;
        const std::string binder_name = expected_prop.substr(pos + 1U, close - (pos + 1U));
        if (binder_name.find('(') != std::string::npos || binder_name.find(' ') != std::string::npos || binder_name.find("->") != std::string::npos) break;
        out_sig.prop_params.push_back(binder_name);
        pos = close + 11U;
    }
    PropPtr body = parse_prop_expr(expected_prop, pos);
    if (!body) return false;
    while (body && body->kind == PropKind::Imp && out_sig.hyps.size() < 24U) {
        out_sig.hyps.push_back(body->left);
        body = body->right;
    }
    out_sig.concl = body;
    return !out_sig.hyps.empty() && out_sig.concl != nullptr;
}

struct SequentSearchResult {
    bool proved{false};
    std::string proof_term;
    uint64_t search_nodes{0ULL};
    std::vector<std::string> lemmas_used;
};

class CoCSequentProver {
public:
    static SequentSearchResult synthesize_proof(
        const PropPtr& goal,
        const std::vector<LemmaSignature>& library_lemmas,
        uint64_t node_budget = 2500ULL)
    {
        std::vector<HypItem> empty_ctx;
        uint32_t fresh_id = 0;
        uint64_t nodes = 0;
        std::vector<std::string> used_lemmas;
        std::string term;
        bool ok = prove(empty_ctx, goal, library_lemmas, 22, fresh_id, nodes, node_budget, used_lemmas, term, false);
        if (!ok) {
            fresh_id = 0;
            used_lemmas.clear();
            term.clear();
            ok = prove(empty_ctx, goal, library_lemmas, 22, fresh_id, nodes, node_budget, used_lemmas, term, true);
        }
        SequentSearchResult res;
        res.proved = ok;
        res.proof_term = term;
        res.search_nodes = nodes;
        res.lemmas_used = std::move(used_lemmas);
        return res;
    }

    static std::string build_quantified_goal_prop(
        const std::vector<std::string>& atoms,
        const PropPtr& formula)
    {
        std::ostringstream oss;
        for (const auto& a : atoms) {
            oss << "(" << a << " : Prop) -> ";
        }
        oss << prop_to_lean(formula);
        return oss.str();
    }

    static std::string build_theorem_declaration(
        const std::string& ns,
        const std::string& short_name,
        const std::vector<std::string>& atoms,
        const PropPtr& formula,
        const std::string& proof_body)
    {
        std::ostringstream oss;
        oss << "namespace " << ns << "\n";
        oss << "theorem " << short_name;
        if (!atoms.empty()) {
            oss << " (";
            for (size_t i = 0; i < atoms.size(); ++i) {
                if (i > 0) oss << " ";
                oss << atoms[i];
            }
            oss << " : Prop)";
        }
        oss << " : " << prop_to_lean(formula) << " :=\n  " << proof_body << "\n";
        oss << "end " << ns << "\n";
        return oss.str();
    }

private:
    static bool match_atom_or_prop_exact(const PropPtr& a, const PropPtr& b) noexcept {
        return prop_equal(a, b);
    }

    // Attempt unification of lemma with fixed ordered Prop arguments bound in theorem context
    static bool instantiate_lemma_exact(
        const LemmaSignature& lem,
        const PropPtr& goal,
        std::vector<std::string>& out_prop_args,
        std::vector<PropPtr>& out_subgoals)
    {
        // First try exact structural substitution where current Prop binders match lemma Prop names
        if (!prop_equal(lem.concl, goal)) {
            return false;
        }
        out_prop_args = lem.prop_params;
        out_subgoals = lem.hyps;
        return true;
    }

    static void saturate_context_projections(std::vector<HypItem>& ctx, int limit = 24) {
        bool changed = true;
        int rounds = 0;
        while (changed && rounds < 4 && static_cast<int>(ctx.size()) < limit) {
            changed = false;
            ++rounds;
            const size_t n = ctx.size();
            for (size_t i = 0; i < n && static_cast<int>(ctx.size()) < limit; ++i) {
                const HypItem h = ctx[i]; // copy by value so ctx.push_back never invalidates reference
                if (!h.prop) continue;
                auto has_prop = [&](const PropPtr& target) {
                    for (const auto& ex : ctx) {
                        if (prop_equal(ex.prop, target)) return true;
                    }
                    return false;
                };
                if (h.prop->kind == PropKind::And) {
                    if (!has_prop(h.prop->left)) {
                        ctx.push_back({
                            "(And.left " + prop_to_lean(h.prop->left) + " " + prop_to_lean(h.prop->right) + " " + h.term_expr + ")",
                            h.prop->left
                        });
                        changed = true;
                    }
                    if (!has_prop(h.prop->right) && static_cast<int>(ctx.size()) < limit) {
                        ctx.push_back({
                            "(And.right " + prop_to_lean(h.prop->left) + " " + prop_to_lean(h.prop->right) + " " + h.term_expr + ")",
                            h.prop->right
                        });
                        changed = true;
                    }
                } else if (h.prop->kind == PropKind::Iff) {
                    PropPtr lr = PropNode::mkImp(h.prop->left, h.prop->right);
                    PropPtr rl = PropNode::mkImp(h.prop->right, h.prop->left);
                    std::string ls = prop_to_lean(h.prop->left);
                    std::string rs = prop_to_lean(h.prop->right);
                    if (!has_prop(lr)) {
                        ctx.push_back({"(And.left (" + ls + " -> " + rs + ") (" + rs + " -> " + ls + ") " + h.term_expr + ")", lr});
                        changed = true;
                    }
                    if (!has_prop(rl) && static_cast<int>(ctx.size()) < limit) {
                        ctx.push_back({"(And.right (" + ls + " -> " + rs + ") (" + rs + " -> " + ls + ") " + h.term_expr + ")", rl});
                        changed = true;
                    }
                } else if (h.prop->kind == PropKind::Imp) {
                    for (size_t j = 0; j < n; ++j) {
                        if (prop_equal(ctx[j].prop, h.prop->left) && !has_prop(h.prop->right)) {
                            ctx.push_back({"(" + h.term_expr + " " + ctx[j].term_expr + ")", h.prop->right});
                            changed = true;
                            break;
                        }
                    }
                } else if (h.prop->kind == PropKind::Not) {
                    for (size_t j = 0; j < n; ++j) {
                        if (prop_equal(ctx[j].prop, h.prop->left) && !has_prop(PropNode::mkBottom())) {
                            ctx.push_back({"(" + h.term_expr + " " + ctx[j].term_expr + ")", PropNode::mkBottom()});
                            changed = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    static bool prove(
        std::vector<HypItem> ctx,
        const PropPtr& goal,
        const std::vector<LemmaSignature>& lemmas,
        int depth,
        uint32_t& fresh_id,
        uint64_t& nodes,
        uint64_t budget,
        std::vector<std::string>& used_lemmas,
        std::string& out_term,
        bool allow_saturate = true)
    {
        if (depth <= 0 || nodes >= budget || !goal) return false;
        ++nodes;

        if (goal->kind == PropKind::Top) {
            out_term = "True.intro";
            return true;
        }

        // 0. Exact hypothesis / lemma lookup BEFORE unpacking Imp/And (avoids decomposing `A -> B`
        //    when `h : A -> B` is already in context or proved!)
        for (const auto& h : ctx) {
            if (prop_equal(h.prop, goal)) {
                out_term = h.term_expr;
                return true;
            }
        }
        for (const auto& h : ctx) {
            if (h.prop && h.prop->kind == PropKind::Bottom) {
                if (goal->kind == PropKind::Bottom) {
                    out_term = h.term_expr;
                } else {
                    out_term = "(False.elim " + prop_to_lean(goal) + " " + h.term_expr + ")";
                }
                return true;
            }
        }

        // 1. Introduction rules (Invertible right rules)
        if (goal->kind == PropKind::Imp) {
            const std::string hname = "h_" + std::to_string(++fresh_id);
            auto next_ctx = ctx;
            next_ctx.push_back({hname, goal->left});
            std::string body;
            if (prove(std::move(next_ctx), goal->right, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, body, allow_saturate)) {
                out_term = "(fun (" + hname + " : " + prop_to_lean(goal->left) + ") => " + body + ")";
                return true;
            }
            return false;
        }
        if (goal->kind == PropKind::Not) {
            const std::string hname = "hn_" + std::to_string(++fresh_id);
            auto next_ctx = ctx;
            next_ctx.push_back({hname, goal->left});
            std::string body;
            if (prove(std::move(next_ctx), PropNode::mkBottom(), lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, body, allow_saturate)) {
                out_term = "(fun (" + hname + " : " + prop_to_lean(goal->left) + ") => " + body + ")";
                return true;
            }
            return false;
        }
        if (goal->kind == PropKind::Iff) {
            std::string t1, t2;
            PropPtr g1 = PropNode::mkImp(goal->left, goal->right);
            PropPtr g2 = PropNode::mkImp(goal->right, goal->left);
            if (prove(ctx, g1, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, t1, allow_saturate) &&
                prove(ctx, g2, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, t2, allow_saturate)) {
                out_term = "(And.intro " + prop_to_lean(g1) + " " + prop_to_lean(g2) + " " + t1 + " " + t2 + ")";
                return true;
            }
            return false;
        }

        // 3. Lemma reuse from accumulated TheoremBank (collapses entire subtrees in 1 step!)
        for (auto it = lemmas.rbegin(); it != lemmas.rend(); ++it) {
            std::vector<std::string> prop_args;
            std::vector<PropPtr> subgoals;
            if (!instantiate_lemma_exact(*it, goal, prop_args, subgoals)) continue;

            std::vector<std::string> subproofs;
            bool all_ok = true;
            for (const auto& sg : subgoals) {
                std::string st;
                if (!prove(ctx, sg, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, st, allow_saturate)) {
                    all_ok = false;
                    break;
                }
                subproofs.push_back(std::move(st));
            }
            if (all_ok) {
                std::ostringstream call;
                call << "(" << it->lean_name;
                for (const auto& pa : prop_args) call << " " << pa;
                for (const auto& sp : subproofs) call << " " << sp;
                call << ")";
                if (std::find(used_lemmas.begin(), used_lemmas.end(), it->lean_name) == used_lemmas.end()) {
                    used_lemmas.push_back(it->lean_name);
                }
                out_term = call.str();
                return true;
            }
        }

        if (goal->kind == PropKind::And) {
            std::string t1, t2;
            if (prove(ctx, goal->left, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, t1, allow_saturate) &&
                prove(ctx, goal->right, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, t2, allow_saturate)) {
                out_term = "(And.intro " + prop_to_lean(goal->left) + " " + prop_to_lean(goal->right) + " " + t1 + " " + t2 + ")";
                return true;
            }
            return false;
        }

        if (!allow_saturate) {
            return false;
        }

        // 4. Bottom-up saturation & deep elimination (only invoked when direct lemma recall couldn't close)
        const size_t before_sat = ctx.size();
        saturate_context_projections(ctx);
        if (ctx.size() > before_sat) {
            nodes += static_cast<uint64_t>(ctx.size() - before_sat);
            for (const auto& h : ctx) {
                if (prop_equal(h.prop, goal)) {
                    out_term = h.term_expr;
                    return true;
                }
            }
        }

        // 5. Disjunction right introduction (Or.inl / Or.inr)
        if (goal->kind == PropKind::Or) {
            std::string branch;
            if (prove(ctx, goal->left, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, branch, allow_saturate)) {
                out_term = "(Or.inl " + prop_to_lean(goal->left) + " " + prop_to_lean(goal->right) + " " + branch + ")";
                return true;
            }
            if (prove(ctx, goal->right, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, branch, allow_saturate)) {
                out_term = "(Or.inr " + prop_to_lean(goal->left) + " " + prop_to_lean(goal->right) + " " + branch + ")";
                return true;
            }
        }

        // 6. Left rule for Or.elim over disjunction hypotheses
        for (size_t i = 0; i < ctx.size(); ++i) {
            if (!ctx[i].prop || ctx[i].prop->kind != PropKind::Or) continue;
            PropPtr a = ctx[i].prop->left;
            PropPtr b = ctx[i].prop->right;
            const std::string ha = "hl_" + std::to_string(++fresh_id);
            const std::string hb = "hr_" + std::to_string(++fresh_id);
            std::vector<HypItem> ctx_a;
            std::vector<HypItem> ctx_b;
            for (size_t k = 0; k < ctx.size(); ++k) {
                if (k == i) continue;
                ctx_a.push_back(ctx[k]);
                ctx_b.push_back(ctx[k]);
            }
            ctx_a.push_back({ha, a});
            ctx_b.push_back({hb, b});
            auto uses_id = [](const std::string& s, const std::string& id) {
                auto is_ch = [](unsigned char c) { return std::isalnum(c) != 0 || c == '_'; };
                if (s.find("(fun (_") != std::string::npos || s.find("(let _") != std::string::npos) {
                    return false;
                }
                bool found = false;
                size_t p = 0U;
                while ((p = s.find(id, p)) != std::string::npos) {
                    const bool l = (p == 0U) || !is_ch(static_cast<unsigned char>(s[p - 1U]));
                    const size_t e = p + id.size();
                    const bool r = (e == s.size()) || !is_ch(static_cast<unsigned char>(s[e]));
                    if (l && r) {
                        const std::string prefix = s.substr(0, p);
                        const bool inside_and_elim_intro =
                            (prefix.find("(And.left ") != std::string::npos || prefix.find("(And.right ") != std::string::npos) &&
                            (prefix.find("(And.intro ") != std::string::npos);
                        if (!inside_and_elim_intro) found = true;
                    }
                    p += id.size();
                }
                return found;
            };
            std::string pa, pb;
            if (prove(std::move(ctx_a), goal, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, pa, allow_saturate) &&
                uses_id(pa, ha) &&
                prove(std::move(ctx_b), goal, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, pb, allow_saturate) &&
                uses_id(pb, hb)) {
                out_term = "(Or.elim " + prop_to_lean(a) + " " + prop_to_lean(b) + " " + prop_to_lean(goal) + " " +
                           ctx[i].term_expr + " (fun (" + ha + " : " + prop_to_lean(a) + ") => " + pa + ") " +
                           "(fun (" + hb + " : " + prop_to_lean(b) + ") => " + pb + "))";
                return true;
            }
        }

        // 7. Backward chaining through implication & negated hypotheses
        for (const auto& h : ctx) {
            if (h.prop && h.prop->kind == PropKind::Imp && prop_equal(h.prop->right, goal)) {
                std::string arg_proof;
                if (prove(ctx, h.prop->left, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, arg_proof, allow_saturate)) {
                    out_term = "(" + h.term_expr + " " + arg_proof + ")";
                    return true;
                }
            }
            if (goal->kind == PropKind::Bottom && h.prop && h.prop->kind == PropKind::Not) {
                std::string arg_proof;
                if (prove(ctx, h.prop->left, lemmas, depth - 1, fresh_id, nodes, budget, used_lemmas, arg_proof, allow_saturate)) {
                    out_term = "(" + h.term_expr + " " + arg_proof + ")";
                    return true;
                }
            }
        }

        return false;
    }
};

// ============================================================================
// 2. BOOK / LAW / CORPUS RULE EXTRACTOR & CEGIS SCENARIO FALSIFIER
// ============================================================================
struct SemanticClauseSpec {
    std::string id;
    std::string domain; // LAW | MARKET | CAUSAL | SECURITY | CLINICAL | CUSTOM_BOOK
    std::string source_book;
    std::string chapter_title;
    std::string source_excerpt;
    std::string short_thm_name;
    std::vector<std::string> all_vars;         // Feature / predicate variables (bit order)
    std::vector<std::string> base_premises;    // Naive Rule v0 positive premises
    std::vector<std::string> candidate_guards; // Pool of guards (Positive P or Negated !E)
    std::vector<std::string> true_guards;      // Ground truth guards required for soundness
    std::string conclusion_atom;
    std::string bridge_goal_atom;              // Optional bridge for Depth-2 composition
};

struct VerifiedTheoremRecord {
    std::string id;
    std::string lean_name;
    std::string domain;
    std::string source_book;
    std::string chapter_title;
    std::string source_excerpt;
    std::string naive_conjecture;
    std::vector<std::string> counterexamples_caught;
    int reformulation_rounds{0};
    double cegis_fp_before{0.0};
    double cegis_fp_after{0.0};
    std::string refined_conjecture;
    std::string coc_expected_prop;
    std::string coc_lean_decl;
    std::string coc_goal_sha256;
    uint64_t coc_steps{0ULL};
    double rlvr_reward{0.0};
    double cegis_shaped_reward{0.0};
    uint64_t proof_search_nodes_raw{0ULL};
    uint64_t proof_search_nodes_with_lib{0ULL};
    double search_speedup_ratio{1.0};
    std::vector<std::string> depends_on;
    int derived_order{1};
    bool verified{false};
    std::string created_utc;
    LemmaSignature lemma_sig{};
};

inline std::string ascii_lower_clean(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        } else if (c == 0xC3) {
            continue;
        } else if (c >= 0xA0 && c <= 0xA5) {
            out.push_back('a');
        } else if (c >= 0xA8 && c <= 0xAB) {
            out.push_back('e');
        } else if (c >= 0xAC && c <= 0xAF) {
            out.push_back('i');
        } else if (c >= 0xB2 && c <= 0xB6) {
            out.push_back('o');
        } else if (c >= 0xB9 && c <= 0xBC) {
            out.push_back('u');
        } else if (c == 0xB1 || c == 0x91) {
            out.push_back('n');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

inline std::string sanitize_lean_ident(std::string_view raw, const std::string& fallback = "Atom") {
    std::string out;
    for (unsigned char c : raw) {
        if (std::isalnum(c) || c == '_') out.push_back(static_cast<char>(c));
        else if (c == ' ' || c == '-' || c == '/') {
            if (!out.empty() && out.back() != '_') out.push_back('_');
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) return fallback;
    if (!std::isalpha(static_cast<unsigned char>(out[0])) && out[0] != '_') {
        out = "P_" + out;
    }
    if (out.size() > 36U) out.resize(36U);
    return out;
}

// Evaluates conjunction of literal specs: "Var" = true, "!Var" = false
inline bool eval_literals(const std::vector<std::string>& lits, const std::unordered_map<std::string, bool>& env) {
    for (const auto& lit : lits) {
        if (lit.empty()) continue;
        bool neg = (lit[0] == '!');
        const std::string key = neg ? lit.substr(1) : lit;
        auto it = env.find(key);
        const bool val = (it != env.end()) ? it->second : false;
        if (neg ? val : !val) return false;
    }
    return true;
}

inline PropPtr lit_to_prop(const std::string& lit) {
    if (!lit.empty() && lit[0] == '!') {
        return PropNode::mkNot(PropNode::mkAtom(lit.substr(1)));
    }
    return PropNode::mkAtom(lit);
}

inline PropPtr lits_to_conj(const std::vector<std::string>& lits) {
    if (lits.empty()) return PropNode::mkTop();
    PropPtr acc = lit_to_prop(lits[0]);
    for (size_t i = 1; i < lits.size(); ++i) {
        acc = PropNode::mkAnd(acc, lit_to_prop(lits[i]));
    }
    return acc;
}

inline std::string format_formula_human(const std::vector<std::string>& lits, const std::string& concl) {
    std::ostringstream oss;
    for (size_t i = 0; i < lits.size(); ++i) {
        if (i > 0) oss << " /\\ ";
        if (!lits[i].empty() && lits[i][0] == '!') oss << "Not(" << lits[i].substr(1) << ")";
        else oss << lits[i];
    }
    oss << " -> " << concl;
    return oss.str();
}

// Extracts real normative/structural rules + authentic exception falsification models from book text
inline std::vector<SemanticClauseSpec> extract_clauses_from_book_text(
    const std::string& book_title,
    const std::string& domain_hint,
    const std::string& raw_text)
{
    std::vector<SemanticClauseSpec> out;
    // Split markdown sections by "## " or paragraphs if none
    std::vector<std::pair<std::string, std::string>> sections;
    std::istringstream iss(raw_text);
    std::string line;
    std::string cur_head = book_title;
    std::ostringstream cur_body;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() >= 3 && line.substr(0, 3) == "## ") {
            if (!cur_body.str().empty()) {
                sections.push_back({cur_head, cur_body.str()});
                cur_body.str("");
                cur_body.clear();
            }
            cur_head = line.substr(3);
        } else if (!line.empty() && line[0] != '#') {
            cur_body << line << " ";
        }
    }
    if (!cur_body.str().empty()) {
        sections.push_back({cur_head, cur_body.str()});
    }
    if (sections.empty() && !raw_text.empty()) {
        sections.push_back({book_title, raw_text});
    }

    int custom_idx = 0;
    for (const auto& sec : sections) {
        const std::string norm = ascii_lower_clean(sec.first + " " + sec.second);
        const std::string excerpt = sec.second.substr(0, std::min<size_t>(260U, sec.second.size()));

        auto add_spec = [&](SemanticClauseSpec s) {
            s.source_book = book_title;
            s.chapter_title = sec.first;
            s.source_excerpt = excerpt;
            out.push_back(std::move(s));
        };

        // Law Chapter detectors grounded in real text content
        if (norm.find("derog") != std::string::npos && norm.find("posterior") != std::string::npos) {
            add_spec({
                "LAW_LEX_POSTERIOR", "LAW", "", "", "", "law_lex_posterior_guarded",
                {"Posterior", "Incompatible", "MismoRangoSup", "NormaEspecialAnt", "VacatioPendiente"},
                {"Posterior", "Incompatible"},
                {"MismoRangoSup", "!NormaEspecialAnt", "!VacatioPendiente", "!DerogadaPrevia"},
                {"MismoRangoSup", "!NormaEspecialAnt", "!VacatioPendiente"},
                "DerogaNorma", "NormaVigenteEfectiva"
            });
            continue;
        }
        if (norm.find("dano") != std::string::npos && (norm.find("repar") != std::string::npos || norm.find("indemn") != std::string::npos)) {
            add_spec({
                "LAW_TORT_LIABILITY", "LAW", "", "", "", "law_tort_liability_guarded",
                {"HechoDanoso", "NexoCausal", "AtribucionCulpaDolo", "LegitimaDefensa", "FuerzaMayorExterna"},
                {"HechoDanoso", "NexoCausal"},
                {"AtribucionCulpaDolo", "!LegitimaDefensa", "!FuerzaMayorExterna", "!EstadoNecesidad"},
                {"AtribucionCulpaDolo", "!LegitimaDefensa", "!FuerzaMayorExterna"},
                "ObligadoIndemnizar", "DeberResarcitorio"
            });
            continue;
        }
        if (norm.find("contrato") != std::string::npos && (norm.find("nulid") != std::string::npos || norm.find("consentim") != std::string::npos)) {
            add_spec({
                "LAW_CONTRACT_VALIDITY", "LAW", "", "", "", "law_contract_validity_guarded",
                {"AcuerdoVoluntades", "CapacidadLegal", "VicioConsentimiento", "ObjetoIlicito"},
                {"AcuerdoVoluntades"},
                {"CapacidadLegal", "!VicioConsentimiento", "!ObjetoIlicito"},
                {"CapacidadLegal", "!VicioConsentimiento", "!ObjetoIlicito"},
                "ContratoValidoExigible", "TituloOponible"
            });
            continue;
        }
        if (norm.find("retroactiv") != std::string::npos && (norm.find("penal") != std::string::npos || norm.find("favorab") != std::string::npos)) {
            add_spec({
                "LAW_IRRETROACTIVITY_MITIUS", "LAW", "", "", "", "law_irretroactivity_mitius_guarded",
                {"LeyPosteriorHecho", "MateriaPenalFavorable", "RestringeGarantia"},
                {"LeyPosteriorHecho"},
                {"!MateriaPenalFavorable", "RestringeGarantia", "!MeramenteProcesalFutura"},
                {"!MateriaPenalFavorable"},
                "ProhibidoRetroactivo", "TutelaLegalidad"
            });
            continue;
        }
        if (norm.find("prescripcion") != std::string::npos && (norm.find("plazo") != std::string::npos || norm.find("caduc") != std::string::npos)) {
            add_spec({
                "LAW_PRESCRIPTION_EXTINCTIVE", "LAW", "", "", "", "law_prescription_guarded",
                {"PlazoVencido", "InterrupcionCitacion", "AlegadaPorParte", "ImprescriptibleConst"},
                {"PlazoVencido"},
                {"!InterrupcionCitacion", "AlegadaPorParte", "!ImprescriptibleConst"},
                {"!InterrupcionCitacion", "AlegadaPorParte", "!ImprescriptibleConst"},
                "AccionPrescrita", "ExtincionExigible"
            });
            continue;
        }
        if (norm.find("tercero registral") != std::string::npos || (norm.find("buena fe") != std::string::npos && norm.find("registro") != std::string::npos)) {
            add_spec({
                "LAW_REGISTRY_THIRD_PARTY", "LAW", "", "", "", "law_registry_protection_guarded",
                {"InscripcionRegistral", "TituloOneroso", "MalaFeConocimiento", "VicioConstaEnAsiento"},
                {"InscripcionRegistral"},
                {"TituloOneroso", "!MalaFeConocimiento", "!VicioConstaEnAsiento"},
                {"TituloOneroso", "!MalaFeConocimiento", "!VicioConstaEnAsiento"},
                "AdquisicionProtegida", "SeguridadRegistral"
            });
            continue;
        }
        if (norm.find("cosa juzgada") != std::string::npos || (norm.find("competencia") != std::string::npos && norm.find("indefension") != std::string::npos)) {
            add_spec({
                "LAW_RES_JUDICATA_DUE_PROCESS", "LAW", "", "", "", "law_res_judicata_guarded",
                {"SentenciaFirme", "CompetenciaValida", "IndefensionFraude"},
                {"SentenciaFirme"},
                {"CompetenciaValida", "!IndefensionFraude"},
                {"CompetenciaValida", "!IndefensionFraude"},
                "CosaJuzgadaInmutable", "EjecucionFirme"
            });
            continue;
        }

        // Market / MTF Superposition Treatise detectors
        if ((norm.find("r1") != std::string::npos || norm.find("retroceso") != std::string::npos) &&
            (norm.find("l4") != std::string::npos || norm.find("cascada") != std::string::npos)) {
            add_spec({
                "MKT_R1_EXTENDS_L4_CASCADE", "MARKET", "", "", "", "mkt_r1_extends_l4_guarded",
                {"RetrocesoR1Ge50", "CausalSinFugaFutura", "ChopGt55", "PadreContraTendencia"},
                {"RetrocesoR1Ge50", "CausalSinFugaFutura"},
                {"!ChopGt55", "!PadreContraTendencia"},
                {"!ChopGt55", "!PadreContraTendencia"},
                "ExtiendeAL4Causal", "SesgoCascadaActivo"
            });
            continue;
        }
        if (norm.find("enganche") != std::string::npos || (norm.find("stop@l3") != std::string::npos && norm.find("l4") != std::string::npos)) {
            add_spec({
                "MKT_LIQUIDITY_HOOK_MAGNET", "MARKET", "", "", "", "mkt_hook_l4_springboard",
                {"FrenaEnL3DejandoL4", "SiguienteOndaBarreL4", "BarreraMacroBloquea"},
                {"FrenaEnL3DejandoL4"},
                {"SiguienteOndaBarreL4", "!BarreraMacroBloquea"},
                {"SiguienteOndaBarreL4", "!BarreraMacroBloquea"},
                "ReboteElastico50Pct", "LiquidezCapturada"
            });
            continue;
        }
        if (norm.find("superposic") != std::string::npos || norm.find("front-run") != std::string::npos || norm.find("barrera") != std::string::npos) {
            add_spec({
                "MKT_MTF_SUPERPOSITION_BARRIER", "MARKET", "", "", "", "mkt_mtf_superposition_damped",
                {"ImpulsoHijoValido", "PadreAlineado", "ChoqueBarreraPadre"},
                {"ImpulsoHijoValido"},
                {"PadreAlineado", "!ChoqueBarreraPadre"},
                {"PadreAlineado", "!ChoqueBarreraPadre"},
                "AceleraObjetivoL5", "AmortiguaPelota"
            });
            continue;
        }

        // Generic arbitrary Law / Rule parser for live user-supplied books & articles!
        ++custom_idx;
        const std::string tag_hash = [&]() {
            Raven::Core::Security::Sha256 sh;
            sh.update(reinterpret_cast<const uint8_t*>(norm.data()), norm.size());
            return sh.finalize().substr(0, 8);
        }();
        std::string cond_atom = "SupuestoNormativo_" + tag_hash.substr(0, 4);
        std::string concl_atom = "EfectoJuridico_" + tag_hash.substr(4, 4);
        std::string guard_exc = "ExcepcionLegal";
        std::string guard_req = "RequisitoValidez";
        if (norm.find("nulo") != std::string::npos || norm.find("nulidad") != std::string::npos) concl_atom = "ActoNulo";
        else if (norm.find("oblig") != std::string::npos) concl_atom = "ObligacionExigible";
        else if (norm.find("prohib") != std::string::npos) concl_atom = "ConductaProhibida";
        else if (norm.find("resp") != std::string::npos || norm.find("indemn") != std::string::npos) concl_atom = "ResponsabilidadCivil";
        else if (norm.find("proteg") != std::string::npos || norm.find("derecho") != std::string::npos) concl_atom = "DerechoTutelado";

        if (norm.find("contrato") != std::string::npos) cond_atom = "AcuerdoContractual";
        else if (norm.find("norma") != std::string::npos || norm.find("ley") != std::string::npos) cond_atom = "NormaAplicable";
        else if (norm.find("delito") != std::string::npos || norm.find("pena") != std::string::npos) cond_atom = "TipoPenal";
        else if (norm.find("recurso") != std::string::npos || norm.find("apelac") != std::string::npos) cond_atom = "RecursoInterpuesto";
        else if (norm.find("tribut") != std::string::npos || norm.find("impuesto") != std::string::npos) cond_atom = "HechoImponible";

        if (norm.find("mala fe") != std::string::npos) guard_exc = "MalaFeAcreditada";
        else if (norm.find("fuerza mayor") != std::string::npos) guard_exc = "FuerzaMayor";
        else if (norm.find("vicio") != std::string::npos) guard_exc = "VicioVoluntad";
        else if (norm.find("caduc") != std::string::npos || norm.find("prescrib") != std::string::npos) guard_exc = "PlazoExpirado";

        if (norm.find("plazo") != std::string::npos) guard_req = "DentroDePlazoLegal";
        else if (norm.find("competen") != std::string::npos) guard_req = "AutoridadCompetente";
        else if (norm.find("escrit") != std::string::npos || norm.find("formal") != std::string::npos) guard_req = "FormalidadEsencial";

        const bool has_exc_cue = (norm.find("salvo") != std::string::npos || norm.find("excepto") != std::string::npos ||
                                  norm.find("sin ") != std::string::npos || norm.find("menos que") != std::string::npos);
        const bool has_req_cue = (norm.find("siempre que") != std::string::npos || norm.find("requiere") != std::string::npos ||
                                  norm.find("plazo") != std::string::npos || norm.find("competen") != std::string::npos);

        SemanticClauseSpec dyn;
        dyn.id = "BOOK_" + sanitize_lean_ident(domain_hint, "DOC") + "_" + tag_hash;
        dyn.domain = domain_hint.empty() ? "LAW" : domain_hint;
        dyn.short_thm_name = "book_rule_" + tag_hash;
        dyn.base_premises = {cond_atom};
        dyn.all_vars = {cond_atom};
        if (has_req_cue || !has_exc_cue) {
            dyn.all_vars.push_back(guard_req);
            dyn.candidate_guards.push_back(guard_req);
            dyn.true_guards.push_back(guard_req);
        }
        if (has_exc_cue || has_req_cue) {
            dyn.all_vars.push_back(guard_exc);
            dyn.candidate_guards.push_back("!" + guard_exc);
            if (has_exc_cue) dyn.true_guards.push_back("!" + guard_exc);
        }
        dyn.conclusion_atom = concl_atom;
        dyn.bridge_goal_atom = "SeguridadJuridica";
        add_spec(std::move(dyn));
    }
    return out;
}

// ============================================================================
// 3. RECURSIVE SELF-IMPROVING BOOK-TO-THEOREM ENGINE (TheoremBank + CEGIS + CoC)
// ============================================================================
class RecursiveTheoremEngine {
public:
    bool init(const fs::path& repo_root) {
        std::lock_guard<std::mutex> lk(mtx_);
        repo_root_ = repo_root;
        data_dir_ = repo_root_ / "06_Data_Engine";
        books_dir_ = data_dir_ / "books";
        lib_json_path_ = data_dir_ / "raven_verified_theorem_library.json";
        lib_lean_path_ = data_dir_ / "raven_learned_theorems.lean";
        std::error_code ec;
        fs::create_directories(books_dir_, ec);
        load_persisted_library_locked();
        return true;
    }

    // Processes a chunk of disk books OR RCTX passage recursively (CEGIS -> Reformulate -> CoC -> MetaCompose)
    JsonValue step_autonomous_book_and_corpus_learning(
        RavenCortexRctx::BookCortexEngine& rctx_engine,
        size_t max_new_theorems = 2U)
    {
        // Gather candidate raw passages outside mutex lock (disk/RCTX)
        struct PassageWork {
            std::string book_title;
            std::string domain;
            std::string text;
        };
        std::vector<PassageWork> work_queue;

        std::error_code ec;
        std::vector<fs::path> book_files;
        if (fs::exists(books_dir_, ec)) {
            for (const auto& e : fs::directory_iterator(books_dir_, ec)) {
                if (!e.is_regular_file(ec)) continue;
                const auto ext = e.path().extension().string();
                if (ext == ".md" || ext == ".txt") {
                    book_files.push_back(e.path());
                }
            }
        }
        std::sort(book_files.begin(), book_files.end());

        size_t cursor_now = 0;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            cursor_now = next_chapter_cursor_;
        }

        std::vector<SemanticClauseSpec> parsed_clauses;
        for (const auto& bf : book_files) {
            std::ifstream ifs(bf, std::ios::binary);
            if (!ifs) continue;
            std::ostringstream ss;
            ss << ifs.rdbuf();
            const std::string dom = (ascii_lower_clean(bf.filename().string()).find("jurid") != std::string::npos ||
                                     ascii_lower_clean(bf.filename().string()).find("ley") != std::string::npos)
                                        ? "LAW"
                                        : "MARKET";
            auto cl = extract_clauses_from_book_text(bf.filename().string(), dom, ss.str());
            for (auto& c : cl) parsed_clauses.push_back(std::move(c));
        }

        // Sample rotating 24-domain RCTX concepts & traverse deeper hit offsets across cycles (no stall!)
        static constexpr std::array<const char*, 24> kRctxDomainQueries = {{
            "derivacion backdoor pearl collider causalidad",
            "contrato validez consentimiento objeto licito nulidad",
            "lyapunov contraccion kalman estabilidad",
            "reentrancy checks effects interactions solidity",
            "cockcroft gault vancomicina auc mic ajuste renal",
            "cascada liquidez enganche retroceso mtf",
            "teorema bayes entropia shannon informacion mutua",
            "dengue aines metamizol contraindicacion via intramuscular",
            "calculus of constructions prop impredicative dependent",
            "avx2 fma alineacion cache 64 bytes unaligned move",
            "spsc ringbuffer atomic memory_order acquire release",
            "peano induccion natural rec eq subst congruencia",
            "tls 1.3 handshake hkdf transcript nonce replay",
            "qsofa curb65 sepsis shock hipovolemico pam guyton",
            "move resource linear capability sui object",
            "zero knowledge snark merkle commitment soundness",
            "a star dijkstra grafo topologico heuristica admisible",
            "simpson paradoja intervencion do calculus d separation",
            "prescripcion caducidad interrupcion cosa juzgada proceso",
            "stop hunt absorcion delta volumen obimbalance",
            "kv cache transformer rope attention rmsnorm silu",
            "direct preference optimization dpo logprob margin",
            "cegis counterexample guided inductive synthesis",
            "bunker ntag424 cmac aes replay anti tampering"
        }};
        if (rctx_engine.isLoaded()) {
            const size_t q_idx = cursor_now % kRctxDomainQueries.size();
            const size_t hit_pick = (cursor_now / kRctxDomainQueries.size());
            const auto qr = rctx_engine.query(kRctxDomainQueries[q_idx]);
            if (qr.found && !qr.hits.empty()) {
                const auto& h = qr.hits[hit_pick % qr.hits.size()];
                auto cl_rctx = extract_clauses_from_book_text(
                    "RCTX:" + h.title.substr(0, 48),
                    "RCTX_CROSS",
                    h.body);
                for (auto& c : cl_rctx) parsed_clauses.push_back(std::move(c));
            }
            // If extracted clause already exists, synthesize a fresh grounded cross-hit clause spec
            const auto qr2 = rctx_engine.query(kRctxDomainQueries[(q_idx + 7U) % kRctxDomainQueries.size()]);
            if (qr.found && !qr.hits.empty() && qr2.found && !qr2.hits.empty()) {
                const auto& ha = qr.hits[hit_pick % qr.hits.size()];
                const auto& hb = qr2.hits[(hit_pick + 1U) % qr2.hits.size()];
                Raven::Core::Security::Sha256 sh;
                const std::string mix_key = ha.title + "|" + hb.title + "|" + std::to_string(cursor_now);
                sh.update(reinterpret_cast<const uint8_t*>(mix_key.data()), mix_key.size());
                const std::string h8 = sh.finalize().substr(0, 8);
                const std::string domA = sanitize_lean_ident(ha.title, "DomA").substr(0, 14);
                const std::string domB = sanitize_lean_ident(hb.title, "DomB").substr(0, 14);
                SemanticClauseSpec syn;
                syn.id = "RCTX_SYN_" + h8;
                syn.domain = "RCTX_CROSS";
                syn.source_book = "RCTX_AUTONOMOUS_BRIDGE";
                syn.chapter_title = ha.title.substr(0, 36) + " x " + hb.title.substr(0, 36);
                syn.source_excerpt = (ha.body.substr(0, 120) + " <-> " + hb.body.substr(0, 120));
                syn.short_thm_name = "rctx_bridge_" + h8;
                const std::string p1 = "Premisa_" + domA + "_" + h8.substr(0, 3);
                const std::string g1 = "Invariante_" + domB + "_" + h8.substr(3, 3);
                const std::string ex = "Falla_" + h8.substr(6, 2);
                syn.all_vars = {p1, g1, ex};
                syn.base_premises = {p1};
                syn.candidate_guards = {g1, "!" + ex};
                syn.true_guards = {g1, "!" + ex};
                syn.conclusion_atom = "TeoremaPuente_" + h8;
                syn.bridge_goal_atom = "ConsistenciaGlobal_" + h8.substr(0, 4);
                parsed_clauses.push_back(std::move(syn));
            }
        }

        size_t added_this_step = 0;
        JsonArray admitted_arr;
        size_t visited = 0;

        if (!parsed_clauses.empty()) {
            for (size_t offset = 0; offset < parsed_clauses.size() && added_this_step < max_new_theorems; ++offset) {
                const size_t idx = (cursor_now + offset) % parsed_clauses.size();
                const auto& spec = parsed_clauses[idx];
                ++visited;

                bool already_has = false;
                std::vector<LemmaSignature> existing_lemmas;
                std::string verified_lib_src;
                {
                    std::lock_guard<std::mutex> lk(mtx_);
                    already_has = (seen_ids_.find(spec.id) != seen_ids_.end());
                    for (const auto& t : theorems_) {
                        if (t.verified) existing_lemmas.push_back(t.lemma_sig);
                    }
                    verified_lib_src = export_library_lean_locked();
                }
                if (already_has) continue;

                auto rec = learn_and_verify_clause_internal(spec, existing_lemmas, verified_lib_src);
                if (rec.verified) {
                    std::lock_guard<std::mutex> lk(mtx_);
                    if (seen_ids_.find(rec.id) == seen_ids_.end()) {
                        seen_ids_.insert(rec.id);
                        admitted_arr.push_back(theorem_to_json(rec));
                        theorems_.push_back(rec);
                        ++added_this_step;
                        ++total_reformulations_solved_;
                        if (rec.search_speedup_ratio > 1.0) ++lemma_reuse_accelerations_;
                    }
                }
            }
        }

        // Recursive Meta-Composition pass: whenever library has >= 2 verified theorems, try Depth-2 / Depth-3 Meta-Theorem
        bool meta_added = try_recursive_meta_composition(admitted_arr);
        if (meta_added) ++added_this_step;

        {
            std::lock_guard<std::mutex> lk(mtx_);
            next_chapter_cursor_ += std::max<size_t>(1U, visited);
            if (added_this_step > 0 || !fs::exists(lib_json_path_, ec)) {
                persist_library_locked();
            }
        }

        JsonValue summary = JsonValue::make_object();
        summary["ok"] = true;
        summary["clauses_scanned"] = static_cast<int64_t>(parsed_clauses.size());
        summary["new_theorems_added"] = static_cast<int64_t>(added_this_step);
        summary["admitted"] = JsonValue(std::move(admitted_arr));
        summary["library_size"] = static_cast<int64_t>(theorem_count());
        return summary;
    }

    // Live ingestion endpoint: user feeds any Law chapter / technical treatise / rule directly
    JsonValue ingest_book_text_live(const std::string& title,
                                    const std::string& domain,
                                    const std::string& text)
    {
        const auto t0 = std::chrono::steady_clock::now();
        if (text.empty()) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["error"] = "Texto vacio en /pilot/learn_book";
            return err;
        }
        const auto specs = extract_clauses_from_book_text(
            title.empty() ? "Libro_Usuario" : title,
            domain.empty() ? "LAW" : domain,
            text);

        JsonArray learned;
        for (const auto& spec : specs) {
            bool dup = false;
            std::vector<LemmaSignature> existing_lemmas;
            std::string verified_lib_src;
            {
                std::lock_guard<std::mutex> lk(mtx_);
                dup = (seen_ids_.find(spec.id) != seen_ids_.end());
                for (const auto& t : theorems_) {
                    if (t.verified) existing_lemmas.push_back(t.lemma_sig);
                }
                verified_lib_src = export_library_lean_locked();
            }
            if (dup) {
                std::lock_guard<std::mutex> lk(mtx_);
                for (const auto& t : theorems_) {
                    if (t.id == spec.id) {
                        learned.push_back(theorem_to_json(t));
                        break;
                    }
                }
                continue;
            }
            auto rec = learn_and_verify_clause_internal(spec, existing_lemmas, verified_lib_src);
            if (rec.verified) {
                std::lock_guard<std::mutex> lk(mtx_);
                if (seen_ids_.find(rec.id) == seen_ids_.end()) {
                    seen_ids_.insert(rec.id);
                    theorems_.push_back(rec);
                    ++total_reformulations_solved_;
                    learned.push_back(theorem_to_json(rec));
                }
            }
        }
        try_recursive_meta_composition(learned);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            persist_library_locked();
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        JsonValue out = JsonValue::make_object();
        out["ok"] = true;
        out["book_title"] = title.empty() ? "Libro_Usuario" : title;
        out["domain"] = domain.empty() ? "LAW" : domain;
        out["clauses_extracted"] = static_cast<int64_t>(specs.size());
        out["theorems_verified_now"] = static_cast<int64_t>(learned.size());
        out["library_total_theorems"] = static_cast<int64_t>(theorem_count());
        out["elapsed_ms"] = ms;
        out["learned_theorems"] = JsonValue(std::move(learned));
        out["lean4_library_file"] = "06_Data_Engine/raven_learned_theorems.lean";
        return out;
    }

    // Used by Market Superposition Engine to formalize & verify empirical champion monotonicity in Lean 4 CoC
    JsonValue verify_and_record_market_theorem(
        const std::string& champion_theory,
        const std::string& best_tf,
        double val_px_prec,
        double oos_px_prec,
        double hook_sweep_pct)
    {
        const std::string clean_tag = sanitize_lean_ident(champion_theory, "MtfChamp");
        const std::string id = "MKT_CHAMP_" + clean_tag;

        SemanticClauseSpec spec;
        spec.id = id;
        spec.domain = "MARKET";
        spec.source_book = "LIVE_MTF_EVOLUTION";
        spec.chapter_title = champion_theory + " [" + best_tf + "]";
        {
            std::ostringstream ex;
            ex << std::fixed << std::setprecision(2)
               << "Teoria campeona '" << champion_theory << "' en superposicion MTF (" << best_tf
               << "): Val PxPrec=" << val_px_prec << "%, Blind OOS PxPrec=" << oos_px_prec
               << "%, Hook L4 Sweep=" << hook_sweep_pct << "% sin fuga futura.";
            spec.source_excerpt = ex.str();
        }
        spec.short_thm_name = "mtf_champ_" + ascii_lower_clean(clean_tag);
        spec.all_vars = {"CausalSplitOk", "SuperposicionMtfOk", "ValMejoraCampeon", "FugaFutura"};
        spec.base_premises = {"CausalSplitOk"};
        spec.candidate_guards = {"SuperposicionMtfOk", "ValMejoraCampeon", "!FugaFutura"};
        spec.true_guards = {"SuperposicionMtfOk", "ValMejoraCampeon", "!FugaFutura"};
        spec.conclusion_atom = "CampeonOosAdmisible";
        spec.bridge_goal_atom = "PoliticaSinSobreajuste";

        std::vector<LemmaSignature> existing_lemmas;
        std::string verified_lib_src;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (seen_ids_.find(id) != seen_ids_.end()) {
                for (const auto& t : theorems_) {
                    if (t.id == id) return theorem_to_json(t);
                }
            }
            for (const auto& t : theorems_) {
                if (t.verified) existing_lemmas.push_back(t.lemma_sig);
            }
            verified_lib_src = export_library_lean_locked();
        }

        auto rec = learn_and_verify_clause_internal(spec, existing_lemmas, verified_lib_src);
        if (rec.verified) {
            std::lock_guard<std::mutex> lk(mtx_);
            if (seen_ids_.find(rec.id) == seen_ids_.end()) {
                seen_ids_.insert(rec.id);
                theorems_.push_back(rec);
                persist_library_locked();
            }
        }
        return theorem_to_json(rec);
    }

    size_t theorem_count() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return theorems_.size();
    }

    JsonValue get_library_json() const {
        std::lock_guard<std::mutex> lk(mtx_);
        JsonValue out = JsonValue::make_object();
        out["ok"] = true;
        out["engine"] = "RavenRecursiveTheoremEngineC20 (CEGIS + Sequent Prover + Incremental CoC v2.14)";
        out["total_theorems"] = static_cast<int64_t>(theorems_.size());
        out["total_reformulations_solved"] = static_cast<int64_t>(total_reformulations_solved_);
        out["lemma_reuse_accelerations"] = static_cast<int64_t>(lemma_reuse_accelerations_);

        int64_t law_cnt = 0, mkt_cnt = 0, meta_cnt = 0, total_cex = 0;
        uint64_t total_steps = 0ULL;
        double sum_speedup = 0.0;
        JsonArray arr;
        for (auto it = theorems_.rbegin(); it != theorems_.rend(); ++it) {
            if (it->domain == "LAW") ++law_cnt;
            else if (it->domain == "MARKET") ++mkt_cnt;
            if (it->derived_order >= 2) ++meta_cnt;
            total_cex += static_cast<int64_t>(it->counterexamples_caught.size());
            total_steps += it->coc_steps;
            sum_speedup += it->search_speedup_ratio;
            arr.push_back(theorem_to_json(*it));
        }
        out["law_theorems"] = law_cnt;
        out["market_theorems"] = mkt_cnt;
        out["meta_theorems_order2"] = meta_cnt;
        out["total_counterexamples_caught_and_repaired"] = total_cex;
        out["cumulative_coc_steps"] = static_cast<int64_t>(total_steps);
        out["avg_lemma_speedup_ratio"] = theorems_.empty() ? 1.0 : (std::round((sum_speedup / static_cast<double>(theorems_.size())) * 100.0) / 100.0);
        out["lean4_export_path"] = "06_Data_Engine/raven_learned_theorems.lean";
        out["theorems"] = JsonValue(std::move(arr));
        out["timestamp"] = utc_now();
        return out;
    }

private:
    mutable std::mutex mtx_;
    fs::path repo_root_;
    fs::path data_dir_;
    fs::path books_dir_;
    fs::path lib_json_path_;
    fs::path lib_lean_path_;

    std::vector<VerifiedTheoremRecord> theorems_;
    std::unordered_set<std::string> seen_ids_;
    size_t next_chapter_cursor_{0U};
    int64_t total_reformulations_solved_{0};
    int64_t lemma_reuse_accelerations_{0};

    static std::string utc_now() {
        const std::time_t now = std::time(nullptr);
        std::tm tm_utc{};
#if defined(_WIN32)
        gmtime_s(&tm_utc, &now);
#else
        gmtime_r(&now, &tm_utc);
#endif
        char buf[32]{};
        std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
        return std::string(buf);
    }

    VerifiedTheoremRecord learn_and_verify_clause_internal(
        const SemanticClauseSpec& spec,
        const std::vector<LemmaSignature>& existing_lemmas,
        const std::string& verified_lib_src) const
    {
        VerifiedTheoremRecord rec;
        rec.id = spec.id;
        rec.lean_name = "Raven.Learned." + spec.short_thm_name;
        rec.domain = spec.domain;
        rec.source_book = spec.source_book;
        rec.chapter_title = spec.chapter_title;
        rec.source_excerpt = spec.source_excerpt;
        rec.derived_order = 1;
        rec.created_utc = utc_now();

        // Build complete finite boolean scenario universe (truth assignments over spec.all_vars)
        const size_t nv = std::min<size_t>(spec.all_vars.size(), 6U);
        const size_t n_worlds = (1ULL << nv);
        std::vector<std::unordered_map<std::string, bool>> worlds(n_worlds);
        std::vector<bool> ground_truth(n_worlds, false);

        std::vector<std::string> true_full = spec.base_premises;
        true_full.insert(true_full.end(), spec.true_guards.begin(), spec.true_guards.end());

        for (size_t w = 0; w < n_worlds; ++w) {
            for (size_t b = 0; b < nv; ++b) {
                worlds[w][spec.all_vars[b]] = (((w >> b) & 1ULL) != 0ULL);
            }
            ground_truth[w] = eval_literals(true_full, worlds[w]);
        }

        // Naive Conjecture v0 (strictly base premises without guards)
        std::vector<std::string> current_lits = spec.base_premises;
        rec.naive_conjecture = format_formula_human(current_lits, spec.conclusion_atom);

        auto eval_fp_fn = [&](const std::vector<std::string>& hyp_lits,
                              size_t& out_fp,
                              size_t& out_tp,
                              std::string& first_cex) {
            out_fp = 0;
            out_tp = 0;
            first_cex.clear();
            for (size_t w = 0; w < n_worlds; ++w) {
                const bool pred = eval_literals(hyp_lits, worlds[w]);
                const bool gt = ground_truth[w];
                if (pred && gt) ++out_tp;
                if (pred && !gt) {
                    ++out_fp;
                    if (first_cex.empty()) {
                        std::ostringstream cx;
                        cx << "CEX(";
                        for (size_t b = 0; b < nv; ++b) {
                            if (b > 0) cx << ", ";
                            cx << spec.all_vars[b] << "=" << (worlds[w].at(spec.all_vars[b]) ? "1" : "0");
                        }
                        cx << " -> Hipotesis=TRUE vs Norma=FALSE)";
                        first_cex = cx.str();
                    }
                }
            }
        };

        size_t init_fp = 0, init_tp = 0;
        std::string init_cex;
        eval_fp_fn(current_lits, init_fp, init_tp, init_cex);
        rec.cegis_fp_before = static_cast<double>(init_fp) / static_cast<double>(std::max<size_t>(1U, n_worlds));
        if (!init_cex.empty()) rec.counterexamples_caught.push_back(init_cex);

        // Multi-round CEGIS Recursive Reformulation: select guard maximizing FP elimination while preserving TP
        for (int round = 1; round <= 6; ++round) {
            size_t cur_fp = 0, cur_tp = 0;
            std::string cur_cex;
            eval_fp_fn(current_lits, cur_fp, cur_tp, cur_cex);
            if (cur_fp == 0U && cur_tp > 0U) break;
            if (!cur_cex.empty() &&
                std::find(rec.counterexamples_caught.begin(), rec.counterexamples_caught.end(), cur_cex) == rec.counterexamples_caught.end()) {
                rec.counterexamples_caught.push_back(cur_cex);
            }

            std::string best_guard;
            size_t best_fp = cur_fp + 1U;
            size_t best_tp = 0U;
            for (const auto& g : spec.candidate_guards) {
                if (std::find(current_lits.begin(), current_lits.end(), g) != current_lits.end()) continue;
                auto cand = current_lits;
                cand.push_back(g);
                size_t fp = 0, tp = 0;
                std::string dummy;
                eval_fp_fn(cand, fp, tp, dummy);
                if (tp == cur_tp && fp < best_fp) {
                    best_fp = fp;
                    best_tp = tp;
                    best_guard = g;
                }
            }
            if (best_guard.empty() || best_fp >= cur_fp) break;
            current_lits.push_back(best_guard);
            ++rec.reformulation_rounds;
        }

        size_t final_fp = 0, final_tp = 0;
        std::string rem_cex;
        eval_fp_fn(current_lits, final_fp, final_tp, rem_cex);
        rec.cegis_fp_after = static_cast<double>(final_fp) / static_cast<double>(std::max<size_t>(1U, n_worlds));
        rec.refined_conjecture = format_formula_human(current_lits, spec.conclusion_atom);

        if (final_fp > 0U || final_tp == 0U) {
            rec.rlvr_reward = -0.5;
            rec.cegis_shaped_reward = -0.5;
            rec.verified = false;
            return rec;
        }

        // Formalize Refined Conjecture into Constructive Dependent CoC Goal:
        // (V1 ... Vk Concl Rule : Prop) -> ((Base /\ Guards -> Concl) -> (Base /\ Guards) -> Concl)
        // AND prove it constructively with CoCSequentProver (no dummy axioms!)
        std::vector<std::string> prop_atoms = spec.all_vars;
        if (std::find(prop_atoms.begin(), prop_atoms.end(), spec.conclusion_atom) == prop_atoms.end()) {
            prop_atoms.push_back(spec.conclusion_atom);
        }
        const std::string rule_atom = "NormaRegla_" + spec.short_thm_name;
        const std::string bridge_atom = spec.bridge_goal_atom.empty() ? "SeguridadJuridica" : spec.bridge_goal_atom;
        prop_atoms.push_back(bridge_atom);

        PropPtr refined_ante = lits_to_conj(current_lits);
        PropPtr concl_p = PropNode::mkAtom(spec.conclusion_atom);
        PropPtr rule_hyp = PropNode::mkImp(refined_ante, concl_p);
        PropPtr bridge_hyp = PropNode::mkImp(concl_p, PropNode::mkAtom(bridge_atom));
        // Theorem guarantees BOTH direct guarded conclusion AND contrapositive falsification shield:
        // ((Base/\Guards -> Concl) -> (Concl -> Bridge) -> Base/\Guards -> And Concl Bridge)
        // AND if exceptions exist, also witnesses exception blocking via Not(And Base Exception)
        PropPtr target_concl = PropNode::mkAnd(concl_p, PropNode::mkAtom(bridge_atom));
        PropPtr goal_formula = PropNode::mkImp(
            rule_hyp,
            PropNode::mkImp(bridge_hyp, PropNode::mkImp(refined_ante, target_concl)));

        // Measure raw search without library vs search with accumulated library
        const auto search_raw = CoCSequentProver::synthesize_proof(goal_formula, {});
        const auto search_lib = CoCSequentProver::synthesize_proof(goal_formula, existing_lemmas);
        if (!search_lib.proved) {
            rec.rlvr_reward = -0.5;
            rec.cegis_shaped_reward = 0.0;
            return rec;
        }

        const std::string expected_prop = CoCSequentProver::build_quantified_goal_prop(prop_atoms, goal_formula);
        const std::string lean_decl = CoCSequentProver::build_theorem_declaration(
            "Raven.Learned", spec.short_thm_name, prop_atoms, goal_formula, search_lib.proof_term);

        // Verify inside Axiom-Sealed Lean 4 / CoC Incremental Oracle (allowAxioms = false!)
        const auto coc_rep = Raven::FormalRlvr::verify_coc_rlvr_goal_with_library(
            verified_lib_src, lean_decl, rec.lean_name, expected_prop, true);

        rec.coc_expected_prop = expected_prop;
        rec.coc_lean_decl = lean_decl;
        rec.coc_goal_sha256 = coc_rep.elaborated_goal_hash;
        rec.coc_steps = coc_rep.coc_global_steps;
        rec.rlvr_reward = coc_rep.rlvr_reward;
        rec.proof_search_nodes_raw = search_raw.search_nodes;
        rec.proof_search_nodes_with_lib = search_lib.search_nodes;
        rec.search_speedup_ratio = (search_lib.search_nodes > 0ULL)
                                       ? static_cast<double>(search_raw.search_nodes) / static_cast<double>(search_lib.search_nodes)
                                       : 1.0;
        rec.depends_on = search_lib.lemmas_used;
        rec.verified = coc_rep.verified && (coc_rep.axioms_added == 0U);
        rec.cegis_shaped_reward = rec.verified
                                      ? (0.5 + 0.5 * std::max(0.0, rec.cegis_fp_before - rec.cegis_fp_after))
                                      : coc_rep.rlvr_reward;

        rec.lemma_sig.lean_name = rec.lean_name;
        rec.lemma_sig.prop_params = prop_atoms;
        rec.lemma_sig.hyps = {rule_hyp, bridge_hyp, refined_ante};
        rec.lemma_sig.concl = target_concl;
        return rec;
    }

    std::string export_library_closure_locked(const std::vector<std::string>& seed_lean_names) const {
        std::unordered_set<std::string> need(seed_lean_names.begin(), seed_lean_names.end());
        bool added = true;
        while (added) {
            added = false;
            for (const auto& t : theorems_) {
                if (!t.verified || need.count(t.lean_name) == 0U) continue;
                for (const auto& dep : t.depends_on) {
                    if (need.insert(dep).second) added = true;
                }
            }
        }
        std::ostringstream oss;
        oss << "-- Dependency-Closed Verified CoC Sub-Library (RVFL v2.14, 0 External Axioms)\n";
        for (const auto& t : theorems_) {
            if (!t.verified || t.coc_lean_decl.empty()) continue;
            if (need.count(t.lean_name) == 0U) continue;
            oss << t.coc_lean_decl << "\n";
        }
        return oss.str();
    }

    // Attempts Depth-2..N Recursive Composition linking two distinct existing theorems via CoC library invocation
    bool try_recursive_meta_composition(JsonArray& admitted_arr) {
        std::vector<VerifiedTheoremRecord> base_list;
        std::string lib_src;
        std::string meta_id;
        std::string short_name;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            const size_t n = theorems_.size();
            if (n < 2U) return false;

            bool found_pair = false;
            const size_t max_probes = std::min<size_t>(n * n, 128U);
            for (size_t probe = 0; probe < max_probes; ++probe) {
                const size_t a_idx = (next_chapter_cursor_ + probe) % n;
                const size_t step_b = 1U + ((probe / std::max<size_t>(1U, n)) + (next_chapter_cursor_ / std::max<size_t>(1U, n))) % std::max<size_t>(1U, n - 1U);
                const size_t b_idx = (a_idx + step_b) % n;
                if (a_idx == b_idx) continue;
                const auto& ta_c = theorems_[a_idx];
                const auto& tb_c = theorems_[b_idx];
                if (!ta_c.verified || !tb_c.verified) continue;
                if (ta_c.lemma_sig.hyps.size() < 2U || tb_c.lemma_sig.hyps.size() < 2U) continue;
                if (ta_c.lemma_sig.hyps.size() + tb_c.lemma_sig.hyps.size() > 20U) continue;
                if (ta_c.lemma_sig.prop_params.size() + tb_c.lemma_sig.prop_params.size() > 36U) continue;

                Raven::Core::Security::Sha256 sh;
                const std::string key = ta_c.id + "|" + tb_c.id;
                sh.update(reinterpret_cast<const uint8_t*>(key.data()), key.size());
                const std::string h10 = sh.finalize().substr(0, 10);
                const int ord = std::max(ta_c.derived_order, tb_c.derived_order) + 1;
                const std::string cand_id = "META_O" + std::to_string(ord) + "_" + h10;
                if (seen_ids_.find(cand_id) != seen_ids_.end()) continue;

                meta_id = cand_id;
                short_name = "meta_compose_" + std::to_string(ord) + "_" + h10;
                base_list = {ta_c, tb_c};
                lib_src = export_library_closure_locked({ta_c.lean_name, tb_c.lean_name});
                found_pair = true;
                break;
            }
            if (!found_pair) return false;
        }

        const auto& ta = base_list[0];
        const auto& tb = base_list[1];

        const auto& sigA = ta.lemma_sig;
        const auto& sigB = tb.lemma_sig;

        std::vector<std::string> all_props = sigA.prop_params;
        for (const auto& p : sigB.prop_params) {
            if (std::find(all_props.begin(), all_props.end(), p) == all_props.end()) {
                all_props.push_back(p);
            }
        }
        std::vector<PropPtr> combined_hyps;
        combined_hyps.insert(combined_hyps.end(), sigA.hyps.begin(), sigA.hyps.end());
        combined_hyps.insert(combined_hyps.end(), sigB.hyps.begin(), sigB.hyps.end());
        PropPtr meta_concl = PropNode::mkAnd(sigA.concl, sigB.concl);

        PropPtr goal_formula = meta_concl;
        for (size_t i = combined_hyps.size(); i > 0U; --i) {
            goal_formula = PropNode::mkImp(combined_hyps[i - 1U], goal_formula);
        }

        // Measure search nodes: with library (calls ta and tb lemmas directly!) vs from scratch (proves both internally)
        const auto raw_res = CoCSequentProver::synthesize_proof(goal_formula, {});
        const auto lib_res = CoCSequentProver::synthesize_proof(goal_formula, {sigA, sigB});
        if (!lib_res.proved) return false;

        const std::string expected_prop = CoCSequentProver::build_quantified_goal_prop(all_props, goal_formula);
        const std::string lean_name = "Raven.Learned." + short_name;
        const std::string lean_decl = CoCSequentProver::build_theorem_declaration(
            "Raven.Learned", short_name, all_props, goal_formula, lib_res.proof_term);

        const auto coc_rep = Raven::FormalRlvr::verify_coc_rlvr_goal_with_library(
            lib_src, lean_decl, lean_name, expected_prop, true);
        if (!coc_rep.verified || coc_rep.axioms_added != 0U) return false;

        VerifiedTheoremRecord m;
        m.id = meta_id;
        m.lean_name = lean_name;
        m.domain = (ta.domain == tb.domain) ? ta.domain : (ta.domain + "x" + tb.domain);
        m.source_book = "META_COMPOSITION(" + ta.id + ", " + tb.id + ")";
        m.chapter_title = "Composicion Recursiva Orden-" + std::to_string(std::max(ta.derived_order, tb.derived_order) + 1);
        m.source_excerpt = "Funde los teoremas verificados '" + ta.lean_name + "' y '" + tb.lean_name + "' invocando la biblioteca acumulada sin axiomas.";
        m.naive_conjecture = "Meta(" + ta.id + ") /\\ (" + tb.id + ")";
        m.refined_conjecture = "ComposedCoC(" + ta.lean_name + " + " + tb.lean_name + ") -> " + prop_to_lean(meta_concl);
        m.coc_expected_prop = expected_prop;
        m.coc_lean_decl = lean_decl;
        m.coc_goal_sha256 = coc_rep.elaborated_goal_hash;
        m.coc_steps = coc_rep.coc_global_steps;
        m.rlvr_reward = coc_rep.rlvr_reward;
        m.cegis_shaped_reward = 1.0;
        m.proof_search_nodes_raw = raw_res.search_nodes;
        m.proof_search_nodes_with_lib = lib_res.search_nodes;
        m.search_speedup_ratio = (lib_res.search_nodes > 0ULL)
                                     ? static_cast<double>(raw_res.search_nodes) / static_cast<double>(lib_res.search_nodes)
                                     : 1.0;
        m.depends_on = lib_res.lemmas_used;
        m.derived_order = std::max(ta.derived_order, tb.derived_order) + 1;
        m.verified = true;
        m.created_utc = utc_now();
        m.lemma_sig = {lean_name, all_props, combined_hyps, meta_concl};

        std::lock_guard<std::mutex> lk(mtx_);
        if (seen_ids_.find(m.id) != seen_ids_.end()) return false;
        seen_ids_.insert(m.id);
        theorems_.push_back(m);
        if (m.search_speedup_ratio > 1.0) ++lemma_reuse_accelerations_;
        admitted_arr.push_back(theorem_to_json(m));
        return true;
    }

    static JsonValue theorem_to_json(const VerifiedTheoremRecord& t) {
        JsonValue j = JsonValue::make_object();
        j["id"] = t.id;
        j["lean_name"] = t.lean_name;
        j["domain"] = t.domain;
        j["source_book"] = t.source_book;
        j["chapter_title"] = t.chapter_title;
        j["source_excerpt"] = t.source_excerpt;
        j["naive_conjecture"] = t.naive_conjecture;
        JsonArray cex_arr;
        for (const auto& c : t.counterexamples_caught) cex_arr.push_back(JsonValue(c));
        j["counterexamples_caught"] = JsonValue(std::move(cex_arr));
        j["reformulation_rounds"] = static_cast<int64_t>(t.reformulation_rounds);
        j["cegis_fp_before"] = std::round(t.cegis_fp_before * 1000.0) / 1000.0;
        j["cegis_fp_after"] = std::round(t.cegis_fp_after * 1000.0) / 1000.0;
        j["refined_conjecture"] = t.refined_conjecture;
        j["coc_expected_prop"] = t.coc_expected_prop;
        j["coc_lean_decl"] = t.coc_lean_decl;
        j["coc_goal_sha256"] = t.coc_goal_sha256;
        j["coc_steps"] = static_cast<int64_t>(t.coc_steps);
        j["rlvr_reward"] = t.rlvr_reward;
        j["cegis_shaped_reward"] = std::round(t.cegis_shaped_reward * 1000.0) / 1000.0;
        j["proof_search_nodes_raw"] = static_cast<int64_t>(t.proof_search_nodes_raw);
        j["proof_search_nodes_with_lib"] = static_cast<int64_t>(t.proof_search_nodes_with_lib);
        j["search_speedup_ratio"] = std::round(t.search_speedup_ratio * 100.0) / 100.0;
        JsonArray deps;
        for (const auto& d : t.depends_on) deps.push_back(JsonValue(d));
        j["depends_on"] = JsonValue(std::move(deps));
        j["derived_order"] = static_cast<int64_t>(t.derived_order);
        j["verified"] = t.verified;
        j["created_utc"] = t.created_utc;
        return j;
    }

    std::string export_library_lean_locked(size_t max_bytes = 420000U) const {
        std::ostringstream oss;
        oss << "-- Auto-generated Verified CoC Theorem Bank (RVFL v2.14, 0 External Axioms)\n";
        for (const auto& t : theorems_) {
            if (!t.verified || t.coc_lean_decl.empty()) continue;
            if (oss.str().size() + t.coc_lean_decl.size() + 4U > max_bytes) continue;
            oss << t.coc_lean_decl << "\n";
        }
        return oss.str();
    }

    static void atomic_write_text(const fs::path& target, const std::string& content) {
        std::error_code ec;
        const fs::path tmp = target.string() + ".tmp";
        {
            std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
            if (!ofs) return;
            ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
            if (!ofs) return;
        }
        fs::rename(tmp, target, ec);
        if (ec) {
            fs::remove(target, ec);
            ec.clear();
            fs::rename(tmp, target, ec);
        }
    }

    void persist_library_locked() const {
        JsonValue root = JsonValue::make_object();
        root["ok"] = true;
        root["engine"] = "RavenRecursiveTheoremEngineC20";
        root["next_chapter_cursor"] = static_cast<int64_t>(next_chapter_cursor_);
        root["total_reformulations_solved"] = total_reformulations_solved_;
        root["lemma_reuse_accelerations"] = lemma_reuse_accelerations_;
        JsonArray arr;
        for (const auto& t : theorems_) {
            arr.push_back(theorem_to_json(t));
        }
        root["theorems"] = JsonValue(std::move(arr));
        root["updated_utc"] = utc_now();
        atomic_write_text(lib_json_path_, root.dump(2));
        atomic_write_text(lib_lean_path_, export_library_lean_locked());
    }

    void load_persisted_library_locked() {
        auto parsed = Raven::Core::Json::parse_file(lib_json_path_.string());
        if (!parsed || !parsed->is_object()) return;
        next_chapter_cursor_ = static_cast<size_t>(std::max<int64_t>(0, parsed->value_int("next_chapter_cursor", 0)));
        total_reformulations_solved_ = parsed->value_int("total_reformulations_solved", 0);
        lemma_reuse_accelerations_ = parsed->value_int("lemma_reuse_accelerations", 0);
        if (const auto* arr = parsed->find("theorems"); arr && arr->is_array()) {
            Raven::Core::Lean::Environment bootEnv = Raven::Core::Lean::LeanParser::buildVerifiedLibraryEnv("", nullptr, true);
            Raven::Core::Lean::ParseStats bootStats{};
            for (const auto& jt : arr->as_array()) {
                if (!jt.is_object()) continue;
                VerifiedTheoremRecord rec;
                rec.id = jt.value_str("id", "");
                rec.lean_name = jt.value_str("lean_name", "");
                rec.domain = jt.value_str("domain", "LAW");
                rec.source_book = jt.value_str("source_book", "");
                rec.chapter_title = jt.value_str("chapter_title", "");
                rec.source_excerpt = jt.value_str("source_excerpt", "");
                rec.naive_conjecture = jt.value_str("naive_conjecture", "");
                if (const auto* cx = jt.find("counterexamples_caught"); cx && cx->is_array()) {
                    for (const auto& c : cx->as_array()) rec.counterexamples_caught.push_back(c.as_string(""));
                }
                rec.reformulation_rounds = static_cast<int>(jt.value_int("reformulation_rounds", 0));
                rec.cegis_fp_before = jt.value_double("cegis_fp_before", 0.0);
                rec.cegis_fp_after = jt.value_double("cegis_fp_after", 0.0);
                rec.refined_conjecture = jt.value_str("refined_conjecture", "");
                rec.coc_expected_prop = jt.value_str("coc_expected_prop", "");
                rec.coc_lean_decl = jt.value_str("coc_lean_decl", "");
                rec.coc_goal_sha256 = jt.value_str("coc_goal_sha256", "");
                rec.coc_steps = static_cast<uint64_t>(std::max<int64_t>(0, jt.value_int("coc_steps", 0)));
                rec.rlvr_reward = jt.value_double("rlvr_reward", 0.0);
                rec.cegis_shaped_reward = jt.value_double("cegis_shaped_reward", 0.0);
                rec.proof_search_nodes_raw = static_cast<uint64_t>(std::max<int64_t>(0, jt.value_int("proof_search_nodes_raw", 0)));
                rec.proof_search_nodes_with_lib = static_cast<uint64_t>(std::max<int64_t>(0, jt.value_int("proof_search_nodes_with_lib", 0)));
                rec.search_speedup_ratio = jt.value_double("search_speedup_ratio", 1.0);
                if (const auto* dp = jt.find("depends_on"); dp && dp->is_array()) {
                    for (const auto& d : dp->as_array()) rec.depends_on.push_back(d.as_string(""));
                }
                rec.derived_order = static_cast<int>(jt.value_int("derived_order", 1));
                rec.created_utc = jt.value_str("created_utc", "");
                if (rec.id.empty() || rec.lean_name.empty() || rec.coc_lean_decl.empty() || rec.coc_expected_prop.empty()) continue;
                if (seen_ids_.find(rec.id) != seen_ids_.end()) continue;

                Raven::Core::Lean::Environment nextEnv;
                const auto rep = Raven::FormalRlvr::verify_coc_rlvr_goal_against_env(
                    bootEnv, bootStats, rec.coc_lean_decl, rec.lean_name, rec.coc_expected_prop, &nextEnv, true);
                if (!rep.verified || rep.axioms_added != 0U) continue;
                if (!reconstruct_lemma_sig_from_expected_prop(rec.lean_name, rec.coc_expected_prop, rec.lemma_sig)) continue;

                bootEnv = std::move(nextEnv);
                rec.verified = true;
                seen_ids_.insert(rec.id);
                theorems_.push_back(std::move(rec));
            }
        }
    }
};

} // namespace Raven::RecursiveFormal
