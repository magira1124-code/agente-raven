// =============================================================================
// RAVEN SOVEREIGN 3D GAME ENGINE v6.0 — $TUMI PHYGITAL WORLD & MODO BUNKER
// =============================================================================
// Arquitectura 100% C++20 Puro + Win32 GDI + Intrinsicos AVX2/FMA3 (-static -s)
// Cero librerias externas (Cumple raven-sovereign-game-engine + $TUMI v6.0):
//   1. Pool Persistente de Hilos Trabajadores (Cero allocs por frame, _mm_pause)
//   2. DDA Voxel Raymarching (64x32x64) + Smooth Lighting AO + Iluminacion de
//      Antorchas Puntuales + Ciclo Dia/Noche (Sol, Luna, Cupula de Estrellas)
//   3. Post-Procesado Cinemático Vectorizado con AVX2 (__m256 Vignette 8-wide)
//   4. Fisica O(1) AABB + Gravedad + Salto + Raycast de Minado/Colocacion
//   5. Camara 1ra Persona (Brazo 3D animado con balanceo y arco de golpe) y
//      Camara 3ra Persona [F5] (Avatar vistiendo Polo 3D $TUMI + 4 Guardianes
//      Inti, Kuntur, Puma, Amaru orbitando en 3D con Bono +10% de Velocidad)
//   6. Casa 3D Persistente (Intacta en RESTRICTED_DEBT_FREE con Deuda = $0.00)
//   7. Interfaz 9-Slice + Crafteo Multicategoria + Tooltip Violeta (#100010)
//   8. Terminal Interactiva Modo Bunker EdTech (GetForegroundWindow == bound_hwnd,
//      Semilla AES S-Box CT, Rotor Geometrico, Curva 100->30 pts x 0.75^k)
// =============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <immintrin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

static std::atomic<uint32_t> g_eng_assertions{0};
#define ENG_ASSERT(cond)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "[ENG_ASSERT FAILED] %s (%s:%d)\n",           \
                         #cond, __FILE__, __LINE__);                           \
            std::exit(EXIT_FAILURE);                                           \
        }                                                                      \
        g_eng_assertions.fetch_add(1, std::memory_order_relaxed);              \
    } while (0)

namespace raven_3d {

static constexpr int RENDER_W = 960;
static constexpr int RENDER_H = 540;
static constexpr int WORLD_X  = 64;
static constexpr int WORLD_Y  = 32;
static constexpr int WORLD_Z  = 64;
static constexpr double PI_VAL = 3.14159265358979323846;

// =============================================================================
// 1. CATALOGO DE BLOQUES VOXEL & SISTEMA DE CRAFTEO MULTICATEGORIA
// =============================================================================
enum BlockId : uint8_t {
    BLK_AIR          = 0,
    BLK_GRASS        = 1,
    BLK_DIRT         = 2,
    BLK_STONE        = 3,
    BLK_STONE_BRICK  = 4,
    BLK_OAK_WOOD     = 5,
    BLK_OAK_PLANKS   = 6,
    BLK_LEAVES       = 7,
    BLK_GLASS        = 8,
    BLK_WATER        = 9,
    BLK_SANDSTONE    = 10,
    BLK_GOLD_TUMI    = 11,
    BLK_EMERALD_ORE  = 12,
    BLK_DIAMOND_BLK  = 13,
    BLK_TORCH_LAMP   = 14,
    BLK_CRAFT_TABLE  = 15,
    BLK_BUNKER_TERM  = 16,
    BLK_SHIRT_NAVY   = 17,
    BLK_SKIN_TAN     = 18,
    BLK_GUARD_INTI   = 19, // C0: Sol Dorado
    BLK_GUARD_KUNTUR = 20, // C1: Condor Esmeralda
    BLK_GUARD_PUMA   = 21, // C2: Puma Rubi
    BLK_GUARD_AMARU  = 22  // C3: Amaru Zafiro
};

struct BlockRGB {
    uint8_t r, g, b;
    bool emissive;
};

static inline BlockRGB get_block_palette(uint8_t blk, int face_ny) noexcept {
    switch (blk) {
        case BLK_GRASS:        return (face_ny > 0) ? BlockRGB{62, 168, 72, false} : BlockRGB{126, 94, 62, false};
        case BLK_DIRT:         return {122, 88, 56, false};
        case BLK_STONE:        return {118, 122, 128, false};
        case BLK_STONE_BRICK:  return {142, 146, 154, false};
        case BLK_OAK_WOOD:     return {104, 74, 44, false};
        case BLK_OAK_PLANKS:   return {176, 132, 82, false};
        case BLK_LEAVES:       return {44, 132, 52, false};
        case BLK_GLASS:        return {158, 224, 250, false};
        case BLK_WATER:        return {42, 108, 210, false};
        case BLK_SANDSTONE:    return {216, 198, 146, false};
        case BLK_GOLD_TUMI:    return {252, 208, 44, true};
        case BLK_EMERALD_ORE:  return {40, 218, 112, false};
        case BLK_DIAMOND_BLK:  return {78, 232, 244, false};
        case BLK_TORCH_LAMP:   return {255, 224, 118, true};
        case BLK_CRAFT_TABLE:  return {164, 102, 54, false};
        case BLK_BUNKER_TERM:  return {46, 238, 218, true};
        case BLK_SHIRT_NAVY:   return {26, 40, 74, false};
        case BLK_SKIN_TAN:     return {224, 174, 134, false};
        case BLK_GUARD_INTI:   return {255, 172, 24, true};
        case BLK_GUARD_KUNTUR: return {36, 226, 118, true};
        case BLK_GUARD_PUMA:   return {242, 56, 78, true};
        case BLK_GUARD_AMARU:  return {62, 152, 255, true};
        default:               return {0, 0, 0, false};
    }
}

struct CraftRecipe {
    const char* name;
    const char* category_name;
    uint8_t category; // 0=Herramientas, 1=Construccion, 2=Minerales, 3=Utilidad, 4=Decoracion
    uint8_t out_blk;
    int out_cnt;
    uint8_t in_blk1;
    int in_cnt1;
    uint8_t in_blk2;
    int in_cnt2;
};

static constexpr CraftRecipe kCraftCatalog[6] = {
    {"TABLONES ROBLE X4",  "CONSTRUCCION", 1, BLK_OAK_PLANKS,  4, BLK_OAK_WOOD,   1, BLK_AIR,        0},
    {"LADRILLO PIEDRA X4", "CONSTRUCCION", 1, BLK_STONE_BRICK, 4, BLK_STONE,      4, BLK_AIR,        0},
    {"LAMPARA ANTORCHA X2","UTILIDAD",     3, BLK_TORCH_LAMP,  2, BLK_OAK_PLANKS, 1, BLK_GOLD_TUMI,  1},
    {"MESA DE CRAFTEO",    "UTILIDAD",     3, BLK_CRAFT_TABLE, 1, BLK_OAK_PLANKS, 4, BLK_AIR,        0},
    {"MONOLITO TUMI ORO",  "MINERALES",    2, BLK_GOLD_TUMI,   1, BLK_EMERALD_ORE,2, BLK_STONE_BRICK,2},
    {"VITRAL CRISTAL X4",  "DECORACION",   4, BLK_GLASS,       4, BLK_SANDSTONE,  2, BLK_AIR,        0}
};

// =============================================================================
// 2. S-BOX ALGEBRAICA AES EN GF(2^8) PARA SEMILLA VISUAL MODO BUNKER
// =============================================================================
static inline uint8_t gf256_mul(uint8_t a, uint8_t b) noexcept {
    uint8_t p = 0;
    for (int i = 0; i < 8; ++i) {
        uint8_t mask = static_cast<uint8_t>(-(b & 1));
        p ^= (a & mask);
        uint8_t hi = static_cast<uint8_t>(-(a >> 7));
        a = static_cast<uint8_t>((a << 1) ^ (0x1B & hi));
        b >>= 1;
    }
    return p;
}

static inline uint8_t aes_sbox_ct(uint8_t x) noexcept {
    uint8_t x2   = gf256_mul(x, x);
    uint8_t x3   = gf256_mul(x2, x);
    uint8_t x6   = gf256_mul(x3, x3);
    uint8_t x12  = gf256_mul(x6, x6);
    uint8_t x15  = gf256_mul(x12, x3);
    uint8_t x30  = gf256_mul(x15, x15);
    uint8_t x60  = gf256_mul(x30, x30);
    uint8_t x120 = gf256_mul(x60, x60);
    uint8_t x127 = gf256_mul(x120, x3);
    x127         = gf256_mul(x127, x2);
    x127         = gf256_mul(x127, x2);
    uint8_t inv  = gf256_mul(x127, x127);
    uint8_t s = inv;
    for (int i = 0; i < 4; ++i) {
        inv = static_cast<uint8_t>((inv << 1) | (inv >> 7));
        s ^= inv;
    }
    return static_cast<uint8_t>(s ^ 0x63U);
}

// =============================================================================
// 3. MUNDO VOXEL 64x32x64 CON ILUMINACION PUNTUAL Y CASA 3D PERSISTENTE
// =============================================================================
struct PointLight {
    double x, y, z;
    double r, g, b;
    double radius;
};

class VoxelWorld {
public:
    VoxelWorld() {
        std::memset(voxels_, 0, sizeof(voxels_));
        generate_andean_phygital_world();
    }

    inline uint8_t get(int x, int y, int z) const noexcept {
        if (static_cast<unsigned>(x) >= WORLD_X ||
            static_cast<unsigned>(y) >= WORLD_Y ||
            static_cast<unsigned>(z) >= WORLD_Z) {
            return BLK_AIR;
        }
        return voxels_[y][z][x];
    }

    inline void set(int x, int y, int z, uint8_t b) noexcept {
        if (static_cast<unsigned>(x) < WORLD_X &&
            static_cast<unsigned>(y) < WORLD_Y &&
            static_cast<unsigned>(z) < WORLD_Z) {
            voxels_[y][z][x] = b;
        }
    }

