---
name: raven-sovereign-game-engine
description: Plantilla y arquitectura constitucional para motores de videojuegos voxel y 3D en C++20..C++26 puro sin librerías externas. Define patrones AVX2/SIMD, oclusión ambiental (AO), sistemas de crafteo multicategoría, interfaces gráficas 9-slice y físicas O(1) de silicio.
---

# Raven Sovereign Game Engine Architecture (C++20..C++26 Puro)

Este skill define la plantilla arquitectónica y los estándares de ingeniería inmutables para el desarrollo de motores de videojuegos voxel y 3D de ultra-alto rendimiento en silicio nativo, garantizando **cero dependencias externas**, **120 FPS estables**, **máxima fidelidad estética** y **consumo mínimo de tokens** para modelos de inferencia (Gemini 3.8, Argon, Raven Titan).

---

## 1. Pilares Constitucionales del Motor

1. **Lenguaje y Ecosistema**:
   - Programación exclusiva en **C++20, C++23 o C++26**.
   - **Cero librerías externas**: Prohibido el uso de Boost, Qt, SDL, SFML, GLFW, CMake, vcpkg o Conan.
   - Únicamente la **Biblioteca Estándar de C++ (ISO STL)** y APIs nativas del sistema operativo (Win32 GDI / Framebuffer directo en Windows).

2. **Rendimiento de Silicio (AVX2 / SIMD / Multi-Threading)**:
   - Pipeline de renderizado por software basado en **DDA Voxel Raymarching** particionado en hilos trabajadores (`std::thread`) sincronizados por atómicos y `_mm_pause()`.
   - Cero asignaciones dinámicas de memoria (`malloc`, `new`, `std::vector::push_back`) dentro del bucle de renderizado principal ($O(1)$ amortizado).
   - Generación y streaming de chunks acelerado mediante tablas de consulta precalculadas (LUTs) de funciones trigonométricas y mapas de altura por columna.

3. **Fidelidad Estética y Shading**:
   - **Oclusión Ambiental (Smooth Lighting AO)**: Atenuación cúbica en esquinas y contactos de vóxeles para dotar al mundo de volumen y profundidad tridimensional real.
   - **Cielo Celeste y Óptica**: Ciclo día/noche con disco solar brillante diurno, luna pálida nocturna y cúpula de estrellas pseudo-aleatorias centelleantes.
   - **Post-Procesado Cinemático**: Viñeteado radial suave en bordes de pantalla para enfoque visual cinematográfico.
   - **Perspectiva en Primera Persona**: Brazo de Steve animado con balanceo de caminata, arco de ataque/minado e ítem sostenido tridimensional en mano derecha.

4. **Interfaz de Usuario Auténtica (Minecraft 9-Slice & Pixel Font)**:
   - Paneles contenedores con textura de piedra procedural dithered (`#C6C6C6` con grano fino) y bisel doble (`#FFFFFF` superior/izquierdo, `#373737` inferior/derecho).
   - Casillas de inventario hundidas en bajo relieve 3D (`#373737` sombra interior, `#8B8B8B` fondo, `#FFFFFF` reborde inferior).
   - Fuente pixel-art proporcional de 8x8 con sombra negra clásica (`#3F3F3F`) para legibilidad cristalina a cualquier resolución.
   - Tooltips flotantes estilo Minecraft Java: ventana violeta oscura (`#100010`) con borde de gradiente púrpura (`#5000FF` / `#28007F`), títulos coloreados por rareza y listado detallado de ingredientes.

5. **Economía de Juego y Sistema de Crafteo Multicategoría**:
   - Registro centralizado de recetas categorizadas:
     - `[HERRAMIENTAS Y ARMAS]`: Picos, Hachas, Palas, Espadas (Madera, Piedra, Hierro, Diamante).
     - `[CONSTRUCCIÓN]`: Tablones, Ladrillos de Piedra, Ladrillos Rojos, Vidrio, Arenisca, Cuarzo, Musgo.
     - `[MINERALES COMPRIMIDOS]`: Bloques de Hierro, Oro, Diamante, Esmeralda, Redstone, Lapislázuli.
     - `[UTILIDAD Y MECANISMOS]`: Antorchas/Luminaria, Mesa de Crafteo, Horno, Cofre, Librería, TNT, Obsidiana.
     - `[TINTES Y DECORACIÓN]`: Lanas de Colores (Roja, Azul, Verde, Amarilla, Negra).
   - Verificador de ingredientes por histograma de 256 casillas (`counts[256]`), admitiendo crafteo manual 2x2 y fabricación instantánea de 1-clic por catálogo.

---

## 2. Plantilla de Estructura de Datos para Recetas

```cpp
struct CraftRecipe {
    const char* name;
    uint8_t category; // 0=Herramientas, 1=Construcción, 2=Minerales, 3=Utilidad, 4=Tintes
    uint8_t out_blk;
    int out_cnt;
    uint8_t in_blk1;
    int in_cnt1;
    uint8_t in_blk2;
    int in_cnt2;
};
```

---

## 3. Matriz de Shading y Oclusión Ambiental (AO)

```cpp
// Ecuación de Sombra Direccional + Oclusión Ambiental
double shade = 0.72;
if (hit.ny > 0) shade = 1.0;
else if (hit.ny < 0) shade = 0.45;
else if (hit.nx != 0) shade = 0.85;
else if (hit.nz != 0) shade = 0.70;

// Oclusión de Esquinas (AO de 4 Vecinos Superiores)
if (hit.ny > 0) {
    bool w = world.is_solid(hit.x - 1, hit.y + 1, hit.z);
    bool e = world.is_solid(hit.x + 1, hit.y + 1, hit.z);
    bool n = world.is_solid(hit.x, hit.y + 1, hit.z - 1);
    bool s = world.is_solid(hit.x, hit.y + 1, hit.z + 1);
    if (w && hit.hit_u < 0.22) shade *= (0.68 + 0.32 * (hit.hit_u / 0.22));
    if (e && hit.hit_u > 0.78) shade *= (0.68 + 0.32 * ((1.0 - hit.hit_u) / 0.22));
    if (n && hit.hit_v < 0.22) shade *= (0.68 + 0.32 * (hit.hit_v / 0.22));
    if (s && hit.hit_v > 0.78) shade *= (0.68 + 0.32 * ((1.0 - hit.hit_v) / 0.22));
}
```

---

## 4. Viñeteado Cinemático de Pantalla

```cpp
// Viñeteado radial cuadrático aplicado en el framebuffer final
double dx = (x - RENDER_W * 0.5) / (RENDER_W * 0.5);
double dy = (y - RENDER_H * 0.5) / (RENDER_H * 0.5);
double vignette = 1.0 - 0.25 * (dx * dx + dy * dy);
r = static_cast<uint8_t>(r * vignette);
g = static_cast<uint8_t>(g * vignette);
b = static_cast<uint8_t>(b * vignette);
```

---

## 5. Compilación y Despliegue de Silicio Soberano

```powershell
g++ -std=c++20 -O3 -mavx2 -mfma "src/main.cpp" -o "Minecraft_Raven_Sovereign.exe" -lgdi32 -luser32
```
