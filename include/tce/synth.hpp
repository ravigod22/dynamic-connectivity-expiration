// Generador sintético de redes de fraude: grafo bipartito de cuentas y
// atributos (teléfono, dispositivo, dirección, ...) con TTL por tipo de
// atributo, atributos hub (popularidad Zipf) y anillos de fraude plantados.
//
// Cada cuenta tiene un perfil persistente (un valor por tipo) que conserva
// con probabilidad p_keep en cada solicitud; los atributos compartidos surgen
// de la popularidad (hubs) y de los anillos.
//
// Cada solicitud de una cuenta en el instante t:
//   1. avanza el reloj a t;
//   2. inserta una arista (cuenta, atributo) por tipo, con exp = t + TTL;
//   3. consulta RIESGO(cuenta) (momento de la decisión) y, con probabilidad
//      q_conn, CONECTADOS(cuenta, otra cuenta vista).
// Las etiquetas de fraude (MARCAR) llegan con retraso: casi todos los
// miembros de anillos y una fracción pequeña del resto.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "tce/events.hpp"

namespace tce {

struct AttrType {
    std::string name;
    double ttl_days;
    double pool_factor; // valores distintos posibles = pool_factor * cuentas
    double zipf_s;      // 0 = uniforme; mayor = hubs más fuertes
};

struct SynthParams {
    int32_t accounts = 100000;
    double days = 365;
    double apps_per_day = 3000;
    double p_new = 0.6;            // la solicitud es de una cuenta nueva
    double p_keep = 0.9;           // una cuenta recurrente conserva cada atributo de su perfil
    double pool_scale = 1.0;       // multiplica todos los pool_factor (menor = más colisiones)
    std::vector<AttrType> types = {
        {"telefono", 30, 5.0, 0.6},
        {"dispositivo", 90, 4.0, 0.8},
        {"direccion", 180, 3.0, 1.0},
    };
    double uniform_ttl_days = 0;   // > 0: fuerza el mismo TTL en todos los tipos
    int32_t rings = 200;
    int32_t ring_size = 15;
    int32_t ring_attrs = 3;        // valores compartidos por tipo dentro del anillo
    double p_ring_attr = 0.8;      // un miembro usa un atributo del anillo
    double p_mark_ring = 0.7;
    double p_mark_other = 0.01;
    double mark_delay_days = 20;
    double q_conn = 0.2;
    double q_risk = 1.0;           // probabilidad de consultar RIESGO en cada solicitud
    double ttl_spread = 1;         // TTL_j = 90 + s·(TTL_j - 90): 0 = todos 90 días, 1 = 30/90/180
    double time_quantum = 0;       // > 0: redondea el instante de cada solicitud a múltiplos (s); 86400 = días
    uint64_t seed = 1;

