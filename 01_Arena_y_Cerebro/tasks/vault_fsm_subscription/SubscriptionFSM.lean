-- ============================================================================
-- NIRVEN LABS / RAVEN FORMAL VERIFIER (Lean 4)
-- Module: Raven.Vault.SubscriptionFSM
-- Invariante Formal: Ciclo de Vida de Suscripción Bunker $TUMI v6.1
-- ============================================================================

namespace Raven.Vault

/-- Estados discretos de suscripción en el búnker -/
inductive SubscriptionState
  | Active
  | Restricted
  | Revoked
  deriving Repr, DecidableEq

/-- Estructura de cuenta de suscripción -/
structure SubscriptionAccount where
  state : SubscriptionState
  remaining_sec : Nat
  deriving Repr

/-- Evento: Transcurso del tiempo (Tick) -/
def tickTime (acc : SubscriptionAccount) (elapsed : Nat) : SubscriptionAccount :=
  match acc.state with
  | .Revoked => acc
  | .Active =>
      if acc.remaining_sec > elapsed then
        { acc with remaining_sec := acc.remaining_sec - elapsed }
      else
        { state := .Restricted, remaining_sec := 0 }
  | .Restricted => { acc with remaining_sec := 0 }

/-- Evento: Renovación por Pago (cuota mensual = 1200 centavos) -/
def renewPayment (acc : SubscriptionAccount) (cents : Nat) (addSec : Nat) : SubscriptionAccount :=
  if cents < 1200 then acc
  else
    match acc.state with
    | .Revoked => acc -- Estado terminal: PROHIBIDO resucitar cuenta revocada sin nuevo registro
    | .Active => { acc with remaining_sec := acc.remaining_sec + addSec }
    | .Restricted => { state := .Active, remaining_sec := addSec }

/-- Evento: Revocación Definitiva (Cero Segundos Zombie) -/
def revokeAccount (acc : SubscriptionAccount) : SubscriptionAccount :=
  { state := .Revoked, remaining_sec := 0 }

/-- Teorema 1: Consistencia Temporal (Si remaining_sec llega a 0 por tick, pasa a Restricted) -/
theorem tick_expiry_is_restricted (acc : SubscriptionAccount) (elapsed : Nat)
    (h_active : acc.state = .Active)
    (h_exp : acc.remaining_sec ≤ elapsed) :
    (tickTime acc elapsed).state = .Restricted := by
  unfold tickTime
  split
  · rename_i h_rev
    contradiction
  · split
    · rename_i h_gt
      omega
    · rfl
  · contradiction

/-- Teorema 2: Invariante No-Zombi (Una cuenta Revocada jamás resucita a Active por simple pago) -/
theorem revoked_is_terminal_for_renew (acc : SubscriptionAccount) (cents addSec : Nat)
    (h_rev : acc.state = .Revoked) :
    (renewPayment acc cents addSec).state = .Revoked := by
  unfold renewPayment
  split
  · exact h_rev
  · split <;> try contradiction
    · rfl

end Raven.Vault
