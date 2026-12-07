// Descripción del dataset sintético: conteos, grado de atributos, tamaño de
// componentes vigentes en cortes temporales y variables por cuenta para la
// matriz de correlación. No mide estructuras; describe la carga.
//
// Uso: stats <dir_salida> [clave=valor ...]
// Escribe en dir_salida: resumen.txt, cortes.csv, grados_<tipo>.csv,
//                        componentes_dia<D>.csv, cuentas_dia<D>.csv
#include <algorithm>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>

#include "tce/synth.hpp"

using namespace tce;

namespace {

struct Dsu {
    std::vector<int32_t> p, sz;
    explicit Dsu(size_t n) : p(n), sz(n, 1) { std::iota(p.begin(), p.end(), 0); }
    int32_t find(int32_t x) {
        while (p[x] != x) x = p[x] = p[p[x]];
        return x;
    }
    void unite(int32_t a, int32_t b) {
        a = find(a), b = find(b);
        if (a == b) return;
        if (sz[a] < sz[b]) std::swap(a, b);
        p[b] = a;
        sz[a] += sz[b];
    }
};

FILE* open(const std::string& dir, const std::string& name) {
    FILE* f = std::fopen((dir + "/" + name).c_str(), "w");
    if (!f) { std::perror(name.c_str()); std::exit(1); }
    return f;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "uso: stats <dir_salida> [k=v ...]\n"); return 2; }
    std::string dir = argv[1];
    SynthParams P;
    for (int i = 2; i < argc; ++i) P.set(argv[i]);
    Workload w = generate(P);
    const int32_t n = static_cast<int32_t>(w.is_account.size());
    const int32_t nt = static_cast<int32_t>(P.types.size());

    // Tipo de cada vértice: -1 cuenta, j tipo de atributo (pool o anillo).
    std::vector<int8_t> kind(static_cast<size_t>(n), -1);
    {
        int32_t v = P.accounts;
        for (int32_t j = 0; j < nt; ++j) {
            int32_t pool = std::max<int32_t>(1, static_cast<int32_t>(P.types[j].pool_factor * P.pool_scale * P.accounts));
            for (int32_t k = 0; k < pool; ++k) kind[v++] = static_cast<int8_t>(j);
        }
        for (int32_t r = 0; r < P.rings; ++r)
            for (int32_t j = 0; j < nt; ++j)
                for (int32_t k = 0; k < P.ring_attrs; ++k) kind[v++] = static_cast<int8_t>(j);
    }
    std::vector<uint8_t> ring(static_cast<size_t>(P.accounts), 0);
    // Los miembros de anillo usan atributos de anillo (vértices >= ring_base).
    const int32_t ring_base = n - P.rings * nt * P.ring_attrs;

    struct E { Vertex u, v; Time t, exp; };
    std::vector<E> edges;
    std::vector<int64_t> ops(5, 0), ins_type(static_cast<size_t>(nt), 0);
    std::vector<int32_t> apps(static_cast<size_t>(P.accounts), 0);
    std::vector<uint8_t> marked(static_cast<size_t>(P.accounts), 0);
    Time now = 0;
    for (const Event& e : w.events) {
        ++ops[static_cast<int>(e.op)];
        if (e.op == Op::Advance) now = e.t;
        else if (e.op == Op::Insert) {
            edges.push_back({e.a, e.b, now, e.t});
            ++ins_type[kind[e.b]];
            if (e.b >= ring_base) ring[e.a] = 1;
        } else if (e.op == Op::Risk) ++apps[e.a];
        else if (e.op == Op::Mark) marked[e.a] = 1;
    }

    FILE* res = open(dir, "resumen.txt");
    std::fprintf(res, "carga: %s\nvertices: %d (cuentas %d)\n", w.name.c_str(), n, P.accounts);
    for (int32_t j = 0; j < nt; ++j)
        std::fprintf(res, "tipo %s: vertices %lld, inserciones %lld, ttl %.0f dias\n", P.types[j].name.c_str(),
                     static_cast<long long>(std::count(kind.begin(), kind.end(), j)),
                     static_cast<long long>(ins_type[j]), P.uniform_ttl_days > 0 ? P.uniform_ttl_days : P.types[j].ttl_days);
    const char* opn[] = {"advance", "insert", "mark", "connected", "risk"};
    for (int k = 0; k < 5; ++k) std::fprintf(res, "eventos %s: %lld\n", opn[k], static_cast<long long>(ops[k]));
    std::fprintf(res, "cuentas con solicitud: %lld\n",
                 static_cast<long long>(std::count_if(apps.begin(), apps.end(), [](int32_t a) { return a > 0; })));
    std::fprintf(res, "cuentas de anillo: %lld, marcadas: %lld\n",
                 static_cast<long long>(std::count(ring.begin(), ring.end(), 1)),
                 static_cast<long long>(std::count(marked.begin(), marked.end(), 1)));

    // Cortes temporales cada 15 días.
    FILE* cut = open(dir, "cortes.csv");
    std::fprintf(cut, "dia,aristas_vigentes,comp_ge2,cuentas_en_comp_ge2,comp_max,comp_media,comp_p99,frac_gigante\n");
    const Time day = 86400;
    const int snap_day = static_cast<int>(P.days / 2);
    for (int d = 15; d <= static_cast<int>(P.days); d += 15) {
        Time t = d * day;
        Dsu dsu(static_cast<size_t>(n));
        std::vector<int32_t> deg(static_cast<size_t>(n), 0);
        int64_t valid = 0;
        for (const E& e : edges)
            if (e.t <= t && e.exp > t) { dsu.unite(e.u, e.v); ++deg[e.u]; ++deg[e.v]; ++valid; }
        std::vector<int32_t> acc_in(static_cast<size_t>(n), 0);
        for (int32_t a = 0; a < P.accounts; ++a) if (apps[a]) ++acc_in[dsu.find(a)];
        std::vector<int32_t> sizes;
        int64_t covered = 0, total_active = 0;
        for (int32_t r = 0; r < n; ++r) if (acc_in[r]) {
            total_active += acc_in[r];
            if (acc_in[r] >= 2) { sizes.push_back(acc_in[r]); covered += acc_in[r]; }
        }
        std::sort(sizes.begin(), sizes.end());
        double mean = sizes.empty() ? 0 : static_cast<double>(covered) / sizes.size();
        int32_t mx = sizes.empty() ? 0 : sizes.back();
        int32_t p99 = sizes.empty() ? 0 : sizes[static_cast<size_t>(0.99 * (sizes.size() - 1))];
        std::fprintf(cut, "%d,%lld,%zu,%lld,%d,%.2f,%d,%.4f\n", d, static_cast<long long>(valid), sizes.size(),
                     static_cast<long long>(covered), mx, mean, p99, total_active ? double(mx) / total_active : 0.0);

        if (d == snap_day / 15 * 15) {
            // Distribución de tamaños de componente (cuentas) en el corte.
            FILE* fc = open(dir, "componentes_dia" + std::to_string(d) + ".csv");
            std::fprintf(fc, "tam,frecuencia\n");
            for (size_t i = 0; i < sizes.size();) {
                size_t k = i;
                while (k < sizes.size() && sizes[k] == sizes[i]) ++k;
                std::fprintf(fc, "%d,%zu\n", sizes[i], k - i);
                i = k;
            }
            std::fclose(fc);
            // Grado de atributos vigentes por tipo.
            for (int32_t j = 0; j < nt; ++j) {
                FILE* fg = open(dir, "grados_" + P.types[j].name + ".csv");
                std::fprintf(fg, "grado,frecuencia\n");
                std::vector<int32_t> h;
                for (int32_t v = P.accounts; v < n; ++v)
                    if (kind[v] == j && deg[v] > 0) {
                        if (static_cast<size_t>(deg[v]) >= h.size()) h.resize(deg[v] + 1, 0);
                        ++h[deg[v]];
                    }
                for (size_t g = 1; g < h.size(); ++g) if (h[g]) std::fprintf(fg, "%zu,%d\n", g, h[g]);
                std::fclose(fg);
            }
            // Variables por cuenta (activas hasta el corte) para correlación.
            std::vector<int32_t> apps_t(static_cast<size_t>(P.accounts), 0), distinct(static_cast<size_t>(P.accounts), 0);
            std::vector<std::vector<Vertex>> seen(static_cast<size_t>(P.accounts));
            for (const E& e : edges) if (e.t <= t) {
                auto& s = seen[e.u];
                if (std::find(s.begin(), s.end(), e.v) == s.end()) s.push_back(e.v);
            }
            for (const E& e : edges) if (e.t <= t && kind[e.v] == 0) ++apps_t[e.u];  // una inserción de teléfono por solicitud
            FILE* fa = open(dir, "cuentas_dia" + std::to_string(d) + ".csv");
            std::fprintf(fa, "solicitudes,atributos_distintos,grado_vigente,grado_vecinos,tam_componente,anillo,marcada\n");
            for (int32_t a = 0; a < P.accounts; ++a) {
                if (!apps_t[a]) continue;
                int64_t nbdeg = 0;
                for (Vertex x : seen[a]) nbdeg += deg[x];
                std::fprintf(fa, "%d,%zu,%d,%lld,%d,%d,%d\n", apps_t[a], seen[a].size(), deg[a],
                             static_cast<long long>(nbdeg), acc_in[dsu.find(a)], ring[a], marked[a]);
            }
            std::fclose(fa);
        }
    }
    std::fclose(cut);
    std::fclose(res);
    std::printf("escrito en %s\n", dir.c_str());
    return 0;
}
