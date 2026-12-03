// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: LeanRavenKernel.hpp (RFV v2.0 - Phase F0 Core)
// Specification: Dependent Type Theory Deductive Kernel (Calculus of Constructions)
// Architecture: C++20 | de Bruijn Indices | Beta-Delta Equivalence | Zero Telemetry
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan + Antigravity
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

enum class TermKind {
    Var,    // de Bruijn index
    Sort,   // Prop = Sort(0), Type u = Sort(u+1)
    Const,  // Global declaration name
    App,    // Application (fn arg)
    Lam,    // Lambda abstraction (fun (x : T) => body)
    Pi      // Dependent product ((x : T) -> body)
};

class Term;
using TermPtr = std::shared_ptr<const Term>;

class Term {
public:
    TermKind kind;
    uint32_t index;       // For Var (de Bruijn index)
    uint32_t level;       // For Sort (universe level)
    std::string name;     // For Const name or binder hint
    TermPtr type;         // For Lam/Pi domain type
    TermPtr body;         // For Lam/Pi body, or App fn
    TermPtr arg;          // For App arg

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
};

// Shifting de Bruijn indices
inline TermPtr lift(const TermPtr& t, int amount, uint32_t cutoff = 0) {
    if (!t) return nullptr;
    switch (t->kind) {
        case TermKind::Var: {
            if (t->index >= cutoff) {
                return Term::mkVar(static_cast<uint32_t>(static_cast<int>(t->index) + amount), t->name);
            }
            return t;
        }
        case TermKind::Sort:
        case TermKind::Const:
            return t;
        case TermKind::App:
            return Term::mkApp(lift(t->body, amount, cutoff), lift(t->arg, amount, cutoff));
        case TermKind::Lam:
            return Term::mkLam(t->name, lift(t->type, amount, cutoff), lift(t->body, amount, cutoff + 1));
        case TermKind::Pi:
            return Term::mkPi(t->name, lift(t->type, amount, cutoff), lift(t->body, amount, cutoff + 1));
    }
    return t;
}

// Substitution: [sub / targetIdx] in t
inline TermPtr subst(const TermPtr& t, const TermPtr& sub, uint32_t targetIdx = 0) {
    if (!t) return nullptr;
    switch (t->kind) {
        case TermKind::Var: {
            if (t->index == targetIdx) {
                return lift(sub, static_cast<int>(targetIdx), 0);
            } else if (t->index > targetIdx) {
                return Term::mkVar(t->index - 1, t->name);
            }
            return t;
        }
        case TermKind::Sort:
        case TermKind::Const:
            return t;
        case TermKind::App:
            return Term::mkApp(subst(t->body, sub, targetIdx), subst(t->arg, sub, targetIdx));
        case TermKind::Lam:
            return Term::mkLam(t->name, subst(t->type, sub, targetIdx), subst(t->body, sub, targetIdx + 1));
        case TermKind::Pi:
            return Term::mkPi(t->name, subst(t->type, sub, targetIdx), subst(t->body, sub, targetIdx + 1));
    }
    return t;
}

inline TermPtr mkArrow(const TermPtr& dom, const TermPtr& codom) {
    return Term::mkPi("_", dom, lift(codom, 1, 0));
}

// Global Declaration
struct Declaration {
    std::string name;
    TermPtr type;
    TermPtr value; // nullptr if Axiom
    bool isAxiom;
};

class Environment {
private:
    std::unordered_map<std::string, Declaration> decls;
public:
    void addAxiom(std::string name, TermPtr type) {
        decls[name] = Declaration{name, type, nullptr, true};
    }
    void addDef(std::string name, TermPtr type, TermPtr val) {
        decls[name] = Declaration{name, type, val, false};
    }
    const Declaration* find(const std::string& name) const {
        auto it = decls.find(name);
        if (it != decls.end()) return &it->second;
        return nullptr;
    }
};

// Context (Local Variable Types)
struct LocalEntry {
    std::string name;
    TermPtr type;
};

class Context {
public:
    std::vector<LocalEntry> entries;

    void push(std::string name, TermPtr type) {
        entries.push_back({std::move(name), std::move(type)});
    }

    void pop() {
        if (!entries.empty()) entries.pop_back();
    }

    TermPtr lookup(uint32_t idx) const {
        if (idx >= entries.size()) {
            throw std::runtime_error("Variable de Bruijn index out of bounds: " + std::to_string(idx));
        }
        // idx 0 corresponds to the most recently pushed entry
        size_t pos = entries.size() - 1 - idx;
        return lift(entries[pos].type, static_cast<int>(idx + 1), 0);
    }
};

// Normalization & Type Checking
class FuelExhaustedException : public std::runtime_error {
public:
    explicit FuelExhaustedException(const std::string& msg = "Fuel exhausted during reduction (infinite loop or cyclic delta-expansion)")
        : std::runtime_error(msg) {}
};

