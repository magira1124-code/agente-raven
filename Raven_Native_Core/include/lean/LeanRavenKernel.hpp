// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: LeanRavenKernel.hpp (RVFL / RFV v2.13 - Hardened CoC + Sealed Oracle TCB)
// Specification: Calculus of Constructions with Impredicative Prop, Stratified
//                Non-Cumulative Universes (u == v), Beta-Delta-Zeta-Iota-Eta,
//                Domain-Checked Eta, Strict False-Only Large Elimination Guard,
//                Axiom-Sealing RLVR Guard, Stack-Depth, Step-Fuel & Global Budget Bounds
// Architecture: Pure C++20 | Zero Dependencies | Zero Telemetry
// Autor Principal & Creador: NirvenLabs
// Co-Disenado por: Nirven Node Labs + Raven Titan + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <stdexcept>
#include <algorithm>
#include <sstream>
#include <cstdint>

namespace Raven::Core::Lean {

// ============================================================================
// 1. Kernel Exception Hierarchy & Deterministic Safety Bounds
// ============================================================================
class KernelError : public std::runtime_error {
public:
    explicit KernelError(const std::string& msg) : std::runtime_error(msg) {}
};

class TypeError : public KernelError {
public:
    explicit TypeError(const std::string& msg) : KernelError(msg) {}
};

class FuelExhaustedError : public KernelError {
public:
    explicit FuelExhaustedError(const std::string& msg) : KernelError(msg) {}
};

// Maximum allowed universe level to prevent uint32_t wraparound (Sort(u+1) -> Sort(0))
static constexpr uint32_t MAX_UNIVERSE_LEVEL = 1048576U; // 2^20

// Default deterministic reduction fuel per top-level kernel operation
static constexpr uint32_t DEFAULT_KERNEL_FUEL = 200000U;

// Maximum AST recursion depth for structural traversals and type inference.
// Sized at 1024 so deep Peano numerals (up to MAX_PEANO_LITERAL = 500) and complex
// inductive proofs evaluate deterministically while fitting safely within thread stack limits.
static constexpr uint32_t MAX_TERM_DEPTH = 1024U;

// Maximum unary Peano numeral literal constructible via mkNatLiteral / lexer
static constexpr uint32_t MAX_PEANO_LITERAL = 500U;

// ============================================================================
// 2. Core Term AST (Immutable De Bruijn Representation)
// ============================================================================
enum class TermKind {
    Var,    // Bound variable via 0-based de Bruijn index (#0, #1, ...)
    Sort,   // Universe level: Prop = Sort(0), Type u = Sort(u+1) (stratified, u == v)
    Const,  // Global constant reference
    App,    // Application (body arg)
    Lam,    // Lambda abstraction: fun (name : type) => body
    Pi,     // Dependent product:  (name : type) -> body
    Let,    // Local definition:   let name : type := arg in body
    UInt64Lit // Native O(1) 64-bit unsigned machine word literal
};

class Term;
using TermPtr = std::shared_ptr<const Term>;

class Term {
public:
    TermKind kind{TermKind::Var};
    uint32_t index{0};    // For Var (de Bruijn index)
    uint32_t level{0};    // For Sort (universe level)
    uint64_t u64Val{0};   // For UInt64Lit O(1) 64-bit value
    std::string name;     // For Const identifier or binder display hint
    TermPtr type;         // For Lam/Pi/Let domain type
    TermPtr body;         // For Lam/Pi/Let body, or App function
    TermPtr arg;          // For App argument, or Let bound value

    static TermPtr mkVar(uint32_t idx, std::string hint = "") {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::Var;
        t->index = idx;
        t->name = std::move(hint);
        return t;
    }

    static TermPtr mkSort(uint32_t lvl) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::Sort;
        t->level = lvl;
        return t;
    }

    static TermPtr mkProp() { return mkSort(0); }
    static TermPtr mkType(uint32_t u = 1) { return mkSort(u); }

    static TermPtr mkConst(std::string name) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::Const;
        t->name = std::move(name);
        return t;
    }

    static TermPtr mkApp(TermPtr fn, TermPtr a) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::App;
        t->body = std::move(fn);
        t->arg = std::move(a);
        return t;
    }

    static TermPtr mkApps(TermPtr fn, const std::vector<TermPtr>& args) {
        TermPtr acc = std::move(fn);
        for (const auto& a : args) {
            acc = mkApp(std::move(acc), a);
        }
        return acc;
    }

    static TermPtr mkLam(std::string binder, TermPtr dom, TermPtr codom) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::Lam;
        t->name = std::move(binder);
        t->type = std::move(dom);
        t->body = std::move(codom);
        return t;
    }

    static TermPtr mkPi(std::string binder, TermPtr dom, TermPtr codom) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::Pi;
        t->name = std::move(binder);
        t->type = std::move(dom);
        t->body = std::move(codom);
        return t;
    }

    static TermPtr mkLet(std::string binder, TermPtr dom, TermPtr val, TermPtr body) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::Let;
        t->name = std::move(binder);
        t->type = std::move(dom);
        t->arg = std::move(val);
        t->body = std::move(body);
        return t;
    }

    static TermPtr mkUInt64(uint64_t v) {
        auto t = std::make_shared<Term>();
        t->kind = TermKind::UInt64Lit;
        t->u64Val = v;
        return t;
    }
};

// ============================================================================
// 3. Depth-Bounded De Bruijn Analysis, 64-Bit Lifting & Substitution
// ============================================================================

inline bool hasLooseBVar(const TermPtr& t, uint32_t cutoff = 0, uint32_t depth = 0) {
    if (!t) return false;
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum AST depth exceeded in hasLooseBVar");
    }
    if (cutoff == UINT32_MAX) {
        throw TypeError("De Bruijn cutoff overflow in hasLooseBVar");
    }
    switch (t->kind) {
        case TermKind::Var:
            return t->index >= cutoff;
        case TermKind::Sort:
        case TermKind::Const:
        case TermKind::UInt64Lit:
            return false;
        case TermKind::App:
            return hasLooseBVar(t->body, cutoff, depth + 1) ||
                   hasLooseBVar(t->arg, cutoff, depth + 1);
        case TermKind::Lam:
        case TermKind::Pi:
            return hasLooseBVar(t->type, cutoff, depth + 1) ||
                   hasLooseBVar(t->body, cutoff + 1, depth + 1);
        case TermKind::Let:
            return hasLooseBVar(t->type, cutoff, depth + 1) ||
                   hasLooseBVar(t->arg, cutoff, depth + 1) ||
                   hasLooseBVar(t->body, cutoff + 1, depth + 1);
    }
    return false;
}

inline bool hasSpecificBVar(const TermPtr& t, uint32_t targetIdx = 0, uint32_t depth = 0) {
    if (!t) return false;
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum AST depth exceeded in hasSpecificBVar");
    }
    if (targetIdx == UINT32_MAX) {
        throw TypeError("De Bruijn targetIdx overflow in hasSpecificBVar");
    }
    switch (t->kind) {
        case TermKind::Var:
            return t->index == targetIdx;
        case TermKind::Sort:
        case TermKind::Const:
        case TermKind::UInt64Lit:
            return false;
        case TermKind::App:
            return hasSpecificBVar(t->body, targetIdx, depth + 1) ||
                   hasSpecificBVar(t->arg, targetIdx, depth + 1);
        case TermKind::Lam:
        case TermKind::Pi:
            return hasSpecificBVar(t->type, targetIdx, depth + 1) ||
                   hasSpecificBVar(t->body, targetIdx + 1, depth + 1);
        case TermKind::Let:
            return hasSpecificBVar(t->type, targetIdx, depth + 1) ||
                   hasSpecificBVar(t->arg, targetIdx, depth + 1) ||
                   hasSpecificBVar(t->body, targetIdx + 1, depth + 1);
    }
    return false;
}

inline bool referencesConst(const TermPtr& t, const std::string& targetName, uint32_t depth = 0) {
    if (!t) return false;
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum AST depth exceeded in referencesConst");
    }
    switch (t->kind) {
        case TermKind::Var:
        case TermKind::Sort:
        case TermKind::UInt64Lit:
            return false;
        case TermKind::Const:
            return t->name == targetName;
        case TermKind::App:
            return referencesConst(t->body, targetName, depth + 1) ||
                   referencesConst(t->arg, targetName, depth + 1);
        case TermKind::Lam:
        case TermKind::Pi:
            return referencesConst(t->type, targetName, depth + 1) ||
                   referencesConst(t->body, targetName, depth + 1);
        case TermKind::Let:
            return referencesConst(t->type, targetName, depth + 1) ||
                   referencesConst(t->arg, targetName, depth + 1) ||
                   referencesConst(t->body, targetName, depth + 1);
    }
    return false;
}

