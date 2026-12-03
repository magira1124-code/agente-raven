---
name: raven-phygital-gamefi-and-bunker-edtech
description: Native C++20 engine for Phygital zero-inventory e-commerce (NTAG 424 DNA / SUN dynamic anti-clone, 3-Key Tripartite Activation Path with immediate NFC counter consumption, Limited 500x4 Drop Orphan Character Pool & Loyalty Completion Rewards, 3-way splittable NFT ownership, Web2.5 custodial vaults), $TUMI Backing Pool solvency via dynamic shares & rebate escrow, and Modo Bunker EdTech anti-cheat.
---

# Raven Native Phygital, $TUMI GameFi & Bunker EdTech Engine (v6.0 — Canonical Specification + 13 State Contracts)

## Overview
This skill operationalizes the **Canonical Definitive Model `$TUMI` / Phygital (`v6.0`)** into a deterministic C++20 silicon engine (`raven_tumi_phygital_bunker_engine.cpp` / `.exe`, `-std=c++20 -O3 -mavx2 -mfma -static -s`) with zero external dependencies, incorporating the **6 Hardened Structural Invariants**, the **8 Canonical Constants in Cents (`int64_t`)**, the **13 Language-Independent State-Transition Contracts**, and the **10 Non-Negotiable Operational Principles**.

---

## 1. Canonical Prices & Constants (`int64_t` Cents / Seconds)

| Concept | Value | Notes |
| :--- | :--- | :--- |
| **Monthly Subscription Fee** (`SUBSCRIPTION_FEE_CENTS`) | `$12.00` (`1,200 ¢`) | Zero debt accumulation in `RESTRICTED_DEBT_FREE` |
| **Orphan Character (Unit Price)** (`CHARACTER_PRICE_CENTS`) | `$8.00` (`800 ¢`) | `$24.00` (`2,400 ¢`) for the remaining 3 in 48h ROFR |
| **P2P Flat Transfer Fee** (`P2P_TRANSFER_FEE_CENTS`) | `$5.00` (`500 ¢`) | `100%` routed to the Backing Pool |
| **Full-Pack Provision** (`PROVISION_PER_FULL_PACK_CENTS`) | `$35.00` (`3,500 ¢`) | `$20.00` (`2,000 ¢`) mint/gas + `$15.00` (`1,500 ¢`) physical shirt reserve |
| **Consolation Physical Shirt Cost** (`PHYSICAL_CONSOLATION_COST_CENTS`) | `$15.00` (`1,500 ¢`) | Debited from the self-funded provision pool |
| **Signed Payment Receipt TTL** (`RECEIPT_MAX_TTL_SEC`) | `300 s` | Bound to `(user_id, object_id, purpose, amount_cents, issued_epoch_sec)` |
| **Post-Bind Wallet Withdrawal Cooldown** | `86,400 s` (`24 h`) | Enforced after server challenge-nonce + 2FA |
| **ROFR 48h Window** | `172,800 s` (`48 h`) | Half-open interval: exercise `< 172800`; sweep `>= 172800` |

---

## 2. The 6 Hardened Structural Invariants (`v6.0`)

### Invariant 1 — Backing Pool, Rebate Escrow & 4 Anti-Sybil Guards
- Accounting exclusively in integer cents (`int64_t`). Canonical split: **70% distribution / 30% gross epoch reserve**.
- Protection rebate (`max(0, 1200 - payout_i)` for accounts with `>= 25` shares) is funded up to **100% of the epoch's 30% gross reserve** (and backed by cumulative historical reserve `total_reserve_cents_` during extreme inflow collapses), held in a dedicated escrow account (`rebate_escrow_vault_cents_`).
- Payout settlement executes **only on accounts in `ACTIVE` state** (looked up via `.find()` under `ledger_mutex()`, never `operator[]`).
  $$\text{Pago}_i = \left\lfloor \frac{S_i \times R_{\text{distribuible}}}{\max(S_{\text{cap}}, \sum_j S_j)} \right\rfloor, \quad R_{\text{distribuible}} = \lfloor 0.70 \times R_{\text{inflow}} \rfloor$$
- **4 Mandatory Anti-Sybil Guards**:
  1. Registered NTAG 424 DNA tag with owner matching the account (`garment_owner == user_id`).
  2. Uniqueness: maximum 1 garment per account per epoch.
  3. Soulbound credential with valid server HMAC.
  4. Account in `AccountStatus::ACTIVE` state.

