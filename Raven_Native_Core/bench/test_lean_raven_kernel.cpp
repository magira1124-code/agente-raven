// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Bench/Test: test_lean_raven_kernel.cpp (RVFL / RFV v2.13 - 53 Isolated Tests)
// Design: Every test creates its own isolated Environment & Context (0 shared
//         mutable state, 0 order dependence). Uses `RVFL_CHECK` (unaffected by
//         `-DNDEBUG`) instead of `<cassert>`. Includes Round 1..8 Adversarial
//         Audit Tests (TCB demarcation, Peano 500=500 arithmetic, dedicated stack,
//         MAX_ENVIRONMENT_DECLS limit, goal AST elaboration and SHA-256 fingerprinting).
// Watermark: 0x4E495256454E
// ============================================================================

#include "lean/LeanRavenKernel.hpp"
#include "lean/LeanRavenParser.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <atomic>
#include <filesystem>
#include <vector>

using namespace Raven::Core::Lean;

#define RVFL_CHECK(cond) \
    do { \
        if (!(cond)) { \
            throw std::runtime_error(std::string("RVFL_CHECK failed at line ") + \
                                     std::to_string(__LINE__) + ": " + #cond); \
        } \
    } while (0)

// Dynamic executable path discovery (never assumes hardcoded N:\ or fixed drives)
inline std::filesystem::path findExecutable(const std::string& name) {
    std::vector<std::filesystem::path> candidates = {
        std::filesystem::current_path() / "bin" / name,
        std::filesystem::current_path() / name,
        std::filesystem::current_path().parent_path() / "bin" / name,
        "./Raven_Native_Core\\bin\\" + name,
        "D:\\NirvenProyec\\Raven_Native_Core\\bin\\" + name
    };
    for (const auto& c : candidates) {
        if (std::filesystem::exists(c)) {
            return std::filesystem::canonical(c);
        }
    }
    return "";
}

// Dynamic proof file discovery
inline std::filesystem::path findProofFile(const std::string& relPath) {
    std::vector<std::filesystem::path> candidates = {
        std::filesystem::current_path() / relPath,
        std::filesystem::current_path() / "proofs" / relPath,
        std::filesystem::current_path().parent_path() / "proofs" / relPath,
        "./Raven_Native_Core\\proofs\\" + relPath,
        "D:\\NirvenProyec\\Raven_Native_Core\\proofs\\" + relPath
    };
    for (const auto& c : candidates) {
        if (std::filesystem::exists(c)) {
            return std::filesystem::canonical(c);
        }
    }
    return "";
}

// Helper to create an isolated environment with basic propositional fixtures A, B, f : A -> B, a : A
static Environment makeFixtureEnv(bool withPrelude = false) {
    Environment env;
    if (withPrelude) {
        env.loadStandardPrelude(false);
    }
    auto prop = Term::mkProp();
    env.addAxiom("A", prop);
    env.addAxiom("B", prop);
    env.addAxiom("f", mkArrow(Term::mkConst("A"), Term::mkConst("B")));
    env.addAxiom("a", Term::mkConst("A"));
    env.addAxiom("b", Term::mkConst("B"));
    return env;
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    std::cout << "====================================================================\n";
    std::cout << "  RVFL / LEAN-RAVEN PROVER (RFV v2.13) — 53 ISOLATED SILICON TESTS\n";
    std::cout << "  CoC + Impredicative Prop + Sealed Prelude | Pure C++20\n";
#ifdef NDEBUG
    std::cout << "  BUILD CONFIG: RELEASE (-DNDEBUG active, assert stripped, RVFL_CHECK sovereign)\n";
#else
    std::cout << "  BUILD CONFIG: DEBUG (standard asserts active, RVFL_CHECK sovereign)\n";
#endif
    std::cout << "====================================================================\n\n" << std::flush;

    auto tStart = std::chrono::high_resolution_clock::now();

    int passed = 0;
    int total = 0;

    auto test = [&](const std::string& name, auto fn) {
        total++;
        std::cout << "[" << (total < 10 ? "0" : "") << total << "] Test: " << name << " ... " << std::flush;
        try {
            fn();
            std::cout << "PASSED (OK)\n" << std::flush;
            passed++;
        } catch (const std::exception& e) {
            std::cout << "FAILED: " << e.what() << "\n" << std::flush;
        }
    };

    // 1. Sort Universes Check
    test("Universes: Type 0 : Type 1 & Prop : Type 0", [&]() {
        Environment env;
        Context ctx;
        auto prop = Term::mkProp();
        auto type0 = Term::mkType(1);
        auto tProp = LeanKernel::inferType(env, ctx, prop);
        RVFL_CHECK(tProp->kind == TermKind::Sort && tProp->level == 1);
        auto tType0 = LeanKernel::inferType(env, ctx, type0);
        RVFL_CHECK(tType0->kind == TermKind::Sort && tType0->level == 2);
    });

    // 2. Identity Function: fun (x : A) => x : A -> A
    test("Identity Function: (fun (x : A) => x) : A -> A", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto termA = Term::mkConst("A");
        auto idTerm = Term::mkLam("x", termA, Term::mkVar(0, "x"));
        auto idType = LeanKernel::inferType(env, ctx, idTerm);
        auto expectedType = mkArrow(termA, termA);
        RVFL_CHECK(LeanKernel::isDefEq(env, idType, expectedType));
    });

    // 3. Modus Ponens Application: (f : A -> B) (a : A) : B
    test("Modus Ponens: (f a) has type B", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto appTerm = Term::mkApp(Term::mkConst("f"), Term::mkConst("a"));
        auto appType = LeanKernel::inferType(env, ctx, appTerm);
        RVFL_CHECK(LeanKernel::isDefEq(env, appType, Term::mkConst("B")));
    });

    // 4. Polymorphic Identity: fun (T : Type 0) => fun (x : T) => x
    test("Polymorphic Identity: fun (T : Type 0) => fun (x : T) => x", [&]() {
        Environment env;
        Context ctx;
        auto type0 = Term::mkType(1);
        auto inner = Term::mkLam("x", Term::mkVar(0, "T"), Term::mkVar(0, "x"));
        auto polyId = Term::mkLam("T", type0, inner);
        auto polyType = LeanKernel::inferType(env, ctx, polyId);
        RVFL_CHECK(polyType->kind == TermKind::Pi);
    });

    // 5. Delta-reduction (Unfolding Definitions)
    test("Delta-reduction: Unfolding Global Definitions in isDefEq", [&]() {
        Environment env = makeFixtureEnv();
        auto termA = Term::mkConst("A");
        env.addDef("MyA", Term::mkProp(), termA);
        RVFL_CHECK(LeanKernel::isDefEq(env, Term::mkConst("MyA"), termA));
    });

    // 6. Negative Test: Application Argument Type Mismatch
    test("Rejection: Type Mismatch in Application Argument", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto invalidApp = Term::mkApp(Term::mkConst("f"), Term::mkConst("b"));
        bool threw = false;
        try { LeanKernel::inferType(env, ctx, invalidApp); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 7. Negative Test: Applying a Non-Function
    test("Rejection: Applying a Non-Function", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto invalidApp = Term::mkApp(Term::mkConst("a"), Term::mkConst("a"));
        bool threw = false;
        try { LeanKernel::inferType(env, ctx, invalidApp); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 8. Negative Test: Unbound Variable Index Out of Bounds
    test("Rejection: Unbound Variable Index Out of Bounds", [&]() {
        Environment env;
        Context ctx;
        auto outOfBoundsVar = Term::mkVar(99);
        bool threw = false;
        try { LeanKernel::inferType(env, ctx, outOfBoundsVar); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 9. Phase F1: Zeta-Reduction (Let-binding)
    test("Phase F1 Zeta-Reduction: (let x : A := a in f x) == f a", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto termA = Term::mkConst("A");
        auto termB = Term::mkConst("B");
        auto letTerm = Term::mkLet("x", termA, Term::mkConst("a"),
            Term::mkApp(Term::mkConst("f"), Term::mkVar(0, "x")));
        auto letType = LeanKernel::inferType(env, ctx, letTerm);
        RVFL_CHECK(LeanKernel::isDefEq(env, letType, termB));
        RVFL_CHECK(LeanKernel::isDefEq(env, letTerm, Term::mkApp(Term::mkConst("f"), Term::mkConst("a"))));
    });

    // 10. Phase F1: Eta-Equivalence (\x : A => f x) == f
    test("Phase F1 Eta-Equivalence: (fun (x : A) => f x) == f", [&]() {
        Environment env = makeFixtureEnv();
        auto termA = Term::mkConst("A");
        auto etaExpanded = Term::mkLam("x", termA, Term::mkApp(Term::mkConst("f"), Term::mkVar(0, "x")));
        RVFL_CHECK(LeanKernel::isDefEq(env, etaExpanded, Term::mkConst("f")));
        RVFL_CHECK(LeanKernel::isDefEq(env, Term::mkConst("f"), etaExpanded));
    });

    // 11. Phase F1: Proof Irrelevance in Prop (Sort 0)
    test("Phase F1 Proof Irrelevance: p1 == p2 for any p1, p2 : A (A : Prop)", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto termA = Term::mkConst("A");
        env.addAxiom("a_alt", termA);
        RVFL_CHECK(LeanKernel::isDefEq(env, ctx, Term::mkConst("a"), Term::mkConst("a_alt")));
    });

    // 12. Phase F1 TCB Soundness: Reject Circular Self-Referential Definitions
    test("TCB Soundness Rejection: Circular Definition (def bad : A := bad)", [&]() {
        Environment env = makeFixtureEnv();
        bool threw = false;
        try { env.addDef("bad_loop", Term::mkConst("A"), Term::mkConst("bad_loop")); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 13. Phase F1 TCB Soundness: Reject Ill-Typed Global Definition
    test("TCB Soundness Rejection: Ill-Typed Global Definition (def wrong : B := a)", [&]() {
        Environment env = makeFixtureEnv();
        bool threw = false;
        try { env.addDef("wrong_def", Term::mkConst("B"), Term::mkConst("a")); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 14. Phase F1 TCB Soundness: Reject Loose de Bruijn Variable in Global Axiom
    test("TCB Soundness Rejection: Open Term in Global Axiom", [&]() {
        Environment env;
        bool threw = false;
        try { env.addAxiom("open_axiom", Term::mkVar(0)); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 15. Phase F2: Standard Prelude & Peano Arithmetic Iota-Reduction
    test("Phase F2 Peano Iota-Reduction: 2 + 3 == 5 & 3 * 4 == 12", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        auto n2 = LeanKernel::mkNatLiteral(2);
        auto n3 = LeanKernel::mkNatLiteral(3);
        auto n4 = LeanKernel::mkNatLiteral(4);
        auto n5 = LeanKernel::mkNatLiteral(5);
        auto n12 = LeanKernel::mkNatLiteral(12);
        auto sum23 = Term::mkApps(Term::mkConst("Nat.add"), {n2, n3});
        auto mul34 = Term::mkApps(Term::mkConst("Nat.mul"), {n3, n4});
        RVFL_CHECK(LeanKernel::isDefEq(env, sum23, n5));
        RVFL_CHECK(LeanKernel::isDefEq(env, mul34, n12));
        RVFL_CHECK(!LeanKernel::isDefEq(env, sum23, n4));
    });

    // 16. Phase F3: Parse & Verify Inline Lean 4 Source Code (Zero Axioms Outside Prelude)
    test("Phase F3 Lean 4 Parser & Elaborator: syllogism + Peano rfl (Sealed Prelude)", [&]() {
        Environment cleanEnv;
        cleanEnv.loadStandardPrelude(true);
        std::string leanCode = R"(
            namespace TestSuite
            theorem syllogism (P Q R : Prop) (h1 : P -> Q) (h2 : Q -> R) : P -> R :=
              fun (p : P) => h2 (h1 p)
            theorem arith_ok : 2 + 2 = 4 := rfl
            end TestSuite
        )";
        auto stats = LeanParser::verifyLeanSource(cleanEnv, leanCode, false);
        RVFL_CHECK(stats.theoremsVerified == 2);
        RVFL_CHECK(stats.axiomsAdded == 0);
    });

    // 17. Phase F3 Rejection: Parser Rejects False Arithmetic Theorem (2 + 2 = 5 := rfl)
    test("Phase F3 Rejection: False Arithmetic Theorem (2 + 2 = 5 := rfl)", [&]() {
        Environment cleanEnv;
        cleanEnv.loadStandardPrelude(true);
        std::string badLean = "theorem false_arith : 2 + 2 = 5 := rfl";
        bool threw = false;
        try { LeanParser::verifyLeanSource(cleanEnv, badLean, false); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 18. Phase F3 Full Master Suite File Verification (23 Declarations, Sealed Prelude)
    test("Phase F3 Master Suite: Verify proofs/rvfl_master_suite.lean (23 Declarations)", [&]() {
        std::ifstream in("./Raven_Native_Core\\proofs\\rvfl_master_suite.lean");
        if (!in.is_open()) in.open("proofs/rvfl_master_suite.lean");
        RVFL_CHECK(in.is_open());
        std::ostringstream ss;
        ss << in.rdbuf();
        Environment masterEnv;
        masterEnv.loadStandardPrelude(true);
        auto stats = LeanParser::verifyLeanSource(masterEnv, ss.str(), false);
        RVFL_CHECK(stats.theoremsVerified == 21);
        RVFL_CHECK(stats.defsVerified == 2);
        RVFL_CHECK(stats.axiomsAdded == 0);
        RVFL_CHECK(stats.commandsExecuted == 7);
    });

    // 19. TCB Soundness Rejection: Append-Only Environment Forbids Redefinition
    test("TCB Soundness Rejection: Redefinition in Append-Only Environment", [&]() {
        Environment env = makeFixtureEnv();
        bool threw = false;
        try { env.addAxiom("A", Term::mkProp()); } catch (const TypeError&) { threw = true; }
        RVFL_CHECK(threw);
    });

    // 20. Context-Propagated Proof Irrelevance Under Dependent Pi Binders
    test("Context-Propagated Proof Irrelevance Under Dependent Pi Binders", [&]() {
        Environment env = makeFixtureEnv();
        Context ctx;
        auto termA = Term::mkConst("A");
        env.addAxiom("F_dep", mkArrow(termA, Term::mkType(1)));
        auto f_p1 = Term::mkApp(Term::mkConst("F_dep"), Term::mkVar(1, "p1"));
        auto f_p2 = Term::mkApp(Term::mkConst("F_dep"), Term::mkVar(0, "p2"));
        auto pi1 = Term::mkPi("p1", termA, Term::mkPi("p2", termA, f_p1));
        auto pi2 = Term::mkPi("p1", termA, Term::mkPi("p2", termA, f_p2));
        RVFL_CHECK(LeanKernel::isDefEq(env, ctx, pi1, pi2));
    });

    // ========================================================================
    // ROUND 1 ADVERSARIAL AUDIT TESTS (Tests 21..31)
    // ========================================================================

    // 21. [Audit R1 #1] Sort with level at uint32_t boundary
    test("Audit R1 #1 Rejection: Sort(UINT32_MAX) & Sort(MAX_UNIVERSE_LEVEL) Overflow", [&]() {
        Environment env;
        Context ctx;
        bool threwMax = false, threwLimit = false, threwLiftOverflow = false;
        try { LeanKernel::inferType(env, ctx, Term::mkSort(UINT32_MAX)); } catch (const TypeError&) { threwMax = true; }
        try { LeanKernel::inferType(env, ctx, Term::mkSort(MAX_UNIVERSE_LEVEL)); } catch (const TypeError&) { threwLimit = true; }
        try { lift(Term::mkVar(10), static_cast<int64_t>(UINT32_MAX), 0); } catch (const TypeError&) { threwLiftOverflow = true; }
        RVFL_CHECK(threwMax && threwLimit && threwLiftOverflow);
    });

    // 22. [Audit R1 #2] Reject `def loop : False := loop` and mutual cycle `f := g, g := f`
    test("Audit R1 #2 Rejection: Self-Loop (def loop : False := loop) & Forward-Ref Mutual Cycle", [&]() {
        Environment env;
        env.loadStandardPrelude(false);
        bool threwSelfLoop = false, threwForwardRef = false;
        try {
            env.addDef("loop", Term::mkConst("False"), Term::mkConst("loop"));
        } catch (const TypeError& e) {
            threwSelfLoop = (std::string(e.what()).find("Circular") != std::string::npos);
        }
        // Genuine mutual cycle attempt on clean env: `def f_mut := g_mut` rejected by forward reference check
        try {
            env.addDef("f_mut", Term::mkProp(), Term::mkConst("g_mut"));
        } catch (const TypeError& e) {
            threwForwardRef = (std::string(e.what()).find("Forward or undeclared") != std::string::npos);
        }
        RVFL_CHECK(threwSelfLoop && threwForwardRef);
    });

    // 23. [Audit R1 #3] Reject global declarations with free `Var(0)` in Axiom, Def, and Theorem
    test("Audit R1 #3 Rejection: Global Declarations with Free Var(0)", [&]() {
        Environment env;
        env.loadStandardPrelude(false);
        bool threwAx = false, threwDefVal = false, threwDefTy = false, threwThm = false;
        try { env.addAxiom("free_ax", Term::mkVar(0)); } catch (const TypeError&) { threwAx = true; }
        try { env.addDef("free_def1", Term::mkProp(), Term::mkVar(0)); } catch (const TypeError&) { threwDefVal = true; }
        try { env.addDef("free_def2", Term::mkVar(0), Term::mkConst("True")); } catch (const TypeError&) { threwDefTy = true; }
        try { env.addTheorem("free_thm", Term::mkConst("True"), Term::mkVar(0)); } catch (const TypeError&) { threwThm = true; }
        RVFL_CHECK(threwAx && threwDefVal && threwDefTy && threwThm);
    });

    // 24. [Audit R1 #4] Reject redefining `Nat`, theorem without proof, and `sorry`
    test("Audit R1 #4 Rejection: Redefining Nat, Null Proof, and 'sorry'", [&]() {
        Environment env;
        env.loadStandardPrelude(false);
        bool threwRedefNat = false, threwNullProof = false, threwSorry = false;
        try { env.addAxiom("Nat", Term::mkProp()); } catch (const TypeError&) { threwRedefNat = true; }
        try { env.addTheorem("null_thm", Term::mkConst("False"), nullptr); } catch (const TypeError&) { threwNullProof = true; }
        try { LeanParser::verifyLeanSource(env, "theorem cheat : False := sorry", false); } catch (const TypeError&) { threwSorry = true; }
        RVFL_CHECK(threwRedefNat && threwNullProof && threwSorry);
    });

    // 25. [Audit R1 #5] Reject Large Elimination of `Or` toward `Bool : Type 0`
    test("Audit R1 #5 Rejection: Or.rec / Or.elim Large Elimination into Bool (Type 0)", [&]() {
        Environment env;
        env.loadStandardPrelude(false);
        Context ctx;
        auto prop = Term::mkProp();
        auto type0 = Term::mkType(1);
        env.addAxiom("Bool", type0);
        env.addAxiom("Bool.true", Term::mkConst("Bool"));
        env.addAxiom("Bool.false", Term::mkConst("Bool"));

        bool threwApplyOrElimBool = false, threwAxiomOrRecBool = false, threwAxiomOrRecType = false;
        try {
            auto tTrue = Term::mkConst("True");
            auto orInl = Term::mkApps(Term::mkConst("Or.inl"), {tTrue, tTrue, Term::mkConst("True.intro")});
            auto fnTrue = Term::mkLam("h", tTrue, Term::mkConst("Bool.true"));
            auto fnFalse = Term::mkLam("h", tTrue, Term::mkConst("Bool.false"));
            auto badElim = Term::mkApps(Term::mkConst("Or.elim"), {tTrue, tTrue, Term::mkConst("Bool"), orInl, fnTrue, fnFalse});
            LeanKernel::inferType(env, ctx, badElim);
        } catch (const TypeError&) {
            threwApplyOrElimBool = true;
        }
        try {
            auto orAB = Term::mkApps(Term::mkConst("Or"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            auto aToBool = mkArrow(Term::mkVar(1, "A"), Term::mkConst("Bool"));
            auto bToBool = mkArrow(Term::mkVar(0, "B"), Term::mkConst("Bool"));
            auto body = mkArrow(orAB, mkArrow(aToBool, mkArrow(bToBool, Term::mkConst("Bool"))));
            env.addAxiom("Or.rec_bool", Term::mkPi("A", prop, Term::mkPi("B", prop, body)));
        } catch (const TypeError&) {
            threwAxiomOrRecBool = true;
        }
        try {
            auto orAB_3 = Term::mkApps(Term::mkConst("Or"), {Term::mkVar(2, "A"), Term::mkVar(1, "B")});
            auto aToC = mkArrow(Term::mkVar(2, "A"), Term::mkVar(0, "C"));
            auto bToC = mkArrow(Term::mkVar(1, "B"), Term::mkVar(0, "C"));
            auto body = mkArrow(orAB_3, mkArrow(aToC, mkArrow(bToC, Term::mkVar(0, "C"))));
            env.addAxiom("Or.rec_type", Term::mkPi("A", prop, Term::mkPi("B", prop, Term::mkPi("C", type0, body))));
        } catch (const TypeError&) {
            threwAxiomOrRecType = true;
        }
        RVFL_CHECK(threwApplyOrElimBool && threwAxiomOrRecBool && threwAxiomOrRecType);
    });

    // 26. [Audit R1 #6] Two proofs of distinct propositions `a : A` and `b : B` are NOT equal
    test("Audit R1 #6 Rejection: Proofs of Distinct Propositions (a : A != b : B)", [&]() {
        Environment env = makeFixtureEnv(true);
        Context ctx;
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, Term::mkConst("a"), Term::mkConst("b")));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, Term::mkConst("True.intro"), Term::mkConst("a")));
    });

    // 27. [Audit R1 #7] Reject Eta-Equivalence `(fun x : Nat => t) == f` when `f` does not have domain `Nat`
    test("Audit R1 #7 Rejection: Eta Mismatched Domain ((fun x : Nat => t) != f : A -> B)", [&]() {
        Environment env = makeFixtureEnv(true);
        Context ctx;
        auto nat = Term::mkConst("Nat");
        auto lamConstBody = Term::mkLam("x", nat, Term::mkApp(Term::mkConst("f"), Term::mkConst("a")));
        auto lamVarBody = Term::mkLam("x", nat, Term::mkApp(Term::mkConst("f"), Term::mkVar(0, "x")));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, lamConstBody, Term::mkConst("f")));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, Term::mkConst("f"), lamConstBody));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, lamVarBody, Term::mkConst("f")));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, Term::mkConst("f"), lamVarBody));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, lamConstBody, Term::mkConst("a")));
    });

    // 28. [Audit R1 #8] Nested Beta-Reduction: `(fun x => fun y => x) a b` reduces to `a`, not `b`
    test("Audit R1 #8 Verification: (fun x => fun y => x) a b reduces to a, not b", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        Context ctx;
        auto nat = Term::mkConst("Nat");
        auto kComb = Term::mkLam("x", nat, Term::mkLam("y", nat, Term::mkVar(1, "x")));
        auto n0 = LeanKernel::mkNatLiteral(0);
        auto n1 = LeanKernel::mkNatLiteral(1);
        auto app = Term::mkApps(kComb, {n0, n1});
        auto reduced = LeanKernel::whnf(env, ctx, app);
        RVFL_CHECK(LeanKernel::isDefEq(env, ctx, reduced, n0));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, reduced, n1));
    });

    // 29. [Audit R1 #9] Impredicative Prop vs Predicative Type 1 & Non-Cumulative Universes
    test("Audit R1 #9 Verification: (Pi (P : Prop), P -> P) : Prop, (Pi (A : Type 1), A) : Type 2", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        Context ctx;
        auto prop = Term::mkProp();
        auto impredPi = Term::mkPi("P", prop, mkArrow(Term::mkVar(0, "P"), Term::mkVar(0, "P")));
        auto impredSort = LeanKernel::inferType(env, ctx, impredPi);
        RVFL_CHECK(impredSort->kind == TermKind::Sort && impredSort->level == 0);

        auto type1 = Term::mkSort(2); // Type 1
        auto predPi = Term::mkPi("A", type1, Term::mkVar(0, "A"));
        auto predSort = LeanKernel::inferType(env, ctx, predPi);
        RVFL_CHECK(predSort->kind == TermKind::Sort && predSort->level == 3);
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, predSort, prop));

        bool threwNonCumulative = false;
        try { LeanKernel::checkType(env, ctx, Term::mkConst("Nat"), Term::mkSort(2)); } catch (const TypeError&) { threwNonCumulative = true; }
        RVFL_CHECK(threwNonCumulative);
    });

    // 30. [Audit R1 #10] Eq.subst over Eq.refl transports term, and refuses to reduce if endpoints mismatch
    test("Audit R1 #10 Verification: Eq.subst transports on Eq.refl & refuses mismatched endpoints", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        Context ctx;
        auto nat = Term::mkConst("Nat");
        auto n0 = LeanKernel::mkNatLiteral(0);
        auto n1 = LeanKernel::mkNatLiteral(1);
        auto motive = Term::mkLam("z", nat, Term::mkConst("True"));
        auto refl0 = Term::mkApps(Term::mkConst("Eq.refl"), {nat, n0});
        auto tIntro = Term::mkConst("True.intro");

        auto validSubst = Term::mkApps(Term::mkConst("Eq.subst"), {nat, motive, n0, n0, refl0, tIntro});
        auto validRed = LeanKernel::whnf(env, ctx, validSubst);
        RVFL_CHECK(validRed->kind == TermKind::Const && validRed->name == "True.intro");

        auto badSubst = Term::mkApps(Term::mkConst("Eq.subst"), {nat, motive, n0, n1, refl0, tIntro});
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, badSubst, tIntro));
        bool threwBadSubstWhnf = false, threwBadSubstType = false;
        try { LeanKernel::whnf(env, ctx, badSubst); } catch (const TypeError&) { threwBadSubstWhnf = true; }
        try { LeanKernel::inferType(env, ctx, badSubst); } catch (const TypeError&) { threwBadSubstType = true; }
        RVFL_CHECK(threwBadSubstWhnf && threwBadSubstType);
    });

    // 31. [Audit R1 #11] Exhausting reduction fuel throws FuelExhaustedError
    test("Audit R1 #11 Rejection: Fuel Exhaustion Throws FuelExhaustedError & Never Verifies", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        Context ctx;
        auto n8 = LeanKernel::mkNatLiteral(8);
        auto n64 = LeanKernel::mkNatLiteral(64);
        auto mul8x8 = Term::mkApps(Term::mkConst("Nat.mul"), {n8, n8});
        auto eqGoal = Term::mkApps(Term::mkConst("Eq"), {Term::mkConst("Nat"), mul8x8, n64});
        auto reflProof = Term::mkApps(Term::mkConst("Eq.refl"), {Term::mkConst("Nat"), n64});

        uint32_t tinyFuel = 12;
        bool caughtFuelExhausted = false;
        try {
            LeanKernel::checkType(env, ctx, reflProof, eqGoal, tinyFuel);
        } catch (const FuelExhaustedError&) {
            caughtFuelExhausted = true;
        }
        RVFL_CHECK(caughtFuelExhausted);
    });

    // ========================================================================
    // ROUND 2 ADVERSARIAL AUDIT TESTS (Tests 32..37)
    // ========================================================================

    // 32. [Audit R2 #1] Reject `axiom falso : False`, `constant`, and `variable` in RLVR / Verifier Mode
    test("Audit R2 #1 Rejection: RLVR Oracle Blocks 'axiom falso : False', 'constant', 'variable'", [&]() {
        Environment env;
        env.loadStandardPrelude(true); // Sealed after prelude!

        bool threwAxiomCheat = false, threwConstCheat = false, threwVarCheat = false, threwDirectAddAxiom = false;
        try {
            LeanParser::verifyLeanSource(env, "axiom falso : False\ntheorem trampa : False := falso", false);
        } catch (const TypeError&) {
            threwAxiomCheat = true;
        }
        try {
            LeanParser::verifyLeanSource(env, "constant falso : False\ntheorem trampa : False := falso", false);
        } catch (const TypeError&) {
            threwConstCheat = true;
        }
        try {
            LeanParser::verifyLeanSource(env, "variable (falso : False)\ntheorem trampa : False := falso", false);
        } catch (const TypeError&) {
            threwVarCheat = true;
        }
        try {
            env.addAxiom("falso_direct", Term::mkConst("False"));
        } catch (const TypeError&) {
            threwDirectAddAxiom = true;
        }
        RVFL_CHECK(threwAxiomCheat && threwConstCheat && threwVarCheat && threwDirectAddAxiom);
    });

    // 33. [Audit R2 #2] Reject Lexer uint32_t Wraparound & Positively Verify Deep Peano Literals (250, 300)
    test("Audit R2 #2: Lexer Numeric Overflow Rejection & Deep Peano Verification (250, 300)", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        bool threwWrap2pow32 = false, threwExceedPeano = false, threwMkNatOverflow = false;
        try {
            LeanParser::verifyLeanSource(env, "theorem t : 4294967296 = 0 := rfl", false);
        } catch (const TypeError&) {
            threwWrap2pow32 = true;
        }
        try {
            LeanParser::verifyLeanSource(env, "theorem t2 : 99999 = 99999 := rfl", false);
        } catch (const TypeError&) {
            threwExceedPeano = true;
        }
        try {
            LeanKernel::mkNatLiteral(MAX_PEANO_LITERAL + 1);
        } catch (const TypeError&) {
            threwMkNatOverflow = true;
        }
        RVFL_CHECK(threwWrap2pow32 && threwExceedPeano && threwMkNatOverflow);

        // Positive verification of deep Peano numerals within [0, MAX_PEANO_LITERAL]:
        // In v2.11 with MAX_TERM_DEPTH=256, 250 and 300 threw FuelExhaustedError because unary AST depth exceeded 256.
        // In v2.12 with MAX_TERM_DEPTH=1024, they typecheck and reduce cleanly with rfl.
        bool verified250 = false;
        try {
            auto s250 = LeanParser::verifyLeanSource(env, "theorem t_250 : 250 = 250 := rfl", false);
            verified250 = (s250.theoremsVerified == 1);
        } catch (...) {
            verified250 = false;
        }
        RVFL_CHECK(verified250);

        bool verified300 = false;
        try {
            auto s300 = LeanParser::verifyLeanSource(env, "theorem t_300 : 300 = 300 := rfl", false);
            verified300 = (s300.theoremsVerified == 1);
        } catch (...) {
            verified300 = false;
        }
        RVFL_CHECK(verified300);
    });

    // 34. [Audit R2 #3] Reject Polymorphic Prop-to-Bool Axiom `(P : Prop) -> P -> Bool`
    test("Audit R2 #3 Rejection: Polymorphic Prop-to-Type Axiom ((P : Prop) -> P -> Bool)", [&]() {
        Environment env;
        env.loadStandardPrelude(false);
        env.addAxiom("Bool", Term::mkType(1));
        bool threwPolyPropToBool = false;
        try {
            // (P : Prop) -> P -> Bool
            auto badChoice = Term::mkPi("P", Term::mkProp(),
                mkArrow(Term::mkVar(0, "P"), Term::mkConst("Bool")));
            env.addAxiom("bad_choice", badChoice);
        } catch (const TypeError&) {
            threwPolyPropToBool = true;
        }
        RVFL_CHECK(threwPolyPropToBool);
    });

    // 35. [Audit R2 #4] Verify `False.rec` (def False -> Nat; theorem False -> True) and `Nat.rec_type` / `Nat.pred`
    test("Audit R2 #4 Verification: False.rec (def False -> Nat) & Constructive Nat.pred", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        std::string code = R"(
            def false_implies_nat (h : False) : Nat :=
              False.rec Nat h
            theorem false_implies_true (h : False) : True :=
              False.elim True h
            theorem pred_zero : Nat.pred 0 = 0 := rfl
            theorem pred_five : Nat.pred 5 = 4 := rfl
        )";
        auto stats = LeanParser::verifyLeanSource(env, code, false);
        RVFL_CHECK(stats.defsVerified == 1 && stats.theoremsVerified == 3);
    });

    // 36. [Audit R2 #5] Deep Term Recursion in `lift`, `subst`, and `hasLooseBVar` Throws `FuelExhaustedError`
    test("Audit R2 #5 Rejection: Deep AST in lift/subst/hasLooseBVar Throws FuelExhaustedError", [&]() {
        TermPtr deep = Term::mkVar(0);
        for (uint32_t i = 0; i <= MAX_TERM_DEPTH + 20; ++i) {
            deep = Term::mkApp(deep, Term::mkVar(0));
        }
        bool threwLoose = false, threwLift = false, threwSubst = false;
        try { hasLooseBVar(deep, 0); } catch (const FuelExhaustedError&) { threwLoose = true; }
        try { lift(deep, 1, 0); } catch (const FuelExhaustedError&) { threwLift = true; }
        try { subst(deep, Term::mkProp(), 0); } catch (const FuelExhaustedError&) { threwSubst = true; }
        RVFL_CHECK(threwLoose && threwLift && threwSubst);
    });

    // 37. [Audit R2 #6] Deep Nested Parentheses in Parser Throws `FuelExhaustedError`
    test("Audit R2 #6 Rejection: Deep Nested Expression in Parser Throws FuelExhaustedError", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        std::string deepSrc = "def deep_nat : Nat := ";
        for (uint32_t i = 0; i <= MAX_PARSER_DEPTH + 10; ++i) deepSrc += "(";
        deepSrc += "0";
        for (uint32_t i = 0; i <= MAX_PARSER_DEPTH + 10; ++i) deepSrc += ")";

        bool threwParserDepth = false;
        try {
            LeanParser::verifyLeanSource(env, deepSrc, false);
        } catch (const FuelExhaustedError&) {
            threwParserDepth = true;
        }
        RVFL_CHECK(threwParserDepth);
    });

    // ========================================================================
    // ROUND 3 & ROUND 4 ADVERSARIAL AUDIT TESTS (Tests 38..45)
    // ========================================================================

    // 38. [Audit R3 #1] RLVR Goal-Target Witness Oracle (`verifyRLVRTarget`)
    test("Audit R3 #1 RLVR Oracle: Rejects Empty, Def, Example, Wrong Name & Wrong Goal; Accepts Exact Witness", [&]() {
        std::string targetName = "goal_thm";
        std::string targetProp = "(A B : Prop) -> And A B -> And B A";

        bool rejEmpty = false, rejDefOnly = false, rejDefSpoof = false, rejExample = false, rejWrongName = false, rejWrongProp = false;
        try { LeanParser::verifyRLVRTarget("", targetName, targetProp); } catch (const TypeError&) { rejEmpty = true; }
        try { LeanParser::verifyRLVRTarget("def n : Nat := 0", targetName, targetProp); } catch (const TypeError&) { rejDefOnly = true; }
        try {
            LeanParser::verifyRLVRTarget(
                "def goal_thm (A B : Prop) (h : And A B) : And B A := And.intro B A (And.right A B h) (And.left A B h)",
                targetName, targetProp);
        } catch (const TypeError&) { rejDefSpoof = true; }
        try {
            LeanParser::verifyRLVRTarget(
                "example (A B : Prop) (h : And A B) : And B A := And.intro B A (And.right A B h) (And.left A B h)",
                targetName, targetProp);
        } catch (const TypeError&) { rejExample = true; }
        try {
            LeanParser::verifyRLVRTarget(
                "theorem other_name (A B : Prop) (h : And A B) : And B A := And.intro B A (And.right A B h) (And.left A B h)",
                targetName, targetProp);
        } catch (const TypeError&) { rejWrongName = true; }
        try {
            LeanParser::verifyRLVRTarget(
                "theorem goal_thm : True := True.intro",
                targetName, targetProp);
        } catch (const TypeError&) { rejWrongProp = true; }

        RVFL_CHECK(rejEmpty && rejDefOnly && rejDefSpoof && rejExample && rejWrongName && rejWrongProp);

        // Positive check: exact theorem name + exact proposition (up to alpha/definitional equality)
        auto stats = LeanParser::verifyRLVRTarget(
            "theorem goal_thm (P Q : Prop) (h : And P Q) : And Q P := And.intro Q P (And.right P Q h) (And.left P Q h)",
            targetName, targetProp);
        RVFL_CHECK(stats.theoremsVerified == 1);
    });

    // 39. [Audit R3 #2] Real Scoped `namespace` / `end` Resolution & Mismatch Rejection
    test("Audit R3 #2 Verification: Scoped namespace/end Qualification & Mismatch Rejection", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        std::string validNs = R"(
            namespace Alpha
            def two : Nat := 2
            theorem two_eq_two : two = 2 := rfl
            end Alpha
            theorem outside_ref : Alpha.two = 2 := Alpha.two_eq_two
        )";
        auto stats = LeanParser::verifyLeanSource(env, validNs, false);
        RVFL_CHECK(stats.defsVerified == 1 && stats.theoremsVerified == 2);
        RVFL_CHECK(env.find("Alpha.two") != nullptr);
        RVFL_CHECK(env.find("Alpha.two_eq_two") != nullptr);
        RVFL_CHECK(env.find("two") == nullptr);

        bool threwMismatchEnd = false, threwUnclosedNs = false;
        try {
            Environment env2;
            env2.loadStandardPrelude(true);
            LeanParser::verifyLeanSource(env2, "namespace Alpha\ndef x : Nat := 0\nend Beta", false);
        } catch (const TypeError&) { threwMismatchEnd = true; }
        try {
            Environment env3;
            env3.loadStandardPrelude(true);
            LeanParser::verifyLeanSource(env3, "namespace Alpha\ndef x : Nat := 0", false);
        } catch (const TypeError&) { threwUnclosedNs = true; }
        RVFL_CHECK(threwMismatchEnd && threwUnclosedNs);
    });

    // 40. [Audit R3 #3] Deep C++ `Let` Chain in `t->arg` Throws `FuelExhaustedError` via `checkType` Depth Propagation
    test("Audit R3 #3 Rejection: Deep C++ Let-Value Chain in checkType Throws FuelExhaustedError", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        Context ctx;
        auto nat = Term::mkConst("Nat");
        TermPtr deepLet = Term::mkConst("Nat.zero");
        for (uint32_t i = 0; i <= MAX_TERM_DEPTH + 20; ++i) {
            deepLet = Term::mkLet("x", nat, deepLet, Term::mkVar(0, "x"));
        }
        bool threwDepth = false;
        try {
            LeanKernel::inferType(env, ctx, deepLet);
        } catch (const FuelExhaustedError&) {
            threwDepth = true;
        }
        RVFL_CHECK(threwDepth);
    });

    // 41. [Audit R3 #4 & R4 #2] `Nat.rec` vs `Nat.rec_type` Motive Sort Check & Type-Checked Public `whnf` / `normalize`
    test("Audit R3 #4 & R4 #2 Rejection: Nat.rec Motive Sort Mismatch & No Untyped Public whnf/normalize", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        Context ctx;
        auto nat = Term::mkConst("Nat");
        auto n0 = Term::mkConst("Nat.zero");
        auto stepId = Term::mkLam("n", nat, Term::mkLam("ih", nat, Term::mkVar(0, "ih")));

        // Motive returning Type 0 (`fun _ : Nat => Nat`) passed to `Nat.rec` (which requires `Nat -> Prop`)
        auto typeMotive = Term::mkLam("_", nat, nat);
        auto badNatRec = Term::mkApps(Term::mkConst("Nat.rec"), {typeMotive, n0, stepId, n0});
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, badNatRec, n0));

        // Motive returning Prop (`fun _ : Nat => True`) passed to `Nat.rec_type` (which requires `Nat -> Type 0`)
        auto propMotive = Term::mkLam("_", nat, Term::mkConst("True"));
        auto badNatRecType = Term::mkApps(Term::mkConst("Nat.rec_type"), {propMotive, Term::mkConst("True.intro"), stepId, n0});
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, badNatRecType, Term::mkConst("True.intro")));

        // Ill-typed `Nat.add True 0` and `Nat.mul True 0` must NOT iota-reduce in `isDefEq`
        auto badAdd = Term::mkApps(Term::mkConst("Nat.add"), {Term::mkConst("True"), n0});
        auto badMul = Term::mkApps(Term::mkConst("Nat.mul"), {Term::mkConst("True"), n0});
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, badAdd, Term::mkConst("True")));
        RVFL_CHECK(!LeanKernel::isDefEq(env, ctx, badMul, n0));

        // Public `whnf` and `normalize` on ill-typed terms must throw `TypeError` (no untyped "whnf a pelo")
        bool threwIllTypedWhnf = false, threwIllTypedWhnf2 = false, threwIllTypedNorm = false;
        try { LeanKernel::whnf(env, ctx, badNatRec); } catch (const TypeError&) { threwIllTypedWhnf = true; }
        try { LeanKernel::whnf(env, ctx, badNatRecType); } catch (const TypeError&) { threwIllTypedWhnf2 = true; }
        try { LeanKernel::normalize(env, badNatRec); } catch (const TypeError&) { threwIllTypedNorm = true; }
        RVFL_CHECK(threwIllTypedWhnf && threwIllTypedWhnf2 && threwIllTypedNorm);
    });

    // 42. [Audit R3 #5, R4 #3, R5 & R6 Reviewer] Strict Large Elimination: Only False Permitted; True/And/Not/Eq/Or toward Type Rejected
    test("Audit R3 #5, R5 & R6: Large Elimination toward Type Strictly Restricted to False (True/And/Not/Eq/Or Blocked)", [&]() {
        Environment env;
        env.loadStandardPrelude(false);
        auto prop = Term::mkProp();
        auto nat = Term::mkConst("Nat");

        // 1) `False -> Nat` (0 constructors, ex falso quodlibet) is permitted
        auto falseToNat = mkArrow(Term::mkConst("False"), nat);
        env.addAxiom("False.elim_nat", falseToNat);
        RVFL_CHECK(env.find("False.elim_nat") != nullptr);

        // 2) `True -> Nat` (inhabited by True.intro) must be rejected
        bool threwTrueToNat = false;
        try {
            env.addAxiom("True.elim_nat", mkArrow(Term::mkConst("True"), nat));
        } catch (const TypeError&) {
            threwTrueToNat = true;
        }
        RVFL_CHECK(threwTrueToNat);

        // 3) `And A B -> Nat` (inhabited by And.intro) must be rejected
        bool threwAndToNat = false;
        try {
            auto andAB = Term::mkApps(Term::mkConst("And"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            env.addAxiom("And.elim_nat", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(andAB, nat))));
        } catch (const TypeError&) {
            threwAndToNat = true;
        }
        RVFL_CHECK(threwAndToNat);

        // 4) `Eq Nat a b -> Nat` (inhabited by Eq.refl) must be rejected
        bool threwEqToNat = false;
        try {
            auto eqNab = Term::mkApps(Term::mkConst("Eq"), {nat, Term::mkVar(1, "a"), Term::mkVar(0, "b")});
            env.addAxiom("Eq.elim_nat", Term::mkPi("a", nat, Term::mkPi("b", nat, mkArrow(eqNab, nat))));
        } catch (const TypeError&) {
            threwEqToNat = true;
        }
        RVFL_CHECK(threwEqToNat);

        // 5) `Not P -> Nat` (inhabited for P=False by id) must be rejected
        bool threwNotToNat = false;
        try {
            auto notP = Term::mkApp(Term::mkConst("Not"), Term::mkVar(0, "P"));
            env.addAxiom("Not.elim_nat", Term::mkPi("P", prop, mkArrow(notP, nat)));
        } catch (const TypeError&) {
            threwNotToNat = true;
        }
        RVFL_CHECK(threwNotToNat);

        // 6) 2-constructor `Or A B -> Nat` rejected
        bool threwOrToNat = false;
        try {
            auto orAB = Term::mkApps(Term::mkConst("Or"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            env.addAxiom("Or.elim_nat", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(orAB, nat))));
        } catch (const TypeError&) {
            threwOrToNat = true;
        }
        RVFL_CHECK(threwOrToNat);

        // 7) Implication into non-subsingleton `(True -> Or A B) -> Nat` rejected
        bool threwImpOrToNat = false;
        try {
            auto orAB = Term::mkApps(Term::mkConst("Or"), {Term::mkVar(1, "A"), Term::mkVar(0, "B")});
            auto impOr = mkArrow(Term::mkConst("True"), orAB);
            env.addAxiom("ImpOr.elim_nat", Term::mkPi("A", prop, Term::mkPi("B", prop, mkArrow(impOr, nat))));
        } catch (const TypeError&) {
            threwImpOrToNat = true;
        }
        RVFL_CHECK(threwImpOrToNat);

        // 8) Single `def`-aliased telescope `def HiddenOrToNat : Type 0 := Or True True -> Nat` rejected
        env.addDef("HiddenOrToNat", Term::mkType(1),
            mkArrow(Term::mkApps(Term::mkConst("Or"), {Term::mkConst("True"), Term::mkConst("True")}), nat));
        bool threwHiddenOrAlias = false;
        try {
            env.addAxiom("bad_hidden_or", Term::mkConst("HiddenOrToNat"));
        } catch (const TypeError&) {
            threwHiddenOrAlias = true;
        }
        RVFL_CHECK(threwHiddenOrAlias);

        // 9) Nested `def`-aliased polymorphic choice (`Choice1` -> `Choice2`) rejected via WHNF telescope unfolding
        env.addDef("Choice1", Term::mkType(1),
            Term::mkPi("P", prop, mkArrow(Term::mkVar(0, "P"), nat)));
        env.addDef("Choice2", Term::mkType(1), Term::mkConst("Choice1"));
        bool threwNestedChoiceAlias = false;
        try {
            env.addAxiom("extract_choice", Term::mkConst("Choice2"));
        } catch (const TypeError&) {
            threwNestedChoiceAlias = true;
        }
        RVFL_CHECK(threwNestedChoiceAlias);
    });

    // 43. [Audit R4 #1] Strict CLI Oracle Exit-Code Enforcement (`--goal` and 1 Input File Mandatory)
    test("Audit R4 #1 Rejection: rvfl.exe Rejects Missing --goal, Missing File, and No-Arg Invocations", [&]() {
        // Physical existence check of binary on disk (dynamic path resolution)
        std::filesystem::path rvflBin = findExecutable("rvfl.exe");
        RVFL_CHECK(!rvflBin.empty() && std::filesystem::exists(rvflBin));

        std::filesystem::path syllogismPath = findProofFile("syllogism.lean");
        RVFL_CHECK(!syllogismPath.empty() && std::filesystem::exists(syllogismPath));

        std::string binStr = rvflBin.string();
        std::string proofStr = syllogismPath.string();

        // CRITICAL AUDIT FIX: Execute the POSITIVE test FIRST so failure of the binary to run/exist
        // does not result in a vacuous pass of the subsequent negative exit-code tests!
        std::string cmdValid = "\"\"" + binStr + "\" \"" + proofStr + "\" --goal Raven.Prover.imp_trans \"(A B C : Prop) -> (A -> B) -> (B -> C) -> A -> C\" >nul 2>&1\"";
        int rcValidGoal = std::system(cmdValid.c_str());
        RVFL_CHECK(rcValidGoal == 0);

        // 1) No arguments -> must exit non-zero
        int rcNoArgs = std::system(("\"\"" + binStr + "\" >nul 2>&1\"").c_str());
        RVFL_CHECK(rcNoArgs != 0);

        // 2) File with valid theorems but WITHOUT `--goal` -> must exit non-zero
        int rcNoGoal = std::system(("\"\"" + binStr + "\" \"" + proofStr + "\" >nul 2>&1\"").c_str());
        RVFL_CHECK(rcNoGoal != 0);

        // 3) `--goal` provided but WITHOUT any `.lean` file (`rvfl.exe --goal nombre "True"`) -> must exit non-zero
        int rcNoFile = std::system(("\"\"" + binStr + "\" --goal Raven.Prover.imp_trans \"True\" >nul 2>&1\"").c_str());
        RVFL_CHECK(rcNoFile != 0);

        // 4) File + `--goal` with wrong proposition -> must exit non-zero
        int rcWrongGoal = std::system(("\"\"" + binStr + "\" \"" + proofStr + "\" --goal Raven.Prover.imp_trans \"True\" >nul 2>&1\"").c_str());
        RVFL_CHECK(rcWrongGoal != 0);
    });

    // 44. [Audit R4 #4 & R5 Claude #5] Context-Threaded Normalization Under Binders (`#reduce fun (n : Nat) => ...`)
    test("Audit R4 #4 & R5 Claude #5: Context-Threaded normalize Under Lam/Pi Binders", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        std::string src = R"(
            #reduce (fun (n : Nat) => n + 0)
            #reduce (fun (n : Nat) => Nat.pred (Nat.succ n))
        )";
        auto stats = LeanParser::verifyLeanSource(env, src, true);
        RVFL_CHECK(stats.commandsExecuted == 2);
        RVFL_CHECK(stats.logs.size() == 2);
        RVFL_CHECK(stats.logs[0].find("==> (fun (n : Nat) => n)") != std::string::npos);
        RVFL_CHECK(stats.logs[1].find("==> (fun (n : Nat) => n)") != std::string::npos);
    });

    // 45. [Audit R4 #5] Lexer & Parser Edge Guards (Unclosed Block Comment `/-`, Empty `forall`, Malformed Dotted Ident)
    test("Audit R4 #5 Rejection: Unclosed Block Comment, Empty forall, and Malformed Dotted Ident", [&]() {
        Environment env;
        env.loadStandardPrelude(true);
        bool threwUnclosedComment = false, threwEmptyForall = false, threwDoubleDot = false, threwTrailingDot = false;
        try {
            LeanParser::verifyLeanSource(env, "/- comentario sin cerrar\ntheorem t : True := True.intro", false);
        } catch (const TypeError&) {
            threwUnclosedComment = true;
        }
        try {
            LeanParser::verifyLeanSource(env, "theorem t : forall , True := True.intro", false);
        } catch (const TypeError&) {
            threwEmptyForall = true;
        }
        try {
            LeanParser::verifyLeanSource(env, "theorem Foo..Bar : True := True.intro", false);
        } catch (const TypeError&) {
            threwDoubleDot = true;
        }
        try {
            LeanParser::verifyLeanSource(env, "theorem Foo. : True := True.intro", false);
        } catch (const TypeError&) {
            threwTrailingDot = true;
        }
        RVFL_CHECK(threwUnclosedComment && threwEmptyForall && threwDoubleDot && threwTrailingDot);
    });

    // ========================================================================
    // ROUND 5 ADVERSARIAL AUDIT TESTS (GPT + Claude — Tests 46..48)
    // ========================================================================

    // 46. [Audit R5 #1 / GPT #1 & Claude #2] Reject Non-Prop Theorems & RLVR Goals (`Nat`, `Prop`, `Type 0`)
    test("Audit R5 #1 (GPT #1 & Claude #2): Reject Non-Prop Theorems & RLVR Goals (Nat, Prop, Type 0)", [&]() {
        Environment env;
        env.loadStandardPrelude(true);

        // 1) Direct `addTheorem` with `Nat : Type 0`, `Prop : Type 0`, `Type 0 : Type 1` must fail
        bool threwAddThmNat = false, threwAddThmProp = false, threwAddThmType0 = false;
        try { env.addTheorem("bad_nat_thm", Term::mkConst("Nat"), Term::mkConst("Nat.zero")); } catch (const TypeError&) { threwAddThmNat = true; }
        try { env.addTheorem("bad_prop_thm", Term::mkProp(), Term::mkConst("True")); } catch (const TypeError&) { threwAddThmProp = true; }
        try { env.addTheorem("bad_type_thm", Term::mkType(1), Term::mkConst("Nat")); } catch (const TypeError&) { threwAddThmType0 = true; }
        RVFL_CHECK(threwAddThmNat && threwAddThmProp && threwAddThmType0);

        // 2) `verifyRLVRTarget` with non-Prop goals `"Nat"`, `"Prop"`, `"Type 0"` must fail
        bool threwGoalNat = false, threwGoalProp = false, threwGoalType0 = false;
        try {
            LeanParser::verifyRLVRTarget("theorem target : Nat := 0", "target", "Nat");
        } catch (const TypeError&) { threwGoalNat = true; }
        try {
            LeanParser::verifyRLVRTarget("theorem target : Prop := True", "target", "Prop");
        } catch (const TypeError&) { threwGoalProp = true; }
        try {
            LeanParser::verifyRLVRTarget("theorem target : Type 0 := Nat", "target", "Type 0");
        } catch (const TypeError&) { threwGoalType0 = true; }
        RVFL_CHECK(threwGoalNat && threwGoalProp && threwGoalType0);

        // 3) CLI `rvfl.exe` with `--goal ... "Nat"` must exit non-zero (dynamic path resolution)
        std::filesystem::path rvflBin = findExecutable("rvfl.exe");
        RVFL_CHECK(!rvflBin.empty() && std::filesystem::exists(rvflBin));
        std::filesystem::path proofPath = findProofFile("syllogism.lean");
        RVFL_CHECK(!proofPath.empty() && std::filesystem::exists(proofPath));
        std::string cmdNatGoal = "\"\"" + rvflBin.string() + "\" \"" + proofPath.string() + "\" --goal Raven.Prover.imp_trans \"Nat\" >nul 2>&1\"";
        int rcCliNatGoal = std::system(cmdNatGoal.c_str());
        RVFL_CHECK(rcCliNatGoal != 0);
    });

    // 47. [Audit R5 #2 / Claude #6] Reject Invisible Zero-Width UTF-8 Outside Comments; Allow BOM at Offset 0
    test("Audit R5 #2 (Claude #6): Reject Zero-Width UTF-8 Outside Comments & Allow BOM at Byte 0", [&]() {
        Environment env1;
        env1.loadStandardPrelude(true);
        // Zero-width space U+200B (\xE2\x80\x8B) outside comments must be rejected
        bool threwZwspInCode = false;
        try {
            std::string badZwsp = "theorem t\xE2\x80\x8B : True := True.intro";
            LeanParser::verifyLeanSource(env1, badZwsp, false);
        } catch (const TypeError&) {
            threwZwspInCode = true;
        }
        RVFL_CHECK(threwZwspInCode);

        // Mid-file UTF-8 BOM U+FEFF (\xEF\xBB\xBF) at i > 0 outside comments must be rejected
        Environment env2;
        env2.loadStandardPrelude(true);
        bool threwMidBom = false;
        try {
            std::string badMidBom = "theorem \xEF\xBB\xBFt : True := True.intro";
            LeanParser::verifyLeanSource(env2, badMidBom, false);
        } catch (const TypeError&) {
            threwMidBom = true;
        }
        RVFL_CHECK(threwMidBom);

        // UTF-8 BOM at byte 0 (i == 0) AND zero-width chars inside `--` comments are permitted
        Environment env3;
        env3.loadStandardPrelude(true);
        std::string validBomAndComment = "\xEF\xBB\xBF-- comentario con \xE2\x80\x8B permitido\ntheorem t_ok : True := True.intro";
        auto stats = LeanParser::verifyLeanSource(env3, validBomAndComment, false);
        RVFL_CHECK(stats.theoremsVerified == 1);
    });

    // 48. [Audit R5 #3 & R8 #1] NDEBUG-Safe RVFL_CHECK, Mixed AST Stress & Thread Stack Safety
    test("Audit R5 #3 & R8 #1: NDEBUG-Safe RVFL_CHECK, Mixed AST Stress & Stack Thread Headroom", [&]() {
        // 1) Verify RVFL_CHECK throws std::runtime_error even when compiled with -DNDEBUG
        bool checkMacroThrew = false;
        try {
            RVFL_CHECK(1 == 2);
        } catch (const std::runtime_error&) {
            checkMacroThrew = true;
        }
        RVFL_CHECK(checkMacroThrew);

        // 2) Mixed AST stress: Nesting App, Lam, Let, and Var beyond MAX_TERM_DEPTH throws FuelExhaustedError
        //    cleanly on standard thread stack without memory corruption or OS stack fault.
        std::atomic<bool> workerCaughtFuel{false};
        std::thread worker([&]() {
            Environment env;
            env.loadStandardPrelude(true);
            Context ctx;
            TermPtr deepMixed = Term::mkConst("Nat.zero");
            for (uint32_t i = 0; i <= MAX_TERM_DEPTH + 16; ++i) {
                if (i % 3 == 0) {
                    deepMixed = Term::mkApp(Term::mkConst("Nat.succ"), deepMixed);
                } else if (i % 3 == 1) {
                    deepMixed = Term::mkLet("y", Term::mkConst("Nat"), Term::mkConst("Nat.zero"), deepMixed);
                } else {
                    deepMixed = Term::mkApp(Term::mkConst("Nat.succ"), deepMixed);
                }
            }
            try {
                LeanKernel::inferType(env, ctx, deepMixed);
            } catch (const FuelExhaustedError& ex) {
                std::string msg = ex.what();
                if (msg.find("Maximum recursion depth exceeded") != std::string::npos ||
                    msg.find("Maximum AST depth exceeded") != std::string::npos) {
                    workerCaughtFuel.store(true);
                }
            }
        });
        worker.join();
        RVFL_CHECK(workerCaughtFuel.load());

        // 3) Dedicated 8 MB Stack Execution: verify execution within runWithDedicatedStack
        bool dedicatedStackPassed = false;
        runWithDedicatedStack(DEFAULT_ORACLE_STACK_SIZE, [&]() {
            Environment env;
            env.loadStandardPrelude(true);
            std::string src = "theorem thm_stack : 100 = 100 := Eq.refl Nat 100";
            auto stats = LeanParser::verifyLeanSource(env, src, false);
            dedicatedStackPassed = (stats.theoremsVerified == 1);
        });
        RVFL_CHECK(dedicatedStackPassed);
    });

    // 49. [Audit R6 Reviewer Counterexample Reproduction & Neutralization]
    // Replicates the exact program reported by the reviewer:
    // 1. Unsealed standard prelude (loadStandardPrelude(false)).
    // 2. Abstract type Empty : Type 0 and eliminator Empty.elim : Empty -> False.
    // 3. Attempt to declare bad_true_elim : True -> (C : Type 0) -> C.
    // 4. Attempt to declare bad_and_elim : (P Q : Prop) -> And P Q -> (C : Type 0) -> C.
    // 5. Attempt to declare bad_not_elim : (P : Prop) -> Not P -> (C : Type 0) -> C.
    // 6. Attempt to declare direct bad_true_to_empty : True -> Empty.
    // Verifies that EVERY ONE of these large elimination attempts throws TypeError and cannot be added.
    test("Audit R6 Reviewer Counterexample Neutralization: bad_true_elim, bad_and_elim, bad_not_elim All Rejected", [&]() {
        Environment env;
        env.loadStandardPrelude(false); // Unsealed environment!

        auto type0 = Term::mkType(1);
        auto prop = Term::mkProp();
        env.addAxiom("Empty", type0);
        env.addAxiom("Empty.elim", mkArrow(Term::mkConst("Empty"), Term::mkConst("False")));

        // 1) bad_true_elim : True -> (C : Type 0) -> C MUST throw TypeError
        bool threwBadTrueElim = false;
        try {
            auto polyC = Term::mkPi("C", type0, Term::mkVar(0, "C"));
            env.addAxiom("bad_true_elim", mkArrow(Term::mkConst("True"), polyC));
        } catch (const TypeError&) {
            threwBadTrueElim = true;
        }
        RVFL_CHECK(threwBadTrueElim);

        // 2) bad_true_to_empty : True -> Empty MUST throw TypeError
        bool threwBadTrueToEmpty = false;
        try {
            env.addAxiom("bad_true_to_empty", mkArrow(Term::mkConst("True"), Term::mkConst("Empty")));
        } catch (const TypeError&) {
            threwBadTrueToEmpty = true;
        }
        RVFL_CHECK(threwBadTrueToEmpty);

        // 3) bad_and_elim : (P Q : Prop) -> And P Q -> (C : Type 0) -> C MUST throw TypeError
        bool threwBadAndElim = false;
        try {
            auto andPQ = Term::mkApps(Term::mkConst("And"), {Term::mkVar(1, "P"), Term::mkVar(0, "Q")});
            auto polyC = Term::mkPi("C", type0, Term::mkVar(0, "C"));
            auto badAndType = Term::mkPi("P", prop, Term::mkPi("Q", prop, mkArrow(andPQ, polyC)));
            env.addAxiom("bad_and_elim", badAndType);
        } catch (const TypeError&) {
            threwBadAndElim = true;
        }
        RVFL_CHECK(threwBadAndElim);

        // 4) bad_not_elim : (P : Prop) -> Not P -> (C : Type 0) -> C MUST throw TypeError
        bool threwBadNotElim = false;
        try {
            auto notP = Term::mkApp(Term::mkConst("Not"), Term::mkVar(0, "P"));
            auto polyC = Term::mkPi("C", type0, Term::mkVar(0, "C"));
            auto badNotType = Term::mkPi("P", prop, mkArrow(notP, polyC));
            env.addAxiom("bad_not_elim", badNotType);
        } catch (const TypeError&) {
            threwBadNotElim = true;
        }
        RVFL_CHECK(threwBadNotElim);

        // 5) Nested def-alias: def BadTrueAlias := True -> (C : Type 0) -> C; axiom bad : BadTrueAlias MUST throw TypeError
        env.addDef("BadTrueAlias", Term::mkType(2),
            mkArrow(Term::mkConst("True"), Term::mkPi("C", type0, Term::mkVar(0, "C"))));
        bool threwBadTrueAlias = false;
        try {
            env.addAxiom("bad_aliased_true", Term::mkConst("BadTrueAlias"));
        } catch (const TypeError&) {
            threwBadTrueAlias = true;
        }
        RVFL_CHECK(threwBadTrueAlias);

        // 6) Invariant: 'bad_true_elim' was never added to the environment
        RVFL_CHECK(env.find("bad_true_elim") == nullptr);
        RVFL_CHECK(env.find("bad_true_to_empty") == nullptr);
        RVFL_CHECK(env.find("bad_and_elim") == nullptr);
        RVFL_CHECK(env.find("bad_not_elim") == nullptr);
    });

    // 50. [Audit R7 Architectural TCB Demarcation: Sealed Oracle vs Unsealed Permissive Environment]
    // Rigorously demonstrates the foundational soundness boundary of the RVFL RLVR Oracle:
    // 1. In an unsealed environment (loadStandardPrelude(false)), arbitrary user axioms can introduce
    //    classical or inconsistent principles if the user explicitly asserts them (e.g., `axiom bad : (C : Type 0) -> C`
    //    or `axiom falso : False`). The kernel accepts `bad` in unsealed mode because it is a valid Sort-inhabiting type.
    // 2. In a sealed environment (loadStandardPrelude(true), as used exclusively by the RLVR Oracle),
    //    attempting to declare ANY new axiom (including `bad : (C : Type 0) -> C` or `falso : False`)
    //    is categorically rejected with TypeError ("Entorno sellado: prohibido declarar nuevos axiomas").
    // 3. In the CLI parser (`LeanParser::verifyLeanSource` with allowAxioms = false), attempting to declare
    //    `axiom bad : ...` throws TypeError immediately.
    // 4. In `verifyRLVRTarget`, candidate files attempting to smuggle axioms are rejected fail-closed.
    // This empirically proves that RLVR soundness is anchored in the Sealed Prelude + Fail-Closed Parser,
    // not on heuristic syntactic pattern matching of arbitrary open axioms.
    test("Audit R7 TCB Demarcation: Unsealed Axiom Permissiveness vs Sealed RLVR Oracle Absolute Defense", [&]() {
        auto type0 = Term::mkType(1);
        auto polyC = Term::mkPi("C", type0, Term::mkVar(0, "C"));

        // 1) In UNSEALED environment, user can declare `bad : (C : Type 0) -> C`
        Environment unsealedEnv;
        unsealedEnv.loadStandardPrelude(false);
        unsealedEnv.addAxiom("bad", polyC);
        RVFL_CHECK(unsealedEnv.find("bad") != nullptr);

        // 2) In SEALED environment (RLVR Oracle mode), `addAxiom("bad", ...)` MUST throw TypeError
        Environment sealedEnv;
        sealedEnv.loadStandardPrelude(true);
        bool threwInSealedEnv = false;
        try {
            sealedEnv.addAxiom("bad", polyC);
        } catch (const TypeError&) {
            threwInSealedEnv = true;
        }
        RVFL_CHECK(threwInSealedEnv);
        RVFL_CHECK(sealedEnv.find("bad") == nullptr);

        // 3) In Parser with allowAxioms = false (Oracle Candidate Verification), parser MUST reject `axiom bad`
        Environment parserEnv;
        parserEnv.loadStandardPrelude(true);
        bool threwInParser = false;
        try {
            LeanParser::verifyLeanSource(parserEnv, "axiom bad : (C : Type 0) -> C", false);
        } catch (const TypeError&) {
            threwInParser = true;
        }
        RVFL_CHECK(threwInParser);

        // 4) In RLVR Target Verification, candidate with `axiom bad` MUST be rejected fail-closed
        bool threwInRLVR = false;
        try {
            LeanParser::verifyRLVRTarget("axiom bad : (C : Type 0) -> C\ntheorem target : True := True.intro", "target", "True");
        } catch (const TypeError&) {
            threwInRLVR = true;
        }
        RVFL_CHECK(threwInRLVR);
    });

    // 51. [Audit R8 #2] Environment Saturation Cota (MAX_ENVIRONMENT_DECLS = 10000) & Step Budget
    test("Audit R8 #2: Environment Capacity Limit (MAX_ENVIRONMENT_DECLS = 10000) Enforced Fail-Closed", [&]() {
        Environment env;
        env.loadStandardPrelude(false); // ~27 declarations loaded
        size_t initialSize = env.size();
        RVFL_CHECK(initialSize < 100);

        bool caughtMaxEnv = false;
        size_t declIndex = 0;
        try {
            while (true) {
                std::string name = "ax_fill_" + std::to_string(declIndex++);
                env.addAxiom(name, Term::mkProp());
            }
        } catch (const FuelExhaustedError& ex) {
            std::string msg = ex.what();
            if (msg.find("MAX_ENVIRONMENT_DECLS = 10000") != std::string::npos) {
                caughtMaxEnv = true;
            }
        }
        RVFL_CHECK(caughtMaxEnv);
        RVFL_CHECK(env.size() == Environment::MAX_ENVIRONMENT_DECLS);

        // Subsequent addTheorem or addDef MUST also throw FuelExhaustedError
        bool threwSubsequentThm = false;
        try {
            env.addTheorem("extra_thm", Term::mkConst("True"), Term::mkConst("True.intro"));
        } catch (const FuelExhaustedError&) {
            threwSubsequentThm = true;
        }
        RVFL_CHECK(threwSubsequentThm);
    });

    // 52. [Audit R8 #3] Goal Proposition Precedence Parsing, AST Elaboration & Cryptographic SHA-256 Hashing
    test("Audit R8 #3: Goal Precedences (+, *, =, ->), Canonical AST Elaboration & SHA-256 Hash", [&]() {
        Environment env;
        env.loadStandardPrelude(true);

        // 1) Precedence: '+' is left-associative -> 1 + 2 + 3 = 6
        TermPtr p1 = LeanParser::parseClosedProposition(env, "1 + 2 + 3 = 6");
        std::string s1 = LeanKernel::toString(p1);
        RVFL_CHECK(s1 == "(((Eq Nat) ((Nat.add ((Nat.add 1) 2)) 3)) 6)");

        // 2) Precedence: '*' binds tighter than '+' -> 2 + 3 * 4 = 14
        TermPtr p2 = LeanParser::parseClosedProposition(env, "2 + 3 * 4 = 14");
        std::string s2 = LeanKernel::toString(p2);
        RVFL_CHECK(s2 == "(((Eq Nat) ((Nat.add 2) ((Nat.mul 3) 4))) 14)");

        // 3) Precedence: '=' binds looser than '+' and '*' -> A = B + C
        TermPtr p3 = LeanParser::parseClosedProposition(env, "(A B C : Nat) -> A = B + C");
        std::string s3 = LeanKernel::toString(p3);
        RVFL_CHECK(s3 == "((A : Nat) -> ((B : Nat) -> ((C : Nat) -> (((Eq Nat) A) ((Nat.add B) C)))))");

        // 4) Precedence: '->' is right-associative
        TermPtr p4 = LeanParser::parseClosedProposition(env, "(A B C : Prop) -> (A -> B) -> (B -> C) -> A -> C");
        std::string s4 = LeanKernel::toString(p4);
        RVFL_CHECK(s4 == "((A : Prop) -> ((B : Prop) -> ((C : Prop) -> ((A -> B) -> ((B -> C) -> (A -> C))))))");

        // 5) verifyRLVRTarget elaborates goal AST, computes SHA-256 fingerprint, and returns structured result
        std::string candidateSrc = "theorem imp_trans (A B C : Prop) (h1 : A -> B) (h2 : B -> C) (ha : A) : C := h2 (h1 ha)";
        RLVRVerificationResult res = LeanParser::verifyRLVRTarget(
            candidateSrc, "imp_trans", "(A B C : Prop) -> (A -> B) -> (B -> C) -> A -> C");
        RVFL_CHECK(res.verified);
        RVFL_CHECK(res.elaboratedGoalProp == s4);
        RVFL_CHECK(!res.elaboratedGoalHash.empty() && res.elaboratedGoalHash.size() == 64);
        RVFL_CHECK(res.stats.theoremsVerified == 1);
    });

    // 53. [Audit R8 #4] Deep Peano Numeral Arithmetic (500=500, 250+250=500, 22*22=484) & Fuel Consumption
    test("Audit R8 #4: Deep Peano Arithmetic (500=500, 250+250=500, 22*22=484) & Step Fuel Audit", [&]() {
        Environment env;
        env.loadStandardPrelude(true);

        std::string peanoSuite = R"(
            theorem peano_refl : 500 = 500 := Eq.refl Nat 500
            theorem peano_add  : 250 + 250 = 500 := Eq.refl Nat 500
            theorem peano_mul  : 22 * 22 = 484 := Eq.refl Nat 484
        )";

        auto t0 = std::chrono::high_resolution_clock::now();
        auto stats = LeanParser::verifyLeanSource(env, peanoSuite, true);
        auto t1 = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        RVFL_CHECK(stats.theoremsVerified == 3);
        uint64_t steps = env.getGlobalStepsConsumed();
        std::cout << "(steps: " << steps << ") " << std::flush;
        RVFL_CHECK(steps > 0 && steps < 100000);
        (void)ms;
    });

    auto tEnd = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();

    std::cout << "\n====================================================================\n";
    std::cout << "  RESULT: " << passed << " / " << total << " ISOLATED TESTS PASSED (" << elapsedMs << " ms)\n";
    if (passed == total) {
        std::cout << "  STATUS: RVFL / LEAN-RAVEN KERNEL v2.13 ALL " << total << " TESTS PASSED (Empirical Silicon Proof Matrix)\n";
    } else {
        std::cout << "  STATUS: RVFL / LEAN-RAVEN KERNEL v2.13 FAILED (" << (total - passed) << " failures)\n";
    }
    std::cout << "====================================================================\n";

    return (passed == total) ? 0 : 1;
}