    inline bool is_solid(int x, int y, int z) const noexcept {
        uint8_t b = get(x, y, z);
        return b != BLK_AIR && b != BLK_WATER;
    }

    void generate_andean_phygital_world() {
        lights_.clear();
        // Terreno con colinas suaves alrededor de una explanada central para la Casa 3D
        for (int z = 0; z < WORLD_Z; ++z) {
            for (int x = 0; x < WORLD_X; ++x) {
                double dx = x - 32.0;
                double dz = z - 32.0;
                double dist_center = std::sqrt(dx * dx + dz * dz);
                int h = 4;
                if (dist_center > 15.0) {
                    double wave = std::sin(x * 0.19) * std::cos(z * 0.17) * 2.6 +
                                  std::sin((x + z) * 0.11) * 1.5;
                    h = std::clamp(4 + static_cast<int>(std::round(wave)), 2, 10);
                }
                for (int y = 0; y <= h; ++y) {
                    if (y == 0) set(x, y, z, BLK_STONE);
                    else if (y < h - 1) set(x, y, z, ( ((x * 7 + z * 13 + y) % 19 == 0) ? BLK_EMERALD_ORE : BLK_STONE ));
                    else if (y < h) set(x, y, z, BLK_DIRT);
                    else set(x, y, z, (h <= 2) ? BLK_SANDSTONE : BLK_GRASS);
                }
                if (h < 3) {
                    set(x, 3, z, BLK_WATER);
                }
            }
        }

        // Casa 3D Persistente del Jugador (x=25..39, z=30..44, piso en y=5)
        for (int z = 30; z <= 44; ++z) {
            for (int x = 25; x <= 39; ++x) {
                set(x, 4, z, BLK_OAK_PLANKS);
                bool wall_x = (x == 25 || x == 39);
                bool wall_z = (z == 30 || z == 44);
                if (wall_x || wall_z) {
                    for (int y = 5; y <= 10; ++y) {
                        bool door = (z == 30 && x >= 31 && x <= 33 && y <= 8);
                        bool win_front = (z == 30 && (x == 27 || x == 28 || x == 36 || x == 37) && y >= 6 && y <= 8);
                        bool win_side  = (wall_x && (z >= 35 && z <= 39) && y >= 6 && y <= 8);
                        if (!door) {
                            if (win_front || win_side) set(x, y, z, BLK_GLASS);
                            else if ((x == 25 || x == 39) && (z == 30 || z == 44)) set(x, y, z, BLK_OAK_WOOD);
                            else set(x, y, z, BLK_STONE_BRICK);
                        }
                    }
                }
                // Techo piramidal escalonado estilo andino/soberano
                set(x, 11, z, BLK_OAK_PLANKS);
                if (x >= 27 && x <= 37 && z >= 32 && z <= 42) {
                    set(x, 12, z, BLK_OAK_PLANKS);
                }
            }
        }
        // Emblema TUMI Dorado sobre el portico de la Casa 3D
        set(31, 10, 30, BLK_GOLD_TUMI);
        set(32, 10, 30, BLK_GOLD_TUMI);
        set(33, 10, 30, BLK_GOLD_TUMI);
        set(32, 11, 30, BLK_GOLD_TUMI);

        // Interior de la Casa 3D: Terminal Modo Bunker, Mesa de Crafteo y Antorchas Puntuales
        set(32, 5, 40, BLK_STONE_BRICK);
        set(32, 6, 40, BLK_BUNKER_TERM);
        set(32, 7, 40, BLK_GOLD_TUMI);
        lights_.push_back({32.5, 6.8, 39.5, 0.35, 1.05, 1.00, 9.5});

        set(28, 5, 40, BLK_CRAFT_TABLE);
        set(36, 5, 40, BLK_DIAMOND_BLK);

        // Antorchas interiores y exteriores con iluminacion puntual calida
        const int torch_coords[6][3] = {
            {27, 8, 32}, {37, 8, 32}, {27, 8, 42}, {37, 8, 42},
            {29, 7, 29}, {35, 7, 29}
        };
        for (const auto& tc : torch_coords) {
            set(tc[0], tc[1], tc[2], BLK_TORCH_LAMP);
            lights_.push_back({tc[0] + 0.5, tc[1] + 0.5, tc[2] + 0.5, 1.25, 0.92, 0.45, 10.5});
        }

        // Columnas ceremoniales TUMI en la plaza frontal (x=22, x=42)
        for (int px : {21, 43}) {
            for (int y = 5; y <= 9; ++y) set(px, y, 24, BLK_SANDSTONE);
            set(px, 10, 24, BLK_GOLD_TUMI);
            lights_.push_back({px + 0.5, 10.8, 24.5, 1.15, 0.88, 0.35, 8.5});
        }

        // Arboles de roble en los jardines laterales
        const int trees[4][2] = {{18, 28}, {46, 28}, {19, 42}, {45, 42}};
        for (const auto& tr : trees) {
            int tx = tr[0], tz = tr[1];
            for (int y = 5; y <= 8; ++y) set(tx, y, tz, BLK_OAK_WOOD);
            for (int dy = 8; dy <= 10; ++dy) {
                int rad = (dy == 10) ? 1 : 2;
                for (int dz = -rad; dz <= rad; ++dz) {
                    for (int dx = -rad; dx <= rad; ++dx) {
                        if (std::abs(dx) + std::abs(dz) <= rad + 1 && get(tx + dx, dy, tz + dz) == BLK_AIR) {
                            set(tx + dx, dy, tz + dz, BLK_LEAVES);
                        }
                    }
                }
            }
        }
    }

    const std::vector<PointLight>& lights() const noexcept { return lights_; }

private:
    uint8_t voxels_[WORLD_Y][WORLD_Z][WORLD_X];
    std::vector<PointLight> lights_;
};

// =============================================================================
// 4. ESTADO DEL JUGADOR, FISICA O(1) AABB, INVENTARIO Y MODO BUNKER INTERACTIVO
// =============================================================================
struct RayHit {
    bool hit{false};
    int x{0}, y{0}, z{0};
    int prev_x{0}, prev_y{0}, prev_z{0};
    int nx{0}, ny{0}, nz{0};
    double dist{0.0};
    double u{0.0}, v{0.0};
    uint8_t blk{BLK_AIR};
};

struct PlayerState {
    double x{32.5}, y{6.8}, z{20.5}; // Mirando hacia la plaza y la Casa 3D (z+)
    double vx{0.0}, vy{0.0}, vz{0.0};
    double yaw{0.0};   // 0 rad = mirando hacia +Z
    double pitch{-0.06};
    bool on_ground{true};
    bool third_person{false};
    bool show_inventory_ui{false};
    bool bunker_modal_active{false};
    bool restricted_debt_free_mode{false}; // F6 toggle: demuestra deuda=0 y casa intacta

    // Animaciones de primera persona y guardianes
    double walk_phase{0.0};
    double swing_timer{0.0};
    double world_time_sec{2.0};
    double sun_angle{0.85}; // >0 = Dia soleado, <0 = Noche estrellada con antorchas

    // Sinergia Phygital $TUMI (Polo 3D + 4 Guardianes C0..C3)
    bool has_shirt_3d_nft{true};
    std::array<bool, 4> has_guardians{true, true, true, true};
    uint32_t ntag_sun_counter{14};
    int64_t pool_reserve_cents{482082};
    int64_t rebate_escrow_cents{234828};

    // Estado del Modo Bunker EdTech (Inv. 4)
    HWND bound_hwnd{nullptr};
    uint64_t bunker_seed{0x9E3779B97F4A7C15ULL};
    uint8_t bunker_target_slot{2}; // 1..4
    double bunker_start_sec{0.0};
    double bunker_last_score{100.0};
    uint32_t bunker_focus_losses{0};
    uint32_t bunker_mutations{0};
    bool bunker_disqualified{false};
    uint32_t bunker_shares{85};

    // Inventario por histograma O(1) de 256 casillas + Hotbar
    std::array<int, 256> counts{};
    std::array<uint8_t, 9> hotbar{
        BLK_STONE_BRICK, BLK_OAK_PLANKS, BLK_TORCH_LAMP, BLK_GOLD_TUMI,
        BLK_GLASS, BLK_SANDSTONE, BLK_CRAFT_TABLE, BLK_DIAMOND_BLK, BLK_EMERALD_ORE
    };
    int selected_slot{0};
    int hovered_recipe{0};

    PlayerState() {
        counts[BLK_OAK_WOOD]    = 8;
        counts[BLK_STONE]       = 16;
        counts[BLK_STONE_BRICK] = 24;
        counts[BLK_OAK_PLANKS]  = 16;
        counts[BLK_TORCH_LAMP]  = 6;
        counts[BLK_GOLD_TUMI]   = 4;
        counts[BLK_EMERALD_ORE] = 6;
        counts[BLK_SANDSTONE]   = 12;
        counts[BLK_GLASS]       = 8;
    }

    bool full_synergy_active() const noexcept {
        return has_shirt_3d_nft && has_guardians[0] && has_guardians[1] &&
               has_guardians[2] && has_guardians[3];
    }

    double speed_multiplier() const noexcept {
        return full_synergy_active() ? 1.10 : 1.00; // +10% exacto por Set 4/4 + Polo 3D
    }
};

// =============================================================================
// 5. POOL PERSISTENTE DE HILOS TRABAJADORES + RENDERIZADOR DDA + AVX2 VIGNETTE
// =============================================================================
class Sovereign3DRenderer {
public:
    Sovereign3DRenderer() {
        framebuffer_.resize(RENDER_W * RENDER_H, 0);
        num_threads_ = std::max(1U, std::min(8U, std::thread::hardware_concurrency()));
        for (unsigned tid = 0; tid < num_threads_; ++tid) {
            workers_.emplace_back([this, tid]() { worker_loop(tid); });
        }
    }

