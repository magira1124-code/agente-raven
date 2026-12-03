---
name: raven-chain-of-verification
description: Metodología Chain-of-Verification (CoV) y auditoría hostil de silicio para código C++20/C++26, benchmarks y matemáticas en Raven Sovereign Suite. Erradica de raíz el sesgo test-on-train, discrepancias aritméticas/dimensionales, sobre-adjudicaciones normativas (FIDE/CIE-10) y afirmaciones de rendimiento sin instrumentación física comprobable.
---

# Raven Chain-of-Verification (CoV) & Silicon Proof Protocol

> **Sello de Integridad:** `0x4E495256454E`  
> **Ámbito de Aplicación:** Obligatorio para todo código C++, benchmark de rendimiento, reporte matemático, motor de ajedrez, tokenizador y auditoría forense en Raven.  
> **Comando de Silicio:** `powershell -ExecutionPolicy Bypass -File "./scripts\run_preflight_gate.ps1"`

---

## 1. Fundamento: ¿Por qué es Necesario el CoV?

La generación de código y análisis por modelos de lenguaje sufre de **asimetría de optimismo**: el modelo constructor tiende a redactar pruebas sintéticas que confirman su código (*test-on-train*) y a formular estimaciones teóricas sin validar dimensiones matemáticas estrictas.

Auditores analíticos escépticos (como Claude o Grok) operan sin la carga de programar: leen el informe con una postura estrictamente hostil y una calculadora en mano, detectando:
1. Pruebas circulares donde el test se hizo con el mismo diccionario (*test-on-train*).
2. Comparaciones dimensionalmente inválidas (ej. comparar el peso de una matriz de pesos densa con un array plano de enteros).
3. Confusión de heurísticas de un script con reglas oficiales (ej. llamar "Tablas FIDE" a un corte arbitrario de 220 plies).
4. Afirmaciones de "cero asignaciones" o "cero fugas" sin instrumentación física en silicio.

**Esta habilidad impone una Cadena de Verificación (Chain-of-Verification / CoV) en 5 pasos antes de que cualquier código o informe se considere final.**

---

## 2. El Protocolo CoV en 5 Pasos

```mermaid
flowchart TD
    Step1["Paso 1: Extracción de Aserciones Nucleares (Fact Extraction)"] --> Step2["Paso 2: Generación de Preguntas de Refutación (Adversarial Querying)"]
    Step2 --> Step3["Paso 3: Verificación Física en Silicio (Execution-Grounded Probe)"]
    Step3 --> Step4["Paso 4: Corrección Cruzada y Sanitización Dimensional"]
    Step4 --> Step5["Paso 5: Veredicto CoV Formal y Emisión"]
```

---

### Paso 1: Extracción de Aserciones Nucleares (*Fact Extraction*)
Antes de emitir cualquier conclusión técnica, extraer explícitamente en una lista:
- **Aserciones de Memoria:** Working set, RSS, huella en disco, asignaciones dinámicas en heap.
- **Aserciones Aritméticas:** Ratios de compresión, conteo de parámetros, clases de salida, speedups.
- **Aserciones Normativas:** Reglas FIDE, intervalos de confianza de ELO, guías clínicas (NTS-MINSA, ATLS).
- **Aserciones de Compilador:** Estándar C++ utilizado (`-std=c++20`), optimizaciones (`-O3 -mavx2`).

---

### Paso 2: Generación de Preguntas de Refutación (*Adversarial Querying*)
Para cada aserción extraída, plantear las preguntas que un auditor hostil formularía:
1. **¿Hay sesgo *Test-on-Train*?** ¿La cadena de prueba está armada con los mismos términos con los que se pobló el diccionario?
2. **¿Existe consistencia dimensional?** En la fórmula $A / B = C$, ¿$A$ y $B$ tienen la misma unidad física? (¿Estamos comparando bytes con bytes o pesos de red con índices?).
3. **¿La terminología es exacta según el estándar oficial?** ¿El resultado es una regla oficial (FIDE, NTS-MINSA) o una variable local del script?
4. **¿La afirmación de memoria está instrumentada?** ¿Existe un interceptor físico de `operator new` o una corrida ASan que demuestre que `allocs == 0`?
5. **¿Qué ocurre en el peor caso (*Worst-Case Bound*)?** ¿Qué pasa con entradas vacías, bytes aleatorios o palabras no presentes en el léxico (*Out-Of-Vocabulary*)?