// 64-bit overflow-checked and stack-depth-bounded de Bruijn lifting
inline TermPtr lift(const TermPtr& t, int64_t amount, uint32_t cutoff = 0, uint32_t depth = 0) {
    if (!t) return nullptr;
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum AST depth exceeded in lift");
    }
    if (cutoff == UINT32_MAX) {
        throw TypeError("De Bruijn cutoff overflow in lift");
    }
    if (amount == 0) {
        // Still validate depth on non-trivial subtrees when called directly
        switch (t->kind) {
            case TermKind::Var:
            case TermKind::Sort:
            case TermKind::Const:
            case TermKind::UInt64Lit:
                return t;
            case TermKind::App:
                lift(t->body, 0, cutoff, depth + 1);
                lift(t->arg, 0, cutoff, depth + 1);
                return t;
            case TermKind::Lam:
            case TermKind::Pi:
                lift(t->type, 0, cutoff, depth + 1);
                lift(t->body, 0, cutoff + 1, depth + 1);
                return t;
            case TermKind::Let:
                lift(t->type, 0, cutoff, depth + 1);
                lift(t->arg, 0, cutoff, depth + 1);
                lift(t->body, 0, cutoff + 1, depth + 1);
                return t;
        }
    }
    switch (t->kind) {
        case TermKind::Var: {
            if (t->index >= cutoff) {
                int64_t newIdx = static_cast<int64_t>(t->index) + amount;
                if (newIdx < 0 || newIdx >= static_cast<int64_t>(UINT32_MAX)) {
                    throw TypeError("De Bruijn index overflow/underflow during lift");
                }
                return Term::mkVar(static_cast<uint32_t>(newIdx), t->name);
            }
            return t;
        }
        case TermKind::Sort:
        case TermKind::Const:
        case TermKind::UInt64Lit:
            return t;
        case TermKind::App:
            return Term::mkApp(lift(t->body, amount, cutoff, depth + 1),
                               lift(t->arg, amount, cutoff, depth + 1));
        case TermKind::Lam:
            return Term::mkLam(t->name,
                               lift(t->type, amount, cutoff, depth + 1),
                               lift(t->body, amount, cutoff + 1, depth + 1));
        case TermKind::Pi:
            return Term::mkPi(t->name,
                              lift(t->type, amount, cutoff, depth + 1),
                              lift(t->body, amount, cutoff + 1, depth + 1));
        case TermKind::Let:
            return Term::mkLet(t->name,
                               lift(t->type, amount, cutoff, depth + 1),
                               lift(t->arg, amount, cutoff, depth + 1),
                               lift(t->body, amount, cutoff + 1, depth + 1));
    }
    return t;
}

// Capture-avoiding and stack-depth-bounded substitution: [sub / targetIdx] in t
inline TermPtr subst(const TermPtr& t, const TermPtr& sub, uint32_t targetIdx = 0, uint32_t depth = 0) {
    if (!t) return nullptr;
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum AST depth exceeded in subst");
    }
    if (targetIdx == UINT32_MAX) {
        throw TypeError("De Bruijn targetIdx overflow in subst");
    }
    switch (t->kind) {
        case TermKind::Var: {
            if (t->index == targetIdx) {
                return lift(sub, static_cast<int64_t>(targetIdx), 0, depth + 1);
            } else if (t->index > targetIdx) {
                return Term::mkVar(t->index - 1, t->name);
            }
            return t;
        }
        case TermKind::Sort:
        case TermKind::Const:
        case TermKind::UInt64Lit:
            return t;
        case TermKind::App:
            return Term::mkApp(subst(t->body, sub, targetIdx, depth + 1),
                               subst(t->arg, sub, targetIdx, depth + 1));
        case TermKind::Lam:
            return Term::mkLam(t->name,
                               subst(t->type, sub, targetIdx, depth + 1),
                               subst(t->body, sub, targetIdx + 1, depth + 1));
        case TermKind::Pi:
            return Term::mkPi(t->name,
                              subst(t->type, sub, targetIdx, depth + 1),
                              subst(t->body, sub, targetIdx + 1, depth + 1));
        case TermKind::Let:
            return Term::mkLet(t->name,
                               subst(t->type, sub, targetIdx, depth + 1),
                               subst(t->arg, sub, targetIdx, depth + 1),
                               subst(t->body, sub, targetIdx + 1, depth + 1));
    }
    return t;
}

inline TermPtr mkArrow(const TermPtr& dom, const TermPtr& codom) {
    return Term::mkPi("_", dom, lift(codom, 1, 0));
}

// ============================================================================
// 4. Local Context & Global Environment Declarations
// ============================================================================
struct Declaration {
    std::string name;
    TermPtr type;
    TermPtr value; // nullptr if Axiom
    bool isAxiom{true};
    bool isTheorem{false};
};

struct LocalEntry {
    std::string name;
    TermPtr type;
    TermPtr value; // non-null for local Let bindings
};

class Context {
private:
    std::vector<LocalEntry> entries_;

public:
    // Stores the type and optional let-value as valid in the context *prior* to this binder.
    // On lookup(idx), the type/value is lifted by (idx + 1).
    void push(std::string name, TermPtr type, TermPtr value = nullptr) {
        if (entries_.size() >= MAX_TERM_DEPTH) {
            throw FuelExhaustedError("Maximum Context binder depth exceeded");
        }
        entries_.push_back({std::move(name), std::move(type), std::move(value)});
    }

    void pop() {
        if (!entries_.empty()) entries_.pop_back();
    }

    size_t size() const { return entries_.size(); }

    TermPtr lookup(uint32_t idx, uint32_t depth = 0) const {
        if (idx >= entries_.size()) {
            throw TypeError("Variable de Bruijn index out of bounds: " + std::to_string(idx));
        }
        size_t pos = entries_.size() - 1 - idx;
        return lift(entries_[pos].type, static_cast<int64_t>(idx) + 1, 0, depth);
    }

    TermPtr lookupValue(uint32_t idx, uint32_t depth = 0) const {
        if (idx >= entries_.size()) return nullptr;
        size_t pos = entries_.size() - 1 - idx;
        if (!entries_[pos].value) return nullptr;
        return lift(entries_[pos].value, static_cast<int64_t>(idx) + 1, 0, depth);
    }
};

class Environment;

// ============================================================================
// 5. Normalization & Type Checking Kernel
// ============================================================================
class LeanKernel {
    friend class Environment;

private:
    // Internal Weak Head Normal Form used only after typechecking or inside type inference
    static TermPtr whnfCore(const Environment& env, const Context& ctx, TermPtr t, uint32_t& fuel, uint32_t depth = 0);

    static TermPtr whnfCore(const Environment& env, const Context& ctx, TermPtr t) {
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        return whnfCore(env, ctx, std::move(t), fuel, 0);
    }

public:
    static TermPtr unpackSpine(const TermPtr& t, std::vector<TermPtr>& argsOut) {
        TermPtr cur = t;
        uint32_t steps = 0;
        while (cur && cur->kind == TermKind::App) {
            if (++steps > MAX_TERM_DEPTH) {
                throw FuelExhaustedError("Application spine depth exceeds MAX_TERM_DEPTH");
            }
            argsOut.push_back(cur->arg);
            cur = cur->body;
        }
        std::reverse(argsOut.begin(), argsOut.end());
        return cur;
    }

    static TermPtr repackExtraArgs(TermPtr reducedHead, const std::vector<TermPtr>& args, size_t consumed) {
        for (size_t i = consumed; i < args.size(); ++i) {
            reducedHead = Term::mkApp(std::move(reducedHead), args[i]);
        }
        return reducedHead;
    }

    // Public Type-Checked Weak Head Normal Form:
    // Unconditionally verifies `t` is well-typed in `(env, ctx)` via `inferType` before reducing.
    // Eliminates raw untyped "whnf a pelo" calls from outside the kernel.
    static TermPtr whnf(const Environment& env, const Context& ctx, TermPtr t, uint32_t& fuel, uint32_t depth = 0) {
        if (!t) throw TypeError("Null term in whnf");
        Context mutCtx = ctx;
        inferType(env, mutCtx, t, fuel, depth);
        return whnfCore(env, ctx, std::move(t), fuel, depth);
    }

    static TermPtr whnf(const Environment& env, const Context& ctx, TermPtr t) {
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        return whnf(env, ctx, std::move(t), fuel, 0);
    }

    static TermPtr whnf(const Environment& env, TermPtr t) {
        Context emptyCtx;
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        return whnf(env, emptyCtx, std::move(t), fuel, 0);
    }

    // Fuel-bounded, Context-aware Definitional Equality (with Domain-Checked Eta & Proof Irrelevance)
    static bool isDefEq(const Environment& env, Context& ctx, TermPtr a, TermPtr b, uint32_t& fuel, uint32_t depth = 0);

    static bool isDefEq(const Environment& env, Context& ctx, TermPtr a, TermPtr b) {
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        return isDefEq(env, ctx, std::move(a), std::move(b), fuel, 0);
    }

    static bool isDefEq(const Environment& env, TermPtr a, TermPtr b) {
        Context emptyCtx;
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        return isDefEq(env, emptyCtx, std::move(a), std::move(b), fuel, 0);
    }

    // Fuel-bounded Type Inference
    static TermPtr inferType(const Environment& env, Context& ctx, const TermPtr& t, uint32_t& fuel, uint32_t depth = 0);

    static TermPtr inferType(const Environment& env, Context& ctx, const TermPtr& t) {
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        return inferType(env, ctx, t, fuel, 0);
    }

    static void checkType(const Environment& env, Context& ctx, const TermPtr& t, const TermPtr& expectedType, uint32_t& fuel, uint32_t depth = 0) {
        if (depth > MAX_TERM_DEPTH) {
            throw FuelExhaustedError("Maximum recursion depth exceeded in checkType");
        }
        TermPtr actualType = inferType(env, ctx, t, fuel, depth + 1);
        if (!isDefEq(env, ctx, actualType, expectedType, fuel, depth + 1)) {
            throw TypeError(
                "Fallo de verificacion de tipo: el tipo deducido [" + toString(actualType) +
                "] no es definicionalmente igual al esperado [" + toString(expectedType) + "]");
        }
    }

