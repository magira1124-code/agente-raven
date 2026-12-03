#include <iostream>
#include "raven_bpe_tokenizer.hpp"

int main() {
    Raven::Tokenizer::RavenBpeTokenizer tok;
    tok.load_binary("./01_Arena_y_Cerebro/raven_vocab_65k.bin");

    std::string text = "pragma solidity contract function uint256 address";
    auto tokens = tok.encode(text, true);

    std::cout << "Original text:   \"" << text << "\" (" << text.length() << " bytes)\n";
    std::cout << "Encoded tokens:  " << tokens.size() << " uint16_t (" << tokens.size() * 2 << " bytes)\n";
    std::cout << "Compression:     " << (float)text.length() / (tokens.size() * 2) << "x\n";
    for (size_t i = 0; i < tokens.size(); ++i) {
        std::cout << "  Token [" << i << "]: ID " << tokens[i] << " -> \"" << tok.decode({tokens[i]}) << "\"\n";
    }
    return 0;
}
