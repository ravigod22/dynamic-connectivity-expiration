// Driver de experimentos. Ejecuta una carga sobre una estructura y escribe una
// fila CSV con throughput, latencias por operación, memoria pico, tamaño de
// componente observado en RIESGO y un checksum de respuestas (dos estructuras
// exactas deben dar el mismo checksum sobre la misma carga).
//
// Uso:
//   bench <lct|poec|dtree|hdt|bic|oracle|none> [range_days=K] synth [clave=valor ...] [--latency] [--header]
//   bench <lct|poec|oracle> file <ruta> [--latency] [--header]
//
// Sin --latency se mide solo el tiempo total (throughput, sin sobrecosto de
// relojes por operación). Con --latency se cronometra cada operación.
#include <malloc.h>
#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "tce/bic.hpp"
#include "tce/dtree.hpp"
#include "tce/hdt.hpp"
#include "tce/events.hpp"
#include "tce/lct_msf.hpp"
#include "tce/oracle.hpp"
#include "tce/poec_exp.hpp"
#include "tce/synth.hpp"

using namespace tce;
using Clock = std::chrono::steady_clock;

namespace {

struct Stats {
    double seconds = 0;
    uint64_t checksum = 0;
    std::vector<uint32_t> lat[5];  // ns por tipo de operación
    std::vector<int64_t> comp;     // cuentas en la componente, por RIESGO
    double mem_mb = 0;             // RSS al final de la corrida menos RSS antes de construir la estructura
};

// RSS actual (no el pico): VmRSS de /proc/self/status, en MB.
double vm_rss_mb() {
    FILE* f = std::fopen("/proc/self/status", "r");
    if (!f) return 0;
    char line[256];
    double kb = 0;
    while (std::fgets(line, sizeof line, f))
        if (std::strncmp(line, "VmRSS:", 6) == 0) { kb = std::atof(line + 6); break; }
    std::fclose(f);
    return kb / 1024.0;
}

double pct(std::vector<uint32_t>& v, double p) {
    if (v.empty()) return 0;
    size_t k = static_cast<size_t>(p * static_cast<double>(v.size() - 1));
    std::nth_element(v.begin(), v.begin() + static_cast<long>(k), v.end());
    return v[k];
}
int64_t pct64(std::vector<int64_t>& v, double p) {
    if (v.empty()) return 0;
    size_t k = static_cast<size_t>(p * static_cast<double>(v.size() - 1));
    std::nth_element(v.begin(), v.begin() + static_cast<long>(k), v.end());
    return v[k];
}

template <class S>
Stats run(const Workload& w, bool latency) {
    Stats st;
    malloc_trim(0);  // devuelve al sistema la memoria liberada por el generador
    const double base = vm_rss_mb();
    S s(w.is_account);
    if (!latency) {
        auto t0 = Clock::now();
        for (const Event& e : w.events) apply(s, e, st.checksum);
        st.seconds = std::chrono::duration<double>(Clock::now() - t0).count();
        st.mem_mb = vm_rss_mb() - base;
        return st;
    }
    for (auto& l : st.lat) l.reserve(w.events.size() / 4);
    auto t0 = Clock::now();
    for (const Event& e : w.events) {
        auto a = Clock::now();
        if (e.op == Op::Risk) {
            Risk r = s.risk(e.a);
            st.checksum = st.checksum * 1000003 + static_cast<uint64_t>(r.accounts) * 7919 + static_cast<uint64_t>(r.marked);
            st.comp.push_back(r.accounts);
        } else {
            apply(s, e, st.checksum);
        }
        auto b = Clock::now();
        st.lat[static_cast<int>(e.op)].push_back(
            static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count()));
    }
    st.seconds = std::chrono::duration<double>(Clock::now() - t0).count();
    st.mem_mb = vm_rss_mb() - base;  // incluye los vectores de latencias
    return st;
}