### Invariant 2 — Subscription, Active Renewal, Receipts & Wallet Binding
- Fixed `$12.00` (`1,200 ¢`) fee. In `RESTRICTED_DEBT_FREE`, no debt ever accumulates (`accumulated_debt_cents = 0` forever).
- `ACTIVE` subscribers can renew (`renew_active_subscription`) by directly consuming their accrued rebate balance from `rebate_escrow_vault_cents_`.
- Every payment requires a signed `VerifiedPaymentReceipt` bound to `(user_id, object_id, purpose, amount_cents, issued_epoch_sec)` with a strict `300 s` TTL.
- External wallet binding requires a server-issued 128-bit challenge nonce (`issue_wallet_bind_challenge`), 2FA HMAC verification, and a `24 h` (`86,400 s`) withdrawal cooldown.
- State machine: `ACTIVE` $\to$ `GRACE_PERIOD` (5–7 days) $\to$ `RESTRICTED_DEBT_FREE` (debt = 0, withdrawals blocked, retains house and items).

### Invariants 3 + 5 — Atomic Tripartite Activation, NTAG 424 DNA SUN & Recovery
- $K_1 =$ QR/NFC (NTAG 424 DNA SUN AES-128-CMAC with bit-sliced constant-time `AES128::sbox_ct`) $\cdot$ $K_2 =$ POS Barcode (AES-128-CTR encrypted OOB envelope) $\cdot$ $K_3 =$ SMS OTP (AES-128-CTR encrypted OOB envelope + 128-bit random salt).
- **Immediate NFC Counter Consumption**: As soon as $K_1$ is cryptographically valid (`k1_ok`), `last_verified_nfc_counter` advances immediately to the read `ctr`, even if $K_2$ or $K_3$ fail (closing replay of the same `(ctr, MAC)` pair).
- 6-digit OTP salted with 128-bit `k3_random_salt`; permanent lock after 5 authenticated failures.
- Per-caller rate-limiting (`ERR_CALLER_RATE_LIMITED`) after 5 unauthenticated probes without a valid tag.
- Constant-time evaluation (`SV2 + CMAC + HMAC` computed unconditionally without leaking concurrent `lock cmpxchg` contention).
- Recovery of $K_2/K_3$ (`recover_activation_keys`) requires matching the original verified checkout payment receipt (`verified_checkout_payment_tx_id`) and vault commitment, incrementing `recovery_version++`.
  $$\text{Token} = \text{FNV1a}_{64} / \text{HMAC}\left(K_1 \parallel K_2 \parallel K_3 \parallel \text{recovery\_version},\; K_{\text{Servidor}}\right)$$

### Invariant 4 — Modo Búnker EdTech
- Focus verification (`verify_foreground_window_match`) compares the active window against the session-bound handle (`bound_hwnd_id_`), never against itself.
- Focus attestation signature is emitted with the monitor's exclusive `enclave_attestation_key_` (strictly separated from the student's `custodial_vault_id`).
- Challenge visual seed (`encrypted_visual_seed`) is encrypted on the server with `AES128` under `server_bunker_secret_`.
- Scoring curve: `100 pts` ($t \le 12\text{ s}$); linear interpolation `100 -> 30 pts` ($12\text{ s} < t \le 25\text{ s}$); `0 pts` ($t > 25\text{ s}$). Each focus loss multiplies the score by $0.75^k$. Disqualification ($> 3$ mutations) is immutable for the entire epoch (`issue_initial_challenge` returns `question_id = 0`).

### Invariant 6 — 500×4 Orphan Pool, Half-Open 48h ROFR & Loyalty Completion Reward
- Hard ceiling: `500` physical shirts, `500` NFTs per character (`C0..C3`), `500` Shirt NFTs.
- Half-open 48h ROFR window: exercise valid if `elapsed < 172,800 s`; automatic sweep to the public collector pool if `elapsed >= 172,800 s`.
- `shirt_nft_minted_at_checkout` flag prevents double Shirt NFT minting when exercising the 48h ROFR.
- P2P self-transfer blocked (`from_id != to_id`). Tokens from a full pack (`minted_in_full_pack`) or already redeemed (`redeemed_for_completion`) require `buyer_acknowledges_redeemed_status = true`.
- Self-funded `$35.00` (`3,500 ¢`) provision per full pack (`$20.00` mint/gas + `$15.00` physical shirt reserve).
- 4/4 completion reward: Shirt NFT if stock `< 500`, or **Physical Consolation Shirt** (`$15.00` debited from the provision fund) **exclusively for external collectors with 0 prior Shirt NFTs**, limited to 1 lifetime claim per user.

---

## 3. Portable Specification of State Transitions (13 Core Contracts)

