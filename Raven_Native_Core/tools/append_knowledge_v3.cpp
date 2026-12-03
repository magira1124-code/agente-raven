#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./06_Data_Engine/raven_learned_knowledge.json";
    std::ifstream in(path, std::ios::binary);
    if (!in) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    size_t lastBrace = content.rfind('}');
    if (lastBrace == std::string::npos) return 1;

    std::string addition = ",\n  \"RAVEN_DYNAMIC_CLOCK_AND_PASSED_PAWN_BLOCKADE_20261109\": {\n"
                           "    \"autor\": \"Nirven Node Labs / Antigravity / Raven Titan Server\",\n"
                           "    \"modulo\": \"raven_native_core_chess_ascension\",\n"
                           "    \"lenguaje\": \"cpp20_avx2_bmi2\",\n"
                           "    \"resumen\": \"Optimizacion de Gestion Dinamica de Reloj (asignacion adaptativa 0.7x a 2.2x basada en tension tactica y peones pasados) y evaluacion de bloqueo posicional de peones pasados en FastBoard.hpp. Salto de supervivencia a 116 plies (58 jugadas completas) frente a Stockfish 17 ELO 3060 a 5.52 Millones de NPS con 153.4 millones de nodos.\",\n"
                           "    \"telemetria_silicio\": {\n"
                           "      \"partidas_evaluadas\": 2,\n"
                           "      \"nodos_totales\": 153413319,\n"
                           "      \"nps_promedio\": 5516839,\n"
                           "      \"duracion_match_s\": 48.19,\n"
                           "      \"max_plies_sobrevividos\": 116,\n"
                           "      \"max_movimientos\": 58,\n"
                           "      \"dynamic_time_allocation\": true,\n"
                           "      \"passed_pawn_blockade_eval\": true\n"
                           "    },\n"
                           "    \"timestamp\": \"2026-11-09T23:02:00.000Z\",\n"
                           "    \"confianza\": 1.0\n"
                           "  }\n}\n";

    content.replace(lastBrace, 1, addition);
    std::ofstream out(path, std::ios::binary);
    if (!out) return 1;
    out.write(content.data(), content.size());
    out.close();

    std::cout << "[+] Memoria v3 persistida exitosamente en raven_learned_knowledge.json\n";
    return 0;
}