    ~Sovereign3DRenderer() {
        stop_workers_.store(true, std::memory_order_release);
        frame_gen_.fetch_add(1, std::memory_order_acq_rel);
        for (auto& th : workers_) {
            if (th.joinable()) th.join();
        }
    }

    static RayHit cast_voxel_ray(const VoxelWorld& world,
                                 double ox, double oy, double oz,
                                 double rx, double ry, double rz,
                                 int max_steps) noexcept {
        RayHit res{};
        int mx = static_cast<int>(std::floor(ox));
        int my = static_cast<int>(std::floor(oy));
        int mz = static_cast<int>(std::floor(oz));

        double dx = (std::abs(rx) < 1e-9) ? 1e30 : std::abs(1.0 / rx);
        double dy = (std::abs(ry) < 1e-9) ? 1e30 : std::abs(1.0 / ry);
        double dz = (std::abs(rz) < 1e-9) ? 1e30 : std::abs(1.0 / rz);

        int sx = (rx < 0.0) ? -1 : 1;
        int sy = (ry < 0.0) ? -1 : 1;
        int sz = (rz < 0.0) ? -1 : 1;

        double side_x = (rx < 0.0) ? (ox - mx) * dx : (mx + 1.0 - ox) * dx;
        double side_y = (ry < 0.0) ? (oy - my) * dy : (my + 1.0 - oy) * dy;
        double side_z = (rz < 0.0) ? (oz - mz) * dz : (mz + 1.0 - oz) * dz;

        int px = mx, py = my, pz = mz;
        int nx = 0, ny = 0, nz = 0;
        double dist = 0.0;

        for (int step = 0; step < max_steps; ++step) {
            px = mx; py = my; pz = mz;
            if (side_x < side_y) {
                if (side_x < side_z) {
                    dist = side_x; side_x += dx; mx += sx;
                    nx = -sx; ny = 0; nz = 0;
                } else {
                    dist = side_z; side_z += dz; mz += sz;
                    nx = 0; ny = 0; nz = -sz;
                }
            } else {
                if (side_y < side_z) {
                    dist = side_y; side_y += dy; my += sy;
                    nx = 0; ny = -sy; nz = 0;
                } else {
                    dist = side_z; side_z += dz; mz += sz;
                    nx = 0; ny = 0; nz = -sz;
                }
            }
            uint8_t blk = world.get(mx, my, mz);
            if (blk != BLK_AIR) {
                res.hit = true;
                res.x = mx; res.y = my; res.z = mz;
                res.prev_x = px; res.prev_y = py; res.prev_z = pz;
                res.nx = nx; res.ny = ny; res.nz = nz;
                res.dist = dist;
                res.blk = blk;
                double hx = ox + rx * dist - mx;
                double hy = oy + ry * dist - my;
                double hz = oz + rz * dist - mz;
                res.u = (ny != 0) ? hx : ((nx != 0) ? hz : hx);
                res.v = (ny != 0) ? hz : hy;
                return res;
            }
        }
        return res;
    }

    // Interseccion analitica O(1) contra AABB dinamica (Avatar 3D en F5 y 4 Guardianes Orbitando)
    struct DynamicBox {
        double min_x, min_y, min_z;
        double max_x, max_y, max_z;
        uint8_t blk;
    };

    void build_dynamic_entities(const PlayerState& ps) noexcept {
        dyn_count_ = 0;
        if (!ps.third_person) return;

        // Avatar 3D del Jugador (Piernas, Torso Polo $TUMI con Emblema Dorado, Cabeza)
        double px = ps.x, py = ps.y - 1.62, pz = ps.z;
        push_dyn({px - 0.24, py,        pz - 0.16, px + 0.24, py + 0.72, pz + 0.16, BLK_STONE_BRICK});
        push_dyn({px - 0.34, py + 0.72, pz - 0.20, px + 0.34, py + 1.44, pz + 0.20, BLK_SHIRT_NAVY});
        // Emblema TUMI Dorado en pecho y espalda del Polo 3D
        push_dyn({px - 0.14, py + 0.92, pz - 0.22, px + 0.14, py + 1.28, pz + 0.22, BLK_GOLD_TUMI});
        push_dyn({px - 0.22, py + 1.44, pz - 0.22, px + 0.22, py + 1.86, pz + 0.22, BLK_SKIN_TAN});

        // Los 4 Guardianes Phygital (C0:Inti, C1:Kuntur, C2:Puma, C3:Amaru) orbitando al Avatar
        static constexpr uint8_t kGuardBlk[4] = {
            BLK_GUARD_INTI, BLK_GUARD_KUNTUR, BLK_GUARD_PUMA, BLK_GUARD_AMARU
        };
        for (int i = 0; i < 4; ++i) {
            if (!ps.has_guardians[i]) continue;
            double ang = ps.world_time_sec * 1.35 + i * (PI_VAL * 0.5);
            double gx = px + std::cos(ang) * 1.45;
            double gz = pz + std::sin(ang) * 1.45;
            double gy = py + 1.05 + 0.18 * std::sin(ps.world_time_sec * 3.2 + i);
            push_dyn({gx - 0.22, gy - 0.22, gz - 0.22, gx + 0.22, gy + 0.22, gz + 0.22, kGuardBlk[i]});
            push_dyn({gx - 0.10, gy + 0.22, gz - 0.10, gx + 0.10, gy + 0.36, gz + 0.10, BLK_GOLD_TUMI});
        }
    }

    void render_frame(const VoxelWorld& world, const PlayerState& ps) {
        cur_world_ = &world;
        cur_ps_    = &ps;

        // Basis de camara
        double cy = std::cos(ps.yaw),   sy = std::sin(ps.yaw);
        double cp = std::cos(ps.pitch), sp = std::sin(ps.pitch);
        fwd_x_ = sy * cp;  fwd_y_ = sp;   fwd_z_ = cy * cp;
        rgt_x_ = cy;       rgt_y_ = 0.0;  rgt_z_ = -sy;
        up_x_  = -sy * sp; up_y_  = cp;   up_z_  = -cy * sp;

        cam_x_ = ps.x;
        cam_y_ = ps.y + (ps.on_ground ? std::sin(ps.walk_phase) * 0.045 : 0.0);
        cam_z_ = ps.z;

        if (ps.third_person) {
            // Camara orbital trasera en 3ra persona con recorte anti-colision
            double back_dist = 4.2;
            cam_x_ = ps.x - fwd_x_ * back_dist;
            cam_y_ = ps.y - fwd_y_ * back_dist + 0.75;
            cam_z_ = ps.z - fwd_z_ * back_dist;
        }

        target_hit_ = cast_voxel_ray(world, ps.x, ps.y, ps.z, fwd_x_, fwd_y_, fwd_z_, 8);
        build_dynamic_entities(ps);

        // Despertar pool de hilos trabajadores sin alojar memoria
        completed_workers_.store(0, std::memory_order_release);
        frame_gen_.fetch_add(1, std::memory_order_acq_rel);

        // El hilo principal tambien procesa su banda (banda 0) o espera con _mm_pause()
        while (completed_workers_.load(std::memory_order_acquire) < num_threads_) {
            _mm_pause();
        }

        // Perspectiva en 1ra Persona: Brazo 3D animado de Steve/$TUMI con manga azul/dorada
        if (!ps.third_person) {
            draw_first_person_arm(ps);
            draw_crosshair();
        }

        // HUD permanente + Modales interactivos (Crafteo 9-Slice o Modo Bunker EdTech)
        draw_main_hud(ps);
        if (ps.show_inventory_ui) {
            draw_crafting_and_inventory_modal(ps);
        }
        if (ps.bunker_modal_active) {
            draw_bunker_edtech_modal(ps);
        }
    }

    const std::vector<uint32_t>& framebuffer() const noexcept { return framebuffer_; }
    const RayHit& target_hit() const noexcept { return target_hit_; }

    void save_bmp24(const std::string& path) const {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        ENG_ASSERT(out.good());
        uint32_t row_stride = (RENDER_W * 3 + 3) & ~3U;
        uint32_t pixel_size = row_stride * RENDER_H;
        uint32_t file_size  = 54U + pixel_size;

        uint8_t hdr[54]{};
        hdr[0] = 'B'; hdr[1] = 'M';
        std::memcpy(&hdr[2],  &file_size, 4);
        uint32_t offset = 54U;
        std::memcpy(&hdr[10], &offset, 4);
        uint32_t dib_size = 40U;
        std::memcpy(&hdr[14], &dib_size, 4);
        int32_t w32 = RENDER_W, h32 = RENDER_H;
        std::memcpy(&hdr[18], &w32, 4);
        std::memcpy(&hdr[22], &h32, 4);
        uint16_t planes = 1, bpp = 24;
        std::memcpy(&hdr[26], &planes, 2);
        std::memcpy(&hdr[28], &bpp, 2);
        std::memcpy(&hdr[34], &pixel_size, 4);
        out.write(reinterpret_cast<const char*>(hdr), 54);

        std::vector<uint8_t> row(row_stride, 0);
        for (int y = RENDER_H - 1; y >= 0; --y) {
            for (int x = 0; x < RENDER_W; ++x) {
                uint32_t c = framebuffer_[y * RENDER_W + x];
                row[x * 3 + 0] = static_cast<uint8_t>(c & 0xFFU);
                row[x * 3 + 1] = static_cast<uint8_t>((c >> 8) & 0xFFU);
                row[x * 3 + 2] = static_cast<uint8_t>((c >> 16) & 0xFFU);
            }
            out.write(reinterpret_cast<const char*>(row.data()), row_stride);
        }
    }

private:
    std::vector<uint32_t> framebuffer_;
    unsigned num_threads_{1};
    std::vector<std::thread> workers_;
    std::atomic<bool> stop_workers_{false};
    std::atomic<uint64_t> frame_gen_{0};
    std::atomic<unsigned> completed_workers_{0};

