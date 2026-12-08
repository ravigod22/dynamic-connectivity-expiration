// Pruebas de estrés de BIC contra el oráculo en su modelo exacto: tiempo en
// días, TTL uniforme igual al rango de la ventana (k días). Solo CONECTADOS.
// Uso: stress_bic [casos=20000] [semilla=1] [eventos=300]
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

#include "tce/bic.hpp"
#include "tce/oracle.hpp"

using namespace tce;

int main(int argc, char** argv) {
    int cases = argc > 1 ? std::atoi(argv[1]) : 20000;
    uint64_t seed0 = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1;
    int ops = argc > 3 ? std::atoi(argv[3]) : 300;
    const Time day = 86400;
    long long queries = 0;
    for (int c = 0; c < cases; ++c) {
        std::mt19937_64 rng(seed0 + static_cast<uint64_t>(c));
        auto U = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
        int n = U(2, 12), k = U(1, 6);
        std::vector<bool> acc(static_cast<size_t>(n), true);
        Bic b(acc, k, day);
        Oracle o(acc);
        int64_t d = U(0, 3);  // día inicial (puede no estar alineado al chunk)
        b.advance(d * day);
        o.advance(d * day);
        for (int i = 0; i < ops; ++i) {
            int r = U(0, 99);
            if (r < 15) {  // avanzar 1..3 días, a veces saltando varios chunks
                d += r < 2 ? U(k, 3 * k) : U(1, 3);
                b.advance(d * day);
                o.advance(d * day);
            } else if (r < 65) {
                Vertex u = U(0, n - 1), v = U(0, n - 1);
                b.insert(u, v, (d + k) * day);
                o.insert(u, v, (d + k) * day);
            } else {
                Vertex u = U(0, n - 1), v = U(0, n - 1);
                ++queries;
                bool x = b.connected(u, v), y = o.connected(u, v);
                if (x != y) {
                    std::printf("[bic] FALLA caso %d (semilla %llu, n=%d, k=%d) evento %d: CONNECTED %d %d bic=%d oraculo=%d dia=%lld\n",
                                c, static_cast<unsigned long long>(seed0 + c), n, k, i, u, v, x, y, static_cast<long long>(d));
                    return 1;
                }
            }
        }
    }
    std::printf("[bic] OK: %d casos, %lld consultas, 0 discrepancias\n", cases, queries);
    return 0;
}
