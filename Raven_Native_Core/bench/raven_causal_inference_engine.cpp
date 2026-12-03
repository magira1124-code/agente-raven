// ============================================================================
// RAVEN SOVEREIGN SUITE — NATIVE CAUSAL INFERENCE & PEARL DO-CALCULUS ENGINE (C++20)
// ----------------------------------------------------------------------------
// Operationalizes Judea Pearl's Causal Discovery & Structural Causal Models (SCM):
//   - Directed Acyclic Graph (DAG) causal topology
//   - d-separation theorem (Directional separation via collider/chain/fork active trails)
//   - Backdoor Criterion: Identification of sufficient adjustment sets to eliminate confounding bias
//   - Frontdoor Criterion: Mediation-based causal identification under unobserved confounders
//   - Interventional Graph Mutilation: do(X = x) surgery vs observational conditioning
//   - Algorithmic resolution of Simpson's Paradox in deterministic silicon
//
// Complies with Sovereign Directives:
//   - ISO C++20 STL only (zero external libraries, no Boost, no Python)
//   - Native Windows x64 binary execution
//   - Microsecond silicon path evaluation benchmarks
// ============================================================================

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace raven::causal {

enum class NodeType {
    EXOGENOUS_U,  // Unobserved confounder / background noise
    ENDOGENOUS_V  // Observable variable
};

enum class EdgeDirection {
    FORWARD,  // u -> v
    BACKWARD  // v -> u (in undirected path traversal)
};

struct Edge {
    std::string from;
    std::string to;
    bool isDirected = true;
};

// Structural Causal Model (SCM) DAG
class CausalDAG {
private:
    std::set<std::string> nodes;
    std::map<std::string, std::set<std::string>> parents;
    std::map<std::string, std::set<std::string>> children;
    std::map<std::string, std::set<std::string>> neighbors; // Undirected skeleton
    std::map<std::string, NodeType> nodeTypes;

public:
    void addNode(const std::string& name, NodeType type = NodeType::ENDOGENOUS_V) {
        nodes.insert(name);
        nodeTypes[name] = type;
        if (parents.find(name) == parents.end()) parents[name] = {};
        if (children.find(name) == children.end()) children[name] = {};
        if (neighbors.find(name) == neighbors.end()) neighbors[name] = {};
    }

    void addDirectedEdge(const std::string& from, const std::string& to) {
        addNode(from);
        addNode(to);
        children[from].insert(to);
        parents[to].insert(from);
        neighbors[from].insert(to);
        neighbors[to].insert(from);
    }

    const std::set<std::string>& getNodes() const { return nodes; }
    const std::set<std::string>& getParents(const std::string& u) const {
        static const std::set<std::string> empty;
        auto it = parents.find(u);
        return it != parents.end() ? it->second : empty;
    }
    const std::set<std::string>& getChildren(const std::string& u) const {
        static const std::set<std::string> empty;
        auto it = children.find(u);
        return it != children.end() ? it->second : empty;
    }
    const std::set<std::string>& getNeighbors(const std::string& u) const {
        static const std::set<std::string> empty;
        auto it = neighbors.find(u);
        return it != neighbors.end() ? it->second : empty;
    }

    std::set<std::string> getAncestors(const std::set<std::string>& targets) const {
        std::set<std::string> ancestors = targets;
        std::queue<std::string> q;
        for (const auto& t : targets) q.push(t);

        while (!q.empty()) {
            std::string curr = q.front();
            q.pop();

            auto it = parents.find(curr);
            if (it != parents.end()) {
                for (const auto& p : it->second) {
                    if (ancestors.find(p) == ancestors.end()) {
                        ancestors.insert(p);
                        q.push(p);
                    }
                }
            }
        }
        return ancestors;
    }

    std::set<std::string> getDescendants(const std::string& target) const {
        std::set<std::string> descendants;
        std::queue<std::string> q;
        q.push(target);

        while (!q.empty()) {
            std::string curr = q.front();
            q.pop();

            auto it = children.find(curr);
            if (it != children.end()) {
                for (const auto& c : it->second) {
                    if (descendants.find(c) == descendants.end()) {
                        descendants.insert(c);
                        q.push(c);
                    }
                }
            }
        }
        return descendants;
    }

    // Interventional Surgery: do(X = x)
    // Deletes all incoming arrows into X (parents of X are severed)
    CausalDAG graphMutilation(const std::set<std::string>& intervenedNodes) const {
        CausalDAG mutilated;
        for (const auto& n : nodes) {
            mutilated.addNode(n, nodeTypes.at(n));
        }

        for (const auto& [parent, chSet] : children) {
            for (const auto& ch : chSet) {
                // If child is in intervenedNodes, edge parent -> ch is severed
                if (intervenedNodes.find(ch) == intervenedNodes.end()) {
                    mutilated.addDirectedEdge(parent, ch);
                }
            }
        }
        return mutilated;
    }

    // Find all simple paths between u and v in the undirected skeleton
    void findAllPathsHelper(const std::string& curr, const std::string& dest,
                            std::set<std::string>& visited,
                            std::vector<std::string>& currentPath,
                            std::vector<std::vector<std::string>>& allPaths) const {
        currentPath.push_back(curr);
        visited.insert(curr);

        if (curr == dest) {
            allPaths.push_back(currentPath);
        } else {
            auto it = neighbors.find(curr);
            if (it != neighbors.end()) {
                for (const auto& nextNode : it->second) {
                    if (visited.find(nextNode) == visited.end()) {
                        findAllPathsHelper(nextNode, dest, visited, currentPath, allPaths);
                    }
                }
            }
        }

        visited.erase(curr);
        currentPath.pop_back();
    }

    std::vector<std::vector<std::string>> findAllPaths(const std::string& u, const std::string& v) const {
        std::vector<std::vector<std::string>> allPaths;
        std::vector<std::string> currentPath;
        std::set<std::string> visited;
        findAllPathsHelper(u, v, visited, currentPath, allPaths);
        return allPaths;
    }

    // Check if node at path[i] is a collider on the given path:
    // A collider occurs if path[i-1] -> path[i] <- path[i+1]
    bool isCollider(const std::vector<std::string>& path, size_t i) const {
        if (i == 0 || i + 1 >= path.size()) return false;
        const std::string& prev = path[i - 1];
        const std::string& curr = path[i];
        const std::string& next = path[i + 1];

        bool prevToCurr = (children.at(prev).count(curr) > 0);
        bool nextToCurr = (children.at(next).count(curr) > 0);

        return (prevToCurr && nextToCurr);
    }

    // d-separation algorithm (Pearl 1988)
    // A path is BLOCKED by conditioning set Z if and only if:
    // 1. Path contains a non-collider node that is in Z (chain: A->B->C or fork: A<-B->C with B in Z)
    // OR
    // 2. Path contains a collider C (A->C<-B) such that neither C nor any descendant of C is in Z.
    // If every path between X and Y is blocked by Z, then X and Y are d-separated by Z.
    bool isPathBlocked(const std::vector<std::string>& path, const std::set<std::string>& Z,
                       const std::set<std::string>& ancestorsOfZ) const {
        for (size_t i = 1; i + 1 < path.size(); ++i) {
            const std::string& node = path[i];
            bool collider = isCollider(path, i);

            if (collider) {
                // Collider: active only if node or descendant in Z.
                // In terms of Pearl's ancestors: if node is in ancestorsOfZ, it's active.
                // If NEITHER node nor any descendant is in Z (i.e. not in ancestorsOfZ), it BLOCKS the path!
                if (ancestorsOfZ.find(node) == ancestorsOfZ.end()) {
                    return true; // Path is blocked by this unconditioned collider
                }
            } else {
                // Non-collider (chain or fork): BLOCKED if node is in Z
                if (Z.find(node) != Z.end()) {
                    return true; // Path is blocked by conditioned non-collider
                }
            }
        }
        return false; // Path is active (unblocked)
    }

    bool isDSeparated(const std::string& X, const std::string& Y, const std::set<std::string>& Z) const {
        std::set<std::string> ancestorsOfZ = getAncestors(Z);
        auto paths = findAllPaths(X, Y);

        for (const auto& p : paths) {
            if (!isPathBlocked(p, Z, ancestorsOfZ)) {
                return false; // Found an active (unblocked) trail!
            }
        }
        return true; // All trails blocked -> d-separated
    }

    // Backdoor Criterion (Pearl 1993):
    // A set of variables Z satisfies the backdoor criterion relative to an ordered pair of variables (X, Y) if:
    // 1. No node in Z is a descendant of X.
    // 2. Z blocks every path between X and Y that contains an arrow into X (backdoor paths: X <- ... Y).
    bool satisfiesBackdoorCriterion(const std::string& X, const std::string& Y, const std::set<std::string>& Z) const {
        // Condition 1: No node in Z can be a descendant of X
        auto descX = getDescendants(X);
        for (const auto& z : Z) {
            if (descX.find(z) != descX.end()) {
                return false; // Violates condition 1: descendant of treatment conditioned on
            }
        }

        // Condition 2: Blocks all backdoor paths
        // A backdoor path is any path starting with X <- ...
        auto allPaths = findAllPaths(X, Y);
        std::set<std::string> ancestorsOfZ = getAncestors(Z);

        for (const auto& p : allPaths) {
            if (p.size() < 2) continue;
            // Backdoor check: is the first step an arrow into X?
            // i.e., p[1] -> X (parents of X contains p[1])
            if (parents.at(X).count(p[1]) > 0) {
                // This is a backdoor path! Must be blocked by Z.
                if (!isPathBlocked(p, Z, ancestorsOfZ)) {
                    return false; // Backdoor path is left unblocked! Confounding bias remains.
                }
            }
        }
        return true;
    }

    // Frontdoor Criterion (Pearl 1995):
    // A set of variables M satisfies the frontdoor criterion relative to (X, Y) if:
    // 1. M intercepts all directed paths from X to Y.
    // 2. There is no unblocked backdoor path from X to M.
    // 3. All backdoor paths from M to Y are blocked by X.
    bool satisfiesFrontdoorCriterion(const std::string& X, const std::string& Y, const std::string& M) const {
        // Condition 1: All directed paths from X to Y go through M
        // Check if there's any directed path from X to Y without M
        // Standard BFS for directed reachability
        std::queue<std::string> q;
        std::set<std::string> visited;
        q.push(X);
        visited.insert(X);
        bool directBypassingM = false;

        while (!q.empty()) {
            std::string curr = q.front();
            q.pop();

            if (curr == Y) {
                directBypassingM = true;
                break;
            }

            for (const auto& ch : children.at(curr)) {
                if (ch != M && visited.find(ch) == visited.end()) {
                    visited.insert(ch);
                    q.push(ch);
                }
            }
        }

        if (directBypassingM) return false; // Found path from X to Y not mediated by M

        // Condition 2: No unblocked backdoor path from X to M (empty set blocks backdoors)
        if (!satisfiesBackdoorCriterion(X, M, {})) return false;

        // Condition 3: All backdoor paths from M to Y are blocked by X
        if (!satisfiesBackdoorCriterion(M, Y, {X})) return false;

        return true;
    }
};

// Simpson's Paradox Silicon Demonstrator
// Evaluates observational P(Recovery | Drug) vs Interventional P(Recovery | do(Drug))
struct SimpsonsParadoxCase {
    // Data distribution:
    // Population: Mild condition (Z=0, 80 pts), Severe condition (Z=1, 80 pts)
    // Treatment assignment X is confounded by severity Z:
    // Severe patients are much more likely to be given the Drug.
    // Recovery Y is higher in mild patients and enhanced by drug within each group.
    
    // Observed counts: [Z][X][Y] (Z: 0=mild, 1=severe; X: 0=no drug, 1=drug; Y: 0=death, 1=recovered)
    int counts[2][2][2] = {{{0}}};

    SimpsonsParadoxCase() {
        // Mild group (Z = 0):
        // No Drug (X=0): 60 patients, 48 recover (80%), 12 die (20%)
        counts[0][0][1] = 48; counts[0][0][0] = 12;
        // Drug (X=1)   : 20 patients, 18 recover (90%),  2 die (10%)
        counts[0][1][1] = 18; counts[0][1][0] = 2;

        // Severe group (Z = 1):
        // No Drug (X=0): 20 patients,  6 recover (30%), 14 die (70%)
        counts[1][0][1] = 6;  counts[1][0][0] = 14;
        // Drug (X=1)   : 60 patients, 24 recover (40%), 36 die (60%)
        counts[1][1][1] = 24; counts[1][1][0] = 36;
    }

    // Observational P(Recovery | Drug)
    double observationalProb(int x) const {
        int totalRecovered = counts[0][x][1] + counts[1][x][1];
        int totalPatients = (counts[0][x][0] + counts[0][x][1]) + (counts[1][x][0] + counts[1][x][1]);
        return static_cast<double>(totalRecovered) / totalPatients;
    }

    // Interventional Pearl do-Calculus:
    // P(Y=1 | do(X=x)) = sum_z P(Y=1 | X=x, Z=z) * P(Z=z)
    double interventionalDoCalculus(int x) const {
        int totalPop = 0;
        int popZ[2] = {0, 0};
        for (int z = 0; z < 2; ++z) {
            for (int xi = 0; xi < 2; ++xi) {
                for (int y = 0; y < 2; ++y) {
                    popZ[z] += counts[z][xi][y];
                    totalPop += counts[z][xi][y];
                }
            }
        }

        double pZ[2] = {
            static_cast<double>(popZ[0]) / totalPop,
            static_cast<double>(popZ[1]) / totalPop
        };

        double pYgivenX_Z0 = static_cast<double>(counts[0][x][1]) / (counts[0][x][0] + counts[0][x][1]);
        double pYgivenX_Z1 = static_cast<double>(counts[1][x][1]) / (counts[1][x][0] + counts[1][x][1]);

        return (pYgivenX_Z0 * pZ[0]) + (pYgivenX_Z1 * pZ[1]);
    }
};

} // namespace raven::causal

