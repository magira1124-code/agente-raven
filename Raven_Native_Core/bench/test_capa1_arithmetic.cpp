// ============================================================================
// RAVEN DEDUCTIVE KERNEL CIC C++20 — CAPA 1 ARITMETICA FORMAL
// Verificacion en frio de las 3 primeras metas:
//   1. zero_mul   : forall y, mul zero y = zero
//   2. mul_zero   : forall n, mul n zero = zero
//   3. add_assoc  : forall a b c, (a + b) + c = a + (b + c)
// Cero axiomas espejo — Deduccion inductiva pura con nat_ind y eq_subst
// ============================================================================

#include "../include/lean/LeanRavenKernel_RFV20.hpp"
#include "../include/lean/RavenFormalVerifier.hpp"
#include <iostream>
#include <chrono>
#include <cassert>

using namespace Raven;
using namespace Raven::Core::Lean;

struct Capa1EvalResult {
    std::string goal_id;
    std::string trajectory_type; // REF, MISMATCH, TYPE_ERR
    double reward;
    std::string result_code;
    std::string detail;
    double elapsed_us;

    void printJson() const {
        std::cout << "{\n"
                  << "  \"goal\": \"" << goal_id << "\",\n"
                  << "  \"trajectory\": \"" << trajectory_type << "\",\n"
                  << "  \"result\": \"" << result_code << "\",\n"
                  << "  \"reward\": " << reward << ",\n"
                  << "  \"detail\": \"" << escapeJson(detail) << "\",\n"
                  << "  \"elapsed_us\": " << elapsed_us << "\n"
                  << "}" << std::endl;
    }
};