    // Lee "clave=valor" (p. ej. accounts=50000 uniform_ttl_days=90).
    void set(const std::string& kv) {
        auto eq = kv.find('=');
        if (eq == std::string::npos) throw std::runtime_error("se esperaba clave=valor: " + kv);
        std::string k = kv.substr(0, eq);
        double v = std::stod(kv.substr(eq + 1));
        static const std::map<std::string, int> idx = {
            {"accounts", 0}, {"days", 1}, {"apps_per_day", 2}, {"p_new", 3}, {"uniform_ttl_days", 4},
            {"rings", 5}, {"ring_size", 6}, {"ring_attrs", 7}, {"p_ring_attr", 8}, {"p_mark_ring", 9},
            {"p_mark_other", 10}, {"mark_delay_days", 11}, {"q_conn", 12}, {"seed", 13}, {"zipf_scale", 14},
            {"p_keep", 15}, {"pool_scale", 16}, {"q_risk", 17}, {"time_quantum", 18}, {"ttl_spread", 19}};
        auto it = idx.find(k);
        if (it == idx.end()) throw std::runtime_error("parámetro desconocido: " + k);
        switch (it->second) {
            case 0: accounts = static_cast<int32_t>(v); break;
            case 1: days = v; break;
            case 2: apps_per_day = v; break;
            case 3: p_new = v; break;
            case 4: uniform_ttl_days = v; break;
            case 5: rings = static_cast<int32_t>(v); break;
            case 6: ring_size = static_cast<int32_t>(v); break;
            case 7: ring_attrs = static_cast<int32_t>(v); break;
            case 8: p_ring_attr = v; break;
            case 9: p_mark_ring = v; break;
            case 10: p_mark_other = v; break;
            case 11: mark_delay_days = v; break;
            case 12: q_conn = v; break;
            case 13: seed = static_cast<uint64_t>(v); break;
            case 14: for (auto& t : types) t.zipf_s *= v; break;  // intensidad de hubs
            case 15: p_keep = v; break;
            case 16: pool_scale = v; break;
            case 17: q_risk = v; break;
            case 18: time_quantum = v; break;
            case 19: ttl_spread = v; break;
        }
    }
    std::string describe() const {
        std::ostringstream o;
        o << "acc=" << accounts << " days=" << days << " apd=" << apps_per_day
          << " ttl=" << (uniform_ttl_days > 0 ? "unif" + std::to_string(int(uniform_ttl_days)) : "het")
          << " zipf=" << types[0].zipf_s << "/" << types[1].zipf_s << "/" << types[2].zipf_s
          << " qr=" << q_risk << " tq=" << time_quantum << " sp=" << ttl_spread << " keep=" << p_keep << " pool=" << pool_scale << " rings=" << rings << "x" << ring_size << " seed=" << seed;
        return o.str();
    }
};

class Zipf {
public:
    Zipf(int32_t n, double s) : cdf_(static_cast<size_t>(n)) {
        double acc = 0;
        for (int32_t i = 0; i < n; ++i) cdf_[static_cast<size_t>(i)] = acc += 1.0 / std::pow(i + 1.0, s);
        for (double& c : cdf_) c /= acc;
    }
    template <class R>
    int32_t operator()(R& rng) const {
        double u = std::uniform_real_distribution<double>(0, 1)(rng);
        return static_cast<int32_t>(std::lower_bound(cdf_.begin(), cdf_.end(), u) - cdf_.begin());
    }

private:
    std::vector<double> cdf_;
};

inline Workload generate(const SynthParams& P) {
    constexpr double kDay = 86400.0;
    std::mt19937_64 rng(P.seed);
    auto unif = [&] { return std::uniform_real_distribution<double>(0, 1)(rng); };

    // Vértices: cuentas, luego el pool de cada tipo, luego atributos de anillos.
    const int32_t ntypes = static_cast<int32_t>(P.types.size());
    std::vector<int32_t> base(static_cast<size_t>(ntypes));
    int32_t nv = P.accounts;
    std::vector<int32_t> pool(static_cast<size_t>(ntypes));
    for (int32_t j = 0; j < ntypes; ++j) {
        pool[j] = std::max<int32_t>(1, static_cast<int32_t>(P.types[j].pool_factor * P.pool_scale * P.accounts));
        base[j] = nv;
        nv += pool[j];
    }
    const int32_t ring_base = nv;
    nv += P.rings * ntypes * P.ring_attrs;

    Workload w;
    w.name = "synth " + P.describe();
    w.is_account.assign(static_cast<size_t>(nv), false);
    std::fill(w.is_account.begin(), w.is_account.begin() + P.accounts, true);

    // Popularidad: Zipf sobre una permutación aleatoria del pool.
    std::vector<Zipf> zipf;
    std::vector<std::vector<int32_t>> perm(static_cast<size_t>(ntypes));
    for (int32_t j = 0; j < ntypes; ++j) {
        zipf.emplace_back(pool[j], P.types[j].zipf_s);
        perm[j].resize(static_cast<size_t>(pool[j]));
        for (int32_t i = 0; i < pool[j]; ++i) perm[j][i] = i;
        std::shuffle(perm[j].begin(), perm[j].end(), rng);
    }
    auto ttl = [&](int32_t j) {
        return static_cast<Time>((P.uniform_ttl_days > 0 ? P.uniform_ttl_days
                                                    : 90 + P.ttl_spread * (P.types[j].ttl_days - 90)) * kDay);
    };

    // Miembros de anillos: las primeras rings*ring_size cuentas de una permutación.
    std::vector<int32_t> acc_perm(static_cast<size_t>(P.accounts));
    for (int32_t i = 0; i < P.accounts; ++i) acc_perm[i] = i;
    std::shuffle(acc_perm.begin(), acc_perm.end(), rng);
    std::vector<int32_t> ring_of(static_cast<size_t>(P.accounts), -1);
    for (int32_t r = 0; r < P.rings; ++r)
        for (int32_t k = 0; k < P.ring_size; ++k) {
            size_t idx = static_cast<size_t>(r) * P.ring_size + k;
            if (idx < acc_perm.size()) ring_of[acc_perm[idx]] = r;
        }

    std::vector<int32_t> seen;  // cuentas que ya solicitaron
    seen.reserve(static_cast<size_t>(P.accounts));
    int32_t next_new = 0;
    using Pending = std::pair<Time, Vertex>;
    std::priority_queue<Pending, std::vector<Pending>, std::greater<>> marks;
    std::vector<uint8_t> label_drawn(static_cast<size_t>(P.accounts), 0);
    // Perfil persistente: valor actual de cada tipo de atributo por cuenta.
    std::vector<Vertex> profile(static_cast<size_t>(P.accounts) * ntypes, -1);

    std::exponential_distribution<double> gap(P.apps_per_day / kDay);
    double t = 0;
    const double t_end = P.days * kDay;
    while (true) {
        t += gap(rng);
        if (t >= t_end) break;
        Time now = static_cast<Time>(t);
        if (P.time_quantum > 0) {
            const Time q = static_cast<Time>(P.time_quantum);
            now = now / q * q;
        }
        while (!marks.empty() && marks.top().first <= now) {
            w.events.push_back({Op::Advance, 0, 0, marks.top().first});
            w.events.push_back({Op::Mark, marks.top().second, 0, 0});
            marks.pop();
        }
        w.events.push_back({Op::Advance, 0, 0, now});

        int32_t a;
        if ((next_new < P.accounts && unif() < P.p_new) || seen.empty()) {
            a = acc_perm[static_cast<size_t>(next_new++) % acc_perm.size()];
            if (next_new <= P.accounts) seen.push_back(a);
        } else {
            a = seen[std::uniform_int_distribution<size_t>(0, seen.size() - 1)(rng)];
        }
        const int32_t r = ring_of[a];
        for (int32_t j = 0; j < ntypes; ++j) {
            Vertex attr;
            if (r >= 0 && unif() < P.p_ring_attr) {
                int32_t k = std::uniform_int_distribution<int32_t>(0, P.ring_attrs - 1)(rng);
                attr = ring_base + (r * ntypes + j) * P.ring_attrs + k;
            } else {
                Vertex& cur = profile[static_cast<size_t>(a) * ntypes + j];
                if (cur < 0 || unif() >= P.p_keep) cur = base[j] + perm[j][zipf[j](rng)];
                attr = cur;
            }
            w.events.push_back({Op::Insert, a, attr, now + ttl(j)});
        }
        if (P.q_risk >= 1 || unif() < P.q_risk) w.events.push_back({Op::Risk, a, 0, 0});
        if (unif() < P.q_conn && seen.size() > 1) {
            Vertex b = seen[std::uniform_int_distribution<size_t>(0, seen.size() - 1)(rng)];
            w.events.push_back({Op::Connected, a, b, 0});
        }
        if (!label_drawn[a]) {
            label_drawn[a] = 1;
            if (unif() < (r >= 0 ? P.p_mark_ring : P.p_mark_other))
                marks.push({now + static_cast<Time>(P.mark_delay_days * kDay), a});
        }
    }
    return w;
}

}  // namespace tce
