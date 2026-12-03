// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: SovereignMuscleMemory.hpp (Raven Native Core C++20)
// Specification: Memoria Muscular Binaria Plana O(1) Open-Addressing Hash Table
// Architecture: 2M Slots (Máscara 0x1FFFFF) | Cero Heap en Búsqueda | Lock-Free Read
// Autor Principal & Creador: Nirven Node Labs
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <vector>
#include <string>
#include <fstream>
#include <iostream>
#include <algorithm>
#include "../bitboard/FastBoard.hpp"

namespace Raven::Core::Engine {

#pragma pack(push, 1)
struct RawMuscleDiskEntry {
    uint64_t hash;
    uint16_t move;
    int16_t score;
};
#pragma pack(pop)

struct alignas(16) MuscleTableEntry {
    uint64_t hash{0};
    uint32_t move{0};
    int16_t score{0};
    int16_t pad{0};
};

class SovereignMuscleMemory {
public:
    static constexpr size_t CAPACITY = 2097152; // 2M slots (Potencia de 2)
    static constexpr size_t MASK = CAPACITY - 1; // 0x1FFFFF
    static constexpr int MAX_PROBE = 64;

private:
    std::vector<MuscleTableEntry> table;
    size_t loadedCount{0};
    bool loaded{false};

public:
    SovereignMuscleMemory() : table(CAPACITY) {}

    [[nodiscard]] bool isLoaded() const noexcept {
        return loaded;
    }

    [[nodiscard]] size_t size() const noexcept {
        return loadedCount;
    }

    bool load(const std::string& primaryPath = "./01_Arena_y_Cerebro\\memory_data\\muscle_memory_chess_raw.bin") {
        std::vector<std::string> candidatePaths = {
            primaryPath,
            "./01_Arena_y_Cerebro/memory_data/muscle_memory_chess_raw.bin",
            "../01_Arena_y_Cerebro/memory_data/muscle_memory_chess_raw.bin",
            "01_Arena_y_Cerebro/memory_data/muscle_memory_chess_raw.bin"
        };

        for (const auto& path : candidatePaths) {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file.is_open()) continue;

            std::streamsize fileSize = file.tellg();
            if (fileSize < 12 || (fileSize % 12 != 0)) {
                file.close();
                continue;
            }

            file.seekg(0, std::ios::beg);
            size_t totalEntries = static_cast<size_t>(fileSize / 12);

            // Buffer de lectura por bloques de 64 KB (5,461 entradas por bloque)
            constexpr size_t BLOCK_ENTRIES = 5461;
            std::vector<RawMuscleDiskEntry> block(BLOCK_ENTRIES);

            loadedCount = 0;
            // Limpiar tabla existente
            std::fill(table.begin(), table.end(), MuscleTableEntry{});

            size_t entriesRead = 0;
            while (entriesRead < totalEntries) {
                size_t toRead = std::min(BLOCK_ENTRIES, totalEntries - entriesRead);
                file.read(reinterpret_cast<char*>(block.data()), toRead * sizeof(RawMuscleDiskEntry));
                std::streamsize bytesRead = file.gcount();
                size_t actualEntries = bytesRead / sizeof(RawMuscleDiskEntry);
                if (actualEntries == 0) break;

                for (size_t i = 0; i < actualEntries; ++i) {
                    const auto& raw = block[i];
                    if (raw.hash == 0) continue;

                    // Decodificar movimiento de 16 bits a formato canónico FastBoard de 32 bits
                    int from = raw.move & 0x3F;
                    int to = (raw.move >> 6) & 0x3F;
                    int promo = (raw.move >> 12) & 0x7;
                    uint32_t canonMove = Bitboard::FastBoard::encodeMove(from, to, Bitboard::NO_PIECE, promo);

                    // Inserción en tabla hash con direccionamiento abierto O(1)
                    size_t slot = raw.hash & MASK;
                    for (int probe = 0; probe < MAX_PROBE; ++probe) {
                        if (table[slot].hash == 0) {
                            table[slot].hash = raw.hash;
                            table[slot].move = canonMove;
                            table[slot].score = raw.score;
                            table[slot].pad = 0;
                            loadedCount++;
                            break;
                        }
                        if (table[slot].hash == raw.hash) {
                            // Si la posición ya existe, conservar el movimiento con mayor score evaluado
                            if (raw.score > table[slot].score) {
                                table[slot].move = canonMove;
                                table[slot].score = raw.score;
                            }
                            break;
                        }
                        slot = (slot + 1) & MASK;
                    }
                }

                entriesRead += actualEntries;
            }

            file.close();
            loaded = (loadedCount > 0);
            return loaded;
        }

        return false;
    }

    [[nodiscard]] bool probe(uint64_t hash, uint32_t& outMove, int16_t& outScore) const noexcept {
        if (!loaded || hash == 0) return false;

        size_t slot = hash & MASK;
        for (int probe = 0; probe < MAX_PROBE; ++probe) {
            uint64_t entryHash = table[slot].hash;
            if (entryHash == 0) return false;
            if (entryHash == hash) {
                outMove = table[slot].move;
                outScore = table[slot].score;
                return true;
            }
            slot = (slot + 1) & MASK;
        }

        return false;
    }
};

} // namespace Raven::Core::Engine