// run<S> construye S(is_account); BIC necesita además su rango en días.
int g_bic_range = 1;
struct BicR : Bic {
    explicit BicR(const std::vector<bool>& a) : Bic(a, g_bic_range) {}
};

Stats run_bic(const Workload& w, bool latency, int range_days) {
    g_bic_range = range_days;
    return run<BicR>(w, latency);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "uso: bench <lct|poec|dtree|hdt|bic|oracle|none> synth [k=v ...] | file <ruta>  [--latency] [--header]\n");
        return 2;
    }
    std::string which = argv[1], src = argv[2];
    bool latency = false, header = false;
    SynthParams P;
    std::string path;
    int range_days = 0;  // solo BIC: rango de la ventana en días
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--latency") latency = true;
        else if (a == "--header") header = true;
        else if (a.rfind("range_days=", 0) == 0) range_days = std::stoi(a.substr(11));
        else if (src == "file" && path.empty()) path = a;
        else P.set(a);
    }
    auto g0 = Clock::now();
    Workload w = src == "file" ? load(path) : generate(P);
    double gen_s = std::chrono::duration<double>(Clock::now() - g0).count();

    Stats st;
    if (which == "lct") st = run<LctMsf>(w, latency);
    else if (which == "poec") st = run<PoecExp>(w, latency);
    else if (which == "oracle") st = run<Oracle>(w, latency);
    else if (which == "dtree") st = run<DTree>(w, latency);
    else if (which == "hdt") st = run<Hdt>(w, latency);
    else if (which == "bic") {
        if (range_days <= 0) { std::fprintf(stderr, "bic requiere range_days=K (y time_quantum=86400 en la carga)\n"); return 2; }
        st = run_bic(w, latency, range_days);
    }
    else if (which == "none") {}  // solo genera: memoria base de la carga
    else { std::fprintf(stderr, "estructura desconocida\n"); return 2; }

    rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    size_t nops = 0;
    for (const Event& e : w.events) nops += e.op != Op::Advance;

    if (header)
        std::printf("estructura,carga,vertices,eventos,ops,seg,mops_s,"
                    "ins_p50,ins_p95,ins_p99,con_p50,con_p95,con_p99,risk_p50,risk_p95,risk_p99,"
                    "comp_p50,comp_p99,comp_max,rss_mb,checksum,gen_seg,est_mb,"
                    "risk_p999,risk_max,ins_p999,ins_max,adv_p99,adv_max\n");
    std::printf("%s,\"%s\",%zu,%zu,%zu,%.4f,%.3f,", which.c_str(), w.name.c_str(), w.is_account.size(),
                w.events.size(), nops, st.seconds, nops / st.seconds / 1e6);
    for (int op : {1, 3, 4})
        std::printf("%.0f,%.0f,%.0f,", pct(st.lat[op], .5), pct(st.lat[op], .95), pct(st.lat[op], .99));
    int64_t cmax = st.comp.empty() ? 0 : *std::max_element(st.comp.begin(), st.comp.end());
    std::printf("%lld,%lld,%lld,", static_cast<long long>(pct64(st.comp, .5)),
                static_cast<long long>(pct64(st.comp, .99)), static_cast<long long>(cmax));
    std::printf("%.1f,%016llx,%.2f,%.1f,", ru.ru_maxrss / 1024.0, static_cast<unsigned long long>(st.checksum), gen_s, st.mem_mb);
    // Colas: p99.9 y máximo de RIESGO e INSERTAR; adv = un avance del reloj
    // (incluye todos los vencimientos del instante: borrados en D-Tree/HDT).
    auto mx = [](const std::vector<uint32_t>& v) { return v.empty() ? 0u : *std::max_element(v.begin(), v.end()); };
    std::printf("%.0f,%u,%.0f,%u,%.0f,%u\n", pct(st.lat[4], .999), mx(st.lat[4]), pct(st.lat[1], .999), mx(st.lat[1]),
                pct(st.lat[0], .99), mx(st.lat[0]));
    return 0;
}
