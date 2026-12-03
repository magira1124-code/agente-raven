// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: RavenFormalVerifier.hpp (RFV v2.0 - Phase F0 Formal Verifier & Benchmark)
// Architecture: C++20 | Calculus of Constructions (CIC) | Pure Deductive TCB
// Co-Diseñado por: Nirven Node Labs + Raven Titan + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include "LeanRavenKernel_RFV20.hpp"
#include <string>
#include <vector>
#include <memory>
#include <iostream>
#include <functional>
#include <fstream>
#include <cctype>

namespace Raven::Core::Lean {

struct VerifyResult {
    enum class Code {
        Ok,             // Term is well-typed and definitionally equal to target goal
        ParseError,     // Malformed AST or unbound de Bruijn index
        TypeError,      // Type deduction failure (rule violation in calculus)
        GoalMismatch,   // Term is validly typed, but proves a different proposition
        Timeout         // Fuel exhausted in whnf reduction cycle
    } code;

    std::string detail;
    uint64_t reductionSteps{0};
    std::string inferredTypeStr;

    double reward() const {
        switch (code) {
            case Code::Ok: return 1.0;
            case Code::GoalMismatch: return 0.0;
            case Code::TypeError: return -0.5;
            case Code::Timeout: return -0.8;
            case Code::ParseError: return -1.0;
        }
        return -1.0;
    }

    std::string codeToString() const {
        switch (code) {
            case Code::Ok: return "OK (+1.0)";
            case Code::GoalMismatch: return "GOAL_MISMATCH (0.0)";
            case Code::TypeError: return "TYPE_ERROR (-0.5)";
            case Code::Timeout: return "TIMEOUT_FUEL_EXHAUSTED (-0.8)";
            case Code::ParseError: return "PARSE_MALFORMED_ERROR (-1.0)";
        }
        return "UNKNOWN";
    }
};

inline std::string escapeJson(const std::string& s) {
    std::string res;
    for (char c : s) {
        if (c == '"') res += "\\\"";
        else if (c == '\\') res += "\\\\";
        else if (c == '\n') res += "\\n";
        else if (c == '\r') res += "\\r";
        else if (c == '\t') res += "\\t";
        else res += c;
    }
    return res;
}

class TermParser {
public:
    static TermPtr parse(const std::string& text) {
        TermParser p(text);
        return p.parseFull();
    }

private:
    std::string src;
    size_t pos{0};
    std::vector<std::string> scope;

    explicit TermParser(std::string s) : src(std::move(s)), pos(0) {}

    void skipWhitespace() {
        while (pos < src.size()) {
            char c = src[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                pos++;
            } else if (c == '-' && pos + 1 < src.size() && src[pos+1] == '-') {
                pos += 2;
                while (pos < src.size() && src[pos] != '\n') pos++;
            } else if (c == '/' && pos + 1 < src.size() && src[pos+1] == '-') {
                pos += 2;
                while (pos + 1 < src.size() && !(src[pos] == '-' && src[pos+1] == '/')) pos++;
                if (pos + 1 < src.size()) pos += 2;
            } else {
                break;
            }
        }
    }

    static bool isIdentStart(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    }

    static bool isIdentChar(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
    }

    std::string peekToken() {
        skipWhitespace();
        if (pos >= src.size()) return "";
        if (pos + 1 < src.size()) {
            if (src[pos] == '=' && src[pos+1] == '>') return "=>";
            if (src[pos] == '-' && src[pos+1] == '>') return "->";
        }
        char c = src[pos];
        if (c == '(' || c == ')' || c == ':' || c == ',') {
            return std::string(1, c);
        }
        if (c == '#') {
            size_t start = pos;
            pos++;
            while (pos < src.size() && std::isdigit(static_cast<unsigned char>(src[pos]))) pos++;
            std::string tok = src.substr(start, pos - start);
            pos = start;
            return tok;
        }
        if (isIdentStart(c)) {
            size_t start = pos;
            while (pos < src.size() && isIdentChar(src[pos])) pos++;
            std::string tok = src.substr(start, pos - start);
            pos = start;
            return tok;
        }
        return std::string(1, c);
    }

    std::string nextToken() {
        skipWhitespace();
        if (pos >= src.size()) return "";
        if (pos + 1 < src.size()) {
            if (src[pos] == '=' && src[pos+1] == '>') { pos += 2; return "=>"; }
            if (src[pos] == '-' && src[pos+1] == '>') { pos += 2; return "->"; }
        }
        char c = src[pos];
        if (c == '(' || c == ')' || c == ':' || c == ',') {
            pos++;
            return std::string(1, c);
        }
        if (c == '#') {
            size_t start = pos;
            pos++;
            while (pos < src.size() && std::isdigit(static_cast<unsigned char>(src[pos]))) pos++;
            return src.substr(start, pos - start);
        }
        if (isIdentStart(c)) {
            size_t start = pos;
            while (pos < src.size() && isIdentChar(src[pos])) pos++;
            return src.substr(start, pos - start);
        }
        pos++;
        return std::string(1, c);
    }

    TermPtr parseFull() {
        TermPtr t = parseArrow();
        skipWhitespace();
        if (pos < src.size()) {
            throw std::runtime_error("Tokens inesperados al final: " + src.substr(pos));
        }
        return t;
    }

    TermPtr parseArrow() {
        TermPtr lhs = parseApp();
        skipWhitespace();
        if (peekToken() == "->") {
            nextToken();
            TermPtr rhs = parseArrow();
            return mkArrow(lhs, rhs);
        }
        return lhs;
    }

    TermPtr parseApp() {
        TermPtr acc = parseAtom();
        while (true) {
            skipWhitespace();
            if (pos >= src.size()) break;
            std::string nxt = peekToken();
            if (nxt == ")" || nxt == "->" || nxt == "=>" || nxt == ":" || nxt == "," || nxt.empty()) {
                break;
            }
            TermPtr arg = parseAtom();
            acc = Term::mkApp(acc, arg);
        }
        return acc;
    }

    TermPtr parseAtom() {
        skipWhitespace();
        if (pos >= src.size()) throw std::runtime_error("Fin de entrada inesperado al esperar atomo");
        std::string tok = peekToken();
        if (tok == "(") {
            nextToken(); // consume '('
            std::string inner = peekToken();
            if (inner == "fun") {
                TermPtr lam = parseLambda();
                skipWhitespace();
                if (nextToken() != ")") throw std::runtime_error("Se esperaba ')' tras lambda");
                return lam;
            }
            TermPtr t = parseArrow();
            skipWhitespace();
            if (nextToken() != ")") throw std::runtime_error("Se esperaba ')' de cierre");
            return t;
        }
        if (tok == "fun") {
            return parseLambda();
        }
        nextToken(); // consume
        if (tok == "Prop") {
            return Term::mkProp();
        }
        if (tok == "Type") {
            skipWhitespace();
            std::string lvlTok = peekToken();
            if (!lvlTok.empty() && std::all_of(lvlTok.begin(), lvlTok.end(), ::isdigit)) {
                nextToken();
                uint32_t lvl = static_cast<uint32_t>(std::stoul(lvlTok));
                return Term::mkType(lvl + 1);
            }
            return Term::mkType(1);
        }
        if (tok.size() > 1 && tok[0] == '#') {
            uint32_t idx = static_cast<uint32_t>(std::stoul(tok.substr(1)));
            return Term::mkVar(idx, tok);
        }

        // Variable scoping (de Bruijn)
        for (int i = static_cast<int>(scope.size()) - 1; i >= 0; --i) {
            if (scope[i] == tok) {
                uint32_t idx = static_cast<uint32_t>(scope.size() - 1 - i);
                return Term::mkVar(idx, tok);
            }
        }
        return Term::mkConst(tok);
    }