class LeanKernel {
public:
    static TermPtr whnf(const Environment& env, TermPtr t, uint64_t* pFuel = nullptr) {
        while (t) {
            if (pFuel) {
                if (*pFuel == 0) throw FuelExhaustedException();
                --(*pFuel);
            }
            if (t->kind == TermKind::App) {
                TermPtr fnNorm = whnf(env, t->body, pFuel);
                if (fnNorm->kind == TermKind::Lam) {
                    // Beta-reduction: (fun x => body) arg  -->  body[arg / 0]
                    t = subst(fnNorm->body, t->arg, 0);
                    continue;
                }
                // Iota-reduction: operadores unarios de Peano ('pred', 'nat_discrim')
                // pred zero             --> zero
                // pred (succ k)         --> k
                // nat_discrim zero      --> True
                // nat_discrim (succ k)  --> False
                if (fnNorm->kind == TermKind::Const) {
                    if (fnNorm->name == "pred") {
                        TermPtr argNorm = whnf(env, t->arg, pFuel);
                        if (argNorm->kind == TermKind::Const && argNorm->name == "zero") {
                            t = Term::mkConst("zero");
                            continue;
                        } else if (argNorm->kind == TermKind::App) {
                            TermPtr succFn = whnf(env, argNorm->body, pFuel);
                            if (succFn->kind == TermKind::Const && succFn->name == "succ") {
                                t = argNorm->arg;
                                continue;
                            }
                        }
                    } else if (fnNorm->name == "nat_discrim") {
                        TermPtr argNorm = whnf(env, t->arg, pFuel);
                        if (argNorm->kind == TermKind::Const && argNorm->name == "zero") {
                            t = Term::mkConst("True");
                            continue;
                        } else if (argNorm->kind == TermKind::App) {
                            TermPtr succFn = whnf(env, argNorm->body, pFuel);
                            if (succFn->kind == TermKind::Const && succFn->name == "succ") {
                                t = Term::mkConst("False");
                                continue;
                            }
                        }
                    }
                }
                // Iota-reduction: recursor de Peano para 'add' y 'mul'
                // add zero y          --> y
                // add (succ k) y      --> succ (add k y)
                // mul zero y          --> zero
                // mul (succ k) y      --> add y (mul k y)
                if (fnNorm->kind == TermKind::App) {
                    TermPtr innerFn = whnf(env, fnNorm->body, pFuel);
                    if (innerFn->kind == TermKind::Const && innerFn->name == "add") {
                        TermPtr firstArg = whnf(env, fnNorm->arg, pFuel);
                        if (firstArg->kind == TermKind::Const && firstArg->name == "zero") {
                            t = t->arg;
                            continue;
                        } else if (firstArg->kind == TermKind::App) {
                            TermPtr succFn = whnf(env, firstArg->body, pFuel);
                            if (succFn->kind == TermKind::Const && succFn->name == "succ") {
                                TermPtr k = firstArg->arg;
                                t = Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), k), t->arg));
                                continue;
                            }
                        }
                    } else if (innerFn->kind == TermKind::Const && innerFn->name == "mul") {
                        TermPtr firstArg = whnf(env, fnNorm->arg, pFuel);
                        if (firstArg->kind == TermKind::Const && firstArg->name == "zero") {
                            // mul zero y --> zero
                            t = Term::mkConst("zero");
                            continue;
                        } else if (firstArg->kind == TermKind::App) {
                            TermPtr succFn = whnf(env, firstArg->body, pFuel);
                            if (succFn->kind == TermKind::Const && succFn->name == "succ") {
                                // mul (succ k) y --> add y (mul k y)
                                TermPtr k = firstArg->arg;
                                TermPtr y = t->arg;
                                t = Term::mkApp(Term::mkApp(Term::mkConst("add"), y),
                                                Term::mkApp(Term::mkApp(Term::mkConst("mul"), k), y));
                                continue;
                            }
                        }
                    }
                }
                return Term::mkApp(fnNorm, t->arg);
            } else if (t->kind == TermKind::Const) {
                // Delta-reduction: unfold definition
                const auto* d = env.find(t->name);
                if (d && !d->isAxiom && d->value) {
                    t = d->value;
                    continue;
                }
                return t;
            } else {
                break;
            }
        }
        return t;
    }

    static bool isDefEq(const Environment& env, TermPtr a, TermPtr b, uint64_t* pFuel = nullptr) {
        a = whnf(env, a, pFuel);
        b = whnf(env, b, pFuel);
        if (a == b) return true;
        if (!a || !b) return false;
        if (a->kind != b->kind) return false;

        switch (a->kind) {
            case TermKind::Var:
                return a->index == b->index;
            case TermKind::Sort:
                return a->level == b->level;
            case TermKind::Const:
                return a->name == b->name;
            case TermKind::App:
                return isDefEq(env, a->body, b->body, pFuel) && isDefEq(env, a->arg, b->arg, pFuel);
            case TermKind::Lam:
            case TermKind::Pi:
                return isDefEq(env, a->type, b->type, pFuel) && isDefEq(env, a->body, b->body, pFuel);
        }
        return false;
    }

    static TermPtr inferType(const Environment& env, Context& ctx, const TermPtr& t, uint64_t* pFuel = nullptr) {
        if (!t) throw std::runtime_error("Null term in inferType");
        if (pFuel) {
            if (*pFuel == 0) throw FuelExhaustedException();
            --(*pFuel);
        }

        switch (t->kind) {
            case TermKind::Var: {
                return ctx.lookup(t->index);
            }
            case TermKind::Sort: {
                return Term::mkSort(t->level + 1);
            }
            case TermKind::Const: {
                const auto* d = env.find(t->name);
                if (!d) throw std::runtime_error("Constante no declarada: " + t->name);
                return d->type;
            }
            case TermKind::Pi: {
                TermPtr domSort = whnf(env, inferType(env, ctx, t->type, pFuel), pFuel);
                if (domSort->kind != TermKind::Sort) {
                    throw std::runtime_error("El dominio de Pi debe ser un Sort");
                }
                ctx.push(t->name, t->type);
                TermPtr codomSort;
                try {
                    codomSort = whnf(env, inferType(env, ctx, t->body, pFuel), pFuel);
                } catch (...) {
                    ctx.pop();
                    throw;
                }
                ctx.pop();

                if (codomSort->kind != TermKind::Sort) {
                    throw std::runtime_error("El codominio de Pi debe ser un Sort");
                }

                // Regla de universos estándar:
                // Si el codominio es Prop (Sort 0), el Pi completo vive en Prop (impredicatividad)
                // De lo contrario, Sort(max(u1, u2))
                if (codomSort->level == 0) {
                    return Term::mkSort(0);
                } else {
                    return Term::mkSort(std::max(domSort->level, codomSort->level));
                }
            }
            case TermKind::Lam: {
                TermPtr domSort = whnf(env, inferType(env, ctx, t->type, pFuel), pFuel);
                if (domSort->kind != TermKind::Sort) {
                    throw std::runtime_error("El tipo del parámetro en Lambda debe ser un Sort");
                }
                ctx.push(t->name, t->type);
                TermPtr bodyType;
                try {
                    bodyType = inferType(env, ctx, t->body, pFuel);
                } catch (...) {
                    ctx.pop();
                    throw;
                }
                ctx.pop();

                return Term::mkPi(t->name, t->type, bodyType);
            }
            case TermKind::App: {
                TermPtr fnType = whnf(env, inferType(env, ctx, t->body, pFuel), pFuel);
                if (fnType->kind != TermKind::Pi) {
                    throw std::runtime_error("Se esperaba un tipo Pi/Función al aplicar, recibido: Kind " + std::to_string(static_cast<int>(fnType->kind)));
                }
                TermPtr argType = inferType(env, ctx, t->arg, pFuel);
                if (!isDefEq(env, argType, fnType->type, pFuel)) {
                    throw std::runtime_error("Discrepancia de tipos en aplicación de argumento");
                }
                // El tipo de retorno es el codominio instanciado con el argumento
                return subst(fnType->body, t->arg, 0);
            }
        }
        throw std::runtime_error("Tipo desconocido en inferType");
    }

    static void checkType(const Environment& env, Context& ctx, const TermPtr& t, const TermPtr& expectedType, uint64_t* pFuel = nullptr) {
        TermPtr actualType = inferType(env, ctx, t, pFuel);
        if (!isDefEq(env, actualType, expectedType, pFuel)) {
            throw std::runtime_error("Fallo de verificación de tipo: el tipo deducido no es definicionalmente igual al esperado");
        }
    }

    static std::string toString(const TermPtr& t) {
        if (!t) return "<null>";
        switch (t->kind) {
            case TermKind::Var:
                return t->name.empty() ? ("#" + std::to_string(t->index)) : t->name;
            case TermKind::Sort:
                return t->level == 0 ? "Prop" : ("Type " + std::to_string(t->level - 1));
            case TermKind::Const:
                return t->name;
            case TermKind::App:
                return "(" + toString(t->body) + " " + toString(t->arg) + ")";
            case TermKind::Lam:
                return "(fun (" + t->name + " : " + toString(t->type) + ") => " + toString(t->body) + ")";
            case TermKind::Pi:
                if (t->name == "_") {
                    return "(" + toString(t->type) + " -> " + toString(t->body) + ")";
                }
                return "(( " + t->name + " : " + toString(t->type) + " ) -> " + toString(t->body) + ")";
        }
        return "?";
    }
};

} // namespace Raven::Core::Lean
