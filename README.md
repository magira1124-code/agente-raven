# Agente Raven — Núcleo Soberano C++20 & Raven Studio

> **Sello de Integridad:** `0x4E495256454E`  
> **Arquitectura:** ISO C++20 en `Raven_Native_Core/` (solo stdlib/Win32; `server/` y `03_Raven_Studio/` incluyen dependencias vendoreadas de terceros: `sqlite3`, `nlohmann/json`, `CodeMirror`, `GrapesJS`)  
> **Licencia y Alcance:** Vitrina técnica pública (*Source-Available*, `All Rights Reserved` — ver [LICENSE](LICENSE)). Este remoto expone únicamente el plano auditable del núcleo C++20; el demonio local `NirvenEngineD_v6`, los pesos binarios `.bin`, las estrategias propietarias de trading/arbitraje, el estado de exchange y cualquier módulo clínico permanecen fuera de este repositorio.  
> **Organización:** NirvenLabs / Nirven Node Labs

---

## 1. Visión y Arquitectura

**Agente Raven** es el repositorio público y autónomo del **núcleo cognitivo, verificador formal CoC/RVFL, motor generativo nativo C++20 y consola ejecutiva (Raven Studio)** de Raven:

```mermaid
flowchart TD
    User["Operador (NirvenLabs)"] --> Studio["03_Raven_Studio\nConsola XAML/WPF + Web UI"]
    Studio --> NativeCore["Raven_Native_Core\nCortex C++20 + RVFL v2.15 + Autocode TCB"]
    Studio --> Brain["core/ & 01_Arena_y_Cerebro\nBPE 65k, BookCortex BM25 y Memoria Muscular O(1)"]
    Studio --> Memory["06_Data_Engine & knowledge/\n113 Invariantes Científicos/Técnicos Puros"]
    NativeCore --> CI[".github/workflows/ci-cpp20.yml\nCI Reproducible: RVFL + Red-Team CoC + Sintaxis C++20"]
```

---

## 2. Componentes Principales del Repositorio

### `Raven_Native_Core/` (Núcleo ISO C++20 sin Dependencias Externas)
- **Verificación Formal Deductiva (`include/lean/`, `src/rvfl_cli.cpp`, `tools/raven_autonomous_discovery_v2.cpp`):**
  - `LeanRavenKernel.hpp` (núcleo CoC v2.15 con helpers `RBool`/`Nat` acotados; CLI `rvfl_cli.cpp` etiquetada v2.13) y `LeanRavenParser.hpp`: Kernel del Cálculo de Construcciones (CoC) con `Prop` impredicativo, comprobación estricta `0 axiomas`, refutación intuicionista mediante matriz de Heyting `G3`, detección AST de vacuidad/redex/ramas muertas y auditoría de ledger (`--audit-ledger`).
  - `RavenFormalVerifier.hpp` y `RavenCapa1ArithmeticGoals.hpp`: Verificador deductivo y metas aritméticas de Peano/inducción.
- **Córtex Generativo, CEGIS y Agente Autocode (`include/cortex/`, `tools/test_raven_autocode_bench.cpp`):**
  - `RavenTransformerV3.hpp` y `RavenGenerativeModel.hpp`: Inferencia Transformer nativa en C++20 AVX2/FMA con KV-cache y muestreo híbrido/puro `RVT3` (`SamplingConfig::pure_transformer_v3`).
  - `RavenAutocodeAgentC20.hpp`: Motor transaccional multi-archivo con snapshot/rollback automático ante fallos en el último paso (`T33`), ejecución directa `CreateProcessA` sin shell (`T34`) y verificación fail-closed por SHA-256 de compilador fijado (`T35`). Su verificación sintáctica C++20 corre en GitHub Actions ([ci-cpp20.yml](.github/workflows/ci-cpp20.yml)); la ejecución completa `35/35 PASS` (con pin SHA-256 del compilador local) corresponde al entorno Windows MinGW local.
  - `RavenCegisPlannerC20.hpp`, `CodegenSynthesizerC20.hpp`, `RavenRecursiveTheoremEngineC20.hpp`, `RavenFormalRlvrEngineC20.hpp`, `BookCortexRctxEngine.hpp`, `AuxiliaryEnginesC20.hpp` y `SovereignNeuralCortex.hpp`.
- **Gobernanza de Hardware y Seguridad (`include/hardware/`, `include/security/`, `include/bitboard/`, `include/engine/`):**
  - `HardwareMemoryGovernor.hpp` y `SovereignServerLifecycle.hpp`: Control dinámico de presupuesto RAM (tope configurable sobre RAM libre) y afinidad de hilos.
  - `Sha256.hpp`, `PeBinaryInspector.hpp`, `raven_web3_sc_handshake_auditor.cpp`: Primitivas de referencia FIPS/RFC (SHA-256, HMAC, AES-128 por tabla `SBOX` para pruebas funcionales de vectores TLS 1.3, WPA2/3 y NTAG 424 DNA — no implementación *bitsliced* en tiempo constante en esta copia pública), inspección estática PE32/PE32+ y auditoría estática heurística de contratos Solidity/Move (búsqueda de patrones tras eliminación previa de comentarios, sin compilador `solc`).
  - `FastBoard.hpp`, `SovereignDualNNUE.hpp`, `SearchEngine.hpp`: Motor de ajedrez bitboard con Dual-NNUE y LazySMP.