    static void checkType(const Environment& env, Context& ctx, const TermPtr& t, const TermPtr& expectedType) {
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        checkType(env, ctx, t, expectedType, fuel, 0);
    }

    static TermPtr normalize(const Environment& env, Context& ctx, TermPtr t, uint32_t& fuel, uint32_t depth = 0) {
        if (!t) return nullptr;
        if (depth > MAX_TERM_DEPTH) {
            throw FuelExhaustedError("Maximum AST depth exceeded in normalize");
        }
        if (depth == 0) {
            Context typeCtx = ctx;
            inferType(env, typeCtx, t, fuel, 0);
        }
        t = whnfCore(env, ctx, t, fuel, depth);
        switch (t->kind) {
            case TermKind::Var:
            case TermKind::Sort:
            case TermKind::Const:
            case TermKind::UInt64Lit:
                return t;
            case TermKind::App:
                return Term::mkApp(normalize(env, ctx, t->body, fuel, depth + 1),
                                   normalize(env, ctx, t->arg, fuel, depth + 1));
            case TermKind::Lam: {
                TermPtr normType = normalize(env, ctx, t->type, fuel, depth + 1);
                ctx.push(t->name, normType);
                TermPtr normBody;
                try {
                    normBody = normalize(env, ctx, t->body, fuel, depth + 1);
                } catch (...) {
                    ctx.pop();
                    throw;
                }
                ctx.pop();
                return Term::mkLam(t->name, std::move(normType), std::move(normBody));
            }
            case TermKind::Pi: {
                TermPtr normType = normalize(env, ctx, t->type, fuel, depth + 1);
                ctx.push(t->name, normType);
                TermPtr normBody;
                try {
                    normBody = normalize(env, ctx, t->body, fuel, depth + 1);
                } catch (...) {
                    ctx.pop();
                    throw;
                }
                ctx.pop();
                return Term::mkPi(t->name, std::move(normType), std::move(normBody));
            }
            case TermKind::Let:
                return normalize(env, ctx, subst(t->body, t->arg, 0, depth + 1), fuel, depth + 1);
        }
        return t;
    }

    static TermPtr normalize(const Environment& env, TermPtr t, uint32_t& fuel, uint32_t depth = 0) {
        Context emptyCtx;
        return normalize(env, emptyCtx, std::move(t), fuel, depth);
    }

    static TermPtr normalize(const Environment& env, TermPtr t) {
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        Context emptyCtx;
        return normalize(env, emptyCtx, std::move(t), fuel, 0);
    }

    static std::string toString(const TermPtr& t, std::vector<std::string>& binders, uint32_t depth = 0) {
        if (!t) return "<null>";
        if (depth > MAX_TERM_DEPTH) return "<depth-limit>";
        switch (t->kind) {
            case TermKind::Var: {
                if (t->index < binders.size()) {
                    const std::string& bName = binders[binders.size() - 1 - t->index];
                    if (!bName.empty() && bName != "_") return bName;
                }
                return t->name.empty() ? ("#" + std::to_string(t->index)) : t->name;
            }
            case TermKind::Sort:
                return t->level == 0 ? "Prop" : ("Type " + std::to_string(t->level - 1));
            case TermKind::Const:
                return t->name;
            case TermKind::UInt64Lit:
                return std::to_string(t->u64Val) + "u64";
            case TermKind::App: {
                uint32_t natVal = 0;
                if (tryExtractNatLiteral(t, natVal)) {
                    return std::to_string(natVal);
                }
                return "(" + toString(t->body, binders, depth + 1) + " " + toString(t->arg, binders, depth + 1) + ")";
            }
            case TermKind::Lam: {
                std::string bName = (t->name.empty() || t->name == "_") ? ("x" + std::to_string(binders.size())) : t->name;
                std::string domStr = toString(t->type, binders, depth + 1);
                binders.push_back(bName);
                std::string bodyStr = toString(t->body, binders, depth + 1);
                binders.pop_back();
                return "(fun (" + bName + " : " + domStr + ") => " + bodyStr + ")";
            }
            case TermKind::Pi: {
                bool isArrow = (t->name == "_" || t->name.empty()) || !hasSpecificBVar(t->body, 0, depth + 1);
                std::string domStr = toString(t->type, binders, depth + 1);
                std::string bName = (t->name.empty() || t->name == "_") ? "_" : t->name;
                binders.push_back(bName);
                std::string bodyStr = toString(t->body, binders, depth + 1);
                binders.pop_back();
                if (isArrow && bName == "_") {
                    return "(" + domStr + " -> " + bodyStr + ")";
                }
                return "((" + bName + " : " + domStr + ") -> " + bodyStr + ")";
            }
            case TermKind::Let: {
                std::string bName = (t->name.empty() || t->name == "_") ? ("x" + std::to_string(binders.size())) : t->name;
                std::string domStr = toString(t->type, binders, depth + 1);
                std::string valStr = toString(t->arg, binders, depth + 1);
                binders.push_back(bName);
                std::string bodyStr = toString(t->body, binders, depth + 1);
                binders.pop_back();
                return "(let " + bName + " : " + domStr + " := " + valStr + " in " + bodyStr + ")";
            }
        }
        return "?";
    }

    static std::string toString(const TermPtr& t) {
        std::vector<std::string> binders;
        return toString(t, binders, 0);
    }

    static bool tryExtractNatLiteral(const TermPtr& t, uint32_t& outVal) {
        outVal = 0;
        TermPtr cur = t;
        while (cur && outVal <= MAX_PEANO_LITERAL) {
            if (cur->kind == TermKind::Const && cur->name == "Nat.zero") {
                return true;
            }
            if (cur->kind == TermKind::App &&
                cur->body && cur->body->kind == TermKind::Const &&
                cur->body->name == "Nat.succ") {
                outVal++;
                cur = cur->arg;
            } else {
                return false;
            }
        }
        return false;
    }

    static TermPtr mkNatLiteral(uint32_t n) {
        if (n > MAX_PEANO_LITERAL) {
            throw TypeError("Literal Peano " + std::to_string(n) +
                            " excede MAX_PEANO_LITERAL (" + std::to_string(MAX_PEANO_LITERAL) + ")");
        }
        TermPtr acc = Term::mkConst("Nat.zero");
        TermPtr succ = Term::mkConst("Nat.succ");
        for (uint32_t i = 0; i < n; ++i) {
            acc = Term::mkApp(succ, acc);
        }
        return acc;
    }
};

// ============================================================================
// 6. Append-Only Acyclic Environment with Axiom Sealing & Subsingleton Guard
// ============================================================================
class Environment {
public:
    static constexpr size_t MAX_ENVIRONMENT_DECLS = 10000U;
    static constexpr uint64_t MAX_GLOBAL_STEPS = 10000000ULL; // 10 million global reduction steps limit per session

private:
    std::unordered_map<std::string, Declaration> decls_;
    std::vector<std::string> declOrder_;
    bool axiomsSealed_{false};
    mutable uint64_t globalStepsConsumed_{0};

    void verifyAllConstsDeclared(const TermPtr& t, const std::string& selfName, uint32_t depth = 0) const {
        if (!t) return;
        if (depth > MAX_TERM_DEPTH) {
            throw FuelExhaustedError("Maximum AST depth exceeded in verifyAllConstsDeclared");
        }
        switch (t->kind) {
            case TermKind::Var:
            case TermKind::Sort:
            case TermKind::UInt64Lit:
                return;
            case TermKind::Const:
                if (t->name == selfName) {
                    throw TypeError("Circular self-referential declaration rejected by kernel: " + selfName);
                }
                if (decls_.find(t->name) == decls_.end()) {
                    throw TypeError("Forward or undeclared constant reference '" + t->name + "' inside: " + selfName);
                }
                return;
            case TermKind::App:
                verifyAllConstsDeclared(t->body, selfName, depth + 1);
                verifyAllConstsDeclared(t->arg, selfName, depth + 1);
                return;
            case TermKind::Lam:
            case TermKind::Pi:
                verifyAllConstsDeclared(t->type, selfName, depth + 1);
                verifyAllConstsDeclared(t->body, selfName, depth + 1);
                return;
            case TermKind::Let:
                verifyAllConstsDeclared(t->type, selfName, depth + 1);
                verifyAllConstsDeclared(t->arg, selfName, depth + 1);
                verifyAllConstsDeclared(t->body, selfName, depth + 1);
                return;
        }
    }