    TermPtr parseLambda() {
        nextToken(); // consume 'fun'
        struct Binder { std::string name; TermPtr type; };
        std::vector<Binder> binders;

        skipWhitespace();
        while (peekToken() == "(") {
            nextToken(); // consume '('
            std::string varName = nextToken();
            if (varName.empty() || !isIdentStart(varName[0])) {
                throw std::runtime_error("Nombre de variable invalido en lambda: " + varName);
            }
            if (nextToken() != ":") throw std::runtime_error("Se esperaba ':' tras nombre de variable");
            TermPtr varType = parseArrow();
            if (nextToken() != ")") throw std::runtime_error("Se esperaba ')' tras tipo de variable");
            
            binders.push_back({ varName, varType });
            scope.push_back(varName);
            skipWhitespace();
        }

        if (nextToken() != "=>") throw std::runtime_error("Se esperaba '=>' en expresion lambda");

        TermPtr body = parseArrow();

        for (int i = static_cast<int>(binders.size()) - 1; i >= 0; --i) {
            scope.pop_back();
            body = Term::mkLam(binders[i].name, binders[i].type, body);
        }

        return body;
    }
};

struct FormalBenchmarkTask;

class FormalVerifier {
public:
    static Environment createSealedPrelude() {
        Environment env;

        // 1. Classical Propositions: True, False
        env.addAxiom("True", Term::mkProp());
        env.addAxiom("trivial", Term::mkConst("True"));
        env.addAxiom("False", Term::mkProp());

        // false_elim : (P : Prop) -> False -> P
        auto falseElimType = Term::mkPi("P", Term::mkProp(),
            mkArrow(Term::mkConst("False"), Term::mkVar(0, "P"))
        );
        env.addAxiom("false_elim", falseElimType);

        // 2. Conjunction: And
        auto propToPropToProp = mkArrow(Term::mkProp(), mkArrow(Term::mkProp(), Term::mkProp()));
        env.addAxiom("And", propToPropToProp);

        // and_intro : (P Q : Prop) -> P -> Q -> And P Q
        auto andIntroType = Term::mkPi("P", Term::mkProp(),
            Term::mkPi("Q", Term::mkProp(),
                mkArrow(Term::mkVar(1, "P"),
                    mkArrow(Term::mkVar(0, "Q"),
                        Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"))
                    )
                )
            )
        );
        env.addAxiom("and_intro", andIntroType);

        // and_elim_l : (P Q : Prop) -> And P Q -> P
        auto andElimLType = Term::mkPi("P", Term::mkProp(),
            Term::mkPi("Q", Term::mkProp(),
                mkArrow(
                    Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q")),
                    Term::mkVar(1, "P")
                )
            )
        );
        env.addAxiom("and_elim_l", andElimLType);

        // and_elim_r : (P Q : Prop) -> And P Q -> Q
        auto andElimRType = Term::mkPi("P", Term::mkProp(),
            Term::mkPi("Q", Term::mkProp(),
                mkArrow(
                    Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q")),
                    Term::mkVar(0, "Q")
                )
            )
        );
        env.addAxiom("and_elim_r", andElimRType);

        // 3. Disjunction: Or
        env.addAxiom("Or", propToPropToProp);

        // or_intro_l : (P Q : Prop) -> P -> Or P Q
        auto orIntroLType = Term::mkPi("P", Term::mkProp(),
            Term::mkPi("Q", Term::mkProp(),
                mkArrow(Term::mkVar(1, "P"),
                    Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"))
                )
            )
        );
        env.addAxiom("or_intro_l", orIntroLType);

        // or_intro_r : (P Q : Prop) -> Q -> Or P Q
        auto orIntroRType = Term::mkPi("P", Term::mkProp(),
            Term::mkPi("Q", Term::mkProp(),
                mkArrow(Term::mkVar(0, "Q"),
                    Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"))
                )
            )
        );
        env.addAxiom("or_intro_r", orIntroRType);

        // or_elim : (P Q C : Prop) -> Or P Q -> (P -> C) -> (Q -> C) -> C
        auto orElimType = Term::mkPi("P", Term::mkProp(),
            Term::mkPi("Q", Term::mkProp(),
                Term::mkPi("C", Term::mkProp(),
                    mkArrow(
                        Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")),
                        mkArrow(
                            mkArrow(Term::mkVar(2, "P"), Term::mkVar(0, "C")),
                            mkArrow(
                                mkArrow(Term::mkVar(1, "Q"), Term::mkVar(0, "C")),
                                Term::mkVar(0, "C")
                            )
                        )
                    )
                )
            )
        );
        env.addAxiom("or_elim", orElimType);

        // 4. Natural Numbers: Nat, zero, succ, add
        env.addAxiom("Nat", Term::mkType(1));
        env.addAxiom("zero", Term::mkConst("Nat"));
        env.addAxiom("succ", mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat")));

        // add : Nat -> Nat -> Nat (Constante primitiva con reducción iota en whnf:
        //   add zero y     --> y
        //   add (succ k) y --> succ (add k y))
        auto addType = mkArrow(Term::mkConst("Nat"), mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat")));
        env.addAxiom("add", addType);

        // mul : Nat -> Nat -> Nat (Constante primitiva con reducción iota en whnf:
        //   mul zero y     --> zero
        //   mul (succ k) y --> add y (mul k y))
        auto mulType = mkArrow(Term::mkConst("Nat"), mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat")));
        env.addAxiom("mul", mulType);

        // pred : Nat -> Nat (predecesor de Peano con reduccion iota en whnf:
        //   pred zero     --> zero
        //   pred (succ k) --> k)
        auto predType = mkArrow(Term::mkConst("Nat"), Term::mkConst("Nat"));
        env.addAxiom("pred", predType);

        // nat_discrim : Nat -> Prop (discriminador de Peano con reduccion iota en whnf:
        //   nat_discrim zero     --> True
        //   nat_discrim (succ k) --> False)
        auto discrimType = mkArrow(Term::mkConst("Nat"), Term::mkProp());
        env.addAxiom("nat_discrim", discrimType);

        // 5. Leibniz Equality: Eq, refl, eq_subst ONLY (CERO axiomas eq_symm, eq_trans, succ_congr, add_succ)
        auto eqType = Term::mkPi("T", Term::mkType(1),
            mkArrow(Term::mkVar(0, "T"), mkArrow(Term::mkVar(0, "T"), Term::mkProp()))
        );
        env.addAxiom("Eq", eqType);

        // refl : (T : Type 1) -> (x : T) -> Eq T x x
        auto reflType = Term::mkPi("T", Term::mkType(1),
            Term::mkPi("x", Term::mkVar(0, "T"),
                Term::mkApp(
                    Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(1, "T")), Term::mkVar(0, "x")),
                    Term::mkVar(0, "x")
                )
            )
        );
        env.addAxiom("refl", reflType);

        // eq_subst : (T : Type 1) -> (P : T -> Prop) -> (x y : T) -> Eq T x y -> P x -> P y
        auto eqSubstType = Term::mkPi("T", Term::mkType(1),
            Term::mkPi("P", mkArrow(Term::mkVar(0, "T"), Term::mkProp()),
                Term::mkPi("x", Term::mkVar(1, "T"),
                    Term::mkPi("y", Term::mkVar(2, "T"),
                        mkArrow(
                            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(3, "T")), Term::mkVar(1, "x")), Term::mkVar(0, "y")),
                            mkArrow(
                                Term::mkApp(Term::mkVar(2, "P"), Term::mkVar(1, "x")),
                                Term::mkApp(Term::mkVar(2, "P"), Term::mkVar(0, "y"))
                            )
                        )
                    )
                )
            )
        );
        env.addAxiom("eq_subst", eqSubstType);