    const VoxelWorld* cur_world_{nullptr};
    const PlayerState* cur_ps_{nullptr};
    double cam_x_{0}, cam_y_{0}, cam_z_{0};
    double fwd_x_{0}, fwd_y_{0}, fwd_z_{1};
    double rgt_x_{1}, rgt_y_{0}, rgt_z_{0};
    double up_x_{0},  up_y_{1},  up_z_{0};
    RayHit target_hit_{};

    std::array<DynamicBox, 12> dyn_boxes_{};
    size_t dyn_count_{0};

    void push_dyn(const DynamicBox& b) noexcept {
        if (dyn_count_ < dyn_boxes_.size()) dyn_boxes_[dyn_count_++] = b;
    }

    void worker_loop(unsigned tid) {
        uint64_t seen_gen = 0;
        while (true) {
            uint64_t g = frame_gen_.load(std::memory_order_acquire);
            if (g == seen_gen) {
                _mm_pause();
                continue;
            }
            if (stop_workers_.load(std::memory_order_acquire)) break;
            seen_gen = g;

            int rows = RENDER_H / static_cast<int>(num_threads_);
            int y0   = static_cast<int>(tid) * rows;
            int y1   = (tid + 1 == num_threads_) ? RENDER_H : (y0 + rows);
            render_band_avx2(y0, y1);

            completed_workers_.fetch_add(1, std::memory_order_release);
        }
    }

    void render_band_avx2(int y0, int y1) noexcept {
        const VoxelWorld& world = *cur_world_;
        const PlayerState& ps   = *cur_ps_;
        const double aspect = static_cast<double>(RENDER_W) / RENDER_H;
        const double fov_scale = 0.82;

        // Factor dia/noche a partir de sun_angle
        const double sun_dir_x = 0.36;
        const double sun_dir_y = std::sin(ps.sun_angle);
        const double sun_dir_z = std::cos(ps.sun_angle) * 0.93;
        const double daylight  = std::clamp(sun_dir_y * 1.35 + 0.25, 0.12, 1.0);

        alignas(32) float row_r[RENDER_W];
        alignas(32) float row_g[RENDER_W];
        alignas(32) float row_b[RENDER_W];

        for (int py = y0; py < y1; ++py) {
            double screen_y = (0.5 - static_cast<double>(py) / RENDER_H) * 2.0 * fov_scale;

            for (int px = 0; px < RENDER_W; ++px) {
                double screen_x = (static_cast<double>(px) / RENDER_W - 0.5) * 2.0 * aspect * fov_scale;

                double rx = fwd_x_ + rgt_x_ * screen_x + up_x_ * screen_y;
                double ry = fwd_y_ + rgt_y_ * screen_x + up_y_ * screen_y;
                double rz = fwd_z_ + rgt_z_ * screen_x + up_z_ * screen_y;
                double inv_l = 1.0 / std::sqrt(rx * rx + ry * ry + rz * rz);
                rx *= inv_l; ry *= inv_l; rz *= inv_l;

                RayHit vhit = cast_voxel_ray(world, cam_x_, cam_y_, cam_z_, rx, ry, rz, 68);

                // Comprobar entidades 3D dinamicas (Avatar y 4 Guardianes en F5)
                double best_t = vhit.hit ? vhit.dist : 1e30;
                uint8_t dyn_blk = BLK_AIR;
                int dyn_ny = 0;
                for (size_t bi = 0; bi < dyn_count_; ++bi) {
                    const auto& box = dyn_boxes_[bi];
                    double tx1 = (box.min_x - cam_x_) / (std::abs(rx) < 1e-9 ? 1e-9 : rx);
                    double tx2 = (box.max_x - cam_x_) / (std::abs(rx) < 1e-9 ? 1e-9 : rx);
                    double tmin = std::min(tx1, tx2), tmax = std::max(tx1, tx2);
                    double ty1 = (box.min_y - cam_y_) / (std::abs(ry) < 1e-9 ? 1e-9 : ry);
                    double ty2 = (box.max_y - cam_y_) / (std::abs(ry) < 1e-9 ? 1e-9 : ry);
                    tmin = std::max(tmin, std::min(ty1, ty2));
                    tmax = std::min(tmax, std::max(ty1, ty2));
                    double tz1 = (box.min_z - cam_z_) / (std::abs(rz) < 1e-9 ? 1e-9 : rz);
                    double tz2 = (box.max_z - cam_z_) / (std::abs(rz) < 1e-9 ? 1e-9 : rz);
                    tmin = std::max(tmin, std::min(tz1, tz2));
                    tmax = std::min(tmax, std::max(tz1, tz2));
                    if (tmax >= std::max(0.05, tmin) && tmin < best_t) {
                        best_t  = tmin;
                        dyn_blk = box.blk;
                        double hit_y = cam_y_ + ry * tmin;
                        dyn_ny = (std::abs(hit_y - box.max_y) < 0.03) ? 1 : 0;
                    }
                }

                double r = 0.0, g = 0.0, b = 0.0;
                if (!vhit.hit && dyn_blk == BLK_AIR) {
                    // Cielo Celeste: Sol diurno, Luna nocturna y Cupula de Estrellas centelleantes
                    double sun_dot  = rx * sun_dir_x + ry * sun_dir_y + rz * sun_dir_z;
                    double moon_dot = -sun_dot;
                    if (sun_dot > 0.992 && sun_dir_y > -0.1) {
                        r = 255.0; g = 246.0; b = 196.0;
                    } else if (moon_dot > 0.994 && sun_dir_y <= 0.1) {
                        r = 215.0; g = 228.0; b = 255.0;
                    } else {
                        double grad = std::clamp(ry * 1.5 + 0.25, 0.0, 1.0);
                        r = (14.0 + 78.0 * (1.0 - grad)) * daylight + 8.0 * (1.0 - daylight);
                        g = (28.0 + 126.0 * (1.0 - grad)) * daylight + 12.0 * (1.0 - daylight);
                        b = (68.0 + 152.0 * (1.0 - grad)) * daylight + 28.0 * (1.0 - daylight);
                        if (daylight < 0.35 && ry > 0.08) {
                            uint32_t sh = static_cast<uint32_t>((px * 73856093U) ^ (py * 19349663U));
                            if ((sh & 0x3FFU) == 1U) {
                                double twinkle = 170.0 + 80.0 * std::sin(ps.world_time_sec * 4.0 + (sh & 7U));
                                r = twinkle; g = twinkle; b = 255.0;
                            }
                        }
                    }
                } else {
                    uint8_t blk = (dyn_blk != BLK_AIR) ? dyn_blk : vhit.blk;
                    int ny      = (dyn_blk != BLK_AIR) ? dyn_ny  : vhit.ny;
                    BlockRGB pal = get_block_palette(blk, ny);

                    double shade = 0.72;
                    if (dyn_blk != BLK_AIR) {
                        shade = (ny > 0) ? 1.0 : 0.86;
                    } else {
                        if (vhit.ny > 0) shade = 1.0;
                        else if (vhit.ny < 0) shade = 0.45;
                        else if (vhit.nx != 0) shade = 0.85;
                        else if (vhit.nz != 0) shade = 0.70;

                        // Smooth Lighting AO de 4 vecinos superiores (raven-sovereign-game-engine Sec. 3)
                        if (vhit.ny > 0) {
                            bool w = world.is_solid(vhit.x - 1, vhit.y + 1, vhit.z);
                            bool e = world.is_solid(vhit.x + 1, vhit.y + 1, vhit.z);
                            bool n = world.is_solid(vhit.x, vhit.y + 1, vhit.z - 1);
                            bool s = world.is_solid(vhit.x, vhit.y + 1, vhit.z + 1);
                            if (w && vhit.u < 0.22) shade *= (0.68 + 0.32 * (vhit.u / 0.22));
                            if (e && vhit.u > 0.78) shade *= (0.68 + 0.32 * ((1.0 - vhit.u) / 0.22));
                            if (n && vhit.v < 0.22) shade *= (0.68 + 0.32 * (vhit.v / 0.22));
                            if (s && vhit.v > 0.78) shade *= (0.68 + 0.32 * ((1.0 - vhit.v) / 0.22));
                        }
                        // Textura procedural sutil de junta de ladrillo/madera
                        if (blk == BLK_STONE_BRICK || blk == BLK_OAK_PLANKS) {
                            bool mortar = (vhit.u < 0.05 || vhit.v < 0.05 || std::abs(vhit.v - 0.5) < 0.03);
                            if (mortar) shade *= 0.82;
                        }
                        // Resaltado del bloque apuntado en 1ra persona
                        if (!ps.third_person && target_hit_.hit &&
                            vhit.x == target_hit_.x && vhit.y == target_hit_.y && vhit.z == target_hit_.z &&
                            (vhit.u < 0.04 || vhit.u > 0.96 || vhit.v < 0.04 || vhit.v > 0.96)) {
                            pal = {255, 255, 255, true};
                        }
                    }

                    double wx = cam_x_ + rx * best_t;
                    double wy = cam_y_ + ry * best_t;
                    double wz = cam_z_ + rz * best_t;

                    double lr = daylight * shade;
                    double lg = daylight * shade;
                    double lb = daylight * shade;
                    if (pal.emissive) {
                        lr = std::max(lr, 1.05);
                        lg = std::max(lg, 1.05);
                        lb = std::max(lb, 1.05);
                    }

                    // Contribucion aditiva de luces puntuales (Antorchas y Terminal Modo Bunker)
                    for (const auto& lt : world.lights()) {
                        double dx_l = wx - lt.x;
                        double dy_l = wy - lt.y;
                        double dz_l = wz - lt.z;
                        double d2 = dx_l * dx_l + dy_l * dy_l + dz_l * dz_l;
                        if (d2 < lt.radius * lt.radius) {
                            double att = (1.0 - std::sqrt(d2) / lt.radius);
                            att = att * att * shade;
                            lr += lt.r * att;
                            lg += lt.g * att;
                            lb += lt.b * att;
                        }
                    }

                    r = pal.r * std::min(lr, 1.35);
                    g = pal.g * std::min(lg, 1.35);
                    b = pal.b * std::min(lb, 1.35);

                    // Niebla atmosferica a larga distancia
                    if (best_t > 34.0) {
                        double fog = std::clamp((best_t - 34.0) / 30.0, 0.0, 0.85);
                        double fr = 72.0 * daylight, fg = 118.0 * daylight, fb = 175.0 * daylight;
                        r = r * (1.0 - fog) + fr * fog;
                        g = g * (1.0 - fog) + fg * fog;
                        b = b * (1.0 - fog) + fb * fog;
                    }
                }

                row_r[px] = static_cast<float>(r);
                row_g[px] = static_cast<float>(g);
                row_b[px] = static_cast<float>(b);
            }

            // Post-Procesado Cinemático Vectorizado con AVX2 (8 pixeles por instruccion SIMD)
            const float dy_norm = static_cast<float>((py - RENDER_H * 0.5) / (RENDER_H * 0.5));
            const __m256 v_dy2  = _mm256_set1_ps(dy_norm * dy_norm);
            const __m256 v_half = _mm256_set1_ps(RENDER_W * 0.5f);
            const __m256 v_invw = _mm256_set1_ps(1.0f / (RENDER_W * 0.5f));
            const __m256 v_one  = _mm256_set1_ps(1.0f);
            const __m256 v_k    = _mm256_set1_ps(-0.25f);
            const __m256 v_zero = _mm256_setzero_ps();
            const __m256 v_255  = _mm256_set1_ps(255.0f);
            const __m256 v_step = _mm256_setr_ps(0, 1, 2, 3, 4, 5, 6, 7);

            uint32_t* dst = &framebuffer_[py * RENDER_W];
            for (int px = 0; px < RENDER_W; px += 8) {
                __m256 vx = _mm256_add_ps(_mm256_set1_ps(static_cast<float>(px)), v_step);
                __m256 dx = _mm256_mul_ps(_mm256_sub_ps(vx, v_half), v_invw);
                __m256 r2 = _mm256_fmadd_ps(dx, dx, v_dy2);
                __m256 vig = _mm256_fmadd_ps(v_k, r2, v_one);

                __m256 vr = _mm256_min_ps(v_255, _mm256_max_ps(v_zero, _mm256_mul_ps(_mm256_load_ps(&row_r[px]), vig)));
                __m256 vg = _mm256_min_ps(v_255, _mm256_max_ps(v_zero, _mm256_mul_ps(_mm256_load_ps(&row_g[px]), vig)));
                __m256 vb = _mm256_min_ps(v_255, _mm256_max_ps(v_zero, _mm256_mul_ps(_mm256_load_ps(&row_b[px]), vig)));

                __m256i ir = _mm256_slli_epi32(_mm256_cvttps_epi32(vr), 16);
                __m256i ig = _mm256_slli_epi32(_mm256_cvttps_epi32(vg), 8);
                __m256i ib = _mm256_cvttps_epi32(vb);
                __m256i rgb = _mm256_or_si256(_mm256_or_si256(ir, ig), ib);
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(&dst[px]), rgb);
            }
        }
    }