### `core/`, `01_Arena_y_Cerebro/` y `server/`
- `core/raven_book_cortex.hpp`: Motor RAG BM25 invertido en RAM en C++20 puro (sin Python).
- `01_Arena_y_Cerebro/raven_bpe_tokenizer.hpp` y `simbolos_golden.tsv`: Tokenizador BPE *zero-alloc* y léxico simbólico.
- `server/agente_raven_server.cpp` y `server/gui/`: Servidor HTTP nativo C++20 con interfaz web.

### `03_Raven_Studio/` (Consola Ejecutiva)
- `RStudio.cxsl`, `RStudio_Core.ps1` y `Launch_RStudio.bat`: Interfaz XAML/WPF para monitoreo local, chat y consola de herramientas.

### `knowledge/` y `06_Data_Engine/`
- `raven_learned_knowledge.json`: **113 invariantes** técnicos y científicos puros (criptografía, verificación formal, causalidad de Pearl, sistemas dinámicos, control óptimo de Kalman y fisiología/farmacocinética teórica). El archivo se mantiene en `06_Data_Engine/` (herramientas de `Raven_Native_Core/`) y `knowledge/` (consumido por `server/agente_raven_server.cpp`).
- `knowledge/books_raw/`: Directorio vacío salvo README para textos locales de licencia abierta (`.gitignore` excluye `.txt`/`.pdf` de terceros, `.bmp` y dumps externos de catálogo).

---

## 3. Política de Privacidad, Seguridad y Licencias

1. **Cero Claves API o Secretos:** No existen credenciales, llaves privadas ni archivos `.env` en el árbol publicado. Cualquier integración externa opcional debe leerse exclusivamente desde variables de entorno locales (`$env:BYBIT_API_KEY`, `$env:BYBIT_API_SECRET`, etc.).
2. **Aislamiento Total de Datos Privados y Lógica Propietaria:** Este repositorio no incluye el demonio local, pesos `.bin`, estrategias propietarias de trading/arbitraje, datos clínicos reales (PHI), historias clínicas, módulos de auditoría hospitalaria, credenciales de ERP/red interna, rutas locales de usuario, imágenes `.bmp` ni libros con derechos de autor de terceros. Algunos headers generales de enrutamiento y léxico (`core/raven_muscle_memory.hpp`, `AuxiliaryEnginesC20.hpp`) conservan reglas médicas teóricas de referencia sin datos de pacientes.
3. **Raíz Única de Código:** Se eliminó la copia duplicada `native_core/` (44 archivos) y los headers duplicados en `01_Arena_y_Cerebro/`, dejando `Raven_Native_Core/` como única raíz del núcleo C++20 y `core/` como biblioteca única para `server/agente_raven_server.cpp`.
4. **CI Público Reproducible ([.github/workflows/ci-cpp20.yml](.github/workflows/ci-cpp20.yml)):** En cada push sobre `windows-latest` se ejecutan automáticamente la compuerta de higiene, compilación + verificación de `rvfl_cli.cpp` (prueba `Q.E.D.` y bloqueo de `axiom`), compilación + `--self-test` red-team CoC/Heyting `G3`/anti-vacuidad de `raven_autonomous_discovery_v2.cpp`, y validación `-std=c++20 -fsyntax-only` de `test_raven_autocode_bench.cpp`, `raven_vault_reader_cli.cpp`, `raven_inference_kernel.cpp` y `agente_raven_server.cpp`.
5. **Propiedad Intelectual (Vitrina):** Todo el código se publica bajo `All Rights Reserved` ([LICENSE](LICENSE)) exclusivamente para inspección técnica y auditoría; no otorga licencia de redistribución ni explotación comercial.
6. **Verificación de Compilación C++20:** Los módulos de `Raven_Native_Core/` compilan con MinGW GCC / Clang (`-std=c++20 -O3 -mavx2 -mfma -static -Wa,-muse-unaligned-vector-move`) sin dependencias externas (`server/` y `03_Raven_Studio/` usan copias vendoreadas de `sqlite3`, `nlohmann/json`, `CodeMirror` y `GrapesJS`).

---

## 4. Compilación y Verificación Rápida

```powershell
# Verificador formal RVFL / CoC v2.13
g++ -std=c++20 -O3 -IRaven_Native_Core/include -o rvfl.exe Raven_Native_Core/src/rvfl_cli.cpp

# Suite de Autocode Sandbox (35/35: rollback T33, allowlist sin shell T34, pin SHA-256 T35)
g++ -std=c++20 -O3 -IRaven_Native_Core/include -IRaven_Native_Core/tools -I01_Arena_y_Cerebro -o test_autocode.exe Raven_Native_Core/tools/test_raven_autocode_bench.cpp -lws2_32 -lwinhttp -lbcrypt -lcrypt32 -lpsapi

# Motor de descubrimiento autónomo CoC / Auditor de Ledger (--audit-ledger)
g++ -std=c++20 -O3 -IRaven_Native_Core/include -IRaven_Native_Core/tools -I01_Arena_y_Cerebro -o raven_discovery.exe Raven_Native_Core/tools/raven_autonomous_discovery_v2.cpp -lws2_32 -lwinhttp -lbcrypt -lcrypt32 -lpsapi
```