| Operation | Key Inputs | Preconditions | Mutations / Effect | Canonical Rejection Codes |
| :--- | :--- | :--- | :--- | :--- |
| `settle_epoch` (Inv.1) | `epoch_id, inflow_cents, shares[]` | `ACTIVE` account; valid tag; 1 garment/epoch; HMAC OK | Distributes 70%; reserves 30%; rebate $\to$ escrow | `INACTIVE; SYBIL_*; NO_SHARES` |
| `renew_subscription` (Inv.2) | `user_id, payment_cents, use_rebate` | `ACTIVE` or `RESTRICTED`; valid receipt (TTL 300s) | Consumes rebate from escrow; state $\to$ `ACTIVE`; `debt=0` | `RECEIPT_INVALID; INSUFFICIENT_FUNDS` |
| `bind_external_wallet` (Inv.2) | `user_id, wallet_addr, challenge_response, 2FA` | Valid challenge-nonce; 2FA OK | Binds wallet; starts 24h withdrawal cooldown | `CHALLENGE_INVALID; 2FA_FAIL` |
| `request_withdrawal` (Inv.2) | `user_id, amount_cents` | `ACTIVE`; bound wallet; 24h cooldown elapsed; `balance >= amount` | Debits balance; records withdrawal | `NOT_ACTIVE; NO_WALLET; COOLDOWN; INSUFFICIENT` |
| `verify_tripartite_activation` (Inv.3+5) | `garment_id, K1, K2, K3, ctr, mac, caller_id` | Not activated; K2/K3 unconsumed; TTL OK; rate-limit OK | If K1 OK $\to$ advances `last_verified_nfc_counter`; if 3/3 $\to$ `activated=true`; consumes K2/K3 | `ALREADY_USED; TTL_EXPIRED; INVALID_3KEY; RATE_LIMITED; REPLAY` |
| `recover_activation_keys` (Inv.5) | `garment_id, payment_tx_hash, vault_hash, new_K2, new_K3` | Not activated; payment and vault hashes match | `recovery_version++`; reissues K2/K3; resets consumed flags | `ALREADY_ACTIVATED; HASH_MISMATCH` |
| `issue_bunker_challenge` (Inv.4) | `user_id, session_hwnd` | Not disqualified in epoch; valid session | Emits challenge with encrypted seed; locks `bound_hwnd_id_` | `DISQUALIFIED; SESSION_INVALID` |
| `submit_bunker_answer` (Inv.4) | `user_id, answer, observed_hwnd, focus_attest, t_sec` | Active challenge; not disqualified | Computes score ($\text{curve} \times 0.75^k$); if $k > 3 \to$ disqualifies (immutable) | `FOCUS_MISMATCH; ATTEST_INVALID; DISQUALIFIED` |
| `purchase_shirt_pack` (Inv.6) | `user_id, gift_char_idx, buy_remaining_3, include_shirt_nft` | `shirts_sold < 500`; valid payment receipt | Increments sold; releases C1–C3 or reserves 48h; sets `shirt_nft_minted` flag | `SOLD_OUT; RECEIPT_INVALID` |
| `exercise_48h_option` (Inv.6) | `user_id, order_id, chars_to_buy[]` | `elapsed < 172800`; no `shirt_nft_minted_at_checkout` for 2nd NFT | Mints characters; never emits 2nd Shirt NFT | `ROFR_EXPIRED; DOUBLE_NFT_BLOCKED` |
| `release_expired_48h` (Inv.6) | `order_id` (automatic sweep) | `elapsed >= 172800` | Releases C1–C3 to public collector pool | — (internal operation) |
| `claim_completion_reward` (Inv.6) | `user_id, has_chars[4], mode` | 4/4 complete; if `PHYSICAL`: 0 prior Shirt NFTs + fund $\ge 1500\text{¢}$; 1 claim/user | Debits `$15` from fund; grants Shirt NFT (if stock) or Physical Consolation Shirt | `INCOMPLETE; ALREADY_CLAIMED; NO_PROVISION; HAS_SHIRT_NFT` |
| `transfer_character_p2p` (Inv.6) | `from_id, to_id, char_id, fee_paid, buyer_ack_redeemed` | `from != to`; `$5` fee to Pool; if redeemed/full_pack $\to$ `ack=true` | Transfers ownership; routes 100% of fee to Backing Pool | `SELF_TRANSFER; FEE_MISSING; ACK_REQUIRED` |

---

## 4. Ten Non-Negotiable Operational Principles
1. Accounting exclusively in integer cents (`int64_t`). Zero floating-point arithmetic in money.
2. No fixed USD liability decoupled from real Pool inflow.
3. No single-key physical activation; a valid $K_1$ immediately consumes the NFC counter.
4. No infinite or retroactive debt (`RESTRICTED_DEBT_FREE`).
5. No Shirt NFT supply inflation beyond `500`.
6. No physical consolation prize without prior self-funded provision and without being an external collector (`0` Shirt NFTs).
7. No static text exam; graphical micro-reactives + time curve + focus penalty.
8. No reusable receipt/OTP after consumption or after `recovery_version++`.
9. No P2P self-transfer or resale of a redeemed token without explicit buyer acknowledgment.
10. Constant-time authentication evaluation; rate-limiting of unauthenticated probes.

---

## 5. Native Binary Executable & Verification
- Source: `./Raven_Native_Core\bench\raven_tumi_phygital_bunker_engine.cpp`
- Executable: `./Raven_Native_Core\bench\raven_tumi_phygital_bunker_engine.exe` (`-static -s`)
- Verification: `1,940 / 1,940` dynamic assertions (`EXIT_CODE = 0`).