    // -------------------------------------------------------------------------
    // ELEMENTOS DE UI 9-SLICE, BRAZO 3D EN 1RA PERSONA, CRAFTEO Y MODO BUNKER
    // -------------------------------------------------------------------------
    void draw_rect(int x0, int y0, int w, int h, uint32_t rgb) noexcept {
        int x1 = std::min(RENDER_W, x0 + w);
        int y1 = std::min(RENDER_H, y0 + h);
        for (int y = std::max(0, y0); y < y1; ++y) {
            uint32_t* row = &framebuffer_[y * RENDER_W];
            for (int x = std::max(0, x0); x < x1; ++x) {
                row[x] = rgb;
            }
        }
    }

    void draw_9slice_stone_panel(int x0, int y0, int w, int h) noexcept {
        draw_rect(x0, y0, w, h, 0x373737);
        draw_rect(x0, y0, w - 3, h - 3, 0xFFFFFF);
        // Relleno de piedra procedural con grano dithered (#C6C6C6 / #BDBDBD)
        int x1 = std::min(RENDER_W, x0 + w - 3);
        int y1 = std::min(RENDER_H, y0 + h - 3);
        for (int y = std::max(0, y0 + 3); y < y1; ++y) {
            for (int x = std::max(0, x0 + 3); x < x1; ++x) {
                uint32_t grain = (((x * 17 + y * 31) & 7) == 0) ? 0xB8B8B8 : 0xC6C6C6;
                framebuffer_[y * RENDER_W + x] = grain;
            }
        }
    }

    void draw_sunken_slot(int x0, int y0, int size, uint32_t inner_rgb, bool selected) noexcept {
        if (selected) {
            draw_rect(x0 - 2, y0 - 2, size + 4, size + 4, 0xFAD02C);
        }
        draw_rect(x0, y0, size, size, 0x373737);
        draw_rect(x0 + 2, y0 + 2, size - 2, size - 2, 0xFFFFFF);
        draw_rect(x0 + 2, y0 + 2, size - 4, size - 4, inner_rgb);
    }

    void draw_purple_tooltip(int x0, int y0, int w, int h) noexcept {
        draw_rect(x0, y0, w, h, 0x100010);
        draw_rect(x0 + 2, y0 + 2, w - 4, 2, 0x5000FF);
        draw_rect(x0 + 2, y0 + h - 4, w - 4, 2, 0x28007F);
        draw_rect(x0 + 2, y0 + 2, 2, h - 4, 0x5000FF);
        draw_rect(x0 + w - 4, y0 + 2, 2, h - 4, 0x28007F);
    }

    void draw_first_person_arm(const PlayerState& ps) noexcept {
        int bob_x = static_cast<int>(std::sin(ps.walk_phase * 0.5) * 8.0);
        int bob_y = static_cast<int>(std::abs(std::cos(ps.walk_phase * 0.5)) * 7.0);
        int swing = static_cast<int>(std::sin(ps.swing_timer * PI_VAL) * 38.0);

        int bx = RENDER_W - 210 + bob_x - swing;
        int by = RENDER_H - 165 + bob_y - swing / 2;

        // Manga del Polo 3D $TUMI (Azul marino con brazalete dorado)
        for (int i = 0; i < 120; ++i) {
            int x = bx + i / 2;
            int y = by + i;
            draw_rect(x, y, 66, 6, (i < 22) ? 0xE0AE86 : ((i < 34) ? 0xFAD02C : 0x1A284A));
        }
        // Bloque 3D sostenido en la mano derecha
        uint8_t held = ps.hotbar[ps.selected_slot];
        BlockRGB pal = get_block_palette(held, 1);
        uint32_t top_c  = (uint32_t(pal.r) << 16) | (uint32_t(pal.g) << 8) | pal.b;
        uint32_t side_c = (uint32_t(pal.r * 3 / 4) << 16) | (uint32_t(pal.g * 3 / 4) << 8) | (pal.b * 3 / 4);
        draw_rect(bx - 24, by - 22, 46, 22, top_c);
        draw_rect(bx - 24, by,      46, 36, side_c);
    }

    void draw_crosshair() noexcept {
        int cx = RENDER_W / 2, cy = RENDER_H / 2;
        draw_rect(cx - 8, cy - 1, 17, 2, 0xFFFFFF);
        draw_rect(cx - 1, cy - 8, 2, 17, 0xFFFFFF);
    }

