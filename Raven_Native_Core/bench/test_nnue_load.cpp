#include <iostream>
#include "engine/SovereignNNUE.hpp"
#include "engine/SovereignMuscleMemory.hpp"

int main() {
    Raven::Core::Engine::SovereignNNUE nnue;
    bool ok = nnue.load("./01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin");
    std::cout << "NNUE loaded from memory_data: " << (ok ? "YES" : "NO") << "\n";
    if (!ok) {
        ok = nnue.load("./01_Arena_y_Cerebro/Raven_Titan_Sovereign.bin");
        std::cout << "NNUE loaded from 01_Arena_y_Cerebro root: " << (ok ? "YES" : "NO") << "\n";
    }
    Raven::Core::Engine::SovereignMuscleMemory muscle;
    bool mOk = muscle.load();
    std::cout << "Muscle memory loaded: " << (mOk ? "YES" : "NO") << "\n";
    return 0;
}