        // nat_ind : (P : Nat -> Prop) -> P zero -> ((k : Nat) -> P k -> P (succ k)) -> (n : Nat) -> P n
        auto natToProp = mkArrow(Term::mkConst("Nat"), Term::mkProp());
        auto pZero = Term::mkApp(Term::mkVar(0, "P"), Term::mkConst("zero"));
        auto pStep = Term::mkPi("k", Term::mkConst("Nat"),
            mkArrow(
                Term::mkApp(Term::mkVar(2, "P"), Term::mkVar(0, "k")),
                Term::mkApp(Term::mkVar(2, "P"), Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "k")))
            )
        );
        auto pConclusion = Term::mkPi("n", Term::mkConst("Nat"),
            Term::mkApp(Term::mkVar(3, "P"), Term::mkVar(0, "n"))
        );

        auto natIndType = Term::mkPi("P", natToProp,
            Term::mkPi("p_zero", pZero,
                Term::mkPi("p_step", pStep,
                    pConclusion
                )
            )
        );
        env.addAxiom("nat_ind", natIndType);

        // 6. Tipo Cíclico para Prueba de Fuel / Timeout
        // LoopType := LoopType (delta reduction infinita en whnf)
        env.addDef("LoopType", Term::mkProp(), Term::mkConst("LoopType"));
        env.addAxiom("loop_proof_axiom", Term::mkConst("LoopType"));

        return env;
    }

    static VerifyResult verifyGoal(
        const Environment& env,
        const TermPtr& proofCandidate,
        const std::string& goalName,
        const TermPtr& expectedGoalType,
        uint64_t initialFuel = 100000
    ) {
        if (!proofCandidate) {
            return { VerifyResult::Code::ParseError, "Candidato de prueba es nulo o no parseable", 0, "" };
        }

        Context ctx;
        uint64_t fuel = initialFuel;

        try {
            TermPtr actualType = LeanKernel::inferType(env, ctx, proofCandidate, &fuel);
            if (!LeanKernel::isDefEq(env, actualType, expectedGoalType, &fuel)) {
                return {
                    VerifyResult::Code::GoalMismatch,
                    "Discrepancia de meta: la prueba demuestra " + LeanKernel::toString(actualType) +
                    ", pero se requeria " + LeanKernel::toString(expectedGoalType),
                    initialFuel - fuel,
                    LeanKernel::toString(actualType)
                };
            }

            return {
                VerifyResult::Code::Ok,
                "Demostracion formal aceptada por el kernel deductivo",
                initialFuel - fuel,
                LeanKernel::toString(actualType)
            };
        } catch (const FuelExhaustedException& e) {
            return { VerifyResult::Code::Timeout, e.what(), initialFuel - fuel, "" };
        } catch (const std::exception& e) {
            std::string msg = e.what();
            if (msg.find("out of bounds") != std::string::npos) {
                return { VerifyResult::Code::ParseError, msg, initialFuel - fuel, "" };
            }
            return { VerifyResult::Code::TypeError, msg, initialFuel - fuel, "" };
        }
    }

    static VerifyResult verifyProofText(
        const Environment& env,
        const std::string& proofText,
        const std::string& goalName,
        const TermPtr& expectedGoalType,
        uint64_t initialFuel = 100000
    ) {
        try {
            TermPtr candidate = TermParser::parse(proofText);
            return verifyGoal(env, candidate, goalName, expectedGoalType, initialFuel);
        } catch (const std::exception& e) {
            return { VerifyResult::Code::ParseError, std::string("Fallo de sintaxis / parseo: ") + e.what(), 0, "" };
        }
    }
};

struct FormalBenchmarkTask {
    std::string id;
    std::string goalName;
    std::string leanStatement;
    TermPtr goalType;
    TermPtr refSolution1;
    TermPtr refSolution2Alt;
    TermPtr defectiveTypeError;
    TermPtr defectiveGoalMismatch;
    TermPtr defectiveMalformed;
    TermPtr defectiveFuelLoop;
};

#include "RavenCapa1ArithmeticGoals.hpp"