---

### Paso 3: Verificación Física en Silicio (*Execution-Grounded Probe*)
Ejecutar físicamente en consola los bancos de prueba de silicio:
1. **Prueba de Reserva Real (Holdout Dataset):**
   - Para tokenizadores: Evaluar sobre contratos reales de OpenZeppelin (`IERC20.sol`) y notas clínicas reales con tildes y ñ.
   - Si el léxico expande ($<1.0\times$), reportar con veracidad: *"Expansión por OOV"*.
2. **Fuzzing de Bytes Arbitrarios:**
   - Barrido de los 256 bytes `0x00` a `0xFF` y 10,000 cadenas de bytes aleatorios para certificar reversibilidad 100% *lossless*.
3. **Contador de `operator new`:**
   - Sobrecargar `void* operator new(size_t)` con un contador atómico durante el bucle crítico de búsqueda o evaluación y certificar en consola: `allocs = 0`.
4. **Ejecución del Runner Pre-Vuelo:**
   ```powershell
   powershell -ExecutionPolicy Bypass -File "./scripts\run_preflight_gate.ps1"
   ```

---

### Paso 4: Corrección Cruzada y Sanitización Dimensional
Si la ejecución física revela que la intuición o fórmula previa contenía una falla:
- **La medición física en silicio siempre anula cualquier especulación.**
- Rectificar las dimensiones matemáticas (ej. $3000^3 \times 8\text{ B} = 216\text{ GB}$, razón de clases $4.12 \times 10^5$).
- Reemplazar cualquier etiqueta inflada por su término exacto (*"Adjudicación por límite de plies del benchmark (partida inconclusa)"*, *"Muestra insuficiente (<30 partidas) para determinación de ELO"*).

---

### Paso 5: Veredicto CoV Formal y Emisión
Solo cuando las 5 compuertas físicas arrojen `[PASO]`, se emite la conclusión con su evidencia empírica en consola, commit de GitHub y número de prueba física en disco.

---

## 3. Matriz de Invariantes Inmutables de Raven

| Dominio | Invariante Obligatoria | Violación Prohibida |
| :--- | :--- | :--- |
| **BPE & Tokens** | El espacio de direccionamiento `uint16_t` (65,536) debe distinguirse del léxico activo (ej. 962 tokens). | Llamar "vocabulario de 65k" a un archivo de 962 tokens sin aclarar capacidad vs léxico. |
| **Compresión** | Toda métrica de compresión debe contrastarse con texto de reserva real nunca visto. | Reportar compresión midiendo exclusivamente frases armadas con las palabras clave del léxico. |
| **Ajedrez FIDE** | Tablas FIDE son solo ahogado, triple repetición, regla de 50 movimientos o insuficiencia material. | Calificar un corte de 220 plies de un script local como "Tablas FIDE Reglamentarias". |
| **Estadística ELO** | Para atribuir un delta ELO con validez formal se requieren $N \ge 30$ partidas con intervalo de confianza. | Atribuir un ELO fijo a partir de 1 o 2 partidas de prueba. |
| **Silicio & Heap** | La etiqueta "Zero-Alloc" exige un contador global de `operator new` que imprima `0` en silicio. | Afirmar cero asignaciones basándose únicamente en la intención teórica del código. |
| **Compilador** | Reportar la bandera exacta usada (`-std=c++20`). | Afirmar "C++26 puro" cuando la línea de comandos ejecutó `-std=c++20`. |