int main() {
    std::cout << "================================================================" << std::endl;
    std::cout << "   RAVEN CIC C++20 — CAPA 1 ARITMETICA FORMAL (VERIFICACION EN FRIO)" << std::endl;
    std::cout << "================================================================" << std::endl;

    Environment env = FormalVerifier::createSealedPrelude();
    std::vector<Capa1EvalResult> results;

    // ========================================================================
    // META 021: zero_mul : forall y : Nat, Eq Nat (mul zero y) zero
    // ========================================================================
    std::cout << "\n=== [META 021: zero_mul] ===" << std::endl;
    auto zeroMulGoal = Term::mkPi("y", Term::mkConst("Nat"),
        Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                Term::mkApp(Term::mkApp(Term::mkConst("mul"), Term::mkConst("zero")), Term::mkVar(0, "y"))
            ),
            Term::mkConst("zero")
        )
    );

    // Ref 1: fun y => refl Nat zero
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto refTerm = Term::mkLam("y", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("zero"))
        );
        auto res = FormalVerifier::verifyGoal(env, refTerm, "zero_mul", zeroMulGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"zero_mul", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun y => refl Nat y
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("y", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(0, "y"))
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "zero_mul", zeroMulGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"zero_mul", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: fun y => refl Nat True
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("y", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("True"))
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "zero_mul", zeroMulGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"zero_mul", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 022: mul_zero : forall n : Nat, Eq Nat (mul n zero) zero
    // ========================================================================
    std::cout << "\n=== [META 022: mul_zero] ===" << std::endl;
    auto mulZeroGoal = Term::mkPi("n", Term::mkConst("Nat"),
        Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                Term::mkApp(Term::mkApp(Term::mkConst("mul"), Term::mkVar(0, "n")), Term::mkConst("zero"))
            ),
            Term::mkConst("zero")
        )
    );

    // Ref 1: nat_ind P base step
    TermPtr mulZeroMaster = nullptr;
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto P = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("mul"), Term::mkVar(0, "z")), Term::mkConst("zero"))
                ),
                Term::mkConst("zero")
            )
        );
        auto base = Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("zero"));
        
        auto P_k = Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                Term::mkApp(Term::mkApp(Term::mkConst("mul"), Term::mkVar(0, "k")), Term::mkConst("zero"))
            ),
            Term::mkConst("zero")
        );
        auto step = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("ih", P_k, Term::mkVar(0, "ih"))
        );

        auto refTerm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("nat_ind"), P),
                base
            ),
            step
        );
        mulZeroMaster = refTerm;

        auto res = FormalVerifier::verifyGoal(env, refTerm, "mul_zero", mulZeroGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_zero", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun n => refl Nat n
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(0, "n"))
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "mul_zero", mulZeroGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_zero", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkConst("mul_zero_non_existent_axiom")
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "mul_zero", mulZeroGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_zero", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 023: add_assoc : forall a b c : Nat, Eq Nat (add (add a b) c) (add a (add b c))
    // ========================================================================
    std::cout << "\n=== [META 023: add_assoc] ===" << std::endl;
    auto addAssocGoal = Term::mkPi("a", Term::mkConst("Nat"),
        Term::mkPi("b", Term::mkConst("Nat"),
            Term::mkPi("c", Term::mkConst("Nat"),
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                        Term::mkApp(Term::mkApp(Term::mkConst("add"), 
                            Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "a")), Term::mkVar(1, "b"))),
                            Term::mkVar(0, "c"))
                    ),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "a")),
                        Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "b")), Term::mkVar(0, "c")))
                )
            )
        )
    );

    // Ref 1: Induccion pura en 'a' con base refl y paso por eq_subst
    TermPtr addAssocMaster = nullptr;
    {
        auto t0 = std::chrono::high_resolution_clock::now();

        auto P_a = Term::mkLam("a_var", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), 
                        Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "a_var")), Term::mkVar(2, "b"))),
                        Term::mkVar(1, "c"))
                ),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "a_var")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "b")), Term::mkVar(1, "c")))
            )
        );

        auto base = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "b")), Term::mkVar(0, "c"))
        );

        auto L = Term::mkApp(Term::mkApp(Term::mkConst("add"), 
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkVar(3, "b"))),
                    Term::mkVar(2, "c"));
        auto R = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(3, "b")), Term::mkVar(2, "c")));

        auto P_k = Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), 
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "k")), Term::mkVar(2, "b"))),
                    Term::mkVar(1, "c"))
            ),
            Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "k")),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "b")), Term::mkVar(1, "c")))
        );

        auto L_lift1 = Term::mkApp(Term::mkApp(Term::mkConst("add"), 
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "k")), Term::mkVar(4, "b"))),
                    Term::mkVar(3, "c"));
        auto Q = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), L_lift1)
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "z"))
            )
        );

        auto base_Q = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), L)
        );

        auto step_body = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            Q
                        ),
                        L
                    ),
                    R
                ),
                Term::mkVar(0, "ih")
            ),
            base_Q
        );

        auto step = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("ih", P_k, step_body)
        );

        auto nat_ind_applied = Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("nat_ind"), P_a),
                base
            ),
            step
        );

        auto proofInside = Term::mkApp(nat_ind_applied, Term::mkVar(2, "a"));
        auto refTerm = Term::mkLam("a", Term::mkConst("Nat"),
            Term::mkLam("b", Term::mkConst("Nat"),
                Term::mkLam("c", Term::mkConst("Nat"), proofInside)
            )
        );
        addAssocMaster = refTerm;

        auto res = FormalVerifier::verifyGoal(env, refTerm, "add_assoc", addAssocGoal, 10000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_assoc", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun a b c => refl Nat a
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("a", Term::mkConst("Nat"),
            Term::mkLam("b", Term::mkConst("Nat"),
                Term::mkLam("c", Term::mkConst("Nat"),
                    Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(2, "a"))
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "add_assoc", addAssocGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_assoc", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: fun a b c => refl Nat True
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("a", Term::mkConst("Nat"),
            Term::mkLam("b", Term::mkConst("Nat"),
                Term::mkLam("c", Term::mkConst("Nat"),
                    Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("True"))
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "add_assoc", addAssocGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_assoc", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 024: succ_inj : forall n m : Nat, Eq Nat (succ n) (succ m) -> Eq Nat n m
    // ========================================================================
    std::cout << "\n=== [META 024: succ_inj] ===" << std::endl;
    auto succInjGoal = Term::mkPi("n", Term::mkConst("Nat"),
        Term::mkPi("m", Term::mkConst("Nat"),
            mkArrow(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "n"))
                    ),
                    Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m"))
                ),
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                        Term::mkVar(1, "n")
                    ),
                    Term::mkVar(0, "m")
                )
            )
        )
    );

    // Ref 1: eq_subst Nat (fun z => Eq Nat n (pred z)) (succ n) (succ m) h (refl Nat n)
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto P = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkVar(3, "n")
                ),
                Term::mkApp(Term::mkConst("pred"), Term::mkVar(0, "z"))
            )
        );

        auto x = Term::mkApp(Term::mkConst("succ"), Term::mkVar(2, "n"));
        auto y = Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "m"));
        auto base_P = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkVar(2, "n")
        );

        auto proofBody = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            P
                        ),
                        x
                    ),
                    y
                ),
                Term::mkVar(0, "h")
            ),
            base_P
        );

        auto refTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkLam("h", 
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                            Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "n"))
                        ),
                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m"))
                    ),
                    proofBody
                )
            )
        );

        auto res = FormalVerifier::verifyGoal(env, refTerm, "succ_inj", succInjGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"succ_inj", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun n m h => refl Nat n
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkLam("h",
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                            Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "n"))
                        ),
                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m"))
                    ),
                    Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(2, "n"))
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "succ_inj", succInjGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"succ_inj", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkLam("h",
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                            Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "n"))
                        ),
                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m"))
                    ),
                    Term::mkConst("succ_inj_axiom_fake")
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "succ_inj", succInjGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"succ_inj", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 025: zero_ne_succ : forall n : Nat, Eq Nat zero (succ n) -> False
    // ========================================================================
    std::cout << "\n=== [META 025: zero_ne_succ] ===" << std::endl;
    auto zeroNeSuccGoal = Term::mkPi("n", Term::mkConst("Nat"),
        mkArrow(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkConst("zero")
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "n"))
            ),
            Term::mkConst("False")
        )
    );

    // Ref 1: eq_subst Nat nat_discrim zero (succ n) h trivial
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto P = Term::mkConst("nat_discrim");
        auto x = Term::mkConst("zero");
        auto y = Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "n"));
        auto base_P = Term::mkConst("trivial");

        auto proofBody = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            P
                        ),
                        x
                    ),
                    y
                ),
                Term::mkVar(0, "h")
            ),
            base_P
        );

        auto refTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("h",
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                        Term::mkConst("zero")
                    ),
                    Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "n"))
                ),
                proofBody
            )
        );

        auto res = FormalVerifier::verifyGoal(env, refTerm, "zero_ne_succ", zeroNeSuccGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"zero_ne_succ", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun n h => refl Nat n
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("h",
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                        Term::mkConst("zero")
                    ),
                    Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "n"))
                ),
                Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkVar(1, "n"))
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "zero_ne_succ", zeroNeSuccGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"zero_ne_succ", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("h",
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                        Term::mkConst("zero")
                    ),
                    Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "n"))
                ),
                Term::mkConst("zero_ne_succ_fake_axiom")
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "zero_ne_succ", zeroNeSuccGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"zero_ne_succ", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 026: add_succ_right : forall n m : Nat, Eq Nat (add n (succ m)) (succ (add n m))
    // ========================================================================
    std::cout << "\n=== [META 026: add_succ_right] ===" << std::endl;
    auto addSuccRightGoal = Term::mkPi("n", Term::mkConst("Nat"),
        Term::mkPi("m", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "n")),
                        Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m")))
                ),
                Term::mkApp(Term::mkConst("succ"),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "n")), Term::mkVar(0, "m")))
            )
        )
    );

    // Ref: Induccion en 'n' con base refl y paso por eq_subst
    TermPtr addSuccRightProof = nullptr;
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto P_asr = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "x")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "m")))
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "x")), Term::mkVar(1, "m")))
            )
        );
        auto base_asr = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m"))
        );
        auto L_domain = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "k")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "m")));
        auto R_domain = Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "k")), Term::mkVar(1, "m")));
        auto P_k_domain = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), L_domain), R_domain);

        auto L_body = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(2, "m")));
        auto R_body = Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkVar(2, "m")));

        auto L_in_Q = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "k")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(3, "m")));
        auto Q_asr = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), L_in_Q)
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "z"))
            )
        );
        auto base_Q_asr = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), L_body)
        );
        auto stepBody_asr = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            Q_asr
                        ),
                        L_body
                    ),
                    R_body
                ),
                Term::mkVar(0, "ih")
            ),
            base_Q_asr
        );
        auto step_asr = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("ih", P_k_domain, stepBody_asr)
        );
        auto indCall_asr = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_asr),
                    base_asr
                ),
                step_asr
            ),
            Term::mkVar(1, "n")
        );
        addSuccRightProof = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"), indCall_asr)
        );

        auto res = FormalVerifier::verifyGoal(env, addSuccRightProof, "add_succ_right", addSuccRightGoal, 10000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_succ_right", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun n m => refl Nat (succ m)
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkApp(
                    Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "m"))
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "add_succ_right", addSuccRightGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_succ_right", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkLam("m", Term::mkConst("Nat"),
                Term::mkConst("add_succ_right_fake_axiom")
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "add_succ_right", addSuccRightGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_succ_right", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 027: add_comm : forall a b : Nat, Eq Nat (add a b) (add b a)
    // ========================================================================
    std::cout << "\n=== [META 027: add_comm] ===" << std::endl;
    auto addCommGoal = Term::mkPi("a", Term::mkConst("Nat"),
        Term::mkPi("b", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "a")), Term::mkVar(0, "b"))
                ),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "b")), Term::mkVar(1, "a"))
            )
        )
    );

    // Ref: Induccion en 'a' con base invertida de add_zero y paso por add_succ_right + eq_trans
    TermPtr addCommMaster = nullptr;
    {
        auto t0 = std::chrono::high_resolution_clock::now();

        // 1. Reconstruir add_zero master (Goal 017)
        auto pPred = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "x")), Term::mkConst("zero"))
                ),
                Term::mkVar(0, "x")
            )
        );
        auto baseProof = Term::mkApp(Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")), Term::mkConst("zero"));
        auto qSubstPred = Term::mkLam("w", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "k")), Term::mkConst("zero")))
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "w"))
            )
        );
        auto baseReflStep = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkConst("zero")))
        );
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
        auto stepProof = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("ih",
                Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "k")), Term::mkConst("zero"))),
                    Term::mkVar(0, "k")),
                stepSubst
            )
        );
        auto addZeroProofMaster = Term::mkLam("n", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(Term::mkConst("nat_ind"), pPred),
                        baseProof
                    ),
                    stepProof
                ),
                Term::mkVar(0, "n")
            )
        );

        // Predicado de induccion: P_comm(x) := Eq Nat (add x b) (add b x)
        auto P_comm = Term::mkLam("x", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "x")), Term::mkVar(1, "b"))
                ),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "b")), Term::mkVar(0, "x"))
            )
        );

        // Caso base: b = add b 0 (simetria de add_zero b)
        auto h_az = Term::mkApp(addZeroProofMaster, Term::mkVar(0, "b"));
        auto X_base = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "b")), Term::mkConst("zero"));
        auto Y_base = Term::mkVar(0, "b");
        auto P_symm_base = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkVar(0, "z")
                ),
                Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "b")), Term::mkConst("zero"))
            )
        );
        auto base_refl_symm = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            X_base
        );
        auto base_comm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            P_symm_base
                        ),
                        X_base
                    ),
                    Y_base
                ),
                h_az
            ),
            base_refl_symm
        );

        // Paso inductivo:
        auto L_comm_dom = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(0, "k")), Term::mkVar(1, "b"));
        auto R_comm_dom = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "b")), Term::mkVar(0, "k"));
        auto P_k_comm = Term::mkApp(Term::mkApp(Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")), L_comm_dom), R_comm_dom);

        auto L_comm_body = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(1, "k")), Term::mkVar(2, "b"));
        auto R_comm_body = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "b")), Term::mkVar(1, "k"));

        auto L_in_Qsucc = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "k")), Term::mkVar(3, "b"));
        auto Q_succ = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), L_in_Qsucc)
                ),
                Term::mkApp(Term::mkConst("succ"), Term::mkVar(0, "z"))
            )
        );
        auto base_refl_succ = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            Term::mkApp(Term::mkConst("succ"), L_comm_body)
        );
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            Q_succ
                        ),
                        L_comm_body
                    ),
                    R_comm_body
                ),
                Term::mkVar(0, "ih")
            ),
            base_refl_succ
        );

        auto h_asr = Term::mkApp(Term::mkApp(addSuccRightProof, Term::mkVar(2, "b")), Term::mkVar(1, "k"));
        auto U_asr = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "b")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(1, "k")));
        auto V_asr = Term::mkApp(Term::mkConst("succ"), Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(2, "b")), Term::mkVar(1, "k")));

        auto U_in_Qsymm2 = Term::mkApp(Term::mkApp(Term::mkConst("add"), Term::mkVar(3, "b")), Term::mkApp(Term::mkConst("succ"), Term::mkVar(2, "k")));
        auto Q_symm2 = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkVar(0, "z")
                ),
                U_in_Qsymm2
            )
        );
        auto base_refl_symm2 = Term::mkApp(
            Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
            U_asr
        );
        auto h2 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            Q_symm2
                        ),
                        U_asr
                    ),
                    V_asr
                ),
                h_asr
            ),
            base_refl_symm2
        );

        auto Q_trans = Term::mkLam("z", Term::mkConst("Nat"),
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("Eq"), Term::mkConst("Nat")),
                    Term::mkApp(Term::mkConst("succ"), L_in_Qsucc)
                ),
                Term::mkVar(0, "z")
            )
        );
        auto h3 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), Term::mkConst("Nat")),
                            Q_trans
                        ),
                        V_asr
                    ),
                    U_asr
                ),
                h2
            ),
            h1
        );

        auto step_comm = Term::mkLam("k", Term::mkConst("Nat"),
            Term::mkLam("ih", P_k_comm, h3)
        );

        auto indCall_comm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_comm),
                    base_comm
                ),
                step_comm
            ),
            Term::mkVar(1, "a")
        );

        auto addCommProof = Term::mkLam("a", Term::mkConst("Nat"),
            Term::mkLam("b", Term::mkConst("Nat"), indCall_comm)
        );
        addCommMaster = addCommProof;

        auto res = FormalVerifier::verifyGoal(env, addCommProof, "add_comm", addCommGoal, 20000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_comm", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun a b => refl Nat a
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("a", Term::mkConst("Nat"),
            Term::mkLam("b", Term::mkConst("Nat"),
                Term::mkApp(
                    Term::mkApp(Term::mkConst("refl"), Term::mkConst("Nat")),
                    Term::mkVar(1, "a")
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "add_comm", addCommGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_comm", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("a", Term::mkConst("Nat"),
            Term::mkLam("b", Term::mkConst("Nat"),
                Term::mkConst("add_comm_fake_axiom")
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "add_comm", addCommGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_comm", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 028: mul_succ_right : forall n m : Nat, Eq Nat (mul n (succ m)) (add n (mul n m))
    // ========================================================================
    std::cout << "\n=== [META 028: mul_succ_right] ===" << std::endl;
    auto nat = Term::mkConst("Nat");
    auto zero = Term::mkConst("zero");
    auto succ = Term::mkConst("succ");
    auto add = Term::mkConst("add");
    auto mul = Term::mkConst("mul");
    auto eq = Term::mkConst("Eq");

    auto succM_goal = Term::mkApp(succ, Term::mkVar(0, "m"));
    auto mulNSuccM = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "n")), succM_goal);
    auto mulNM = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "n")), Term::mkVar(0, "m"));
    auto addNMulNM = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "n")), mulNM);
    auto eqGoal_msr = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulNSuccM), addNMulNM);
    auto mulSuccRightGoal = Term::mkPi("n", nat, Term::mkPi("m", nat, eqGoal_msr));

    TermPtr mulSuccRightMaster = nullptr;
    // Ref: Induccion en 'n' usando add_assoc y add_comm
    {
        auto t0 = std::chrono::high_resolution_clock::now();

        auto P_msr = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkApp(succ, Term::mkVar(1, "m")))
                ),
                Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkVar(1, "m")))
            )
        );

        auto base_msr = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), zero);

        auto P_k_dom = Term::mkApp(
            Term::mkApp(
                Term::mkApp(eq, nat),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")), Term::mkApp(succ, Term::mkVar(1, "m")))
            ),
            Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")), Term::mkVar(1, "m")))
        );

        auto k_term = Term::mkVar(1, "k");
        auto ih_term = Term::mkVar(0, "ih");
        auto m_term = Term::mkVar(2, "m");
        auto Y_term = Term::mkApp(Term::mkApp(mul, k_term), m_term);

        auto L0 = Term::mkApp(Term::mkApp(mul, Term::mkApp(succ, k_term)), Term::mkApp(succ, m_term));

        auto L0_in_Q1 = Term::mkApp(Term::mkApp(mul, Term::mkApp(succ, Term::mkVar(2, "k"))), Term::mkApp(succ, Term::mkVar(3, "m")));
        auto Q1 = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    L0_in_Q1
                ),
                Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(3, "m")), Term::mkVar(0, "z")))
            )
        );
        auto base_refl_L0 = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), L0);
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q1
                        ),
                        Term::mkApp(Term::mkApp(mul, k_term), Term::mkApp(succ, m_term))
                    ),
                    Term::mkApp(Term::mkApp(add, k_term), Y_term)
                ),
                ih_term
            ),
            base_refl_L0
        );

        auto T1 = Term::mkApp(Term::mkApp(add, m_term), Term::mkApp(Term::mkApp(add, k_term), Y_term));
        auto T2 = Term::mkApp(Term::mkApp(add, Term::mkApp(Term::mkApp(add, m_term), k_term)), Y_term);
        auto T3 = Term::mkApp(Term::mkApp(add, Term::mkApp(Term::mkApp(add, k_term), m_term)), Y_term);
        auto T4 = Term::mkApp(Term::mkApp(add, k_term), Term::mkApp(Term::mkApp(add, m_term), Y_term));

        auto h_assoc1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(addAssocMaster, m_term),
                k_term
            ),
            Y_term
        );
        auto T2_in_Qsymm1 = Term::mkApp(Term::mkApp(add, Term::mkApp(Term::mkApp(add, Term::mkVar(3, "m")), Term::mkVar(2, "k"))), Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "k")), Term::mkVar(3, "m")));
        auto Q_symm1 = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(0, "z")
                ),
                T2_in_Qsymm1
            )
        );
        auto base_refl_T2 = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), T2);
        auto h_assoc1_symm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_symm1
                        ),
                        T2
                    ),
                    T1
                ),
                h_assoc1
            ),
            base_refl_T2
        );

        auto h_comm_mk = Term::mkApp(Term::mkApp(addCommMaster, m_term), k_term);
        auto T2_in_Qcomm = T2_in_Qsymm1;
        auto Y_in_Qcomm = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "k")), Term::mkVar(3, "m"));
        auto Q_comm = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    T2_in_Qcomm
                ),
                Term::mkApp(Term::mkApp(add, Term::mkVar(0, "w")), Y_in_Qcomm)
            )
        );
        auto h_comm_app = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_comm
                        ),
                        Term::mkApp(Term::mkApp(add, m_term), k_term)
                    ),
                    Term::mkApp(Term::mkApp(add, k_term), m_term)
                ),
                h_comm_mk
            ),
            base_refl_T2
        );

        auto h_assoc2 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(addAssocMaster, k_term),
                m_term
            ),
            Y_term
        );

        auto T1_in_Qtr1 = Term::mkApp(Term::mkApp(add, Term::mkVar(3, "m")), Term::mkApp(Term::mkApp(add, Term::mkVar(2, "k")), Y_in_Qcomm));
        auto Q_tr1 = Term::mkLam("v", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    T1_in_Qtr1
                ),
                Term::mkVar(0, "v")
            )
        );
        auto h_13 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_tr1
                        ),
                        T2
                    ),
                    T3
                ),
                h_comm_app
            ),
            h_assoc1_symm
        );

        auto Q_tr2 = Q_tr1;
        auto h_14 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_tr2
                        ),
                        T3
                    ),
                    T4
                ),
                h_assoc2
            ),
            h_13
        );

        auto Q_succ = Term::mkLam("u", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(succ, T1_in_Qtr1)
                ),
                Term::mkApp(succ, Term::mkVar(0, "u"))
            )
        );
        auto base_refl_succT1 = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), Term::mkApp(succ, T1));
        auto h_succ14 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_succ
                        ),
                        T1
                    ),
                    T4
                ),
                h_14
            ),
            base_refl_succT1
        );

        auto Q_tr3 = Term::mkLam("v", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    L0_in_Q1
                ),
                Term::mkVar(0, "v")
            )
        );
        auto succT1 = Term::mkApp(succ, T1);
        auto succT4 = Term::mkApp(succ, T4);
        auto h_step_final = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_tr3
                        ),
                        succT1
                    ),
                    succT4
                ),
                h_succ14
            ),
            h1
        );

        auto step_msr = Term::mkLam("k", nat,
            Term::mkLam("ih", P_k_dom, h_step_final)
        );

        auto indCall_msr = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_msr),
                    base_msr
                ),
                step_msr
            ),
            Term::mkVar(1, "n")
        );

        mulSuccRightMaster = Term::mkLam("n", nat,
            Term::mkLam("m", nat, indCall_msr)
        );

        auto res = FormalVerifier::verifyGoal(env, mulSuccRightMaster, "mul_succ_right", mulSuccRightGoal, 30000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_succ_right", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun n m => refl Nat n
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), Term::mkVar(1, "n"))
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "mul_succ_right", mulSuccRightGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_succ_right", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkConst("mul_succ_right_fake_axiom")
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "mul_succ_right", mulSuccRightGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_succ_right", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 030: add_mul_distrib : forall a b c : Nat, Eq Nat (mul (add a b) c) (add (mul a c) (mul b c))
    // ========================================================================
    std::cout << "\n=== [META 030: add_mul_distrib] ===" << std::endl;
    auto addAB_amd = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "a")), Term::mkVar(1, "b"));
    auto mulAddABC = Term::mkApp(Term::mkApp(mul, addAB_amd), Term::mkVar(0, "c"));
    auto mulAC = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "a")), Term::mkVar(0, "c"));
    auto mulBC = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "b")), Term::mkVar(0, "c"));
    auto addMulACMulBC = Term::mkApp(Term::mkApp(add, mulAC), mulBC);
    auto eqGoal_amd = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulAddABC), addMulACMulBC);
    auto addMulDistribGoal = Term::mkPi("a", nat, Term::mkPi("b", nat, Term::mkPi("c", nat, eqGoal_amd)));

    TermPtr addMulDistribMaster = nullptr;
    // Ref: Induccion en 'a' usando add_assoc
    {
        auto t0 = std::chrono::high_resolution_clock::now();

        auto P_amd = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, 
                        Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), Term::mkVar(2, "b"))),
                        Term::mkVar(1, "c"))
                ),
                Term::mkApp(
                    Term::mkApp(add, 
                        Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkVar(1, "c"))),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "b")), Term::mkVar(1, "c"))
                )
            )
        );

        auto mul_b_c_base = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "b")), Term::mkVar(0, "c"));
        auto base_amd = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), mul_b_c_base);

        auto P_k_dom = Term::mkApp(
            Term::mkApp(
                Term::mkApp(eq, nat),
                Term::mkApp(Term::mkApp(mul, 
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), Term::mkVar(2, "b"))),
                    Term::mkVar(1, "c"))
            ),
            Term::mkApp(
                Term::mkApp(add, 
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")), Term::mkVar(1, "c"))),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "b")), Term::mkVar(1, "c"))
            )
        );

        auto ih_term = Term::mkVar(0, "ih");
        auto k_term = Term::mkVar(1, "k");
        auto c_term = Term::mkVar(2, "c");
        auto b_term = Term::mkVar(3, "b");

        auto X = Term::mkApp(Term::mkApp(mul, Term::mkApp(Term::mkApp(add, k_term), b_term)), c_term);
        auto Y = Term::mkApp(Term::mkApp(mul, k_term), c_term);
        auto Z = Term::mkApp(Term::mkApp(mul, b_term), c_term);

        auto X_in_Q1 = Term::mkApp(Term::mkApp(mul, Term::mkApp(Term::mkApp(add, Term::mkVar(2, "k")), Term::mkVar(4, "b"))), Term::mkVar(3, "c"));
        auto c_in_Q1 = Term::mkVar(3, "c");
        auto Q1 = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, c_in_Q1), X_in_Q1)
                ),
                Term::mkApp(Term::mkApp(add, c_in_Q1), Term::mkVar(0, "w"))
            )
        );
        auto base_refl_Q1 = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), Term::mkApp(Term::mkApp(add, c_term), X));
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q1
                        ),
                        X
                    ),
                    Term::mkApp(Term::mkApp(add, Y), Z)
                ),
                ih_term
            ),
            base_refl_Q1
        );

        auto h_assoc = Term::mkApp(
            Term::mkApp(
                Term::mkApp(addAssocMaster, c_term),
                Y
            ),
            Z
        );
        auto U = Term::mkApp(Term::mkApp(add, Term::mkApp(Term::mkApp(add, c_term), Y)), Z);
        auto V = Term::mkApp(Term::mkApp(add, c_term), Term::mkApp(Term::mkApp(add, Y), Z));

        auto Y_in_Q = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "k")), Term::mkVar(3, "c"));
        auto Z_in_Q = Term::mkApp(Term::mkApp(mul, Term::mkVar(4, "b")), Term::mkVar(3, "c"));
        auto U_in_Q = Term::mkApp(Term::mkApp(add, Term::mkApp(Term::mkApp(add, c_in_Q1), Y_in_Q)), Z_in_Q);
        auto Q_symm = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(0, "w")
                ),
                U_in_Q
            )
        );
        auto base_refl_U = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), U);
        auto h_assoc_symm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_symm
                        ),
                        U
                    ),
                    V
                ),
                h_assoc
            ),
            base_refl_U
        );

        auto Q_tr = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, c_in_Q1), X_in_Q1)
                ),
                Term::mkVar(0, "w")
            )
        );
        auto h_step_final = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_tr
                        ),
                        V
                    ),
                    U
                ),
                h_assoc_symm
            ),
            h1
        );

        auto step_amd = Term::mkLam("k", nat,
            Term::mkLam("ih", P_k_dom, h_step_final)
        );

        auto indCall_amd = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_amd),
                    base_amd
                ),
                step_amd
            ),
            Term::mkVar(2, "a")
        );

        addMulDistribMaster = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat, indCall_amd)
            )
        );

        auto res = FormalVerifier::verifyGoal(env, addMulDistribMaster, "add_mul_distrib", addMulDistribGoal, 30000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_mul_distrib", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun a b c => refl Nat a
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), Term::mkVar(2, "a"))
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "add_mul_distrib", addMulDistribGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_mul_distrib", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkConst("add_mul_distrib_fake_axiom")
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "add_mul_distrib", addMulDistribGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"add_mul_distrib", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 031: mul_assoc : forall a b c : Nat, Eq Nat (mul (mul a b) c) (mul a (mul b c))
    // ========================================================================
    std::cout << "\n=== [META 031: mul_assoc] ===" << std::endl;
    auto mulAB_ma = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "a")), Term::mkVar(1, "b"));
    auto mulABC_ma = Term::mkApp(Term::mkApp(mul, mulAB_ma), Term::mkVar(0, "c"));
    auto mulBC_ma = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "b")), Term::mkVar(0, "c"));
    auto mulA_BC_ma = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "a")), mulBC_ma);
    auto eqGoal_ma = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulABC_ma), mulA_BC_ma);
    auto mulAssocGoal = Term::mkPi("a", nat, Term::mkPi("b", nat, Term::mkPi("c", nat, eqGoal_ma)));

    TermPtr mulAssocMaster = nullptr;
    // Ref: Induccion en 'a' usando add_mul_distrib
    {
        auto t0 = std::chrono::high_resolution_clock::now();

        auto P_ma = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, 
                        Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkVar(2, "b"))),
                        Term::mkVar(1, "c"))
                ),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "b")), Term::mkVar(1, "c")))
            )
        );

        auto base_ma = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), zero);

        auto P_k_dom = Term::mkApp(
            Term::mkApp(
                Term::mkApp(eq, nat),
                Term::mkApp(Term::mkApp(mul, 
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")), Term::mkVar(2, "b"))),
                    Term::mkVar(1, "c"))
            ),
            Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "b")), Term::mkVar(1, "c")))
        );

        auto ih_term = Term::mkVar(0, "ih");
        auto k_term = Term::mkVar(1, "k");
        auto c_term = Term::mkVar(2, "c");
        auto b_term = Term::mkVar(3, "b");

        auto Kb = Term::mkApp(Term::mkApp(mul, k_term), b_term);
        auto bc = Term::mkApp(Term::mkApp(mul, b_term), c_term);
        auto Kbc = Term::mkApp(Term::mkApp(mul, Kb), c_term);
        auto K_bc = Term::mkApp(Term::mkApp(mul, k_term), bc);

        auto h_distrib = Term::mkApp(
            Term::mkApp(
                Term::mkApp(addMulDistribMaster, b_term),
                Kb
            ),
            c_term
        );

        auto b_in_Q = Term::mkVar(4, "b");
        auto c_in_Q = Term::mkVar(3, "c");
        auto k_in_Q = Term::mkVar(2, "k");
        auto Kb_in_Q = Term::mkApp(Term::mkApp(mul, k_in_Q), b_in_Q);
        auto bc_in_Q = Term::mkApp(Term::mkApp(mul, b_in_Q), c_in_Q);
        auto LHS_in_Q = Term::mkApp(Term::mkApp(mul, Term::mkApp(Term::mkApp(add, b_in_Q), Kb_in_Q)), c_in_Q);

        auto Q_ih = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    LHS_in_Q
                ),
                Term::mkApp(Term::mkApp(add, bc_in_Q), Term::mkVar(0, "w"))
            )
        );

        auto h_step_final = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_ih
                        ),
                        Kbc
                    ),
                    K_bc
                ),
                ih_term
            ),
            h_distrib
        );

        auto step_ma = Term::mkLam("k", nat,
            Term::mkLam("ih", P_k_dom, h_step_final)
        );

        auto indCall_ma = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_ma),
                    base_ma
                ),
                step_ma
            ),
            Term::mkVar(2, "a")
        );

        mulAssocMaster = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat, indCall_ma)
            )
        );

        auto res = FormalVerifier::verifyGoal(env, mulAssocMaster, "mul_assoc", mulAssocGoal, 30000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_assoc", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun a b c => refl Nat a
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), Term::mkVar(2, "a"))
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "mul_assoc", mulAssocGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_assoc", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkConst("mul_assoc_fake_axiom")
                )
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "mul_assoc", mulAssocGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_assoc", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }

    // ========================================================================
    // META 029: mul_comm : forall n m : Nat, Eq Nat (mul n m) (mul m n)
    // ========================================================================
    std::cout << "\n=== [META 029: mul_comm] ===" << std::endl;
    auto mulNM_mc = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "n")), Term::mkVar(0, "m"));
    auto mulMN_mc = Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "m")), Term::mkVar(1, "n"));
    auto eqGoal_mc = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulNM_mc), mulMN_mc);
    auto mulCommGoal = Term::mkPi("n", nat, Term::mkPi("m", nat, eqGoal_mc));

    TermPtr mulCommMaster = nullptr;
    // Ref: Induccion en 'n' usando mul_zero y mul_succ_right
    {
        auto t0 = std::chrono::high_resolution_clock::now();

        auto P_mc = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkVar(1, "m"))
                ),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "m")), Term::mkVar(0, "x"))
            )
        );

        auto m_in_base = Term::mkVar(0, "m");
        auto h_mz = Term::mkApp(mulZeroMaster, m_in_base);
        auto mul_m_0 = Term::mkApp(Term::mkApp(mul, m_in_base), zero);

        auto Q_symm0 = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(0, "w")
                ),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "m")), zero)
            )
        );
        auto base_refl_mz = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), mul_m_0);
        auto base_mc = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_symm0
                        ),
                        mul_m_0
                    ),
                    zero
                ),
                h_mz
            ),
            base_refl_mz
        );

        auto P_k_dom = Term::mkApp(
            Term::mkApp(
                Term::mkApp(eq, nat),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")), Term::mkVar(1, "m"))
            ),
            Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "m")), Term::mkVar(0, "k"))
        );

        auto ih_term = Term::mkVar(0, "ih");
        auto k_term = Term::mkVar(1, "k");
        auto m_term = Term::mkVar(2, "m");

        auto mul_k_m = Term::mkApp(Term::mkApp(mul, k_term), m_term);
        auto mul_m_k = Term::mkApp(Term::mkApp(mul, m_term), k_term);
        auto LHS = Term::mkApp(Term::mkApp(add, m_term), mul_k_m);
        auto mid = Term::mkApp(Term::mkApp(add, m_term), mul_m_k);
        auto RHS = Term::mkApp(Term::mkApp(mul, m_term), Term::mkApp(succ, k_term));

        auto m_in_Q = Term::mkVar(3, "m");
        auto k_in_Q = Term::mkVar(2, "k");
        auto LHS_in_Q = Term::mkApp(Term::mkApp(add, m_in_Q), Term::mkApp(Term::mkApp(mul, k_in_Q), m_in_Q));
        auto Q1 = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    LHS_in_Q
                ),
                Term::mkApp(Term::mkApp(add, m_in_Q), Term::mkVar(0, "w"))
            )
        );
        auto base_refl_LHS = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), LHS);
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q1
                        ),
                        mul_k_m
                    ),
                    mul_m_k
                ),
                ih_term
            ),
            base_refl_LHS
        );

        auto h_msr = Term::mkApp(Term::mkApp(mulSuccRightMaster, m_term), k_term);

        auto RHS_in_Q = Term::mkApp(Term::mkApp(mul, m_in_Q), Term::mkApp(succ, k_in_Q));
        auto Q_symm = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(0, "w")
                ),
                RHS_in_Q
            )
        );
        auto base_refl_RHS = Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), RHS);
        auto h_symm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_symm
                        ),
                        RHS
                    ),
                    mid
                ),
                h_msr
            ),
            base_refl_RHS
        );

        auto Q_tr = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    LHS_in_Q
                ),
                Term::mkVar(0, "w")
            )
        );
        auto h_step_final = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(Term::mkConst("eq_subst"), nat),
                            Q_tr
                        ),
                        mid
                    ),
                    RHS
                ),
                h_symm
            ),
            h1
        );

        auto step_mc = Term::mkLam("k", nat,
            Term::mkLam("ih", P_k_dom, h_step_final)
        );

        auto indCall_mc = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_mc),
                    base_mc
                ),
                step_mc
            ),
            Term::mkVar(1, "n")
        );

        mulCommMaster = Term::mkLam("n", nat,
            Term::mkLam("m", nat, indCall_mc)
        );

        auto res = FormalVerifier::verifyGoal(env, mulCommMaster, "mul_comm", mulCommGoal, 30000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_comm", "REF", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::Ok);
    }

    // Mismatch: fun n m => refl Nat n
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto mismatchTerm = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkApp(Term::mkApp(Term::mkConst("refl"), nat), Term::mkVar(1, "n"))
            )
        );
        auto res = FormalVerifier::verifyGoal(env, mismatchTerm, "mul_comm", mulCommGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_comm", "MISMATCH", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::GoalMismatch);
    }

    // Type error: constante no declarada
    {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto typeErrTerm = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkConst("mul_comm_fake_axiom")
            )
        );
        auto res = FormalVerifier::verifyGoal(env, typeErrTerm, "mul_comm", mulCommGoal, 1000);
        auto t1 = std::chrono::high_resolution_clock::now();
        double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        results.push_back(Capa1EvalResult{"mul_comm", "TYPE_ERR", res.reward(), res.codeToString(), res.detail, us});
        results.back().printJson();
        assert(res.code == VerifyResult::Code::TypeError);
    }
    std::cout << "\n----------------------------------------------------------------" << std::endl;
    std::cout << ">>> TODOS LOS CHEQUEOS CAPA 1 SUPERADOS EN FRIO CON CERO AXIOMAS ESPEJO <<<" << std::endl;
    std::cout << "================================================================" << std::endl;
    return 0;
}