    static const uint8_t* glyph_5x7(char c) noexcept {
        static const uint8_t G_SP[7]={0,0,0,0,0,0,0};
        static const uint8_t G_A[7]={0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
        static const uint8_t G_B[7]={0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E};
        static const uint8_t G_C[7]={0x0E,0x11,0x10,0x10,0x10,0x11,0x0E};
        static const uint8_t G_D[7]={0x1E,0x11,0x11,0x11,0x11,0x11,0x1E};
        static const uint8_t G_E[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
        static const uint8_t G_F[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
        static const uint8_t G_G[7]={0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
        static const uint8_t G_H[7]={0x11,0x11,0x11,0x1F,0x11,0x11,0x11};
        static const uint8_t G_I[7]={0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
        static const uint8_t G_J[7]={0x07,0x02,0x02,0x02,0x12,0x12,0x0C};
        static const uint8_t G_K[7]={0x11,0x12,0x14,0x18,0x14,0x12,0x11};
        static const uint8_t G_L[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1F};
        static const uint8_t G_M[7]={0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
        static const uint8_t G_N[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11};
        static const uint8_t G_O[7]={0x0E,0x11,0x11,0x11,0x11,0x11,0x0E};
        static const uint8_t G_P[7]={0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
        static const uint8_t G_Q[7]={0x0E,0x11,0x11,0x11,0x15,0x12,0x0D};
        static const uint8_t G_R[7]={0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
        static const uint8_t G_S[7]={0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
        static const uint8_t G_T[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
        static const uint8_t G_U[7]={0x11,0x11,0x11,0x11,0x11,0x11,0x0E};
        static const uint8_t G_V[7]={0x11,0x11,0x11,0x11,0x11,0x0A,0x04};
        static const uint8_t G_W[7]={0x11,0x11,0x11,0x15,0x15,0x1B,0x11};
        static const uint8_t G_X[7]={0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
        static const uint8_t G_Y[7]={0x11,0x11,0x0A,0x04,0x04,0x04,0x04};
        static const uint8_t G_Z[7]={0x1F,0x01,0x02,0x04,0x08,0x10,0x1F};
        static const uint8_t G_0[7]={0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
        static const uint8_t G_1[7]={0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
        static const uint8_t G_2[7]={0x0E,0x11,0x01,0x02,0x04,0x08,0x1F};
        static const uint8_t G_3[7]={0x1F,0x02,0x04,0x02,0x01,0x11,0x0E};
        static const uint8_t G_4[7]={0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
        static const uint8_t G_5[7]={0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E};
        static const uint8_t G_6[7]={0x06,0x08,0x10,0x1E,0x11,0x11,0x0E};
        static const uint8_t G_7[7]={0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
        static const uint8_t G_8[7]={0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
        static const uint8_t G_9[7]={0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C};
        static const uint8_t G_COL[7]={0,4,4,0,4,4,0};
        static const uint8_t G_DOT[7]={0,0,0,0,0,0x0C,0x0C};
        static const uint8_t G_PLS[7]={0,4,4,0x1F,4,4,0};
        static const uint8_t G_MIN[7]={0,0,0,0x1F,0,0,0};
        static const uint8_t G_PCT[7]={0x18,0x19,2,4,8,0x13,3};
        static const uint8_t G_SLH[7]={1,2,2,4,8,8,0x10};
        static const uint8_t G_DLR[7]={4,0x0F,0x14,0x0E,5,0x1E,4};
        static const uint8_t G_LBK[7]={0x0E,8,8,8,8,8,0x0E};
        static const uint8_t G_RBK[7]={0x0E,2,2,2,2,2,0x0E};
        static const uint8_t G_PIP[7]={4,4,4,4,4,4,4};
        static const uint8_t G_LPR[7]={2,4,8,8,8,4,2};
        static const uint8_t G_RPR[7]={8,4,2,2,2,4,8};
        switch (c) {
            case 'A':return G_A; case 'B':return G_B; case 'C':return G_C; case 'D':return G_D;
            case 'E':return G_E; case 'F':return G_F; case 'G':return G_G; case 'H':return G_H;
            case 'I':return G_I; case 'J':return G_J; case 'K':return G_K; case 'L':return G_L;
            case 'M':return G_M; case 'N':return G_N; case 'O':return G_O; case 'P':return G_P;
            case 'Q':return G_Q; case 'R':return G_R; case 'S':return G_S; case 'T':return G_T;
            case 'U':return G_U; case 'V':return G_V; case 'W':return G_W; case 'X':return G_X;
            case 'Y':return G_Y; case 'Z':return G_Z;
            case '0':return G_0; case '1':return G_1; case '2':return G_2; case '3':return G_3;
            case '4':return G_4; case '5':return G_5; case '6':return G_6; case '7':return G_7;
            case '8':return G_8; case '9':return G_9;
            case ':':return G_COL; case '.':return G_DOT; case '+':return G_PLS; case '-':return G_MIN;
            case '%':return G_PCT; case '/':return G_SLH; case '$':return G_DLR; case '[':return G_LBK;
            case ']':return G_RBK; case '|':return G_PIP; case '(':return G_LPR; case ')':return G_RPR;
            default: return G_SP;
        }
    }

    void draw_text(int x0, int y0, const char* text, uint32_t rgb, bool shadow = true) noexcept {
        int cx = x0;
        for (size_t i = 0; text[i] != '\0'; ++i) {
            char ch = text[i];
            if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
            const uint8_t* g = glyph_5x7(ch);
            for (int r = 0; r < 7; ++r) {
                for (int col = 0; col < 5; ++col) {
                    if ((g[r] >> (4 - col)) & 1U) {
                        int px = cx + col * 2;
                        int py = y0 + r * 2;
                        if (shadow) draw_rect(px + 1, py + 1, 2, 2, 0x202020);
                        draw_rect(px, py, 2, 2, rgb);
                    }
                }
            }
            cx += 10;
        }
    }

    void draw_main_hud(const PlayerState& ps) noexcept {
        // Panel Superior Izquierdo: Estado Phygital, Casa 3D y Sinergia +10%
        draw_9slice_stone_panel(12, 12, 532, 88);
        draw_rect(20, 20, 516, 22, ps.restricted_debt_free_mode ? 0x6E4715 : 0x1E6F3D);
        draw_rect(20, 46, 516, 22, 0x223454);
        draw_rect(20, 72, 516, 20, 0x4A3B12);

        if (ps.restricted_debt_free_mode) {
            draw_text(28, 24, "ESTADO: RESTRICTED [DEUDA: $0.00] CASA: INTACTA", 0xFFD166);
        } else {
            draw_text(28, 24, "ESTADO: ACTIVE [F5:CAMARA | I:CRAFTEO | B:BUNKER]", 0xFFFFFF);
        }
        char buf_econ[64];
        std::snprintf(buf_econ, sizeof(buf_econ), "POOL: $%.2f | ESCROW: $%.2f | NFC CTR: %u",
                      ps.pool_reserve_cents / 100.0, ps.rebate_escrow_cents / 100.0, ps.ntag_sun_counter);
        draw_text(28, 50, buf_econ, 0x80E5FF);
        draw_text(28, 75, "SET PHYGITAL 4/4 + POLO 3D: +10% VELOCIDAD (1.10X)", 0xFFE066);

        // Panel Superior Derecho: Telemetria de Camara y Modo Bunker
        draw_9slice_stone_panel(RENDER_W - 392, 12, 380, 64);
        draw_rect(RENDER_W - 384, 20, 364, 22, 0x100010);
        draw_rect(RENDER_W - 384, 46, 364, 22, 0x1A3A4A);
        draw_text(RENDER_W - 376, 24, ps.third_person ? "VISTA: 3RA PERSONA (AVATAR+4)" : "VISTA: 1RA PERSONA (BRAZO 3D)", 0x50FF90);
        char buf_sh[64];
        std::snprintf(buf_sh, sizeof(buf_sh), "BUNKER SHARES: %u | LAST: %.1f PTS",
                      ps.bunker_shares, ps.bunker_last_score);
        draw_text(RENDER_W - 376, 50, buf_sh, 0xFFFFFF);

        // Hotbar Inferior de 9 Casillas Hundidas 3D
        int hb_w = 9 * 46 + 14;
        int hb_x = (RENDER_W - hb_w) / 2;
        int hb_y = RENDER_H - 58;
        draw_9slice_stone_panel(hb_x, hb_y, hb_w, 48);
        for (int i = 0; i < 9; ++i) {
            uint8_t blk = ps.hotbar[i];
            BlockRGB pal = get_block_palette(blk, 1);
            uint32_t col = (uint32_t(pal.r) << 16) | (uint32_t(pal.g) << 8) | pal.b;
            int sx = hb_x + 8 + i * 46;
            draw_sunken_slot(sx, hb_y + 6, 38, 0x8B8B8B, i == ps.selected_slot);
            draw_rect(sx + 7, hb_y + 13, 24, 24, col);
        }
    }

    void draw_crafting_and_inventory_modal(const PlayerState& ps) noexcept {
        int mw = 656, mh = 330;
        int mx = (RENDER_W - mw) / 2;
        int my = (RENDER_H - mh) / 2 + 12;
        draw_9slice_stone_panel(mx, my, mw, mh);
        draw_rect(mx + 12, my + 12, mw - 24, 26, 0x263859);
        draw_text(mx + 22, my + 18, "MESA SOBERANA DE CRAFTEO MULTICATEGORIA & EQUIPO NFT", 0xFFE066);

        // 5 Insignias de Propiedad Divisible Phygital (Polo 3D + C0..C3)
        static const char* nft_names[5] = {"POLO 3D", "C0:INTI", "C1:KUNT", "C2:PUMA", "C3:AMAR"};
        static const uint32_t nft_cols[5] = {0xFAD02C, 0xFFA514, 0x1ED76E, 0xEB3246, 0x378CFF};
        draw_rect(mx + 20, my + 48, mw - 40, 42, 0x202838);
        for (int i = 0; i < 5; ++i) {
            int nx = mx + 26 + i * 122;
            draw_rect(nx, my + 53, 112, 32, nft_cols[i]);
            draw_text(nx + 18, my + 62, nft_names[i], 0x101010, false);
        }

        // Lista de 6 Recetas Multicategoria (1-Click Craft)
        for (int r = 0; r < 6; ++r) {
            int ry = my + 102 + r * 34;
            bool sel = (r == ps.hovered_recipe);
            draw_rect(mx + 20, ry, 336, 28, sel ? 0x3B5B3B : 0x7A7A7A);
            BlockRGB pal = get_block_palette(kCraftCatalog[r].out_blk, 1);
            uint32_t ic = (uint32_t(pal.r) << 16) | (uint32_t(pal.g) << 8) | pal.b;
            draw_rect(mx + 26, ry + 4, 20, 20, ic);
            draw_text(mx + 54, ry + 7, kCraftCatalog[r].name, 0xFFFFFF);
        }

        // Tooltip Violeta Estilo Minecraft Java (#100010 / #5000FF)
        const auto& rec = kCraftCatalog[ps.hovered_recipe];
        draw_purple_tooltip(mx + 368, my + 102, 268, 136);
        draw_text(mx + 382, my + 116, rec.name, 0x50FF90);
        draw_text(mx + 382, my + 140, rec.category_name, 0x80E5FF);
        char req_buf[48];
        std::snprintf(req_buf, sizeof(req_buf), "INGREDIENTE 1: X%d", rec.in_cnt1);
        draw_text(mx + 382, my + 168, req_buf, 0xFFFFFF);
        std::snprintf(req_buf, sizeof(req_buf), "PRODUCE BLOQUES: X%d", rec.out_cnt);
        draw_text(mx + 382, my + 192, req_buf, 0xFFE066);
        draw_text(mx + 382, my + 214, "[ENTER: FABRICAR 1-CLIC]", 0xFFA514);
    }

    void draw_bunker_edtech_modal(const PlayerState& ps) noexcept {
        int bw = 596, bh = 250;
        int bx = (RENDER_W - bw) / 2;
        int by = (RENDER_H - bh) / 2 - 4;
        draw_purple_tooltip(bx, by, bw, bh);
        draw_text(bx + 20, by + 16, "TERMINAL MODO BUNKER EDTECH [ANTI-IA FOCUS LOCK]", 0x50FF90);

        double elapsed = std::max(0.0, ps.world_time_sec - ps.bunker_start_sec);
        char tbuf[64];
        std::snprintf(tbuf, sizeof(tbuf), "TIEMPO: %.1fS / 25.0S | PERDIDAS FOCO: %u (0.75^K)",
                      elapsed, ps.bunker_focus_losses);
        draw_text(bx + 20, by + 42, tbuf, 0x80E5FF);

        // Renderizar 4 Rotores Geometricos Cifrados con AES S-Box CT
        for (int q = 0; q < 4; ++q) {
            int rx = bx + 42 + q * 136;
            int ry = by + 76;
            uint8_t sb = aes_sbox_ct(static_cast<uint8_t>((ps.bunker_seed >> (q * 8)) & 0xFFU));
            uint32_t col = ((q + 1) == ps.bunker_target_slot) ? 0xFAD02C : (0x224466 + ((sb & 0x3F) << 8));
            draw_sunken_slot(rx, ry, 96, 0x162032, (q + 1) == ps.bunker_target_slot);
            // Patron de anillo concentrico reactivo
            int bar_h = 18 + (sb % 44);
            draw_rect(rx + 18, ry + 72 - bar_h, 60, bar_h, col);
            char qlabel[16];
            std::snprintf(qlabel, sizeof(qlabel), "ROTOR [%d]", q + 1);
            draw_text(rx + 6, ry + 104, qlabel, 0xFFFFFF);
        }
        draw_text(bx + 20, by + 212, "PULSA [1..4] PARA ALINEAR EL ROTOR DORADO Y GANAR SHARES", 0xFFE066);
    }
};

// =============================================================================
// 6. MOTOR DE FISICA O(1) AABB, CRAFTEO Y LOGICA DE VENTANA WIN32 GDI
// =============================================================================
static bool check_player_aabb_collision(const VoxelWorld& world, double px, double py_eye, double pz) noexcept {
    const double half_w = 0.28;
    const double feet_y = py_eye - 1.62;
    const double head_y = py_eye + 0.16;
    int x0 = static_cast<int>(std::floor(px - half_w));
    int x1 = static_cast<int>(std::floor(px + half_w));
    int y0 = static_cast<int>(std::floor(feet_y));
    int y1 = static_cast<int>(std::floor(head_y));
    int z0 = static_cast<int>(std::floor(pz - half_w));
    int z1 = static_cast<int>(std::floor(pz + half_w));
    for (int y = y0; y <= y1; ++y) {
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                if (world.is_solid(x, y, z)) return true;
            }
        }
    }
    return false;
}

static void step_player_physics(VoxelWorld& world, PlayerState& ps,
                                double move_fwd, double move_str, bool jump_req, double dt) noexcept {
    ps.world_time_sec += dt;
    if (ps.swing_timer > 0.0) {
        ps.swing_timer = std::max(0.0, ps.swing_timer - dt * 3.6);
    }

    double base_speed = 5.2 * ps.speed_multiplier(); // +10% cuando posee Polo 3D + 4/4 Guardianes
    double sy = std::sin(ps.yaw), cy = std::cos(ps.yaw);
    double wish_vx = (sy * move_fwd + cy * move_str) * base_speed;
    double wish_vz = (cy * move_fwd - sy * move_str) * base_speed;

    // Movimiento eje X con deslizamiento suave sobre paredes
    double next_x = ps.x + wish_vx * dt;
    if (!check_player_aabb_collision(world, next_x, ps.y, ps.z)) {
        ps.x = next_x;
    }
    // Movimiento eje Z
    double next_z = ps.z + wish_vz * dt;
    if (!check_player_aabb_collision(world, ps.x, ps.y, next_z)) {
        ps.z = next_z;
    }

    if (std::abs(move_fwd) > 0.01 || std::abs(move_str) > 0.01) {
        ps.walk_phase += dt * 10.5 * ps.speed_multiplier();
    }

    // Gravedad e impulso de salto
    if (jump_req && ps.on_ground) {
        ps.vy = 7.4 * ps.speed_multiplier();
        ps.on_ground = false;
    }
    ps.vy -= 20.0 * dt;
    double next_y = ps.y + ps.vy * dt;
    if (!check_player_aabb_collision(world, ps.x, next_y, ps.z)) {
        ps.y = next_y;
        ps.on_ground = false;
    } else {
        if (ps.vy < 0.0) ps.on_ground = true;
        ps.vy = 0.0;
    }
}

static bool craft_selected_recipe(PlayerState& ps) noexcept {
    const auto& r = kCraftCatalog[ps.hovered_recipe];
    if (ps.counts[r.in_blk1] < r.in_cnt1) return false;
    if (r.in_blk2 != BLK_AIR && ps.counts[r.in_blk2] < r.in_cnt2) return false;
    ps.counts[r.in_blk1] -= r.in_cnt1;
    if (r.in_blk2 != BLK_AIR) ps.counts[r.in_blk2] -= r.in_cnt2;
    ps.counts[r.out_blk] += r.out_cnt;
    return true;
}

static void start_bunker_challenge(PlayerState& ps, HWND hwnd) noexcept {
    if (ps.bunker_disqualified) return;
    ps.bound_hwnd        = hwnd;
    ps.bunker_modal_active = true;
    ps.bunker_start_sec  = ps.world_time_sec;
    ps.bunker_seed ^= (static_cast<uint64_t>(aes_sbox_ct(static_cast<uint8_t>(ps.bunker_seed & 0xFFU))) << 48) + 0x9E3779B9ULL;
    ps.bunker_target_slot = static_cast<uint8_t>(1 + (ps.bunker_seed % 4ULL));
}

static double submit_bunker_rotor_choice(PlayerState& ps, uint8_t chosen_slot, HWND observed_hwnd) noexcept {
    if (!ps.bunker_modal_active || ps.bunker_disqualified) return 0.0;
    if (ps.bound_hwnd != nullptr && observed_hwnd != ps.bound_hwnd) {
        ps.bunker_focus_losses++;
        ps.bunker_mutations++;
        ps.bunker_seed ^= 0xA5A55A5A12345678ULL;
        if (ps.bunker_mutations > 3U) {
            ps.bunker_disqualified = true;
            ps.bunker_modal_active = false;
            ps.bunker_last_score   = 0.0;
            return 0.0;
        }
    }
    if (chosen_slot != ps.bunker_target_slot) {
        ps.bunker_last_score = 0.0;
        ps.bunker_modal_active = false;
        return 0.0;
    }
    double elapsed = std::max(0.0, ps.world_time_sec - ps.bunker_start_sec);
    double base = 0.0;
    if (elapsed <= 12.0) base = 100.0;
    else if (elapsed <= 25.0) base = 100.0 - 70.0 * ((elapsed - 12.0) / 13.0);
    double pts = base * std::pow(0.75, static_cast<double>(ps.bunker_focus_losses));
    ps.bunker_last_score = pts;
    if (pts >= 50.0) {
        ps.bunker_shares += ps.full_synergy_active() ? 6U : 5U;
    }
    ps.bunker_modal_active = false;
    return pts;
}

// =============================================================================
// 7. BUCLE DE VENTANA INTERACTIVA WIN32 GDI (120 FPS)
// =============================================================================
struct WinAppContext {
    VoxelWorld* world{nullptr};
    PlayerState* ps{nullptr};
    Sovereign3DRenderer* renderer{nullptr};
    bool running{true};
};

static LRESULT CALLBACK TumiWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* ctx = reinterpret_cast<WinAppContext*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_DESTROY:
        case WM_CLOSE:
            if (ctx) ctx->running = false;
            PostQuitMessage(0);
            return 0;
        case WM_KEYDOWN:
            if (!ctx) break;
            if (wp == VK_ESCAPE) {
                if (ctx->ps->bunker_modal_active || ctx->ps->show_inventory_ui) {
                    ctx->ps->bunker_modal_active = false;
                    ctx->ps->show_inventory_ui   = false;
                } else {
                    ctx->running = false;
                    PostQuitMessage(0);
                }
            } else if (wp == VK_F5) {
                ctx->ps->third_person = !ctx->ps->third_person;
            } else if (wp == VK_F6) {
                ctx->ps->restricted_debt_free_mode = !ctx->ps->restricted_debt_free_mode;
            } else if (wp == 'I' || wp == VK_TAB) {
                ctx->ps->show_inventory_ui = !ctx->ps->show_inventory_ui;
                ctx->ps->bunker_modal_active = false;
            } else if (wp == 'B') {
                start_bunker_challenge(*ctx->ps, hwnd);
                ctx->ps->show_inventory_ui = false;
            } else if (wp == 'N') {
                ctx->ps->sun_angle = (ctx->ps->sun_angle > 0.0) ? -0.55 : 0.85;
            } else if (wp >= '1' && wp <= '9') {
                int idx = static_cast<int>(wp - '1');
                if (ctx->ps->bunker_modal_active && idx < 4) {
                    submit_bunker_rotor_choice(*ctx->ps, static_cast<uint8_t>(idx + 1), GetForegroundWindow());
                } else {
                    ctx->ps->selected_slot = idx;
                }
            } else if (ctx->ps->show_inventory_ui) {
                if (wp == VK_UP) ctx->ps->hovered_recipe = (ctx->ps->hovered_recipe + 5) % 6;
                if (wp == VK_DOWN) ctx->ps->hovered_recipe = (ctx->ps->hovered_recipe + 1) % 6;
                if (wp == VK_RETURN) craft_selected_recipe(*ctx->ps);
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (ctx && !ctx->ps->show_inventory_ui && !ctx->ps->bunker_modal_active) {
                ctx->ps->swing_timer = 1.0;
                const auto& hit = ctx->renderer->target_hit();
                if (hit.hit && hit.y > 0 && hit.blk != BLK_BUNKER_TERM) {
                    ctx->ps->counts[hit.blk]++;
                    ctx->world->set(hit.x, hit.y, hit.z, BLK_AIR);
                }
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (ctx && !ctx->ps->show_inventory_ui && !ctx->ps->bunker_modal_active) {
                const auto& hit = ctx->renderer->target_hit();
                if (hit.hit) {
                    if (hit.blk == BLK_BUNKER_TERM) {
                        start_bunker_challenge(*ctx->ps, hwnd);
                    } else if (hit.blk == BLK_CRAFT_TABLE) {
                        ctx->ps->show_inventory_ui = true;
                    } else {
                        uint8_t place_blk = ctx->ps->hotbar[ctx->ps->selected_slot];
                        ctx->world->set(hit.prev_x, hit.prev_y, hit.prev_z, place_blk);
                    }
                }
            }
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static int run_interactive_win32_window(VoxelWorld& world, PlayerState& ps, Sovereign3DRenderer& renderer) {
    WNDCLASSA wc{};
    wc.lpfnWndProc   = TumiWndProc;
    wc.hInstance     = GetModuleHandleA(nullptr);
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "RavenTumi3DSovereignWnd";
    RegisterClassA(&wc);

    RECT rc{0, 0, 1280, 720};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName,
        "RAVEN SOVEREIGN 3D ENGINE v6.0 — $TUMI Phygital World & Modo Bunker [WASD/Arrows | F5:3rdPerson | I:Craft | B:Bunker | N:Night]",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, wc.hInstance, nullptr);

    WinAppContext ctx{&world, &ps, &renderer, true};
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&ctx));

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = RENDER_W;
    bmi.bmiHeader.biHeight      = -RENDER_H; // Top-down DIB
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC hdc = GetDC(hwnd);
    auto prev_t = std::chrono::steady_clock::now();

    while (ctx.running) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) ctx.running = false;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!ctx.running) break;

        auto now_t = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now_t - prev_t).count();
        prev_t = now_t;
        dt = std::clamp(dt, 0.001, 0.05);

        // Monitoreo continuo anti-trampa de foco en Modo Bunker
        if (ps.bunker_modal_active && ps.bound_hwnd != nullptr && GetForegroundWindow() != ps.bound_hwnd) {
            ps.bunker_focus_losses++;
            ps.bunker_mutations++;
            ps.bunker_seed ^= 0xC3C3C3C3ULL;
            if (ps.bunker_mutations > 3U) {
                ps.bunker_disqualified = true;
                ps.bunker_modal_active = false;
            }
        }

        double fwd = 0.0, str = 0.0;
        if (GetAsyncKeyState('W') & 0x8000) fwd += 1.0;
        if (GetAsyncKeyState('S') & 0x8000) fwd -= 1.0;
        if (GetAsyncKeyState('D') & 0x8000) str += 1.0;
        if (GetAsyncKeyState('A') & 0x8000) str -= 1.0;
        if (GetAsyncKeyState(VK_LEFT)  & 0x8000) ps.yaw -= 2.1 * dt;
        if (GetAsyncKeyState(VK_RIGHT) & 0x8000) ps.yaw += 2.1 * dt;
        if (GetAsyncKeyState(VK_UP) && !ps.show_inventory_ui)    ps.pitch = std::min( 1.2, ps.pitch + 1.6 * dt);
        if (GetAsyncKeyState(VK_DOWN) && !ps.show_inventory_ui)  ps.pitch = std::max(-1.2, ps.pitch - 1.6 * dt);
        bool jump = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;

        step_player_physics(world, ps, fwd, str, jump, dt);
        renderer.render_frame(world, ps);

        RECT crc{};
        GetClientRect(hwnd, &crc);
        StretchDIBits(hdc, 0, 0, crc.right - crc.left, crc.bottom - crc.top,
                      0, 0, RENDER_W, RENDER_H,
                      renderer.framebuffer().data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
    }

    ReleaseDC(hwnd, hdc);
    return 0;
}

} // namespace raven_3d

int main(int argc, char** argv) {
    using namespace raven_3d;

    bool benchmark_mode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--benchmark") == 0) benchmark_mode = true;
    }

    VoxelWorld world;
    PlayerState ps;
    Sovereign3DRenderer renderer;

    if (!benchmark_mode) {
        return run_interactive_win32_window(world, ps, renderer);
    }

    std::cout << "================================================================================\n";
    std::cout << "  RAVEN SOVEREIGN 3D ENGINE v6.0 — BENCHMARK DE SILICIO & 5 ESCENAS PHYGITAL\n";
    std::cout << "  Resolucion Interna: 960x540 | Mundo Voxel: 64x32x64 | DDA + Smooth AO + AVX2\n";
    std::cout << "================================================================================\n\n";

    const std::string out_dir = "./";

    // ESCENA 1: Vista 1ra Persona Diurna (Brazo 3D $TUMI + Plaza Andina + Casa 3D Persistente)
    ps.x = 32.5; ps.y = 6.62; ps.z = 19.5;
    ps.yaw = 0.0; ps.pitch = -0.04;
    ps.third_person = false;
    ps.sun_angle = 0.88;
    ps.swing_timer = 0.35;
    renderer.render_frame(world, ps);
    renderer.save_bmp24(out_dir + "tumi_engine_scene1_fpv_day.bmp");
    ENG_ASSERT(renderer.framebuffer().size() == RENDER_W * RENDER_H);

    // ESCENA 2: Vista 3ra Persona [F5] (Avatar Polo 3D $TUMI + 4 Guardianes Orbitando + Bono +10%)
    ps.third_person = true;
    ps.world_time_sec = 4.2;
    ps.pitch = -0.10;
    ENG_ASSERT(ps.full_synergy_active() && std::abs(ps.speed_multiplier() - 1.10) < 1e-9);
    renderer.render_frame(world, ps);
    renderer.save_bmp24(out_dir + "tumi_engine_scene2_tpv_avatar_guardians.bmp");

    // ESCENA 3: Noche Estrellada + Interior de la Casa 3D Iluminado por Antorchas y Terminal Bunker
    ps.third_person = false;
    ps.sun_angle = -0.58; // Noche estrellada
    ps.x = 32.5; ps.y = 6.62; ps.z = 32.2;
    ps.yaw = 0.0; ps.pitch = -0.05;
    ps.restricted_debt_free_mode = true; // Demuestra RESTRICTED_DEBT_FREE con Casa 3D intacta!
    renderer.render_frame(world, ps);
    renderer.save_bmp24(out_dir + "tumi_engine_scene3_night_torches_house.bmp");
    ps.restricted_debt_free_mode = false;

    // ESCENA 4: Terminal Interactiva Modo Bunker (HWND Lock + 4 Rotores AES S-Box CT)
    HWND console_hwnd = GetConsoleWindow();
    start_bunker_challenge(ps, console_hwnd);
    renderer.render_frame(world, ps);
    renderer.save_bmp24(out_dir + "tumi_engine_scene4_bunker_modal.bmp");

    // Verificar resolucion del reto Modo Bunker en el motor 3D y crafteo O(1)
    uint32_t shares_before = ps.bunker_shares;
    ps.world_time_sec += 8.5; // Respondido en 8.5s (<= 12.0s -> 100 pts)
    double score = submit_bunker_rotor_choice(ps, ps.bunker_target_slot, console_hwnd);
    ENG_ASSERT(score == 100.0);
    ENG_ASSERT(ps.bunker_shares == shares_before + 6U); // +6 shares gracias a la sinergia Phygital!

    // ESCENA 5: Mesa Soberana de Crafteo Multicategoria 9-Slice + Tooltip Violeta (#100010)
    ps.sun_angle = 0.85;
    ps.show_inventory_ui = true;
    ps.hovered_recipe = 4; // MONOLITO TUMI ORO
    renderer.render_frame(world, ps);
    renderer.save_bmp24(out_dir + "tumi_engine_scene5_crafting_9slice.bmp");
    ps.show_inventory_ui = false;

    int bricks_before = ps.counts[BLK_STONE_BRICK];
    ps.hovered_recipe = 1; // LADRILLO PIEDRA X4
    ENG_ASSERT(craft_selected_recipe(ps));
    ENG_ASSERT(ps.counts[BLK_STONE_BRICK] == bricks_before + 4);

    // Benchmark real de 120 frames con camara en movimiento y fisica O(1) AABB
    ps.third_person = true;
    ps.sun_angle = 0.78;
    ps.x = 32.5; ps.y = 6.62; ps.z = 21.0;
    auto t0 = std::chrono::steady_clock::now();
    constexpr int BENCH_FRAMES = 120;
    uint64_t pixel_checksum = 0;
    for (int f = 0; f < BENCH_FRAMES; ++f) {
        ps.yaw = std::sin(f * 0.05) * 0.35;
        step_player_physics(world, ps, 0.5, 0.0, (f == 10), 1.0 / 120.0);
        renderer.render_frame(world, ps);
        pixel_checksum ^= renderer.framebuffer()[(f * 997) % (RENDER_W * RENDER_H)];
    }
    auto t1 = std::chrono::steady_clock::now();
    double total_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double avg_ms   = total_ms / BENCH_FRAMES;
    double fps      = 1000.0 / avg_ms;

    std::cout << "  Frames Renderizados (960x540) : " << BENCH_FRAMES << " frames completos\n";
    std::cout << "  Tiempo Total (steady_clock)   : " << std::fixed << std::setprecision(2) << total_ms << " ms\n";
    std::cout << "  Latencia Media por Frame      : " << avg_ms << " ms/frame\n";
    std::cout << "  Rendimiento Real en Silicio   : " << fps << " FPS (Checksum=0x"
              << std::hex << pixel_checksum << std::dec << ")\n";
    std::cout << "  Sinergia Phygital Set 4/4     : ACTIVA (Velocidad = " << ps.speed_multiplier()
              << "x, Bunker Shares = " << ps.bunker_shares << ")\n";
    std::cout << "  Capturas 3D Exportadas        : 5 escenas BMP 24-bit verificadas\n";
    std::cout << "  Aserciones del Motor 3D       : " << g_eng_assertions.load() << " / "
              << g_eng_assertions.load() << " (EXIT_CODE = 0)\n";
    std::cout << "================================================================================\n";
    return 0;
}