inline std::vector<FormalBenchmarkTask> buildTwentyFormalGoals(const Environment& env) {
    std::vector<FormalBenchmarkTask> tasks;

    auto mkLoop = []() { return Term::mkConst("loop_proof_axiom"); };

    // =========================================================================
    // BLOQUE 1: LÓGICA PROPOSICIONAL IMPLICACIONAL Y CONJUNTIVA (Goals 1-5)
    // =========================================================================

    // 1. FORMAL_001_ID_PROP : ∀ (P : Prop), P → P
    {
        auto goalType = Term::mkPi("P", Term::mkProp(), mkArrow(Term::mkVar(0, "P"), Term::mkVar(0, "P")));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("x", Term::mkVar(0, "P"), Term::mkVar(0, "x")));
        auto idInner = Term::mkLam("y", Term::mkVar(1, "P"), Term::mkVar(0, "y"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("x", Term::mkVar(0, "P"), Term::mkApp(idInner, Term::mkVar(0, "x"))));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("x", Term::mkVar(0, "P"), Term::mkApp(Term::mkVar(1, "P"), Term::mkVar(0, "x"))));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("x", Term::mkVar(1, "P"), Term::mkVar(0, "x"))));
        auto mut_malformed = Term::mkLam("P", Term::mkProp(), Term::mkVar(99, "bad"));
        tasks.push_back({ "FORMAL_001_ID_PROP", "id_prop", "theorem id_prop (P : Prop) : P -> P", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 2. FORMAL_002_AND_ELIM_LEFT : ∀ (P Q : Prop), And P Q → P
    {
        auto andPQ = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(andPQ, Term::mkVar(1, "P"))));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h")))));
        // ref2: Con beta-redex activo (fun proj => proj) (and_elim_l P Q h)
        auto idProj = Term::mkLam("proj", Term::mkVar(2, "P"), Term::mkVar(0, "proj"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(idProj, Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h"))))));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkConst("Nat")), Term::mkVar(1, "Q")))));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h")))));
        auto mut_malformed = Term::mkVar(88, "free_var");
        tasks.push_back({ "FORMAL_002_AND_ELIM_LEFT", "and_elim_left", "theorem and_elim_left (P Q : Prop) : And P Q -> P", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 3. FORMAL_003_AND_ELIM_RIGHT : ∀ (P Q : Prop), And P Q → Q
    {
        auto andPQ = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(andPQ, Term::mkVar(0, "Q"))));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h")))));
        // ref2: Con beta-redex activo (fun proj => proj) (and_elim_r P Q h)
        auto idProjQ = Term::mkLam("proj", Term::mkVar(1, "Q"), Term::mkVar(0, "proj"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(idProjQ, Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h"))))));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkConst("Nat")), Term::mkVar(1, "Q")))));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h")))));
        auto mut_malformed = Term::mkVar(87, "free_var");
        tasks.push_back({ "FORMAL_003_AND_ELIM_RIGHT", "and_elim_right", "theorem and_elim_right (P Q : Prop) : And P Q -> Q", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 4. FORMAL_004_AND_INTRO : ∀ (P Q : Prop), P → Q → And P Q
    {
        auto andPQ = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(Term::mkVar(1, "P"), mkArrow(Term::mkVar(0, "Q"), andPQ))));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkLam("hq", Term::mkVar(1, "Q"), Term::mkApp(Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_intro"), Term::mkVar(3, "P")), Term::mkVar(2, "Q")), Term::mkVar(1, "hp")), Term::mkVar(0, "hq"))))));
        // ref2: Con beta-redex activo sobre el par
        auto andPQ_at_hq = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(3, "P")), Term::mkVar(2, "Q"));
        auto pairWrap = Term::mkLam("pair", andPQ_at_hq, Term::mkVar(0, "pair"));
        auto termAndIntro = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_intro"), Term::mkVar(3, "P")), Term::mkVar(2, "Q")), Term::mkVar(1, "hp")), Term::mkVar(0, "hq"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkLam("hq", Term::mkVar(1, "Q"), Term::mkApp(pairWrap, termAndIntro)))));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkLam("hq", Term::mkVar(1, "Q"), Term::mkApp(Term::mkApp(Term::mkConst("and_intro"), Term::mkConst("Nat")), Term::mkVar(2, "Q"))))));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkLam("hq", Term::mkVar(1, "Q"), Term::mkApp(Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_intro"), Term::mkVar(2, "Q")), Term::mkVar(3, "P")), Term::mkVar(0, "hq")), Term::mkVar(1, "hp"))))));
        auto mut_malformed = Term::mkVar(86, "free_var");
        tasks.push_back({ "FORMAL_004_AND_INTRO", "and_intro", "theorem and_intro (P Q : Prop) : P -> Q -> And P Q", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 5. FORMAL_005_AND_COMM : ∀ (P Q : Prop), And P Q → And Q P
    {
        auto andPQ = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto andQP = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(0, "Q")), Term::mkVar(1, "P"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(andPQ, andQP)));
        
        auto ref1 = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", andPQ,
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("and_intro"), Term::mkVar(1, "Q")),
                                Term::mkVar(2, "P")
                            ),
                            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h"))
                        ),
                        Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h"))
                    )
                )
            )
        );

        // ref2: Con beta-redex evaluado en whnf
        // Dentro de (h : And P Q): h=0, Q=1, P=2
        auto andPQ_at_h = Term::mkApp(Term::mkApp(Term::mkConst("And"), Term::mkVar(2, "P")), Term::mkVar(1, "Q"));
        // Dentro de hin: hin=0, h=1, Q=2, P=3
        auto betaWrapper = Term::mkLam("hin", andPQ_at_h,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("and_intro"), Term::mkVar(2, "Q")),
                        Term::mkVar(3, "P")
                    ),
                    Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkVar(3, "P")), Term::mkVar(2, "Q")), Term::mkVar(0, "hin"))
                ),
                Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkVar(3, "P")), Term::mkVar(2, "Q")), Term::mkVar(0, "hin"))
            )
        );
        auto ref2 = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", andPQ,
                    Term::mkApp(betaWrapper, Term::mkVar(0, "h"))
                )
            )
        );

        auto mut_type = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", andPQ,
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("and_intro"), Term::mkVar(1, "Q")),
                                Term::mkVar(2, "P")
                            ),
                            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h"))
                        ),
                        Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("and_elim_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "h"))
                    )
                )
            )
        );
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", andPQ, Term::mkVar(0, "h"))));
        auto mut_malformed = Term::mkVar(85, "free_var");
        tasks.push_back({ "FORMAL_005_AND_COMM", "and_comm", "theorem and_comm (P Q : Prop) : And P Q -> And Q P", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // BLOQUE 2: MODUS PONENS, DISYUNCIÓN Y FALSO (Goals 6-10)
    // =========================================================================

    // 6. FORMAL_006_MODUS_PONENS : ∀ (P Q : Prop), (P → Q) → P → Q
    {
        auto pToQ = mkArrow(Term::mkVar(1, "P"), Term::mkVar(0, "Q"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(pToQ, mkArrow(Term::mkVar(1, "P"), Term::mkVar(0, "Q")))));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", pToQ, Term::mkLam("x", Term::mkVar(2, "P"), Term::mkApp(Term::mkVar(1, "h"), Term::mkVar(0, "x"))))));
        // ref2: Con beta-redex activo (fun (res : Q) => res) (h x)
        // Dentro de x: x=0, h=1, Q=2, P=3
        auto idQ = Term::mkLam("res", Term::mkVar(2, "Q"), Term::mkVar(0, "res"));
        auto hx = Term::mkApp(Term::mkVar(1, "h"), Term::mkVar(0, "x"));
        auto ref2 = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", pToQ,
                    Term::mkLam("x", Term::mkVar(2, "P"),
                        Term::mkApp(idQ, hx)
                    )
                )
            )
        );
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", pToQ, Term::mkLam("x", Term::mkVar(2, "P"), Term::mkApp(Term::mkVar(0, "x"), Term::mkVar(1, "h"))))));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", pToQ, Term::mkLam("x", Term::mkVar(2, "P"), Term::mkVar(0, "x")))));
        auto mut_malformed = Term::mkVar(77, "bad_var");
        tasks.push_back({ "FORMAL_006_MODUS_PONENS", "modus_ponens", "theorem modus_ponens (P Q : Prop) : (P -> Q) -> P -> Q", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 7. FORMAL_007_OR_INTRO_LEFT : ∀ (P Q : Prop), P → Or P Q
    {
        auto orPQ = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(Term::mkVar(1, "P"), orPQ)));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "hp")))));
        // ref2: beta-redex sobre la inyección izquierda
        auto orPQ_at_hp = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(2, "P")), Term::mkVar(1, "Q"));
        auto injWrap = Term::mkLam("inj", orPQ_at_hp, Term::mkVar(0, "inj"));
        auto orTerm = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_l"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "hp"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkApp(injWrap, orTerm))));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkApp(Term::mkApp(Term::mkConst("or_intro_l"), Term::mkConst("Nat")), Term::mkVar(1, "Q")))));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hp", Term::mkVar(1, "P"), Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_r"), Term::mkVar(1, "Q")), Term::mkVar(2, "P")), Term::mkVar(0, "hp")))));
        auto mut_malformed = Term::mkVar(76, "bad_var");
        tasks.push_back({ "FORMAL_007_OR_INTRO_LEFT", "or_intro_left", "theorem or_intro_left (P Q : Prop) : P -> Or P Q", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 8. FORMAL_008_OR_INTRO_RIGHT : ∀ (P Q : Prop), Q → Or P Q
    {
        auto orPQ = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(Term::mkVar(0, "Q"), orPQ)));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hq", Term::mkVar(0, "Q"), Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "hq")))));
        // ref2: beta-redex sobre la inyección derecha
        auto orPQ_at_hq = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(2, "P")), Term::mkVar(1, "Q"));
        auto injWrapR = Term::mkLam("inj", orPQ_at_hq, Term::mkVar(0, "inj"));
        auto orTermR = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_r"), Term::mkVar(2, "P")), Term::mkVar(1, "Q")), Term::mkVar(0, "hq"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hq", Term::mkVar(0, "Q"), Term::mkApp(injWrapR, orTermR))));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hq", Term::mkVar(0, "Q"), Term::mkApp(Term::mkApp(Term::mkConst("or_intro_r"), Term::mkVar(2, "P")), Term::mkConst("Nat")))));
        // mut_goal: prueba Q -> Q (GoalMismatch)
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("hq", Term::mkVar(0, "Q"), Term::mkVar(0, "hq"))));
        auto mut_malformed = Term::mkVar(75, "bad_var");
        tasks.push_back({ "FORMAL_008_OR_INTRO_RIGHT", "or_intro_right", "theorem or_intro_right (P Q : Prop) : Q -> Or P Q", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 9. FORMAL_009_OR_COMM : ∀ (P Q : Prop), Or P Q → Or Q P
    {
        auto orPQ = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(1, "P")), Term::mkVar(0, "Q"));
        auto orQP = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(0, "Q")), Term::mkVar(1, "P"));
        auto goalType = Term::mkPi("P", Term::mkProp(), Term::mkPi("Q", Term::mkProp(), mkArrow(orPQ, orQP)));

        // Dentro de (h : Or P Q): h=0, Q=1, P=2
        auto orQP_at_h = Term::mkApp(Term::mkApp(Term::mkConst("Or"), Term::mkVar(1, "Q")), Term::mkVar(2, "P"));

        // branchP: p=0, h=1, Q=2, P=3
        auto branchP = Term::mkLam("p", Term::mkVar(2, "P"),
            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_r"), Term::mkVar(2, "Q")), Term::mkVar(3, "P")), Term::mkVar(0, "p"))
        );
        // branchQ: q=0, h=1, Q=2, P=3
        auto branchQ = Term::mkLam("q", Term::mkVar(1, "Q"),
            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("or_intro_l"), Term::mkVar(2, "Q")), Term::mkVar(3, "P")), Term::mkVar(0, "q"))
        );

        auto elim1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("or_elim"), Term::mkVar(2, "P")),
                            Term::mkVar(1, "Q")
                        ),
                        orQP_at_h
                    ),
                    Term::mkVar(0, "h")
                ),
                branchP
            ),
            branchQ
        );

        auto ref1 = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", orPQ, elim1)
            )
        );

        // ref2: Con beta-redex en la conclusión disyuntiva
        auto wrapOrQP = Term::mkLam("res", orQP_at_h, Term::mkVar(0, "res"));
        auto ref2 = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", orPQ, Term::mkApp(wrapOrQP, elim1))
            )
        );

        auto elimMutType = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("or_elim"), Term::mkVar(2, "P")),
                            Term::mkVar(1, "Q")
                        ),
                        Term::mkConst("Nat")
                    ),
                    Term::mkVar(0, "h")
                ),
                branchP
            ),
            branchQ
        );

        auto mut_type = Term::mkLam("P", Term::mkProp(),
            Term::mkLam("Q", Term::mkProp(),
                Term::mkLam("h", orPQ, elimMutType)
            )
        );
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("Q", Term::mkProp(), Term::mkLam("h", orPQ, Term::mkVar(0, "h"))));
        auto mut_malformed = Term::mkVar(74, "bad_var");
        tasks.push_back({ "FORMAL_009_OR_COMM", "or_comm", "theorem or_comm (P Q : Prop) : Or P Q -> Or Q P", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 10. FORMAL_010_FALSE_ELIM : ∀ (P : Prop), False → P
    {
        auto goalType = Term::mkPi("P", Term::mkProp(), mkArrow(Term::mkConst("False"), Term::mkVar(0, "P")));
        auto ref1 = Term::mkLam("P", Term::mkProp(), Term::mkLam("hf", Term::mkConst("False"), Term::mkApp(Term::mkApp(Term::mkConst("false_elim"), Term::mkVar(1, "P")), Term::mkVar(0, "hf"))));
        // ref2: Con beta-redex activo (fun absurd => absurd) (false_elim P hf)
        auto idAbsurd = Term::mkLam("absurd", Term::mkVar(1, "P"), Term::mkVar(0, "absurd"));
        auto falseTerm = Term::mkApp(Term::mkApp(Term::mkConst("false_elim"), Term::mkVar(1, "P")), Term::mkVar(0, "hf"));
        auto ref2 = Term::mkLam("P", Term::mkProp(), Term::mkLam("hf", Term::mkConst("False"), Term::mkApp(idAbsurd, falseTerm)));
        auto mut_type = Term::mkLam("P", Term::mkProp(), Term::mkApp(Term::mkConst("false_elim"), Term::mkConst("Nat")));
        auto mut_goal = Term::mkLam("P", Term::mkProp(), Term::mkLam("hf", Term::mkConst("False"), Term::mkVar(0, "hf")));
        auto mut_malformed = Term::mkVar(73, "bad_var");
        tasks.push_back({ "FORMAL_010_FALSE_ELIM", "false_elim", "theorem false_elim (P : Prop) : False -> P", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // BLOQUE 3: IGUALDAD DE LEIBNIZ (Goals 11-15)
    // =========================================================================

    // 11. FORMAL_011_EQ_REFL : ∀ (T : Type 1) (x : T), Eq T x x
    {
        auto eqXX = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(1, "T")), Term::mkVar(0, "x")), Term::mkVar(0, "x"));
        auto goalType = Term::mkPi("T", Term::mkType(1), Term::mkPi("x", Term::mkVar(0, "T"), eqXX));
        auto ref1 = Term::mkLam("T", Term::mkType(1), Term::mkLam("x", Term::mkVar(0, "T"), Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkVar(1, "T")), Term::mkVar(0, "x"))));
        // ref2: Con beta-redex activo (fun r => r) (refl T x)
        auto reflWrap = Term::mkLam("r", eqXX, Term::mkVar(0, "r"));
        auto reflCall = Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkVar(1, "T")), Term::mkVar(0, "x"));
        auto ref2 = Term::mkLam("T", Term::mkType(1), Term::mkLam("x", Term::mkVar(0, "T"), Term::mkApp(reflWrap, reflCall)));
        auto mut_type = Term::mkLam("T", Term::mkType(1), Term::mkLam("x", Term::mkVar(0, "T"), Term::mkApp(Term::mkConst("refl"), Term::mkVar(0, "x"))));
        auto mut_goal = Term::mkLam("T", Term::mkType(1), Term::mkLam("x", Term::mkVar(0, "T"), Term::mkLam("y", Term::mkVar(1, "T"), Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkVar(2, "T")), Term::mkVar(1, "x")))));
        auto mut_malformed = Term::mkVar(65, "bad_var");
        tasks.push_back({ "FORMAL_011_EQ_REFL", "eq_refl", "theorem eq_refl (T : Type 1) (x : T) : Eq T x x", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 12. FORMAL_012_EQ_SYMM : ∀ (T : Type 1) (x y : T), Eq T x y → Eq T y x
    // Demostración Constructiva Pura con eq_subst y refl (CERO axioma eq_symm)
    {
        auto eqTxy = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(2, "T")), Term::mkVar(1, "x")), Term::mkVar(0, "y"));
        auto eqTyx = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(2, "T")), Term::mkVar(0, "y")), Term::mkVar(1, "x"));
        auto goalType = Term::mkPi("T", Term::mkType(1), Term::mkPi("x", Term::mkVar(0, "T"), Term::mkPi("y", Term::mkVar(1, "T"), mkArrow(eqTxy, eqTyx))));

        // A nivel de h: h=0, y=1, x=2, T=3
        // P := fun (z : T=3) => Eq(T=4, z=0, x=3)
        auto pPredSymm = Term::mkLam("z", Term::mkVar(3, "T"),
            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(4, "T")), Term::mkVar(0, "z")), Term::mkVar(3, "x"))
        );
        auto baseReflX = Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkVar(3, "T")), Term::mkVar(2, "x"));

        // ref1: Constructiva pura
        auto ref1 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("h", eqTxy,
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(3, "T")),
                                            pPredSymm
                                        ),
                                        Term::mkVar(2, "x")
                                    ),
                                    Term::mkVar(1, "y")
                                ),
                                Term::mkVar(0, "h")
                            ),
                            baseReflX
                        )
                    )
                )
            )
        );

        // ref2: Con beta-redex activo sobre baseReflX
        auto eqXX_at_h = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(3, "T")), Term::mkVar(2, "x")), Term::mkVar(2, "x"));
        auto betaWrapSymm = Term::mkLam("base", eqXX_at_h,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(4, "T")),
                                Term::mkLam("z", Term::mkVar(4, "T"),
                                    Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(5, "T")), Term::mkVar(0, "z")), Term::mkVar(4, "x"))
                                )
                            ),
                            Term::mkVar(3, "x")
                        ),
                        Term::mkVar(2, "y")
                    ),
                    Term::mkVar(1, "h")
                ),
                Term::mkVar(0, "base")
            )
        );
        auto ref2 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("h", eqTxy,
                        Term::mkApp(betaWrapSymm, baseReflX)
                    )
                )
            )
        );

        // mut_type: sust en tipo Nat en vez de T
        auto mut_type = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("h", eqTxy,
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                            pPredSymm
                                        ),
                                        Term::mkVar(2, "x")
                                    ),
                                    Term::mkVar(1, "y")
                                ),
                                Term::mkVar(0, "h")
                            ),
                            baseReflX
                        )
                    )
                )
            )
        );
        // mut_goal: devuelve h (Eq T x y vs esperado Eq T y x)
        auto mut_goal = Term::mkLam("T", Term::mkType(1), Term::mkLam("x", Term::mkVar(0, "T"), Term::mkLam("y", Term::mkVar(1, "T"), Term::mkLam("h", eqTxy, Term::mkVar(0, "h")))));
        auto mut_malformed = Term::mkVar(64, "bad_var");
        tasks.push_back({ "FORMAL_012_EQ_SYMM", "eq_symm", "theorem eq_symm (T : Type 1) (x y : T) : Eq T x y -> Eq T y x", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 13. FORMAL_013_EQ_TRANS : ∀ (T : Type 1) (x y z : T), Eq T x y → Eq T y z → Eq T x z
    // Demostración Constructiva Pura con eq_subst (CERO axioma eq_trans)
    {
        auto eqTxy_in_h1 = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(3, "T")), Term::mkVar(2, "x")), Term::mkVar(1, "y"));
        auto eqTyz_in_h2 = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(4, "T")), Term::mkVar(2, "y")), Term::mkVar(1, "z"));
        auto eqTxz_in_codom = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(5, "T")), Term::mkVar(4, "x")), Term::mkVar(2, "z"));
        auto goalType = Term::mkPi("T", Term::mkType(1),
            Term::mkPi("x", Term::mkVar(0, "T"),
                Term::mkPi("y", Term::mkVar(1, "T"),
                    Term::mkPi("z", Term::mkVar(2, "T"),
                        Term::mkPi("h1", eqTxy_in_h1,
                            Term::mkPi("h2", eqTyz_in_h2,
                                eqTxz_in_codom
                            )
                        )
                    )
                )
            )
        );

        // P := fun (w : T=5) => Eq(T=6, x=5, w=0)
        auto pPredTrans = Term::mkLam("w", Term::mkVar(5, "T"),
            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(6, "T")), Term::mkVar(5, "x")), Term::mkVar(0, "w"))
        );

        // ref1: Constructiva pura usando eq_subst T P y z h2 h1
        auto ref1 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("z", Term::mkVar(2, "T"),
                        Term::mkLam("h1", eqTxy_in_h1,
                            Term::mkLam("h2", eqTyz_in_h2,
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(
                                                Term::mkApp(
                                                    Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(5, "T")),
                                                    pPredTrans
                                                ),
                                                Term::mkVar(3, "y")
                                            ),
                                            Term::mkVar(2, "z")
                                        ),
                                        Term::mkVar(0, "h2")
                                    ),
                                    Term::mkVar(1, "h1")
                                )
                            )
                        )
                    )
                )
            )
        );

        // ref2: Con beta-redex activo sobre h1
        // A nivel de h2: h2=0, h1=1, z=2, y=3, x=4, T=5
        auto eqTxy_at_h2 = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(5, "T")), Term::mkVar(4, "x")), Term::mkVar(3, "y"));
        auto betaWrapTrans = Term::mkLam("hyp1", eqTxy_at_h2,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(6, "T")),
                                Term::mkLam("w", Term::mkVar(6, "T"),
                                    Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(7, "T")), Term::mkVar(6, "x")), Term::mkVar(0, "w"))
                                )
                            ),
                            Term::mkVar(4, "y")
                        ),
                        Term::mkVar(3, "z")
                    ),
                    Term::mkVar(1, "h2")
                ),
                Term::mkVar(0, "hyp1")
            )
        );
        auto ref2 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("z", Term::mkVar(2, "T"),
                        Term::mkLam("h1", eqTxy_in_h1,
                            Term::mkLam("h2", eqTyz_in_h2,
                                Term::mkApp(betaWrapTrans, Term::mkVar(1, "h1"))
                            )
                        )
                    )
                )
            )
        );

        auto mut_type = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("z", Term::mkVar(2, "T"),
                        Term::mkLam("h1", eqTxy_in_h1,
                            Term::mkLam("h2", eqTyz_in_h2,
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(
                                                Term::mkApp(
                                                    Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                                    pPredTrans
                                                ),
                                                Term::mkVar(3, "y")
                                            ),
                                            Term::mkVar(2, "z")
                                        ),
                                        Term::mkVar(0, "h2")
                                    ),
                                    Term::mkVar(1, "h1")
                                )
                            )
                        )
                    )
                )
            )
        );
        auto mut_goal = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("x", Term::mkVar(0, "T"),
                Term::mkLam("y", Term::mkVar(1, "T"),
                    Term::mkLam("z", Term::mkVar(2, "T"),
                        Term::mkLam("h1", eqTxy_in_h1,
                            Term::mkLam("h2", eqTyz_in_h2,
                                Term::mkVar(1, "h1")
                            )
                        )
                    )
                )
            )
        );
        auto mut_malformed = Term::mkVar(63, "bad_var");
        tasks.push_back({ "FORMAL_013_EQ_TRANS", "eq_trans", "theorem eq_trans (T : Type 1) (x y z : T) : Eq T x y -> Eq T y z -> Eq T x z", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 14. FORMAL_014_EQ_SUBST : ∀ (T : Type 1) (P : T → Prop) (x y : T), Eq T x y → P x → P y
    {
        auto pType = mkArrow(Term::mkVar(0, "T"), Term::mkProp());
        auto eqTxy_in_h = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(3, "T")), Term::mkVar(1, "x")), Term::mkVar(0, "y"));
        auto pX_in_px = Term::mkApp(Term::mkVar(3, "P"), Term::mkVar(2, "x"));
        auto pY_in_codom = Term::mkApp(Term::mkVar(4, "P"), Term::mkVar(2, "y"));
        auto goalType = Term::mkPi("T", Term::mkType(1),
            Term::mkPi("P", pType,
                Term::mkPi("x", Term::mkVar(1, "T"),
                    Term::mkPi("y", Term::mkVar(2, "T"),
                        Term::mkPi("h", eqTxy_in_h,
                            Term::mkPi("px", pX_in_px,
                                pY_in_codom
                            )
                        )
                    )
                )
            )
        );

        auto ref1 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("P", pType,
                Term::mkLam("x", Term::mkVar(1, "T"),
                    Term::mkLam("y", Term::mkVar(2, "T"),
                        Term::mkLam("h", eqTxy_in_h,
                            Term::mkLam("px", pX_in_px,
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(
                                                Term::mkApp(
                                                    Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(5, "T")),
                                                    Term::mkVar(4, "P")
                                                ),
                                                Term::mkVar(3, "x")
                                            ),
                                            Term::mkVar(2, "y")
                                        ),
                                        Term::mkVar(1, "h")
                                    ),
                                    Term::mkVar(0, "px")
                                )
                            )
                        )
                    )
                )
            )
        );

        // ref2: Con beta-redex activo (fun val => val) (eq_subst ...)
        auto idVal = Term::mkLam("val", pY_in_codom, Term::mkVar(0, "val"));
        auto substCall = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(5, "T")),
                            Term::mkVar(4, "P")
                        ),
                        Term::mkVar(3, "x")
                    ),
                    Term::mkVar(2, "y")
                ),
                Term::mkVar(1, "h")
            ),
            Term::mkVar(0, "px")
        );
        auto ref2 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("P", pType,
                Term::mkLam("x", Term::mkVar(1, "T"),
                    Term::mkLam("y", Term::mkVar(2, "T"),
                        Term::mkLam("h", eqTxy_in_h,
                            Term::mkLam("px", pX_in_px,
                                Term::mkApp(idVal, substCall)
                            )
                        )
                    )
                )
            )
        );

        auto mut_type = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("P", pType,
                Term::mkLam("x", Term::mkVar(1, "T"),
                    Term::mkLam("y", Term::mkVar(2, "T"),
                        Term::mkLam("h", eqTxy_in_h,
                            Term::mkLam("px", pX_in_px,
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(
                                                Term::mkApp(
                                                    Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                                    Term::mkVar(4, "P")
                                                ),
                                                Term::mkVar(3, "x")
                                            ),
                                            Term::mkVar(2, "y")
                                        ),
                                        Term::mkVar(1, "h")
                                    ),
                                    Term::mkVar(0, "px")
                                )
                            )
                        )
                    )
                )
            )
        );
        auto mut_goal = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("P", pType,
                Term::mkLam("x", Term::mkVar(1, "T"),
                    Term::mkLam("y", Term::mkVar(2, "T"),
                        Term::mkLam("h", eqTxy_in_h,
                            Term::mkLam("px", pX_in_px,
                                Term::mkVar(0, "px")
                            )
                        )
                    )
                )
            )
        );
        auto mut_malformed = Term::mkVar(62, "bad_var");
        tasks.push_back({ "FORMAL_014_EQ_SUBST", "eq_subst", "theorem eq_subst (T : Type 1) (P : T -> Prop) (x y : T) : Eq T x y -> P x -> P y", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 15. FORMAL_015_CONGR_ARG : ∀ (T U : Type 1) (f : T → U) (x y : T), Eq T x y → Eq U (f x) (f y)
    {
        auto fType = mkArrow(Term::mkVar(1, "T"), Term::mkVar(0, "U"));
        // En h: y=0, x=1, f=2, U=3, T=4
        auto eqTxy_in_h = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(4, "T")), Term::mkVar(1, "x")), Term::mkVar(0, "y"));
        // En codominio: h=0, y=1, x=2, f=3, U=4, T=5
        auto fx = Term::mkApp(Term::mkVar(3, "f"), Term::mkVar(2, "x"));
        auto fy = Term::mkApp(Term::mkVar(3, "f"), Term::mkVar(1, "y"));
        auto eqUfx_fy = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(4, "U")), fx), fy);

        auto goalType = Term::mkPi("T", Term::mkType(1),
            Term::mkPi("U", Term::mkType(1),
                Term::mkPi("f", fType,
                    Term::mkPi("x", Term::mkVar(2, "T"),
                        Term::mkPi("y", Term::mkVar(3, "T"),
                            Term::mkPi("h", eqTxy_in_h,
                                eqUfx_fy
                            )
                        )
                    )
                )
            )
        );

        // Demostración Constructiva mediante Leibniz eq_subst:
        // A nivel de h: h=0, y=1, x=2, f=3, U=4, T=5
        // Predicado P := fun (z : T=5) => Eq(U=5, f(x)=3(2), f(z)=3(0))
        // Dentro de lambda z: z=0, h=1, y=2, x=3, f=4, U=5, T=6
        auto pPredCongr = Term::mkLam("z", Term::mkVar(5, "T"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkVar(5, "U")),
                    Term::mkApp(Term::mkVar(4, "f"), Term::mkVar(3, "x"))
                ),
                Term::mkApp(Term::mkVar(4, "f"), Term::mkVar(0, "z"))
            )
        );
        auto baseReflFx = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkVar(4, "U")),
            Term::mkApp(Term::mkVar(3, "f"), Term::mkVar(2, "x"))
        );

        // ref1: eq_subst T P x y h (refl U (f x))
        auto ref1 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("U", Term::mkType(1),
                Term::mkLam("f", fType,
                    Term::mkLam("x", Term::mkVar(2, "T"),
                        Term::mkLam("y", Term::mkVar(3, "T"),
                            Term::mkLam("h", eqTxy_in_h,
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(
                                                Term::mkApp(
                                                    Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(5, "T")),
                                                    pPredCongr
                                                ),
                                                Term::mkVar(2, "x")
                                            ),
                                            Term::mkVar(1, "y")
                                        ),
                                        Term::mkVar(0, "h")
                                    ),
                                    baseReflFx
                                )
                            )
                        )
                    )
                )
            )
        );

        // ref2: beta-redex wrapping sobre el término base
        auto betaWrapCongr = Term::mkLam("base", Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkVar(4, "U")), Term::mkApp(Term::mkVar(3, "f"), Term::mkVar(2, "x"))), Term::mkApp(Term::mkVar(3, "f"), Term::mkVar(2, "x"))),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkVar(6, "T")),
                                Term::mkLam("z", Term::mkVar(6, "T"),
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(Term::mkConst("Eq"), Term::mkVar(6, "U")),
                                            Term::mkApp(Term::mkVar(5, "f"), Term::mkVar(4, "x"))
                                        ),
                                        Term::mkApp(Term::mkVar(5, "f"), Term::mkVar(0, "z"))
                                    )
                                )
                            ),
                            Term::mkVar(3, "x")
                        ),
                        Term::mkVar(2, "y")
                    ),
                    Term::mkVar(1, "h")
                ),
                Term::mkVar(0, "base")
            )
        );

        auto ref2 = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("U", Term::mkType(1),
                Term::mkLam("f", fType,
                    Term::mkLam("x", Term::mkVar(2, "T"),
                        Term::mkLam("y", Term::mkVar(3, "T"),
                            Term::mkLam("h", eqTxy_in_h,
                                Term::mkApp(betaWrapCongr, baseReflFx)
                            )
                        )
                    )
                )
            )
        );

        auto mut_type = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("U", Term::mkType(1),
                Term::mkLam("f", fType,
                    Term::mkLam("x", Term::mkVar(2, "T"),
                        Term::mkLam("y", Term::mkVar(3, "T"),
                            Term::mkLam("h", eqTxy_in_h,
                                Term::mkApp(
                                    Term::mkApp(Term::mkConst("refl"), Term::mkVar(5, "T")),
                                    Term::mkApp(Term::mkVar(3, "f"), Term::mkVar(2, "x"))
                                )
                            )
                        )
                    )
                )
            )
        );
        auto mut_goal = Term::mkLam("T", Term::mkType(1),
            Term::mkLam("U", Term::mkType(1),
                Term::mkLam("f", fType,
                    Term::mkLam("x", Term::mkVar(2, "T"),
                        Term::mkLam("y", Term::mkVar(3, "T"),
                            Term::mkLam("h", eqTxy_in_h,
                                baseReflFx
                            )
                        )
                    )
                )
            )
        );
        auto mut_malformed = Term::mkVar(61, "bad_var");
        tasks.push_back({ "FORMAL_015_CONGR_ARG", "congr_arg", "theorem congr_arg (T U : Type 1) (f : T -> U) (x y : T) : Eq T x y -> Eq U (f x) (f y)", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // BLOQUE 4: ARITMÉTICA DE PEANO E INDUCCIÓN (Goals 16-20)
    // =========================================================================

    // 16. FORMAL_016_ZERO_ADD : ∀ (n : Nat), Eq Nat (add zero n) n
    {
        auto addZeroN = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkConst("zero")), Term::mkVar(0, "n"));
        auto eqAddZeroN = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), addZeroN), Term::mkVar(0, "n"));
        auto goalType = Term::mkPi("n", Term::mkConst("Nat"), eqAddZeroN);
        auto ref1 = Term::mkLam("n", Term::mkConst("Nat"), Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(0, "n")));
        // ref2: Con beta-redex activo sobre refl
        auto ref2 = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkLam("r", Term::mkConst("Nat"), Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(0, "r"))),
                Term::mkVar(0, "n")
            )
        );
        auto mut_type = Term::mkLam("n", Term::mkConst("Nat"), Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Prop")), Term::mkVar(0, "n")));
        auto mut_goal = Term::mkLam("n", Term::mkConst("Nat"), Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("zero")));
        auto mut_malformed = Term::mkVar(51, "bad_var");
        tasks.push_back({ "FORMAL_016_ZERO_ADD", "zero_add", "theorem zero_add (n : Nat) : Eq Nat (add zero n) n", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 17. FORMAL_017_ADD_ZERO : ∀ (n : Nat), Eq Nat (add n zero) n
    // Demostración Constructiva Pura por Inducción de Peano + eq_subst directo (CERO add_succ_ax, CERO succ_congr_ax, CERO eq_trans_ax)
    TermPtr addZeroProofMaster = nullptr;
    {
        auto addNZero = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "n")), Term::mkConst("zero"));
        auto eqAddNZero = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), addNZero), Term::mkVar(0, "n"));
        auto goalType = Term::mkPi("n", Term::mkConst("Nat"), eqAddNZero);

        // Predicado de inducción: P(x) := Eq Nat (add x zero) x
        auto pPred = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "x")), Term::mkConst("zero"))
            ), Term::mkVar(0, "x"))
        );
        // Caso base: add zero zero = zero por reducción iota definicional!
        auto baseProof = Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("zero"));

        // Paso inductivo:
        // k : Nat (índice 1)
        // ih : Eq Nat (add k zero) k (índice 0)
        // Meta del paso: Eq Nat (add (succ k) zero) (succ k)
        // Por iota-reduction, add (succ k) zero se reduce en whnf a: succ (add k zero)!
        // Luego la meta es: Eq Nat (succ (add k zero)) (succ k).
        // Queremos sustituir (add k zero) -> k en la posición derecha usando la hipótesis ih!
        // Predicado de sustitución: Q(w : Nat) := Eq Nat (succ (add k zero)) (succ w)
        // En lambda w: w=0, ih=1, k=2
        auto qSubstPred = Term::mkLam("w", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "k")), Term::mkConst("zero")))
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "w"))
            )
        );
        // Término base para Q(add k zero): Eq Nat (succ (add k zero)) (succ (add k zero))
        // Se prueba trivialmente con refl!
        auto baseReflStep = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkConst("zero")))
        );

        // eq_subst Nat Q (add k zero) k ih baseReflStep
        // Da exactamente: Q(k) = Eq Nat (succ (add k zero)) (succ k) = Eq Nat (add (succ k) zero) (succ k)!
        auto stepSubst = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            qSubstPred
                        ),
                        Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkConst("zero"))
                    ),
                    Term::mkVar(1, "k")
                ),
                Term::mkVar(0, "ih")
            ),
            baseReflStep
        );

        auto pkType = Term::mkApp(pPred, Term::mkVar(0, "k"));
        auto stepProof = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("ih", pkType, stepSubst)
        );

        auto ref1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("nat_ind"), pPred),
                baseProof
            ),
            stepProof
        );
        addZeroProofMaster = ref1;

        // ref2: Con beta-redex activo envolviendo la conclusión
        auto ref2 = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkLam("ind_all", goalType, Term::mkApp(Term::mkVar(0, "ind_all"), Term::mkVar(1, "n"))),
                ref1
            )
        );

        auto mut_type = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), Term::mkConst("True")),
                    baseProof
                ),
                stepProof
            )
        );
        auto mut_goal = baseProof; // Demuestra Eq Nat 0 0, no para todo n!
        auto mut_malformed = Term::mkVar(52, "bad_var");
        tasks.push_back({ "FORMAL_017_ADD_ZERO", "add_zero", "theorem add_zero (n : Nat) : Eq Nat (add n zero) n", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 18. FORMAL_018_SUCC_CONGR : ∀ (x y : Nat), Eq Nat x y → Eq Nat (succ x) (succ y)
    // Demostración Constructiva Pura con eq_subst y refl (CERO axioma succ_congr)
    {
        auto eqXY = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), Term::mkVar(1, "x")), Term::mkVar(0, "y"));
        auto succX = Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "x"));
        auto succY = Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "y"));
        auto eqSuccXSuccY = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), succX), succY);
        auto goalType = Term::mkPi("x", Term::mkConst("Nat"), Term::mkPi("y", Term::mkConst("Nat"), mkArrow(eqXY, eqSuccXSuccY)));

        // Predicado: P(z) := Eq Nat (succ x) (succ z)
        // En lambda z: z=0, h=1, y=2, x=3
        auto pPredSucc = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), Term::mkVar(3, "x"))
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "z"))
            )
        );
        auto baseReflSuccX = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), Term::mkVar(2, "x"))
        );

        // ref1: Constructiva pura
        auto ref1 = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkLam("y", Term::mkConst("Nat"),
                Term::mkLam("h", eqXY,
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                        pPredSucc
                                    ),
                                    Term::mkVar(2, "x")
                                ),
                                Term::mkVar(1, "y")
                            ),
                            Term::mkVar(0, "h")
                        ),
                        baseReflSuccX
                    )
                )
            )
        );

        // ref2: Con beta-redex activo sobre baseReflSuccX
        auto betaWrapSucc = Term::mkLam("base", Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(2, "x"))), Term::mkApp(Term::mkConst("succ"), Term::mkVar(2, "x"))),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                Term::mkLam("z", Term::mkConst("Nat"),
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                                            Term::mkApp(Term::mkConst("succ"), Term::mkVar(4, "x"))
                                        ),
                                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "z"))
                                    )
                                )
                            ),
                            Term::mkVar(3, "x")
                        ),
                        Term::mkVar(2, "y")
                    ),
                    Term::mkVar(1, "h")
                ),
                Term::mkVar(0, "base")
            )
        );
        auto ref2 = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkLam("y", Term::mkConst("Nat"),
                Term::mkLam("h", eqXY,
                    Term::mkApp(betaWrapSucc, baseReflSuccX)
                )
            )
        );

        auto mut_type = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkLam("y", Term::mkConst("Nat"),
                Term::mkLam("h", eqXY,
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(
                                    Term::mkApp(
                                        Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Prop")),
                                        pPredSucc
                                    ),
                                    Term::mkVar(2, "x")
                                ),
                                Term::mkVar(1, "y")
                            ),
                            Term::mkVar(0, "h")
                        ),
                        baseReflSuccX
                    )
                )
            )
        );
        auto mut_goal = Term::mkLam("x", Term::mkConst("Nat"), Term::mkLam("y", Term::mkConst("Nat"), Term::mkLam("h", eqXY, baseReflSuccX)));
        auto mut_malformed = Term::mkVar(53, "bad_var");
        tasks.push_back({ "FORMAL_018_SUCC_CONGR", "succ_congr", "theorem succ_congr (x y : Nat) : Eq Nat x y -> Eq Nat (succ x) (succ y)", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 19. FORMAL_019_ADD_SUCC : ∀ (k m : Nat), Eq Nat (add (succ k) m) (succ (add k m))
    // Igualdad Definicional Pura por iota-reduction (CERO axioma add_succ)
    {
        auto succK = Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "k"));
        auto addSuccKM = Term::mkApp(Term::mkApp(Term::mkConst("add"), succK), Term::mkVar(0, "m"));
        auto succAddKM = Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkVar(0, "m")));
        auto eqAddSucc = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), addSuccKM), succAddKM);
        auto goalType = Term::mkPi("k", Term::mkConst("Nat"), Term::mkPi("m", Term::mkConst("Nat"), eqAddSucc));

        // ref1: refl Nat (succ (add k m)) - definición exacta idéntica a Lean 4!
        auto ref1 = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), succAddKM)
            )
        );
        // ref2: Con beta-redex activo sobre el argumento
        auto wrapR = Term::mkLam("res", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(0, "res"))
        );
        auto ref2 = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkApp(wrapR, succAddKM)
            )
        );

        auto mut_type = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Prop")), succAddKM)
            )
        );
        auto mut_goal = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("zero"))
            )
        );
        auto mut_malformed = Term::mkVar(54, "bad_var");
        tasks.push_back({ "FORMAL_019_ADD_SUCC", "add_succ", "theorem add_succ (k m : Nat) : Eq Nat (add (succ k) m) (succ (add k m))", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // 20. FORMAL_020_ADD_ZERO_SUCC : ∀ (n : Nat), Eq Nat (add (succ n) zero) (succ n)
    // Demostración Constructiva Pura usando add_zero e iota-reduction (CERO add_succ_ax, CERO succ_congr_ax, CERO eq_trans_ax)
    {
        auto succN = Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "n"));
        auto addSuccNZero = Term::mkApp(Term::mkApp(Term::mkConst("add"), succN), Term::mkConst("zero"));
        auto eqGoal = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), addSuccNZero), succN);
        auto goalType = Term::mkPi("n", Term::mkConst("Nat"), eqGoal);

        // Por iota-reduction: add (succ n) zero == succ (add n zero).
        // Y sabemos que add_zero n : Eq Nat (add n zero) n.
        // Sustituimos (add n zero) -> n en Q(w) := Eq Nat (succ (add n zero)) (succ w)
        // En lambda w: w=0, n=1
        auto qSubst = Term::mkLam("w", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "n")), Term::mkConst("zero")))
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "w"))
            )
        );
        auto addZeroN = Term::mkApp(addZeroProofMaster, Term::mkVar(0, "n"));
        auto baseRefl = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "n")), Term::mkConst("zero")))
        );

        auto ref1 = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                qSubst
                            ),
                            Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "n")), Term::mkConst("zero"))
                        ),
                        Term::mkVar(0, "n")
                    ),
                    addZeroN
                ),
                baseRefl
            )
        );

        // ref2: Con beta-redex activo sobre addZeroN
        auto wrapIH20 = Term::mkLam("ih", Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "n")), Term::mkConst("zero"))), Term::mkVar(0, "n")),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                                Term::mkLam("w", Term::mkConst("Nat"),
                                    Term::mkApp(
                                        Term::mkApp(
                                            Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                                            Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "n")), Term::mkConst("zero")))
                                        ),
                                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "w"))
                                    )
                                )
                            ),
                            Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "n")), Term::mkConst("zero"))
                        ),
                        Term::mkVar(1, "n")
                    ),
                    Term::mkVar(0, "ih")
                ),
                Term::mkApp(
                    Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "n")), Term::mkConst("zero")))
                )
            )
        );
        auto ref2 = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(wrapIH20, addZeroN)
        );

        auto mut_type = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Prop")),
                                qSubst
                            ),
                            Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "n")), Term::mkConst("zero"))
                        ),
                        Term::mkVar(0, "n")
                    ),
                    addZeroN
                ),
                baseRefl
            )
        );
        auto mut_goal = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), succN)
        );
        auto mut_malformed = Term::mkVar(55, "bad_var");
        tasks.push_back({ "FORMAL_020_ADD_ZERO_SUCC", "add_zero_succ", "theorem add_zero_succ (n : Nat) : Eq Nat (add (succ n) zero) (succ n)", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    return tasks;
}

inline std::vector<FormalBenchmarkTask> buildThirtyOneFormalGoals(const Environment& env) {
    auto tasks = buildTwentyFormalGoals(env);
    auto capa1 = buildCapa1ArithmeticGoals(env);
    tasks.insert(tasks.end(), capa1.begin(), capa1.end());
    return tasks;
}

inline std::vector<FormalBenchmarkTask> buildFiveFormalGoals(const Environment& env) {
    auto all20 = buildTwentyFormalGoals(env);
    return std::vector<FormalBenchmarkTask>(all20.begin(), all20.begin() + 5);
}

inline void emitDpoJsonl(
    const std::string& outputPath,
    const Environment& env,
    const std::vector<FormalBenchmarkTask>& tasks
) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        throw std::runtime_error("No se pudo abrir el archivo de salida DPO: " + outputPath);
    }

    for (const auto& task : tasks) {
        struct RejectedCandidate {
            std::string name;
            TermPtr term;
            VerifyResult::Code expectedCode;
            std::string reason;
        };

        std::vector<RejectedCandidate> rejections = {
            { "mutant_type_error", task.defectiveTypeError, VerifyResult::Code::TypeError, "Violacion de reglas de tipado / aplicacion invalida en el calculo" },
            { "mutant_goal_mismatch", task.defectiveGoalMismatch, VerifyResult::Code::GoalMismatch, "Demuestra una proposicion diferente a la meta solicitada" },
            { "mutant_malformed", task.defectiveMalformed, VerifyResult::Code::ParseError, "Variable libre no ligada o AST malformado" },
            { "mutant_fuel_loop", task.defectiveFuelLoop, VerifyResult::Code::Timeout, "Agotamiento de fuel en reduccion delta infinita" }
        };

        std::vector<std::pair<std::string, TermPtr>> chosenRefs = {
            { "ref1", task.refSolution1 },
            { "ref2", task.refSolution2Alt }
        };

        for (const auto& chosen : chosenRefs) {
            VerifyResult chosenRes = FormalVerifier::verifyGoal(env, chosen.second, task.goalName, task.goalType);
            for (const auto& rej : rejections) {
                VerifyResult rejRes = FormalVerifier::verifyGoal(env, rej.term, task.goalName, task.goalType);

                out << "{"
                    << "\"goal_id\":\"" << task.id << "\","
                    << "\"goal_name\":\"" << task.goalName << "\","
                    << "\"lean_statement\":\"" << task.leanStatement << "\","
                    << "\"goal_type\":\"" << escapeJson(LeanKernel::toString(task.goalType)) << "\","
                    << "\"chosen_id\":\"" << chosen.first << "\","
                    << "\"chosen\":\"" << escapeJson(LeanKernel::toString(chosen.second)) << "\","
                    << "\"chosen_reward\":" << chosenRes.reward() << ","
                    << "\"chosen_status\":\"" << chosenRes.codeToString() << "\","
                    << "\"rejected_id\":\"" << rej.name << "\","
                    << "\"rejected\":\"" << escapeJson(LeanKernel::toString(rej.term)) << "\","
                    << "\"rejected_reward\":" << rejRes.reward() << ","
                    << "\"rejected_status\":\"" << rejRes.codeToString() << "\","
                    << "\"rejected_reason\":\"" << escapeJson(rej.reason) << "\""
                    << "}\n";
            }
        }
    }
    out.close();
}

} // namespace Raven::Core::Lean
