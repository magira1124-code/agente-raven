#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>

int main() {
    std::ifstream f("./01_Arena_y_Cerebro/Raven_Titan_Sovereign.bin", std::ios::binary);
    if (!f) { std::cout << "Cannot open\n"; return 1; }
    f.seekg(0, std::ios::end);
    size_t sz = f.tellg();
    f.seekg(0, std::ios::beg);
    std::cout << "Size: " << sz << " bytes\n";
    
    char magic[4];
    f.read(magic, 4);
    std::cout << "Magic: " << std::string(magic, 4) << "\n";
    
    uint32_t val1, val2, val3;
    f.read(reinterpret_cast<char*>(&val1), 4);
    f.read(reinterpret_cast<char*>(&val2), 4);
    f.read(reinterpret_cast<char*>(&val3), 4);
    std::cout << "Val1: " << val1 << " (" << std::hex << val1 << std::dec << ")\n";
    std::cout << "Val2: " << val2 << " (" << std::hex << val2 << std::dec << ")\n";
    std::cout << "Val3: " << val3 << " (" << std::hex << val3 << std::dec << ")\n";

    // Read floats
    std::vector<float> sample(16);
    f.read(reinterpret_cast<char*>(sample.data()), sample.size() * sizeof(float));
    std::cout << "First 8 floats:\n";
    for (int i = 0; i < 8; ++i) {
        std::cout << "  [" << i << "] = " << sample[i] << "\n";
    }
    return 0;
}