    // Strict Large Elimination Guard for Axioms:
    // In CoC with Impredicative Prop and Proof Irrelevance, any axiom whose Pi-telescope
    // takes a proof hypothesis `h : D` where `D : Prop` (Sort 0) and produces a value in
    // `Sort(u)` with `u > 0` (`Type`) is strictly forbidden UNLESS the telescope contains a
    // hypothesis of type `False` (the unique 0-constructor empty proposition, justifying ex falso quodlibet).
    //
    // ARCHITECTURAL SOUNDNESS BOUNDARY & TCB SPECIFICATION:
    // 1. In an unsealed environment, consistency is strictly conditioned on the consistency of user-provided axioms
    //    (Consistent(Env) <=> Consistent(Axioms)). An axiom such as `axiom bad : (C : Type 0) -> C` does not take a Prop
    //    hypothesis (it directly inhabits all types), and is logically equivalent to `axiom falso : False`. The kernel does
    //    not and cannot solve general first-order consistency of arbitrary open user axioms without full model-checking.
    // 2. The Trusted Computing Base (TCB) of the RLVR Oracle relies fundamentally on the SEALED PRELUDE
    //    (`Environment::sealAxioms()`) and fail-closed parsing (`allowAxioms = false`), where untrusted agent
    //    axioms are 100% prohibited. Only the constructive standard prelude constants (True, False, And, Or, Eq, Nat)
    //    exist in the oracle's environment.
    // 3. PRAGMATIC DESIGN DECISION IN RVFL (Subsingleton Large Elimination Boundary):
    //    In pure Calculus of Inductive Constructions (CIC), subsingleton propositions with constructors and minor
    //    premises (e.g., `And.rec_type : (A B : Prop) -> (C : Type 0) -> (A -> B -> C) -> And A B -> C`) can eliminate
    //    to Type in theory because proof irrelevance cannot distinguish inhabitants.
    //    In RVFL, because the lightweight kernel deliberately does not implement an open inductive family compiler
    //    with full positivity checking and recursor synthesizers, allowing open axioms that eliminate from Prop to Type
    //    introduces critical unsoundness vectors (as demonstrated by `bad_true_elim`).
    //    Therefore, RVFL deliberately enforces a strict security policy: NO proposition in Prop may eliminate to Type
    //    via open axiom except `False` (justifying ex falso quodlibet).
    //    This is an intentional defense-in-depth safety barrier for RVFL, fixing the behavior in Test 42.
    void forbidLargePropElimination(const std::string& declName, const TermPtr& type) const {
        Context ctx;
        uint32_t fuel = DEFAULT_KERNEL_FUEL;
        TermPtr cur = type;
        bool takesPropHypothesis = false;
        bool hasFalseHypothesis = false;

        while (cur) {
            cur = LeanKernel::whnfCore(*this, ctx, cur, fuel, 0);
            if (!cur || cur->kind != TermKind::Pi) break;

            TermPtr domSort = LeanKernel::whnfCore(*this, ctx, LeanKernel::inferType(*this, ctx, cur->type, fuel, 0), fuel, 0);
            if (domSort && domSort->kind == TermKind::Sort && domSort->level == 0) {
                takesPropHypothesis = true;
                TermPtr domWhnf = LeanKernel::whnfCore(*this, ctx, cur->type, fuel, 0);
                if (domWhnf && domWhnf->kind == TermKind::Const && domWhnf->name == "False") {
                    hasFalseHypothesis = true;
                }
            }
            ctx.push(cur->name, cur->type);
            cur = cur->body;
        }

        // If the final codomain is a universe (TermKind::Sort, e.g. `Prop -> Type 0`), this is a type constructor, not a value eliminator.
        if (takesPropHypothesis && (!hasFalseHypothesis) && cur && cur->kind != TermKind::Sort) {
            TermPtr codomSort = LeanKernel::whnfCore(*this, ctx, LeanKernel::inferType(*this, ctx, cur, fuel, 0), fuel, 0);
            if (codomSort && codomSort->kind == TermKind::Sort && codomSort->level > 0) {
                throw TypeError(
                    "Inconsistencia de eliminacion grande desde Prop no vacio hacia Type rechazada en axioma: '" +
                    declName + "' (solo se permite eliminacion grande hacia Type desde False)");
            }
        }
    }

public:
    // Seals the environment so no further axioms can be added (mandatory for RLVR reward verification)
    void sealAxioms() { axiomsSealed_ = true; }
    bool areAxiomsSealed() const { return axiomsSealed_; }

    void recordStep() const {
        if (++globalStepsConsumed_ > MAX_GLOBAL_STEPS) {
            throw FuelExhaustedError("Presupuesto global acumulativo de combustible agotado (MAX_GLOBAL_STEPS = " +
                                     std::to_string(MAX_GLOBAL_STEPS) + ")");
        }
    }

    uint64_t getGlobalStepsConsumed() const { return globalStepsConsumed_; }
    void resetGlobalSteps() { globalStepsConsumed_ = 0; }

    void addAxiom(std::string name, TermPtr type) {
        if (axiomsSealed_) {
            throw TypeError("Entorno sellado (Modo Oraculo RLVR): prohibido declarar nuevos axiomas/variables: " + name);
        }
        if (decls_.size() >= MAX_ENVIRONMENT_DECLS) {
            throw FuelExhaustedError("Maximum environment declaration count exceeded (MAX_ENVIRONMENT_DECLS = 10000)");
        }
        if (!type) throw TypeError("Null type in addAxiom: " + name);
        if (decls_.find(name) != decls_.end()) {
            throw TypeError("Redefinicion prohibida en Environment inmutable (Axiom): " + name);
        }
        if (hasLooseBVar(type, 0)) {
            throw TypeError("Axiom type contains unbound de Bruijn variables: " + name);
        }
        verifyAllConstsDeclared(type, name);
        Context emptyCtx;
        TermPtr sortType = LeanKernel::whnfCore(*this, emptyCtx, LeanKernel::inferType(*this, emptyCtx, type));
        if (!sortType || sortType->kind != TermKind::Sort) {
            throw TypeError("Axiom type must inhabit a Sort universe: " + name);
        }
        forbidLargePropElimination(name, type);
        declOrder_.push_back(name);
        decls_[name] = Declaration{name, std::move(type), nullptr, true, false};
    }

    void addDef(std::string name, TermPtr type, TermPtr val) {
        if (decls_.size() >= MAX_ENVIRONMENT_DECLS) {
            throw FuelExhaustedError("Maximum environment declaration count exceeded (MAX_ENVIRONMENT_DECLS = 10000)");
        }
        if (!type || !val) throw TypeError("Null type or value in addDef: " + name);
        if (decls_.find(name) != decls_.end()) {
            throw TypeError("Redefinicion prohibida en Environment inmutable (Def): " + name);
        }
        if (hasLooseBVar(type, 0) || hasLooseBVar(val, 0)) {
            throw TypeError("Definition contains unbound de Bruijn variables: " + name);
        }
        verifyAllConstsDeclared(type, name);
        verifyAllConstsDeclared(val, name);
        Context emptyCtx;
        TermPtr sortType = LeanKernel::whnfCore(*this, emptyCtx, LeanKernel::inferType(*this, emptyCtx, type));
        if (!sortType || sortType->kind != TermKind::Sort) {
            throw TypeError("Definition type must inhabit a Sort universe: " + name);
        }
        LeanKernel::checkType(*this, emptyCtx, val, type);
        declOrder_.push_back(name);
        decls_[name] = Declaration{name, std::move(type), std::move(val), false, false};
    }

    void addTheorem(std::string name, TermPtr proposition, TermPtr proof) {
        if (decls_.size() >= MAX_ENVIRONMENT_DECLS) {
            throw FuelExhaustedError("Maximum environment declaration count exceeded (MAX_ENVIRONMENT_DECLS = 10000)");
        }
        if (!proposition || !proof) throw TypeError("Null proposition or proof in addTheorem: " + name);
        if (decls_.find(name) != decls_.end()) {
            throw TypeError("Redefinicion prohibida en Environment inmutable (Theorem): " + name);
        }
        if (hasLooseBVar(proposition, 0) || hasLooseBVar(proof, 0)) {
            throw TypeError("Theorem contains unbound de Bruijn variables: " + name);
        }
        verifyAllConstsDeclared(proposition, name);
        verifyAllConstsDeclared(proof, name);
        Context emptyCtx;
        TermPtr sortType = LeanKernel::whnfCore(*this, emptyCtx, LeanKernel::inferType(*this, emptyCtx, proposition));
        if (!sortType || sortType->kind != TermKind::Sort || sortType->level != 0) {
            throw TypeError("Theorem statement must inhabit Prop (Sort 0): " + name);
        }
        LeanKernel::checkType(*this, emptyCtx, proof, proposition);
        declOrder_.push_back(name);
        decls_[name] = Declaration{name, std::move(proposition), std::move(proof), false, true};
    }

    const Declaration* find(const std::string& name) const {
        auto it = decls_.find(name);
        if (it != decls_.end()) return &it->second;
        return nullptr;
    }

    const std::vector<std::string>& getDeclarationOrder() const {
        return declOrder_;
    }

    size_t size() const { return decls_.size(); }

