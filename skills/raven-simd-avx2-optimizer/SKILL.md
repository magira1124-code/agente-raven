---
name: raven-simd-avx2-optimizer
description: Vectorizacion intrinseca AVX2/FMA de 256 bits (_mm256_fmadd_ps, reducciones horizontales y alineacion de cache de 64 bytes).
---

# Raven SIMD AVX2/FMA Optimizer

## Patron de Vectorizacion en Silicio
- Procesar 8 flotantes de 32 bits por ciclo mediante `_mm256_fmadd_ps(a, b, c)`.
- Alinear buffers criticos con `alignas(64)` para evitar *false sharing* y cruces de linea de cache.
- Benchmark de referencia en esta estacion: **55.76 GFLOPS** en GEMM AVX2 (3.28x sobre escalar) y **2,166.48 MElementos/s** en cuantizacion INT8.
