---
name: raven-web3-smart-contract-and-handshake-auditor
description: Analizador estatico heuristico de Smart Contracts (Solidity EVM y Sui Move) con eliminacion previa de comentarios y pruebas funcionales de protocolos de Handshake (TLS 1.3 RFC 8446, WPA2/3 4-Way EAPOL, TCP SYN-Cookies RFC 4987 y NTAG 424 DNA ISO/IEC 9798-2) validadas contra vectores oficiales FIPS/RFC en C++20.
---

# Raven Web3 Heuristic Smart Contract Analyzer & Handshake Vector Tester (`C++20`)

## 1. Alcance y Límites Metodológicos
- **Primitivas y Vectores Oficiales Verificados al Arranque:**
  - **SHA-256 (`FIPS 180-4`):** `"abc"` $\to$ `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad`.
  - **HMAC-SHA-256 (`RFC 4231 Test Case 2`):** Key `"Jefe"`, Data `"what do ya want for nothing?"` $\to$ `5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843`.
  - **HKDF-SHA-256 (`RFC 5869 Test Case 1`):** PRK `077709362c2e32df0ddc3f0dc47bba6390b6c73bb50f9c3122ec844ad7c2b3e5`, OKM (42B) `3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865`.
  - **AES-128 (`FIPS 197 Appendix B`):** Key `2b7e151628aed2a6abf7158809cf4f3c`, Plaintext `3243f6a8885a308d313198a2e0370734` $\to$ Ciphertext `3925841d02dc09fbdc118597196a0b32`.
  - **SipHash-2-4 (`Aumasson & Bernstein Official Vector`):** Key `00..0f`, Msg `00..0e` (15B) $\to$ `0xa129ca6149be45e5`.
  - *Nota:* Para transporte criptográfico en producción se debe enlazar con **OpenSSL** o **libsodium**. Para verificación simbólica formal de protocolos criptográficos utilizar **Tamarin Prover** o **ProVerif**.
- **Análisis Estático Heurístico de Smart Contracts:**
  - Elimina comentarios `//` y `/* */` antes de evaluar patrones y cuenta con suite de regresión automatizada ([`test_auditor_regression.js`](file:///./local_workspace y `run_comment_regression_test()` en C++20) para garantizar que menciones de `onlyOwner` dentro de comentarios nunca supriman alertas (`SWC-106`).
  - Para auditorías de producción debe complementarse con análisis de flujo de datos e representación intermedia vía **Slither** / **Aderyn** y pruebas de invariantes en **Foundry**.

## 2. Taxonomía Corregida de Reglas Heurísticas
- **`SWC-107` (Reentrancy):** Llamada externa `.call{value: ...}` antes de actualizar `balances[msg.sender]` sin `nonReentrant`.
- **`SWC-101` (Integer Overflow/Underflow):** `pragma solidity <0.8.0` sin `SafeMath`.
- **`SWC-112` (Delegatecall to Untrusted Callee):** `.delegatecall()` sin control de acceso.
- **`SWC-106` (Unprotected Selfdestruct):** `selfdestruct` / `suicide` sin `onlyOwner` en código activo.
- **`SWC-117 / SWC-121` (Signature Replay & Malleability):** `ecrecover` sin `nonce` monotónico o sin `block.chainid` (EIP-712).
- **`DEFI-ORACLE-001` (`OWASP-SC02 / CWE-829`, Spot Price Oracle Manipulation):** Uso de `getReserves()` instantáneo sin TWAP ni oráculo con heartbeat. *(No confundir con `SWC-136`).*
- **`SWC-136` (Unencrypted Private Data On-Chain):** Variables de estado `private` que almacenan secretos en texto plano en storage on-chain (legibles vía `eth_getStorageAt`).
- **`SWC-114` (Transaction Order Dependence / Front-Running):** Solución en texto plano enviada a la mempool sin esquema Commit-Reveal.
- **`SWC-109` (Uninitialized Storage Pointer):** Struct local `storage` sin inicializar apuntando al `slot 0`.
- **`SWC-128` (DoS With Block Gas Limit):** Bucle sobre `.length` de array dinámico.
- **`SWC-115` (Authorization through `tx.origin`):** Uso de `tx.origin == owner`.
- **`MOVE-CAP-001` (Sui Move Shared Object Missing Capability):** Mutación de `&mut Treasury` compartido sin exigir `&AdminCap`.

## 3. Ejecución
- **C++20:** `./Raven_Native_Core\bin\raven_web3_sc_handshake_auditor.exe`
- **Suite de Regresión JS:** `node ./05_Ciberseguridad\test_auditor_regression.js`
