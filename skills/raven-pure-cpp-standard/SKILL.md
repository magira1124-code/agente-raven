---
name: raven-pure-cpp-standard
description: Directiva constitucional de C++17..C++26 puro, cero dependencias externas, compilacion MinGW GCC 16.1 (-O3 -march=native -mavx2 -mfma) y anclaje de memoria episodica.
---

# Raven Pure C++20/C++26 Sovereign Standard

## Reglas Constitucionales
- Compilar siempre en ISO C++20/C++23 puro (`-std=c++20 -O3 -march=native -mavx2 -mfma`).
- Cero dependencias externas de terceros (solo STL y APIs nativas Win32/Winsock2/WinHTTP).
- Evitar Undefined Behavior por desbordamiento de enteros con signo en bucles `-O3` (usar tipos `uint32_t` / `uint64_t` explicitos en generadores LCG/hashes).