    // Loads the Fixed Constructive Logic, Equality, and Peano Arithmetic Prelude.
    // If `sealAfter` is true, seals the environment against any user/agent axioms after loading.
    void loadStandardPrelude(bool sealAfter = false) {
        if (decls_.empty()) {
            auto buildCached = [](bool seal) {
                Environment e;
                e.buildStandardPreludeUncached(seal);
                return e;
            };
            if (sealAfter) {
                static const Environment kSealedPrelude = buildCached(true);
                *this = kSealedPrelude;
                return;
            } else {
                static const Environment kUnsealedPrelude = buildCached(false);
                *this = kUnsealedPrelude;
                return;
            }
        }
        buildStandardPreludeUncached(sealAfter);
    }

private:
    void buildStandardPreludeUncached(bool sealAfter = false) {
        auto prop = Term::mkProp();
        auto type0 = Term::mkType(1);

        // 1. True & False (0-constructor subsingleton False eliminates into both Prop and Type 0)
        addAxiom("True", prop);
        addAxiom("True.intro", Term::mkConst("True"));
        addAxiom("False", prop);
        // False.elim : (C : Prop) -> False -> C
        addAxiom("False.elim",
            Term::mkPi("C", prop, mkArrow(Term::mkConst("False"), Term::mkVar(0, "C"))));
        // False.rec : (C : Type 0) -> False -> C  (allows False -> Nat, etc.)
        addAxiom("False.rec",
            Term::mkPi("C", type0, mkArrow(Term::mkConst("False"), Term::mkVar(0, "C"))));

        // Not (P : Prop) : Prop := P -> False
        addDef("Not",
            mkArrow(prop, prop),
            Term::mkLam("P", prop, mkArrow(Term::mkVar(0, "P"), Term::mkConst("False"))));

        // 2. Conjunction (And) - 1 constructor
        addAxiom("And", mkArrow(prop, mkArrow(prop, prop)));
        {
            auto andAB = Term::mkApps(Term::mkConst("And"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            auto inner = mkArrow(Term::mkVar(1, "A"), mkArrow(Term::mkVar(0, "B"), andAB));
            addAxiom("And.intro", Term::mkPi("A", prop, Term::mkPi("B", prop, inner)));
        }
        {
            auto andAB = Term::mkApps(Term::mkConst("And"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            addAxiom("And.left", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(andAB, Term::mkVar(1, "A")))));
            addAxiom("And.right", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(andAB, Term::mkVar(0, "B")))));
        }

        // 3. Disjunction (Or) - 2 constructors, strictly restricted to Small Elimination (C : Prop)
        addAxiom("Or", mkArrow(prop, mkArrow(prop, prop)));
        {
            auto orAB = Term::mkApps(Term::mkConst("Or"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            addAxiom("Or.inl", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(Term::mkVar(1, "A"), orAB))));
            addAxiom("Or.inr", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(Term::mkVar(0, "B"), orAB))));
            // Or.elim : (A : Prop) -> (B : Prop) -> (C : Prop) -> Or A B -> (A -> C) -> (B -> C) -> C
            auto orAB_3 = Term::mkApps(Term::mkConst("Or"), {Term::mkVar(2, "A"), Term::mkVar(1, "B")});
            auto aToC = mkArrow(Term::mkVar(2, "A"), Term::mkVar(0, "C"));
            auto bToC = mkArrow(Term::mkVar(1, "B"), Term::mkVar(0, "C"));
            auto elimBody = mkArrow(orAB_3, mkArrow(aToC, mkArrow(bToC, Term::mkVar(0, "C"))));
            addAxiom("Or.elim", Term::mkPi("A", prop, Term::mkPi("B", prop, Term::mkPi("C", prop, elimBody))));
        }

        // 4. Iff (Bi-implication): Iff A B := And (A -> B) (B -> A)
        {
            auto aToB = mkArrow(Term::mkVar(1, "A"), Term::mkVar(0, "B"));
            auto bToA = mkArrow(Term::mkVar(0, "B"), Term::mkVar(1, "A"));
            auto iffBody = Term::mkApps(Term::mkConst("And"), {aToB, bToA});
            addDef("Iff",
                mkArrow(prop, mkArrow(prop, prop)),
                Term::mkLam("A", prop, Term::mkLam("B", prop, iffBody)));
        }

        // 5. Dependent Equality (Eq : (T : Type 0) -> T -> T -> Prop)
        addAxiom("Eq",
            Term::mkPi("T", type0, mkArrow(Term::mkVar(0, "T"), mkArrow(Term::mkVar(0, "T"), prop))));
        {
            auto eqTxX = Term::mkApps(Term::mkConst("Eq"), {Term::mkVar(1, "T"), Term::mkVar(0, "x"), Term::mkVar(0, "x")});
            addAxiom("Eq.refl", Term::mkPi("T", type0, Term::mkPi("x", Term::mkVar(0, "T"), eqTxX)));
        }
        // Eq.subst : (T : Type 0) -> (P : T -> Prop) -> (a : T) -> (b : T) -> Eq T a b -> P a -> P b
        {
            auto eqTab = Term::mkApps(Term::mkConst("Eq"), {Term::mkVar(3, "T"), Term::mkVar(1, "a"), Term::mkVar(0, "b")});
            auto pA = Term::mkApp(Term::mkVar(2, "P"), Term::mkVar(1, "a"));
            auto pB = Term::mkApp(Term::mkVar(2, "P"), Term::mkVar(0, "b"));
            auto body = mkArrow(eqTab, mkArrow(pA, pB));
            addAxiom("Eq.subst",
                Term::mkPi("T", type0,
                    Term::mkPi("P", mkArrow(Term::mkVar(0, "T"), prop),
                        Term::mkPi("a", Term::mkVar(1, "T"),
                            Term::mkPi("b", Term::mkVar(2, "T"), body)))));
        }
        // Eq.symm : (T : Type 0) -> (a : T) -> (b : T) -> Eq T a b -> Eq T b a
        {
            auto varT = Term::mkVar(3, "T");
            auto varA = Term::mkVar(2, "a");
            auto varB = Term::mkVar(1, "b");
            auto varH = Term::mkVar(0, "h");
            auto motive = Term::mkLam("z", varT,
                Term::mkApps(Term::mkConst("Eq"), {Term::mkVar(4, "T"), Term::mkVar(0, "z"), Term::mkVar(3, "a")}));
            auto reflA = Term::mkApps(Term::mkConst("Eq.refl"), {varT, varA});
            auto symmProofBody = Term::mkApps(Term::mkConst("Eq.subst"), {varT, motive, varA, varB, varH, reflA});

            auto eqTab = Term::mkApps(Term::mkConst("Eq"), {Term::mkVar(2, "T"), Term::mkVar(1, "a"), Term::mkVar(0, "b")});
            auto eqTba = Term::mkApps(Term::mkConst("Eq"), {Term::mkVar(3, "T"), Term::mkVar(1, "b"), Term::mkVar(2, "a")});
            auto symmType = Term::mkPi("T", type0,
                Term::mkPi("a", Term::mkVar(0, "T"),
                    Term::mkPi("b", Term::mkVar(1, "T"),
                        Term::mkPi("h", eqTab, eqTba))));
            auto symmProof = Term::mkLam("T", type0,
                Term::mkLam("a", Term::mkVar(0, "T"),
                    Term::mkLam("b", Term::mkVar(1, "T"),
                        Term::mkLam("h", eqTab, symmProofBody))));
            addTheorem("Eq.symm", symmType, symmProof);
        }

        // 6. Peano Natural Numbers (Nat : Type 0) with Computational Iota-Reduction
        addAxiom("Nat", type0);
        addAxiom("Nat.zero", Term::mkConst("Nat"));
        addAxiom("Nat.succ", mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat")));
        addAxiom("Nat.add", mkArrow(Term::mkConst("Nat"), mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat"))));
        addAxiom("Nat.mul", mkArrow(Term::mkConst("Nat"), mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat"))));

        // Nat.rec : (motive : Nat -> Prop) -> motive Nat.zero -> ((n : Nat) -> motive n -> motive (Nat.succ n)) -> (t : Nat) -> motive t
        {
            auto nat = Term::mkConst("Nat");
            auto motiveType = mkArrow(nat, prop);
            auto baseType = Term::mkApp(Term::mkVar(0, "motive"), Term::mkConst("Nat.zero"));
            auto stepInner = mkArrow(
                Term::mkApp(Term::mkVar(1, "motive"), Term::mkVar(0, "n")),
                Term::mkApp(Term::mkVar(1, "motive"), Term::mkApp(Term::mkConst("Nat.succ"), Term::mkVar(0, "n"))));
            auto stepType = Term::mkPi("n", nat, stepInner);
            auto targetType = Term::mkPi("t", nat, Term::mkApp(Term::mkVar(1, "motive"), Term::mkVar(0, "t")));
            addAxiom("Nat.rec", Term::mkPi("motive", motiveType, mkArrow(baseType, mkArrow(stepType, targetType))));
        }

        // Nat.rec_type : (motive : Nat -> Type 0) -> motive Nat.zero -> ((n : Nat) -> motive n -> motive (Nat.succ n)) -> (t : Nat) -> motive t
        {
            auto nat = Term::mkConst("Nat");
            auto motiveType = mkArrow(nat, type0);
            auto baseType = Term::mkApp(Term::mkVar(0, "motive"), Term::mkConst("Nat.zero"));
            auto stepInner = mkArrow(
                Term::mkApp(Term::mkVar(1, "motive"), Term::mkVar(0, "n")),
                Term::mkApp(Term::mkVar(1, "motive"), Term::mkApp(Term::mkConst("Nat.succ"), Term::mkVar(0, "n"))));
            auto stepType = Term::mkPi("n", nat, stepInner);
            auto targetType = Term::mkPi("t", nat, Term::mkApp(Term::mkVar(1, "motive"), Term::mkVar(0, "t")));
            addAxiom("Nat.rec_type", Term::mkPi("motive", motiveType, mkArrow(baseType, mkArrow(stepType, targetType))));
        }

        // Nat.pred : Nat -> Nat (defined constructively via Nat.rec_type, not axiomatized!)
        {
            auto nat = Term::mkConst("Nat");
            auto motive = Term::mkLam("_", nat, nat);
            auto base = Term::mkConst("Nat.zero");
            auto step = Term::mkLam("n", nat, Term::mkLam("ih", nat, Term::mkVar(1, "n")));
            auto predVal = Term::mkApps(Term::mkConst("Nat.rec_type"), {motive, base, step});
            addDef("Nat.pred", mkArrow(nat, nat), predVal);
        }

        // 7. Constructive Bit-Boolean RBool & Bounded Decidable Nat Helpers (RVFL v2.15)
        addAxiom("RBool", type0);
        addAxiom("RBool.true", Term::mkConst("RBool"));
        addAxiom("RBool.false", Term::mkConst("RBool"));
        addAxiom("RBool.cond",
            Term::mkPi("C", type0,
                mkArrow(Term::mkConst("RBool"),
                    mkArrow(Term::mkVar(0, "C"), mkArrow(Term::mkVar(0, "C"), Term::mkVar(0, "C"))))));

        {
            auto nat = Term::mkConst("Nat");
            auto rb  = Term::mkConst("RBool");
            addAxiom("Nat.sub", mkArrow(nat, mkArrow(nat, nat)));
            addAxiom("Nat.mod", mkArrow(nat, mkArrow(nat, nat)));
            addAxiom("Nat.ble", mkArrow(nat, mkArrow(nat, rb)));
            addAxiom("Nat.blt", mkArrow(nat, mkArrow(nat, rb)));
            auto natLeBody = Term::mkApps(Term::mkConst("Eq"), {
                rb,
                Term::mkApps(Term::mkConst("Nat.ble"), {Term::mkVar(1, "a"), Term::mkVar(0, "b")}),
                Term::mkConst("RBool.true")
            });
            addDef("Nat.Le", mkArrow(nat, mkArrow(nat, prop)),
                Term::mkLam("a", nat, Term::mkLam("b", nat, natLeBody)));
        }

        // 8. Native O(1) 64-bit Machine-Word Arithmetic (UInt64) for Systems Invariants
        addAxiom("UInt64", type0);
        {
            auto u64 = Term::mkConst("UInt64");
            auto rb  = Term::mkConst("RBool");
            auto u64Bin = mkArrow(u64, mkArrow(u64, u64));
            auto u64Cmp = mkArrow(u64, mkArrow(u64, rb));
            addAxiom("UInt64.add", u64Bin);
            addAxiom("UInt64.sub", u64Bin);
            addAxiom("UInt64.mul", u64Bin);
            addAxiom("UInt64.mod", u64Bin);
            addAxiom("UInt64.band", u64Bin);
            addAxiom("UInt64.bor", u64Bin);
            addAxiom("UInt64.ble", u64Cmp);
            addAxiom("UInt64.blt", u64Cmp);
            addAxiom("UInt64.addSafe", u64Cmp);
            auto u64LeBody = Term::mkApps(Term::mkConst("Eq"), {
                rb,
                Term::mkApps(Term::mkConst("UInt64.ble"), {Term::mkVar(1, "a"), Term::mkVar(0, "b")}),
                Term::mkConst("RBool.true")
            });
            addDef("UInt64.Le", mkArrow(u64, mkArrow(u64, prop)),
                Term::mkLam("a", u64, Term::mkLam("b", u64, u64LeBody)));
        }

        if (sealAfter) {
            sealAxioms();
        }
    }

public:
    std::string exportLean4() const {
        std::ostringstream oss;
        oss << "-- ============================================================================\n"
            << "-- Autogenerado por RVFL / RFV v2.12 (Lean-Raven Native C++20 Prover)\n"
            << "-- Deductive Verification Seal: 0x4E495256454E\n"
            << "-- ============================================================================\n\n";
        for (const auto& name : declOrder_) {
            const auto* d = find(name);
            if (!d) continue;
            if (d->isAxiom) {
                oss << "axiom " << d->name << " : " << LeanKernel::toString(d->type) << "\n";
            } else if (d->isTheorem) {
                oss << "theorem " << d->name << " : " << LeanKernel::toString(d->type)
                    << " :=\n  " << LeanKernel::toString(d->value) << "\n\n";
            } else {
                oss << "def " << d->name << " : " << LeanKernel::toString(d->type)
                    << " :=\n  " << LeanKernel::toString(d->value) << "\n\n";
            }
        }
        return oss.str();
    }
};

// ============================================================================
// 7. Implementation of whnfCore, isDefEq, and inferType
// ============================================================================

inline TermPtr LeanKernel::whnfCore(const Environment& env, const Context& ctx, TermPtr t, uint32_t& fuel, uint32_t depth) {
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum recursion depth exceeded in whnf");
    }
    while (t) {
        if (fuel == 0) {
            throw FuelExhaustedError("Kernel WHNF reduction fuel exhausted");
        }
        --fuel;
        env.recordStep();

        if (t->kind == TermKind::Var) {
            TermPtr localVal = ctx.lookupValue(t->index, depth + 1);
            if (localVal) {
                t = localVal;
                continue;
            }
            return t;
        } else if (t->kind == TermKind::App) {
            TermPtr fnNorm = whnfCore(env, ctx, t->body, fuel, depth + 1);
            if (fnNorm->kind == TermKind::Lam) {
                // Beta-reduction: (fun x => body) arg  -->  body[arg / 0]
                t = subst(fnNorm->body, t->arg, 0, depth + 1);
                continue;
            }
            TermPtr appWithNormFn = Term::mkApp(fnNorm, t->arg);
            std::vector<TermPtr> args;
            TermPtr head = unpackSpine(appWithNormFn, args);
            if (head && head->kind == TermKind::Const) {
                auto isWellTypedNat = [&](const TermPtr& candidate) -> bool {
                    try {
                        Context mutCtx = ctx;
                        TermPtr ty = inferType(env, mutCtx, candidate, fuel, depth + 1);
                        return isDefEq(env, mutCtx, ty, Term::mkConst("Nat"), fuel, depth + 1);
                    } catch (const TypeError&) {
                        return false;
                    }
                };
                // 1) Nat.add a b
                if (head->name == "Nat.add" && args.size() >= 2) {
                    TermPtr arg0 = whnfCore(env, ctx, args[0], fuel, depth + 1);
                    TermPtr arg1 = whnfCore(env, ctx, args[1], fuel, depth + 1);
                    if (arg1->kind == TermKind::Const && arg1->name == "Nat.zero" && isWellTypedNat(arg0)) {
                        t = repackExtraArgs(arg0, args, 2);
                        continue;
                    }
                    if (arg1->kind == TermKind::App &&
                        arg1->body && arg1->body->kind == TermKind::Const &&
                        arg1->body->name == "Nat.succ") {
                        TermPtr red = Term::mkApp(Term::mkConst("Nat.succ"),
                            Term::mkApps(Term::mkConst("Nat.add"), {arg0, arg1->arg}));
                        t = repackExtraArgs(std::move(red), args, 2);
                        continue;
                    }
                    if (arg0->kind == TermKind::Const && arg0->name == "Nat.zero" && isWellTypedNat(arg1)) {
                        t = repackExtraArgs(arg1, args, 2);
                        continue;
                    }
                }
                // 2) Nat.mul a b
                if (head->name == "Nat.mul" && args.size() >= 2) {
                    TermPtr arg0 = whnfCore(env, ctx, args[0], fuel, depth + 1);
                    TermPtr arg1 = whnfCore(env, ctx, args[1], fuel, depth + 1);
                    if (arg1->kind == TermKind::Const && arg1->name == "Nat.zero" && isWellTypedNat(arg0)) {
                        t = repackExtraArgs(Term::mkConst("Nat.zero"), args, 2);
                        continue;
                    }
                    if (arg1->kind == TermKind::App &&
                        arg1->body && arg1->body->kind == TermKind::Const &&
                        arg1->body->name == "Nat.succ") {
                        auto mulAB = Term::mkApps(Term::mkConst("Nat.mul"), {arg0, arg1->arg});
                        TermPtr red = Term::mkApps(Term::mkConst("Nat.add"), {mulAB, arg0});
                        t = repackExtraArgs(std::move(red), args, 2);
                        continue;
                    }
                }
                // 2b) Nat.sub / Nat.mod / Nat.ble / Nat.blt (O(1) bounded decidable reduction)
                if ((head->name == "Nat.sub" || head->name == "Nat.mod" ||
                     head->name == "Nat.ble" || head->name == "Nat.blt") && args.size() >= 2) {
                    TermPtr arg0 = whnfCore(env, ctx, args[0], fuel, depth + 1);
                    TermPtr arg1 = whnfCore(env, ctx, args[1], fuel, depth + 1);
                    uint32_t v0 = 0, v1 = 0;
                    if (tryExtractNatLiteral(arg0, v0) && tryExtractNatLiteral(arg1, v1)) {
                        TermPtr red;
                        if (head->name == "Nat.sub") red = mkNatLiteral(v0 > v1 ? (v0 - v1) : 0U);
                        else if (head->name == "Nat.mod") red = mkNatLiteral(v1 == 0U ? 0U : (v0 % v1));
                        else if (head->name == "Nat.ble") red = Term::mkConst(v0 <= v1 ? "RBool.true" : "RBool.false");
                        else red = Term::mkConst(v0 < v1 ? "RBool.true" : "RBool.false");
                        t = repackExtraArgs(std::move(red), args, 2);
                        continue;
                    }
                }
                // 2c) RBool.cond C b t f
                if (head->name == "RBool.cond" && args.size() >= 4) {
                    bool condOk = false;
                    try {
                        Context mutCtx = ctx;
                        inferType(env, mutCtx, Term::mkApps(head, {args[0], args[1], args[2], args[3]}), fuel, depth + 1);
                        condOk = true;
                    } catch (const TypeError&) {
                        condOk = false;
                    }
                    if (condOk) {
                        TermPtr bNorm = whnfCore(env, ctx, args[1], fuel, depth + 1);
                        if (bNorm->kind == TermKind::Const && bNorm->name == "RBool.true") {
                            t = repackExtraArgs(args[2], args, 4);
                            continue;
                        }
                        if (bNorm->kind == TermKind::Const && bNorm->name == "RBool.false") {
                            t = repackExtraArgs(args[3], args, 4);
                            continue;
                        }
                    }
                }
                // 2d) Native O(1) UInt64 arithmetic, bitmasks & overflow safety predicates
                if ((head->name == "UInt64.add" || head->name == "UInt64.sub" ||
                     head->name == "UInt64.mul" || head->name == "UInt64.mod" ||
                     head->name == "UInt64.band" || head->name == "UInt64.bor" ||
                     head->name == "UInt64.ble" || head->name == "UInt64.blt" ||
                     head->name == "UInt64.addSafe") && args.size() >= 2) {
                    TermPtr arg0 = whnfCore(env, ctx, args[0], fuel, depth + 1);
                    TermPtr arg1 = whnfCore(env, ctx, args[1], fuel, depth + 1);
                    if (arg0->kind == TermKind::UInt64Lit && arg1->kind == TermKind::UInt64Lit) {
                        const uint64_t a64 = arg0->u64Val;
                        const uint64_t b64 = arg1->u64Val;
                        TermPtr red;
                        if (head->name == "UInt64.add") red = Term::mkUInt64(a64 + b64);
                        else if (head->name == "UInt64.sub") red = Term::mkUInt64(a64 - b64);
                        else if (head->name == "UInt64.mul") red = Term::mkUInt64(a64 * b64);
                        else if (head->name == "UInt64.mod") red = Term::mkUInt64(b64 == 0ULL ? 0ULL : (a64 % b64));
                        else if (head->name == "UInt64.band") red = Term::mkUInt64(a64 & b64);
                        else if (head->name == "UInt64.bor") red = Term::mkUInt64(a64 | b64);
                        else if (head->name == "UInt64.ble") red = Term::mkConst(a64 <= b64 ? "RBool.true" : "RBool.false");
                        else if (head->name == "UInt64.blt") red = Term::mkConst(a64 < b64 ? "RBool.true" : "RBool.false");
                        else red = Term::mkConst(a64 <= (UINT64_MAX - b64) ? "RBool.true" : "RBool.false");
                        t = repackExtraArgs(std::move(red), args, 2);
                        continue;
                    }
                }
                // 3) Nat.rec (motive : Nat -> Prop) vs Nat.rec_type (motive : Nat -> Type 0)
                if ((head->name == "Nat.rec" || head->name == "Nat.rec_type") && args.size() >= 4) {
                    uint32_t expectedMotiveLevel = (head->name == "Nat.rec") ? 0U : 1U;
                    bool redexOk = false;
                    try {
                        Context mutCtx = ctx;
                        TermPtr motiveTy = whnfCore(env, mutCtx, inferType(env, mutCtx, args[0], fuel, depth + 1), fuel, depth + 1);
                        if (motiveTy && motiveTy->kind == TermKind::Pi &&
                            isDefEq(env, mutCtx, motiveTy->type, Term::mkConst("Nat"), fuel, depth + 1)) {
                            mutCtx.push(motiveTy->name, motiveTy->type);
                            TermPtr codom;
                            try {
                                codom = whnfCore(env, mutCtx, motiveTy->body, fuel, depth + 1);
                            } catch (...) {
                                mutCtx.pop();
                                throw;
                            }
                            mutCtx.pop();
                            if (codom && codom->kind == TermKind::Sort && codom->level == expectedMotiveLevel) {
                                inferType(env, mutCtx, Term::mkApps(Term::mkConst(head->name), {args[0], args[1], args[2], args[3]}), fuel, depth + 1);
                                redexOk = true;
                            }
                        }
                    } catch (const TypeError&) {
                        redexOk = false;
                    }
                    if (redexOk) {
                        TermPtr target = whnfCore(env, ctx, args[3], fuel, depth + 1);
                        if (target->kind == TermKind::Const && target->name == "Nat.zero") {
                            t = repackExtraArgs(args[1], args, 4);
                            continue;
                        }
                        if (target->kind == TermKind::App &&
                            target->body && target->body->kind == TermKind::Const &&
                            target->body->name == "Nat.succ") {
                            TermPtr pred = target->arg;
                            TermPtr recPred = Term::mkApps(Term::mkConst(head->name), {args[0], args[1], args[2], pred});
                            TermPtr red = Term::mkApps(args[2], {pred, recPred});
                            t = repackExtraArgs(std::move(red), args, 4);
                            continue;
                        }
                    }
                }
                // 4) And.left / And.right Iota-reduction on And.intro
                if ((head->name == "And.left" || head->name == "And.right") && args.size() >= 3) {
                    TermPtr pair = whnfCore(env, ctx, args[2], fuel, depth + 1);
                    std::vector<TermPtr> pairArgs;
                    TermPtr pairHead = unpackSpine(pair, pairArgs);
                    if (pairHead && pairHead->kind == TermKind::Const &&
                        pairHead->name == "And.intro" && pairArgs.size() == 4) {
                        bool redexOk = false;
                        try {
                            Context mutCtx = ctx;
                            inferType(env, mutCtx, Term::mkApps(head, {args[0], args[1], pair}), fuel, depth + 1);
                            redexOk = true;
                        } catch (const TypeError&) {
                            redexOk = false;
                        }
                        if (redexOk) {
                            TermPtr proj = (head->name == "And.left") ? pairArgs[2] : pairArgs[3];
                            t = repackExtraArgs(std::move(proj), args, 3);
                            continue;
                        }
                    }
                }
                // 5) Or.elim A B C h f g (Small elimination only: requires C : Prop / Sort 0)
                if (head->name == "Or.elim" && args.size() >= 6) {
                    bool redexOk = false;
                    try {
                        Context mutCtx = ctx;
                        TermPtr motiveSort = whnfCore(env, mutCtx, inferType(env, mutCtx, args[2], fuel, depth + 1), fuel, depth + 1);
                        if (motiveSort && motiveSort->kind == TermKind::Sort && motiveSort->level == 0) {
                            inferType(env, mutCtx, Term::mkApps(head, {args[0], args[1], args[2], args[3], args[4], args[5]}), fuel, depth + 1);
                            redexOk = true;
                        }
                    } catch (const TypeError&) {
                        redexOk = false;
                    }
                    if (redexOk) {
                        TermPtr disj = whnfCore(env, ctx, args[3], fuel, depth + 1);
                        std::vector<TermPtr> disjArgs;
                        TermPtr disjHead = unpackSpine(disj, disjArgs);
                        if (disjHead && disjHead->kind == TermKind::Const && disjArgs.size() == 3) {
                            if (disjHead->name == "Or.inl") {
                                TermPtr red = Term::mkApp(args[4], disjArgs[2]);
                                t = repackExtraArgs(std::move(red), args, 6);
                                continue;
                            } else if (disjHead->name == "Or.inr") {
                                TermPtr red = Term::mkApp(args[5], disjArgs[2]);
                                t = repackExtraArgs(std::move(red), args, 6);
                                continue;
                            }
                        }
                    }
                }
                // 6) Eq.subst T P a b (Eq.refl T' x) h  -->  h
                if (head->name == "Eq.subst" && args.size() >= 6) {
                    TermPtr eqProof = whnfCore(env, ctx, args[4], fuel, depth + 1);
                    std::vector<TermPtr> eqArgs;
                    TermPtr eqHead = unpackSpine(eqProof, eqArgs);
                    if (eqHead && eqHead->kind == TermKind::Const &&
                        eqHead->name == "Eq.refl" && eqArgs.size() == 2) {
                        bool redexOk = false;
                        try {
                            Context mutCtx = ctx;
                            if (isDefEq(env, mutCtx, args[0], eqArgs[0], fuel, depth + 1) &&
                                isDefEq(env, mutCtx, args[2], args[3], fuel, depth + 1) &&
                                isDefEq(env, mutCtx, args[2], eqArgs[1], fuel, depth + 1)) {
                                inferType(env, mutCtx, Term::mkApps(head, {args[0], args[1], args[2], args[3], eqProof, args[5]}), fuel, depth + 1);
                                redexOk = true;
                            }
                        } catch (const TypeError&) {
                            redexOk = false;
                        }
                        if (redexOk) {
                            t = repackExtraArgs(args[5], args, 6);
                            continue;
                        }
                    }
                }
            }
            return appWithNormFn;
        } else if (t->kind == TermKind::Const) {
            const auto* d = env.find(t->name);
            if (d && !d->isAxiom && !d->isTheorem && d->value) {
                t = d->value;
                continue;
            }
            return t;
        } else if (t->kind == TermKind::Let) {
            t = subst(t->body, t->arg, 0, depth + 1);
            continue;
        } else {
            break;
        }
    }
    return t;
}

inline bool LeanKernel::isDefEq(const Environment& env, Context& ctx, TermPtr a, TermPtr b, uint32_t& fuel, uint32_t depth) {
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum recursion depth exceeded in isDefEq");
    }
    if (fuel == 0) {
        throw FuelExhaustedError("Kernel isDefEq fuel exhausted");
    }
    --fuel;

    if (a == b) return true;
    if (!a || !b) return false;
    if (a->kind == b->kind) {
        if (a->kind == TermKind::Var && a->index == b->index) return true;
        if (a->kind == TermKind::Sort) return a->level == b->level;
        if (a->kind == TermKind::UInt64Lit) return a->u64Val == b->u64Val;
        // TermKind::Const is strictly universe-monomorphic (no universe params); still require env declaration
        if (a->kind == TermKind::Const && a->name == b->name && env.find(a->name) != nullptr) return true;
    }

    a = whnfCore(env, ctx, a, fuel, depth + 1);
    b = whnfCore(env, ctx, b, fuel, depth + 1);
    if (a == b) return true;
    if (!a || !b) return false;

    bool structEq = false;

    // Domain-Checked Eta-Equivalence
    if (a->kind == TermKind::Lam && b->kind != TermKind::Lam) {
        bool domainOk = false;
        try {
            TermPtr typeB = whnfCore(env, ctx, inferType(env, ctx, b, fuel, depth + 1), fuel, depth + 1);
            if (typeB && typeB->kind == TermKind::Pi && isDefEq(env, ctx, a->type, typeB->type, fuel, depth + 1)) {
                domainOk = true;
            }
        } catch (const TypeError&) {
            domainOk = false;
        }
        if (domainOk) {
            ctx.push(a->name, a->type);
            try {
                structEq = isDefEq(env, ctx, a->body, Term::mkApp(lift(b, 1, 0, depth + 1), Term::mkVar(0, a->name)), fuel, depth + 1);
            } catch (...) {
                ctx.pop();
                throw;
            }
            ctx.pop();
            if (structEq) return true;
        }
    } else if (b->kind == TermKind::Lam && a->kind != TermKind::Lam) {
        bool domainOk = false;
        try {
            TermPtr typeA = whnfCore(env, ctx, inferType(env, ctx, a, fuel, depth + 1), fuel, depth + 1);
            if (typeA && typeA->kind == TermKind::Pi && isDefEq(env, ctx, typeA->type, b->type, fuel, depth + 1)) {
                domainOk = true;
            }
        } catch (const TypeError&) {
            domainOk = false;
        }
        if (domainOk) {
            ctx.push(b->name, b->type);
            try {
                structEq = isDefEq(env, ctx, Term::mkApp(lift(a, 1, 0, depth + 1), Term::mkVar(0, b->name)), b->body, fuel, depth + 1);
            } catch (...) {
                ctx.pop();
                throw;
            }
            ctx.pop();
            if (structEq) return true;
        }
    } else if (a->kind == b->kind) {
        switch (a->kind) {
            case TermKind::Var:
                structEq = (a->index == b->index);
                break;
            case TermKind::Sort:
                // Stratified non-cumulative universes (exact level match u == v)
                structEq = (a->level == b->level);
                break;
            case TermKind::Const:
                structEq = (a->name == b->name && env.find(a->name) != nullptr);
                break;
            case TermKind::UInt64Lit:
                structEq = (a->u64Val == b->u64Val);
                break;
            case TermKind::App:
                structEq = isDefEq(env, ctx, a->body, b->body, fuel, depth + 1) &&
                           isDefEq(env, ctx, a->arg, b->arg, fuel, depth + 1);
                break;
            case TermKind::Lam:
            case TermKind::Pi: {
                if (isDefEq(env, ctx, a->type, b->type, fuel, depth + 1)) {
                    ctx.push(a->name, a->type);
                    try {
                        structEq = isDefEq(env, ctx, a->body, b->body, fuel, depth + 1);
                    } catch (...) {
                        ctx.pop();
                        throw;
                    }
                    ctx.pop();
                }
                break;
            }
            case TermKind::Let:
                structEq = isDefEq(env, ctx, subst(a->body, a->arg, 0, depth + 1), subst(b->body, b->arg, 0, depth + 1), fuel, depth + 1);
                break;
        }
        if (structEq) return true;
    }

    // Proof Irrelevance in Prop (Sort 0):
    // Only catches TypeError; FuelExhaustedError and std::bad_alloc propagate!
    try {
        TermPtr typeA = inferType(env, ctx, a, fuel, depth + 1);
        TermPtr sortA = whnfCore(env, ctx, inferType(env, ctx, typeA, fuel, depth + 1), fuel, depth + 1);
        if (sortA && sortA->kind == TermKind::Sort && sortA->level == 0) {
            TermPtr typeB = inferType(env, ctx, b, fuel, depth + 1);
            if (isDefEq(env, ctx, typeA, typeB, fuel, depth + 1)) {
                return true;
            }
        }
    } catch (const TypeError&) {
        // Not a well-typed proof term in ctx; fall through to false
    }
    return false;
}

inline TermPtr LeanKernel::inferType(const Environment& env, Context& ctx, const TermPtr& t, uint32_t& fuel, uint32_t depth) {
    if (!t) throw TypeError("Null term in inferType");
    if (depth > MAX_TERM_DEPTH) {
        throw FuelExhaustedError("Maximum recursion depth exceeded in inferType");
    }
    if (fuel == 0) {
        throw FuelExhaustedError("Kernel inferType fuel exhausted");
    }
    --fuel;

    switch (t->kind) {
        case TermKind::Var: {
            return ctx.lookup(t->index, depth + 1);
        }
        case TermKind::Sort: {
            if (t->level >= MAX_UNIVERSE_LEVEL) {
                throw TypeError("Desbordamiento de nivel de universo: Sort(" +
                                std::to_string(t->level) + ") excede MAX_UNIVERSE_LEVEL");
            }
            return Term::mkSort(t->level + 1);
        }
        case TermKind::Const: {
            const auto* d = env.find(t->name);
            if (!d) throw TypeError("Constante no declarada: " + t->name);
            return d->type;
        }
        case TermKind::UInt64Lit:
            return Term::mkConst("UInt64");
        case TermKind::Pi: {
            TermPtr domSort = whnfCore(env, ctx, inferType(env, ctx, t->type, fuel, depth + 1), fuel, depth + 1);
            if (!domSort || domSort->kind != TermKind::Sort) {
                throw TypeError("El dominio de Pi debe habitar un universo Sort");
            }
            ctx.push(t->name, t->type);
            TermPtr codomSort;
            try {
                codomSort = whnfCore(env, ctx, inferType(env, ctx, t->body, fuel, depth + 1), fuel, depth + 1);
            } catch (...) {
                ctx.pop();
                throw;
            }
            ctx.pop();

            if (!codomSort || codomSort->kind != TermKind::Sort) {
                throw TypeError("El codominio de Pi debe habitar un universo Sort");
            }

            // Impredicative Prop (Sort 0): imax(u1, 0) = 0; otherwise max(u1, u2)
            if (codomSort->level == 0) {
                return Term::mkSort(0);
            } else {
                return Term::mkSort(std::max(domSort->level, codomSort->level));
            }
        }
        case TermKind::Lam: {
            TermPtr domSort = whnfCore(env, ctx, inferType(env, ctx, t->type, fuel, depth + 1), fuel, depth + 1);
            if (!domSort || domSort->kind != TermKind::Sort) {
                throw TypeError("El tipo del parametro en Lambda debe habitar un universo Sort");
            }
            ctx.push(t->name, t->type);
            TermPtr bodyType;
            try {
                bodyType = inferType(env, ctx, t->body, fuel, depth + 1);
            } catch (...) {
                ctx.pop();
                throw;
            }
            ctx.pop();

            return Term::mkPi(t->name, t->type, bodyType);
        }
        case TermKind::Let: {
            TermPtr domSort = whnfCore(env, ctx, inferType(env, ctx, t->type, fuel, depth + 1), fuel, depth + 1);
            if (!domSort || domSort->kind != TermKind::Sort) {
                throw TypeError("El tipo en Let debe habitar un universo Sort");
            }
            checkType(env, ctx, t->arg, t->type, fuel, depth + 1);
            ctx.push(t->name, t->type, t->arg);
            TermPtr bodyType;
            try {
                bodyType = inferType(env, ctx, t->body, fuel, depth + 1);
            } catch (...) {
                ctx.pop();
                throw;
            }
            ctx.pop();
            return subst(bodyType, t->arg, 0, depth + 1);
        }
        case TermKind::App: {
            TermPtr fnType = whnfCore(env, ctx, inferType(env, ctx, t->body, fuel, depth + 1), fuel, depth + 1);
            if (!fnType || fnType->kind != TermKind::Pi) {
                throw TypeError(
                    "Se esperaba un tipo Pi/Funcion al aplicar, recibido: " + toString(fnType));
            }
            TermPtr argType = inferType(env, ctx, t->arg, fuel, depth + 1);
            if (!isDefEq(env, ctx, argType, fnType->type, fuel, depth + 1)) {
                throw TypeError(
                    "Discrepancia de tipos en aplicacion de argumento: se esperaba [" +
                    toString(fnType->type) + "], recibido [" + toString(argType) + "]");
            }
            return subst(fnType->body, t->arg, 0, depth + 1);
        }
    }
    throw TypeError("TermKind desconocido en inferType");
}

} // namespace Raven::Core::Lean