int main() {
    std::cout << "================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — NATIVE CAUSAL INFERENCE ENGINE (C++20)\n";
    std::cout << "================================================================\n\n";

    // Build Classical Confounded Clinical Graph:
    // Z (Severity) -> X (Treatment)
    // Z (Severity) -> Y (Recovery)
    // X (Treatment) -> Y (Recovery)
    // U (Genetics) -> Z
    raven::causal::CausalDAG dag;
    dag.addDirectedEdge("Severity_Z", "Treatment_X");
    dag.addDirectedEdge("Severity_Z", "Recovery_Y");
    dag.addDirectedEdge("Treatment_X", "Recovery_Y");
    dag.addDirectedEdge("Genetics_U", "Severity_Z");

    std::cout << "[GRAFO CAUSAL CARGADO]:\n";
    std::cout << "  Genetics_U   -> Severity_Z\n";
    std::cout << "  Severity_Z   -> Treatment_X\n";
    std::cout << "  Severity_Z   -> Recovery_Y\n";
    std::cout << "  Treatment_X  -> Recovery_Y\n\n";

    // 1. D-Separation Analysis
    std::cout << "----------------------------------------------------------------\n";
    std::cout << " 1. ANALISIS DE D-SEPARACION (PEARL ACTIVE TRAILS)\n";
    std::cout << "----------------------------------------------------------------\n";

    bool sep1 = dag.isDSeparated("Genetics_U", "Recovery_Y", {});
    std::cout << "  d-sep(Genetics_U, Recovery_Y | {})             : " << (sep1 ? "VERDADERO" : "FALSO (Conectado via Severity)") << "\n";

    bool sep2 = dag.isDSeparated("Genetics_U", "Recovery_Y", {"Severity_Z"});
    std::cout << "  d-sep(Genetics_U, Recovery_Y | {Severity_Z})   : " << (sep2 ? "VERDADERO (Bloqueado por Z)" : "FALSO") << "\n";

    bool sep3 = dag.isDSeparated("Treatment_X", "Recovery_Y", {});
    std::cout << "  d-sep(Treatment_X, Recovery_Y | {})            : " << (sep3 ? "VERDADERO" : "FALSO (Camino directo causal)") << "\n";

    // 2. Backdoor Criterion Validation
    std::cout << "\n----------------------------------------------------------------\n";
    std::cout << " 2. CRITERIO DE PUERTA TRASERA (BACKDOOR ADJUSTMENT)\n";
    std::cout << "----------------------------------------------------------------\n";
    std::cout << " Objetivo: Estimar efecto causal P(Y | do(X)) sin sesgo de confusion.\n";

    bool bd_empty = dag.satisfiesBackdoorCriterion("Treatment_X", "Recovery_Y", {});
    std::cout << "  Ajuste por conjunto vacio {}                   : " 
              << (bd_empty ? "VALIDO" : "INVALIDO (Sesgo por camino X <- Severity_Z -> Y)") << "\n";

    bool bd_z = dag.satisfiesBackdoorCriterion("Treatment_X", "Recovery_Y", {"Severity_Z"});
    std::cout << "  Ajuste por {Severity_Z}                        : " 
              << (bd_z ? "VALIDO (Bloquea todo camino confusor)" : "INVALIDO") << "\n";

    // 3. Frontdoor Criterion Validation
    std::cout << "\n----------------------------------------------------------------\n";
    std::cout << " 3. CRITERIO DE PUERTA DELANTERA (FRONTDOOR IDENTIFICATION)\n";
    std::cout << "----------------------------------------------------------------\n";
    // Construct Frontdoor Smoking -> Tar -> Cancer with unobserved confounder U
    raven::causal::CausalDAG frontdoorDag;
    frontdoorDag.addDirectedEdge("Smoking_X", "Tar_M");
    frontdoorDag.addDirectedEdge("Tar_M", "Cancer_Y");
    frontdoorDag.addDirectedEdge("Genotype_U", "Smoking_X");
    frontdoorDag.addDirectedEdge("Genotype_U", "Cancer_Y");

    bool fd_valid = frontdoorDag.satisfiesFrontdoorCriterion("Smoking_X", "Cancer_Y", "Tar_M");
    std::cout << "  Grafo: Smoking -> Tar -> Cancer, Genotype_U -> {Smoking, Cancer}\n";
    std::cout << "  Frontdoor via Mediator 'Tar_M'                  : " 
              << (fd_valid ? "VALIDO (Efecto causal identificado aun con Genotype_U oculto)" : "INVALIDO") << "\n";

    // 4. Simpson's Paradox Resolution via do-Calculus in Silicon
    std::cout << "\n----------------------------------------------------------------\n";
    std::cout << " 4. RESOLUCION EN SILICIO DE LA PARADOJA DE SIMPSON VIA DO-CALCULUS\n";
    std::cout << "----------------------------------------------------------------\n";
    raven::causal::SimpsonsParadoxCase simpson;

    double p_rec_no_drug = simpson.observationalProb(0);
    double p_rec_drug = simpson.observationalProb(1);

    std::cout << " [DATOS OBSERVACIONALES (ASOCIATIVOS)]:\n";
    std::cout << "   - P(Recuperacion | Sin Farmaco) = " << std::fixed << std::setprecision(1) << (p_rec_no_drug * 100.0) << "%\n";
    std::cout << "   - P(Recuperacion | Con Farmaco) = " << std::fixed << std::setprecision(1) << (p_rec_drug * 100.0) << "%\n";
    std::cout << "   -> ILUSION FALAZ: Parece que el farmaco es DANINO (-15% recuperacion)!\n";
    std::cout << "      (Causa: Pacientes graves recibieron el farmaco con mayor frecuencia)\n\n";

    double p_do_no_drug = simpson.interventionalDoCalculus(0);
    double p_do_drug = simpson.interventionalDoCalculus(1);

    std::cout << " [INFERENCIA CAUSAL EN SILICIO (INTERVENCIONAL / DO-CALCULUS)]:\n";
    std::cout << "   - P(Recuperacion | do(Sin Farmaco)) = " << std::fixed << std::setprecision(1) << (p_do_no_drug * 100.0) << "%\n";
    std::cout << "   - P(Recuperacion | do(Con Farmaco)) = " << std::fixed << std::setprecision(1) << (p_do_drug * 100.0) << "%\n";
    std::cout << "   -> VERDAD CAUSAL: El farmaco SALVA VIDAS (+10% eficacia causal neta)!\n";
    std::cout << "      Ajuste Backdoor P(Y|do(X)) = sum_z P(Y|X,z)P(z) neutralizo el sesgo.\n";

    // 5. Silicon Benchmark
    std::cout << "\n----------------------------------------------------------------\n";
    std::cout << " 5. BENCHMARK EN SILICIO: EVALUACION CAUSAL Y D-SEPARACION\n";
    std::cout << "----------------------------------------------------------------\n";
    std::cout << " Ejecutando 500,000 evaluaciones de caminos d-separacion y backdoor...\n";

    auto t0 = std::chrono::high_resolution_clock::now();
    int verifiedCount = 0;
    for (int i = 0; i < 500000; ++i) {
        if (dag.satisfiesBackdoorCriterion("Treatment_X", "Recovery_Y", {"Severity_Z"})) {
            verifiedCount++;
        }
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double rate = 500000.0 / (ms / 1000.0);

    std::cout << " -> 500,000 comprobaciones causales en silicio : " << std::fixed << std::setprecision(2) << ms << " ms\n";
    std::cout << " -> Rendimiento de Inferencia Causal          : " << std::fixed << std::setprecision(0) << rate << " evaluaciones/segundo\n";
    std::cout << "================================================================\n";

    return 0;
}
