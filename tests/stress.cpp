// Pruebas de estrés: secuencias aleatorias de eventos ejecutadas a la vez
// sobre la estructura evaluada y el oráculo; cualquier discrepancia aborta
// e imprime la semilla y la secuencia mínima para reproducirla.
//
// Uso: stress <lct|poec|dtree|hdt> [casos=20000] [semilla_inicial=1] [ops_por_caso=300]
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "tce/dtree.hpp"
#include "tce/hdt.hpp"
#include "tce/lct_msf.hpp"
#include "tce/oracle.hpp"
#include "tce/poec_exp.hpp"

using namespace tce;

enum class Op { Advance, Insert, Mark, Connected, Risk };
struct Ev { Op op; int64_t a, b, c; };

static std::string show(const Ev& e) {
    static const char* names[] = {"ADVANCE", "INSERT", "MARK", "CONNECTED", "RISK"};
    return std::string(names[static_cast<int>(e.op)]) + " " + std::to_string(e.a) + " " +
           std::to_string(e.b) + " " + std::to_string(e.c);
}

// Genera un caso: pocos vértices (muchos ciclos y reemplazos), TTL
// heterogéneos con empates, renovaciones de la misma arista y saltos de
// tiempo que expiran varias aristas a la vez.
static std::vector<Ev> gen_case(std::mt19937_64& rng, int n, int ops) {
    std::vector<Ev> evs;
    Time t = 0;
    auto rnd = [&](int64_t lo, int64_t hi) { return std::uniform_int_distribution<int64_t>(lo, hi)(rng); };
    const int ttl_kinds = static_cast<int>(rnd(1, 4));
    std::vector<int64_t> ttls;
    for (int i = 0; i < ttl_kinds; ++i) ttls.push_back(rnd(1, 12));
    Ev last_ins{Op::Insert, 0, 1, 1};
    for (int i = 0; i < ops; ++i) {
        int64_t r = rnd(0, 99);
        if (r < 15) {
            t += rnd(0, 4);
            evs.push_back({Op::Advance, t, 0, 0});
        } else if (r < 55) {
            int64_t u = rnd(0, n - 1), v = rnd(0, n - 1);
            if (rnd(0, 9) == 0) { u = last_ins.a; v = last_ins.b; }  // renovación
            int64_t exp = t + ttls[rnd(0, ttl_kinds - 1)];
            if (rnd(0, 19) == 0) exp = t;  // ya expirada: debe ignorarse
            last_ins = {Op::Insert, u, v, exp};
            evs.push_back(last_ins);
        } else if (r < 62) {
            evs.push_back({Op::Mark, rnd(0, n - 1), 0, 0});
        } else if (r < 81) {
            evs.push_back({Op::Connected, rnd(0, n - 1), rnd(0, n - 1), 0});
        } else {
            evs.push_back({Op::Risk, rnd(0, n - 1), 0, 0});
        }
    }
    return evs;
}

// Ejecuta la secuencia; devuelve el índice del primer evento discrepante o -1.
template <class S>
static long run(const std::vector<Ev>& evs, const std::vector<bool>& acc, std::string* msg) {
    S s(acc);
    Oracle o(acc);
    for (size_t i = 0; i < evs.size(); ++i) {
        const Ev& e = evs[i];
        switch (e.op) {
            case Op::Advance: s.advance(e.a); o.advance(e.a); break;
            case Op::Insert: s.insert(e.a, e.b, e.c); o.insert(e.a, e.b, e.c); break;
            case Op::Mark: s.mark(e.a); o.mark(e.a); break;
            case Op::Connected: {
                bool x = s.connected(e.a, e.b), y = o.connected(e.a, e.b);
                if (x != y) {
                    if (msg) *msg = "connected=" + std::to_string(x) + " oraculo=" + std::to_string(y);
                    return static_cast<long>(i);
                }
                break;
            }
            case Op::Risk: {
                Risk x = s.risk(e.a), y = o.risk(e.a);
                if (!(x == y)) {
                    if (msg)
                        *msg = "risk=(" + std::to_string(x.accounts) + "," + std::to_string(x.marked) +
                               ") oraculo=(" + std::to_string(y.accounts) + "," + std::to_string(y.marked) + ")";
                    return static_cast<long>(i);
                }
                break;
            }
        }
    }
    return -1;
}

// Reduce la secuencia fallida quitando eventos mientras siga fallando.
template <class S>
static std::vector<Ev> shrink(std::vector<Ev> evs, const std::vector<bool>& acc) {
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t i = 0; i < evs.size(); ++i) {
            std::vector<Ev> c = evs;
            c.erase(c.begin() + static_cast<long>(i));
            if (run<S>(c, acc, nullptr) >= 0) { evs = std::move(c); changed = true; --i; }
        }
    }
    return evs;
}

template <class S>
static int stress(long cases, uint64_t seed0, int ops) {
    long total_ops = 0;
    for (long k = 0; k < cases; ++k) {
        uint64_t seed = seed0 + static_cast<uint64_t>(k);
        std::mt19937_64 rng(seed);
        int n = static_cast<int>(std::uniform_int_distribution<int>(2, 14)(rng));
        std::vector<bool> acc(static_cast<size_t>(n));
        for (int v = 0; v < n; ++v) acc[static_cast<size_t>(v)] = rng() % 2;
        auto evs = gen_case(rng, n, ops);
        std::string msg;
        long bad = run<S>(evs, acc, &msg);
        total_ops += static_cast<long>(evs.size());
        if (bad >= 0) {
            std::printf("FALLO semilla=%llu n=%d evento=%ld %s\n", static_cast<unsigned long long>(seed), n, bad,
                        msg.c_str());
            evs.resize(static_cast<size_t>(bad) + 1);
            auto mini = shrink<S>(evs, acc);
            std::printf("Secuencia mínima (%zu eventos):\n", mini.size());
            for (const Ev& e : mini) std::printf("  %s\n", show(e).c_str());
            return 1;
        }
    }
    std::printf("OK: %ld casos, %ld eventos, 0 discrepancias\n", cases, total_ops);
    return 0;
}

int main(int argc, char** argv) {
    std::string which = argc > 1 ? argv[1] : "lct";
    long cases = argc > 2 ? std::atol(argv[2]) : 20000;
    uint64_t seed0 = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 1;
    int ops = argc > 4 ? std::atoi(argv[4]) : 300;
    std::printf("[%s] ", which.c_str());
    if (which == "lct") return stress<LctMsf>(cases, seed0, ops);
    if (which == "poec") return stress<PoecExp>(cases, seed0, ops);
    if (which == "dtree") return stress<DTree>(cases, seed0, ops);
    if (which == "hdt") return stress<Hdt>(cases, seed0, ops);
    std::fprintf(stderr, "estructura desconocida: %s\n", which.c_str());
    return 2;
}
