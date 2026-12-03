// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Header: RavenCapa1ArithmeticGoals.hpp
// Formal Benchmark Tasks for Capa 1 Arithmetic: Goals 021 to 031
// Pure Calculus of Constructions (CIC) C++20 | Zero Mirror Axioms
// ============================================================================

#pragma once

#include "LeanRavenKernel.hpp"
#include <vector>
#include <string>

inline std::vector<FormalBenchmarkTask> buildCapa1ArithmeticGoals(const Environment& env) {
    std::vector<FormalBenchmarkTask> tasks;
    auto mkLoop = []() { return Term::mkConst("loop_proof_axiom"); };

    auto nat = Term::mkConst("Nat");
    auto zero = Term::mkConst("zero");
    auto succ = Term::mkConst("succ");
    auto add = Term::mkConst("add");
    auto mul = Term::mkConst("mul");
    auto eq = Term::mkConst("Eq");
    auto refl = Term::mkConst("refl");
    auto eq_subst = Term::mkConst("eq_subst");

    // =========================================================================
    // 21. FORMAL_021_ZERO_MUL : ∀ (y : Nat), Eq Nat (mul zero y) zero
    // =========================================================================
    {
        auto goalType = Term::mkPi("y", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, zero), Term::mkVar(0, "y"))
                ),
                zero
            )
        );
        auto ref1 = Term::mkLam("y", nat,
            Term::mkApp(Term::mkApp(refl, nat), zero)
        );
        auto ref2 = Term::mkLam("y", nat,
            Term::mkApp(
                Term::mkLam("p", Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), zero), zero), Term::mkVar(0, "p")),
                Term::mkApp(Term::mkApp(refl, nat), zero)
            )
        );
        auto mut_type = Term::mkLam("y", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(
                                Term::mkApp(eq_subst, Term::mkConst("Prop")),
                                Term::mkLam("w", nat, nat)
                            ),
                            zero
                        ),
                        zero
                    ),
                    Term::mkApp(Term::mkApp(refl, nat), zero)
                ),
                zero
            )
        );
        auto mut_goal = Term::mkLam("y", nat,
            Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(0, "y"))
        );
        auto mut_malformed = Term::mkVar(56, "bad_var");
        tasks.push_back({ "FORMAL_021_ZERO_MUL", "zero_mul", "theorem zero_mul (y : Nat) : Eq Nat (mul zero y) zero", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 22. FORMAL_022_MUL_ZERO : ∀ (n : Nat), Eq Nat (mul n zero) zero
    // =========================================================================
    TermPtr mulZeroMaster = nullptr;
    {
        auto goalType = Term::mkPi("n", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "n")), zero)
                ),
                zero
            )
        );

        auto P = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "z")), zero)
                ),
                zero
            )
        );
        auto base = Term::mkApp(Term::mkApp(refl, nat), zero);
        auto P_k = Term::mkApp(
            Term::mkApp(
                Term::mkApp(eq, nat),
                Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "k")), zero)
            ),
            zero
        );
        auto step = Term::mkLam("k", nat,
            Term::mkLam("ih", P_k, Term::mkVar(0, "ih"))
        );
        auto ref1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(Term::mkConst("nat_ind"), P),
                base
            ),
            step
        );
        mulZeroMaster = ref1;

        auto ref2 = Term::mkApp(
            Term::mkLam("p", goalType, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("n", nat, Term::mkConst("mul_zero_fake_axiom"));
        auto mut_goal = Term::mkLam("n", nat, Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(0, "n")));
        auto mut_malformed = Term::mkVar(57, "bad_var");
        tasks.push_back({ "FORMAL_022_MUL_ZERO", "mul_zero", "theorem mul_zero (n : Nat) : Eq Nat (mul n zero) zero", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 23. FORMAL_023_ADD_ASSOC : ∀ (a b c : Nat), Eq Nat (add (add a b) c) (add a (add b c))
    // =========================================================================
    TermPtr addAssocMaster = nullptr;
    {
        auto addAB = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "a")), Term::mkVar(1, "b"));
        auto addABC = Term::mkApp(Term::mkApp(add, addAB), Term::mkVar(0, "c"));
        auto addBC = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "b")), Term::mkVar(0, "c"));
        auto addA_BC = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "a")), addBC);
        auto eqGoal = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), addABC), addA_BC);
        auto goalType = Term::mkPi("a", nat, Term::mkPi("b", nat, Term::mkPi("c", nat, eqGoal)));

        auto P_a = Term::mkLam("a_var", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, 
                        Term::mkApp(Term::mkApp(add, Term::mkVar(0, "a_var")), Term::mkVar(2, "b"))),
                        Term::mkVar(1, "c"))
                ),
                Term::mkApp(Term::mkApp(add, Term::mkVar(0, "a_var")),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(2, "b")), Term::mkVar(1, "c")))
            )
        );

        auto base = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkApp(Term::mkApp(add, Term::mkVar(1, "b")), Term::mkVar(0, "c"))
        );

        auto L = Term::mkApp(Term::mkApp(add, 
                    Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")), Term::mkVar(3, "b"))),
                    Term::mkVar(2, "c"));
        auto R = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(3, "b")), Term::mkVar(2, "c")));

        auto P_k = Term::mkApp(
            Term::mkApp(
                Term::mkApp(eq, nat),
                Term::mkApp(Term::mkApp(add, 
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), Term::mkVar(2, "b"))),
                    Term::mkVar(1, "c"))
            ),
            Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")),
                Term::mkApp(Term::mkApp(add, Term::mkVar(2, "b")), Term::mkVar(1, "c")))
        );

        auto L_lift1 = Term::mkApp(Term::mkApp(add, 
                    Term::mkApp(Term::mkApp(add, Term::mkVar(2, "k")), Term::mkVar(4, "b"))),
                    Term::mkVar(3, "c"));
        auto Q = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(succ, L_lift1)
                ),
                Term::mkApp(succ, Term::mkVar(0, "z"))
            )
        );

        auto base_Q = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkApp(succ, L)
        );

        auto step_body = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto step = Term::mkLam("k", nat,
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
        auto ref1 = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat, proofInside)
            )
        );
        addAssocMaster = ref1;

        auto ref2 = Term::mkApp(
            Term::mkLam("p", goalType, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkApp(Term::mkApp(refl, nat), Term::mkConst("True"))
                )
            )
        );
        auto mut_goal = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(2, "a"))
                )
            )
        );
        auto mut_malformed = Term::mkVar(58, "bad_var");
        tasks.push_back({ "FORMAL_023_ADD_ASSOC", "add_assoc", "theorem add_assoc (a b c : Nat) : Eq Nat (add (add a b) c) (add a (add b c))", goalType, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 24. FORMAL_024_SUCC_INJ : ∀ (n m : Nat), Eq Nat (succ n) (succ m) -> Eq Nat n m
    // =========================================================================
    {
        auto succInjGoal = Term::mkPi("n", nat,
            Term::mkPi("m", nat,
                mkArrow(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq, nat),
                            Term::mkApp(succ, Term::mkVar(1, "n"))
                        ),
                        Term::mkApp(succ, Term::mkVar(0, "m"))
                    ),
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq, nat),
                            Term::mkVar(1, "n")
                        ),
                        Term::mkVar(0, "m")
                    )
                )
            )
        );

        auto P = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(3, "n")
                ),
                Term::mkApp(Term::mkConst("pred"), Term::mkVar(0, "z"))
            )
        );

        auto x = Term::mkApp(succ, Term::mkVar(2, "n"));
        auto y = Term::mkApp(succ, Term::mkVar(1, "m"));
        auto base_P = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkVar(2, "n")
        );

        auto proofBody = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto ref1 = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkLam("h", 
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq, nat),
                            Term::mkApp(succ, Term::mkVar(1, "n"))
                        ),
                        Term::mkApp(succ, Term::mkVar(0, "m"))
                    ),
                    proofBody
                )
            )
        );

        auto ref2 = Term::mkApp(
            Term::mkLam("p", succInjGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkLam("h", 
                    Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), Term::mkApp(succ, Term::mkVar(1, "n"))), Term::mkApp(succ, Term::mkVar(0, "m"))),
                    Term::mkConst("succ_inj_axiom_fake")
                )
            )
        );
        auto mut_goal = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkLam("h", 
                    Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), Term::mkApp(succ, Term::mkVar(1, "n"))), Term::mkApp(succ, Term::mkVar(0, "m"))),
                    Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(2, "n"))
                )
            )
        );
        auto mut_malformed = Term::mkVar(59, "bad_var");
        tasks.push_back({ "FORMAL_024_SUCC_INJ", "succ_inj", "theorem succ_inj (n m : Nat) : Eq Nat (succ n) (succ m) -> Eq Nat n m", succInjGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 25. FORMAL_025_ZERO_NE_SUCC : ∀ (n : Nat), Eq Nat zero (succ n) -> False
    // =========================================================================
    {
        auto zeroNeSuccGoal = Term::mkPi("n", nat,
            mkArrow(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(eq, nat),
                        zero
                    ),
                    Term::mkApp(succ, Term::mkVar(0, "n"))
                ),
                Term::mkConst("False")
            )
        );

        auto P = Term::mkConst("nat_discrim");
        auto x = zero;
        auto y = Term::mkApp(succ, Term::mkVar(1, "n"));
        auto base_P = Term::mkConst("trivial");

        auto proofBody = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto ref1 = Term::mkLam("n", nat,
            Term::mkLam("h",
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(eq, nat),
                        zero
                    ),
                    Term::mkApp(succ, Term::mkVar(0, "n"))
                ),
                proofBody
            )
        );

        auto ref2 = Term::mkApp(
            Term::mkLam("p", zeroNeSuccGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("n", nat,
            Term::mkLam("h",
                Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), zero), Term::mkApp(succ, Term::mkVar(0, "n"))),
                Term::mkConst("zero_ne_succ_fake_axiom")
            )
        );
        auto mut_goal = Term::mkLam("n", nat,
            Term::mkLam("h",
                Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), zero), Term::mkApp(succ, Term::mkVar(0, "n"))),
                Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(1, "n"))
            )
        );
        auto mut_malformed = Term::mkVar(60, "bad_var");
        tasks.push_back({ "FORMAL_025_ZERO_NE_SUCC", "zero_ne_succ", "theorem zero_ne_succ (n : Nat) : Eq Nat zero (succ n) -> False", zeroNeSuccGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 26. FORMAL_026_ADD_SUCC_RIGHT : ∀ (n m : Nat), Eq Nat (add n (succ m)) (succ (add n m))
    // =========================================================================
    TermPtr addSuccRightMaster = nullptr;
    {
        auto addSuccRightGoal = Term::mkPi("n", nat,
            Term::mkPi("m", nat,
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(eq, nat),
                        Term::mkApp(Term::mkApp(add, Term::mkVar(1, "n")), Term::mkApp(succ, Term::mkVar(0, "m")))
                    ),
                    Term::mkApp(succ,
                        Term::mkApp(Term::mkApp(add, Term::mkVar(1, "n")), Term::mkVar(0, "m")))
                )
            )
        );

        auto P_asr = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), Term::mkApp(succ, Term::mkVar(1, "m")))
                ),
                Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), Term::mkVar(1, "m")))
            )
        );
        auto base_asr = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkApp(succ, Term::mkVar(0, "m"))
        );
        auto L_domain = Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), Term::mkApp(succ, Term::mkVar(1, "m")));
        auto R_domain = Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), Term::mkVar(1, "m")));
        auto P_k_domain = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), L_domain), R_domain);

        auto L_body = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")), Term::mkApp(succ, Term::mkVar(2, "m")));
        auto R_body = Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")), Term::mkVar(2, "m")));

        auto L_in_Q = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "k")), Term::mkApp(succ, Term::mkVar(3, "m")));
        auto Q_asr = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(succ, L_in_Q)
                ),
                Term::mkApp(succ, Term::mkVar(0, "z"))
            )
        );
        auto base_Q_asr = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkApp(succ, L_body)
        );

        auto step_body = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto step = Term::mkLam("k", nat,
            Term::mkLam("ih", P_k_domain, step_body)
        );

        auto indCall = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(Term::mkConst("nat_ind"), P_asr),
                    base_asr
                ),
                step
            ),
            Term::mkVar(1, "n")
        );

        auto ref1 = Term::mkLam("n", nat,
            Term::mkLam("m", nat, indCall)
        );
        addSuccRightMaster = ref1;

        auto ref2 = Term::mkApp(
            Term::mkLam("p", addSuccRightGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkConst("add_succ_right_fake_axiom")
            )
        );
        auto mut_goal = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkApp(Term::mkApp(refl, nat), Term::mkApp(succ, Term::mkVar(0, "m")))
            )
        );
        auto mut_malformed = Term::mkVar(61, "bad_var");
        tasks.push_back({ "FORMAL_026_ADD_SUCC_RIGHT", "add_succ_right", "theorem add_succ_right (n m : Nat) : Eq Nat (add n (succ m)) (succ (add n m))", addSuccRightGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 27. FORMAL_027_ADD_COMM : ∀ (a b : Nat), Eq Nat (add a b) (add b a)
    // =========================================================================
    TermPtr addCommMaster = nullptr;
    {
        auto addCommGoal = Term::mkPi("a", nat,
            Term::mkPi("b", nat,
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(eq, nat),
                        Term::mkApp(Term::mkApp(add, Term::mkVar(1, "a")), Term::mkVar(0, "b"))
                    ),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "b")), Term::mkVar(1, "a"))
                )
            )
        );

        // 1. Reconstruir add_zero master (Goal 017)
        auto pPred = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), zero)
                ),
                Term::mkVar(0, "x")
            )
        );
        auto baseProof = Term::mkApp(Term::mkApp(refl, nat), zero);
        auto qSubstPred = Term::mkLam("w", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(2, "k")), zero))
                ),
                Term::mkApp(succ, Term::mkVar(0, "w"))
            )
        );
        auto baseReflStep = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")), zero))
        );
        auto stepSubst = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
                            qSubstPred
                        ),
                        Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")), zero)
                    ),
                    Term::mkVar(1, "k")
                ),
                Term::mkVar(0, "ih")
            ),
            baseReflStep
        );
        auto stepProof = Term::mkLam("k", nat,
            Term::mkLam("ih",
                Term::mkApp(Term::mkApp(Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), zero)),
                    Term::mkVar(0, "k")),
                stepSubst
            )
        );
        auto addZeroProofMaster = Term::mkLam("n", nat,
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

        auto P_comm = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), Term::mkVar(1, "b"))
                ),
                Term::mkApp(Term::mkApp(add, Term::mkVar(1, "b")), Term::mkVar(0, "x"))
            )
        );
        auto h_az = Term::mkApp(addZeroProofMaster, Term::mkVar(0, "b"));
        auto X_base = Term::mkApp(Term::mkApp(add, Term::mkVar(0, "b")), zero);
        auto Y_base = Term::mkVar(0, "b");
        auto P_symm_base = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(0, "z")
                ),
                Term::mkApp(Term::mkApp(add, Term::mkVar(1, "b")), zero)
            )
        );
        auto base_refl_symm = Term::mkApp(
            Term::mkApp(refl, nat),
            X_base
        );
        auto base_comm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto L_comm_dom = Term::mkApp(Term::mkApp(add, Term::mkVar(0, "k")), Term::mkVar(1, "b"));
        auto R_comm_dom = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "b")), Term::mkVar(0, "k"));
        auto P_k_comm = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), L_comm_dom), R_comm_dom);

        auto L_comm_body = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "k")), Term::mkVar(2, "b"));
        auto R_comm_body = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "b")), Term::mkVar(1, "k"));

        auto L_in_Qsucc = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "k")), Term::mkVar(3, "b"));
        auto Q_succ = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(succ, L_in_Qsucc)
                ),
                Term::mkApp(succ, Term::mkVar(0, "z"))
            )
        );
        auto base_refl_succ = Term::mkApp(
            Term::mkApp(refl, nat),
            Term::mkApp(succ, L_comm_body)
        );
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto h_asr = Term::mkApp(Term::mkApp(addSuccRightMaster, Term::mkVar(2, "b")), Term::mkVar(1, "k"));
        auto U_asr = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "b")), Term::mkApp(succ, Term::mkVar(1, "k")));
        auto V_asr = Term::mkApp(succ, Term::mkApp(Term::mkApp(add, Term::mkVar(2, "b")), Term::mkVar(1, "k")));

        auto U_in_Qsymm2 = Term::mkApp(Term::mkApp(add, Term::mkVar(3, "b")), Term::mkApp(succ, Term::mkVar(2, "k")));
        auto Q_symm2 = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkVar(0, "z")
                ),
                U_in_Qsymm2
            )
        );
        auto base_refl_symm2 = Term::mkApp(
            Term::mkApp(refl, nat),
            U_asr
        );
        auto h2 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto Q_trans = Term::mkLam("z", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(succ, L_in_Qsucc)
                ),
                Term::mkVar(0, "z")
            )
        );
        auto h3 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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

        auto step_comm = Term::mkLam("k", nat,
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

        auto ref1 = Term::mkLam("a", nat,
            Term::mkLam("b", nat, indCall_comm)
        );
        addCommMaster = ref1;

        auto ref2 = Term::mkApp(
            Term::mkLam("p", addCommGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkConst("add_comm_fake_axiom")
            )
        );
        auto mut_goal = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(1, "a"))
            )
        );
        auto mut_malformed = Term::mkVar(62, "bad_var");
        tasks.push_back({ "FORMAL_027_ADD_COMM", "add_comm", "theorem add_comm (a b : Nat) : Eq Nat (add a b) (add b a)", addCommGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 28. FORMAL_028_MUL_SUCC_RIGHT : ∀ (n m : Nat), Eq Nat (mul n (succ m)) (add n (mul n m))
    // =========================================================================
    TermPtr mulSuccRightMaster = nullptr;
    {
        auto succM_goal = Term::mkApp(succ, Term::mkVar(0, "m"));
        auto mulNSuccM = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "n")), succM_goal);
        auto mulNM = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "n")), Term::mkVar(0, "m"));
        auto addNMulNM = Term::mkApp(Term::mkApp(add, Term::mkVar(1, "n")), mulNM);
        auto eqGoal_msr = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulNSuccM), addNMulNM);
        auto mulSuccRightGoal = Term::mkPi("n", nat, Term::mkPi("m", nat, eqGoal_msr));

        auto P_msr = Term::mkLam("x", nat,
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(eq, nat),
                    Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkApp(succ, Term::mkVar(1, "m")))
                ),
                Term::mkApp(Term::mkApp(add, Term::mkVar(0, "x")), Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "x")), Term::mkVar(1, "m")))
            )
        );

        auto base_msr = Term::mkApp(Term::mkApp(refl, nat), zero);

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
        auto base_refl_L0 = Term::mkApp(Term::mkApp(refl, nat), L0);
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
        auto base_refl_T2 = Term::mkApp(Term::mkApp(refl, nat), T2);
        auto h_assoc1_symm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
                            Term::mkApp(eq_subst, nat),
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
                            Term::mkApp(eq_subst, nat),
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
                            Term::mkApp(eq_subst, nat),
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
        auto base_refl_succT1 = Term::mkApp(Term::mkApp(refl, nat), Term::mkApp(succ, T1));
        auto h_succ14 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
                            Term::mkApp(eq_subst, nat),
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

        auto ref1 = Term::mkLam("n", nat,
            Term::mkLam("m", nat, indCall_msr)
        );
        mulSuccRightMaster = ref1;

        auto ref2 = Term::mkApp(
            Term::mkLam("p", mulSuccRightGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkConst("mul_succ_right_fake_axiom")
            )
        );
        auto mut_goal = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(1, "n"))
            )
        );
        auto mut_malformed = Term::mkVar(63, "bad_var");
        tasks.push_back({ "FORMAL_028_MUL_SUCC_RIGHT", "mul_succ_right", "theorem mul_succ_right (n m : Nat) : Eq Nat (mul n (succ m)) (add n (mul n m))", mulSuccRightGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 29. FORMAL_029_MUL_COMM : ∀ (n m : Nat), Eq Nat (mul n m) (mul m n)
    // =========================================================================
    {
        auto mulNM_mc = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "n")), Term::mkVar(0, "m"));
        auto mulMN_mc = Term::mkApp(Term::mkApp(mul, Term::mkVar(0, "m")), Term::mkVar(1, "n"));
        auto eqGoal_mc = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulNM_mc), mulMN_mc);
        auto mulCommGoal = Term::mkPi("n", nat, Term::mkPi("m", nat, eqGoal_mc));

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
        auto base_refl_mz = Term::mkApp(Term::mkApp(refl, nat), mul_m_0);
        auto base_mc = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
        auto base_refl_LHS = Term::mkApp(Term::mkApp(refl, nat), LHS);
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
        auto base_refl_RHS = Term::mkApp(Term::mkApp(refl, nat), RHS);
        auto h_symm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
                            Term::mkApp(eq_subst, nat),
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

        auto ref1 = Term::mkLam("n", nat,
            Term::mkLam("m", nat, indCall_mc)
        );

        auto ref2 = Term::mkApp(
            Term::mkLam("p", mulCommGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkConst("mul_comm_fake_axiom")
            )
        );
        auto mut_goal = Term::mkLam("n", nat,
            Term::mkLam("m", nat,
                Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(1, "n"))
            )
        );
        auto mut_malformed = Term::mkVar(64, "bad_var");
        tasks.push_back({ "FORMAL_029_MUL_COMM", "mul_comm", "theorem mul_comm (n m : Nat) : Eq Nat (mul n m) (mul m n)", mulCommGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 30. FORMAL_030_ADD_MUL_DISTRIB : ∀ (a b c : Nat), Eq Nat (mul (add a b) c) (add (mul a c) (mul b c))
    // =========================================================================
    TermPtr addMulDistribMaster = nullptr;
    {
        auto addAB_amd = Term::mkApp(Term::mkApp(add, Term::mkVar(2, "a")), Term::mkVar(1, "b"));
        auto mulAddABC = Term::mkApp(Term::mkApp(mul, addAB_amd), Term::mkVar(0, "c"));
        auto mulAC = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "a")), Term::mkVar(0, "c"));
        auto mulBC = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "b")), Term::mkVar(0, "c"));
        auto addMulACMulBC = Term::mkApp(Term::mkApp(add, mulAC), mulBC);
        auto eqGoal_amd = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulAddABC), addMulACMulBC);
        auto addMulDistribGoal = Term::mkPi("a", nat, Term::mkPi("b", nat, Term::mkPi("c", nat, eqGoal_amd)));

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
        auto base_amd = Term::mkApp(Term::mkApp(refl, nat), mul_b_c_base);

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
        auto base_refl_Q1 = Term::mkApp(Term::mkApp(refl, nat), Term::mkApp(Term::mkApp(add, c_term), X));
        auto h1 = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
        auto base_refl_U = Term::mkApp(Term::mkApp(refl, nat), U);
        auto h_assoc_symm = Term::mkApp(
            Term::mkApp(
                Term::mkApp(
                    Term::mkApp(
                        Term::mkApp(
                            Term::mkApp(eq_subst, nat),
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
                            Term::mkApp(eq_subst, nat),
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

        auto ref1 = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat, indCall_amd)
            )
        );
        addMulDistribMaster = ref1;

        auto ref2 = Term::mkApp(
            Term::mkLam("p", addMulDistribGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkConst("add_mul_distrib_fake_axiom")
                )
            )
        );
        auto mut_goal = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(2, "a"))
                )
            )
        );
        auto mut_malformed = Term::mkVar(65, "bad_var");
        tasks.push_back({ "FORMAL_030_ADD_MUL_DISTRIB", "add_mul_distrib", "theorem add_mul_distrib (a b c : Nat) : Eq Nat (mul (add a b) c) (add (mul a c) (mul b c))", addMulDistribGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    // =========================================================================
    // 31. FORMAL_031_MUL_ASSOC : ∀ (a b c : Nat), Eq Nat (mul (mul a b) c) (mul a (mul b c))
    // =========================================================================
    {
        auto mulAB_ma = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "a")), Term::mkVar(1, "b"));
        auto mulABC_ma = Term::mkApp(Term::mkApp(mul, mulAB_ma), Term::mkVar(0, "c"));
        auto mulBC_ma = Term::mkApp(Term::mkApp(mul, Term::mkVar(1, "b")), Term::mkVar(0, "c"));
        auto mulA_BC_ma = Term::mkApp(Term::mkApp(mul, Term::mkVar(2, "a")), mulBC_ma);
        auto eqGoal_ma = Term::mkApp(Term::mkApp(Term::mkApp(eq, nat), mulABC_ma), mulA_BC_ma);
        auto mulAssocGoal = Term::mkPi("a", nat, Term::mkPi("b", nat, Term::mkPi("c", nat, eqGoal_ma)));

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

        auto base_ma = Term::mkApp(Term::mkApp(refl, nat), zero);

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
                            Term::mkApp(eq_subst, nat),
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

        auto ref1 = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat, indCall_ma)
            )
        );

        auto ref2 = Term::mkApp(
            Term::mkLam("p", mulAssocGoal, Term::mkVar(0, "p")),
            ref1
        );
        auto mut_type = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkConst("mul_assoc_fake_axiom")
                )
            )
        );
        auto mut_goal = Term::mkLam("a", nat,
            Term::mkLam("b", nat,
                Term::mkLam("c", nat,
                    Term::mkApp(Term::mkApp(refl, nat), Term::mkVar(2, "a"))
                )
            )
        );
        auto mut_malformed = Term::mkVar(66, "bad_var");
        tasks.push_back({ "FORMAL_031_MUL_ASSOC", "mul_assoc", "theorem mul_assoc (a b c : Nat) : Eq Nat (mul (mul a b) c) (mul a (mul b c))", mulAssocGoal, ref1, ref2, mut_type, mut_goal, mut_malformed, mkLoop() });
    }

    return tasks;
}
