// Error de BIC bajo TTL heterogéneo (P1/H5). Ejecuta LCT (exacto) y BIC con
// un rango fijo sobre la misma carga y compara cada respuesta de CONECTADOS.
// FP: BIC dice conectados y no lo están (rango > TTL real: aristas vencidas
// siguen vivas). FN: BIC dice no conectados y sí lo están (rango < TTL real).
// Uso: bic_error range_days=K [clave=valor ...]   (fuerza time_quantum=86400)
// Salida CSV: rango,carga,consultas,positivos,fp,fn,tasa_fp,tasa_fn,precision,recall
// (la exactitud global engaña: casi todos los pares consultados son negativos)
#include <cstdio>
#include <string>

#include "tce/bic.hpp"
#include "tce/events.hpp"
#include "tce/lct_msf.hpp"
#include "tce/synth.hpp"

using namespace tce;

int main(int argc, char** argv) {
    SynthParams P;
    int range = 0;
    bool header = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("range_days=", 0) == 0) range = std::stoi(a.substr(11));
        else if (a == "--header") header = true;
        else P.set(a);
    }
    if (range <= 0) { std::fprintf(stderr, "uso: bic_error range_days=K [clave=valor ...]\n"); return 2; }
    P.time_quantum = 86400;
    if (header) std::printf("rango,carga,consultas,positivos,fp,fn,tasa_fp,tasa_fn,precision,recall\n");
    Workload w = generate(P);
    LctMsf exact(w.is_account);
    Bic bic(w.is_account, range);
    long long q = 0, pos = 0, fp = 0, fn = 0;
    for (const Event& e : w.events) {
        switch (e.op) {
            case Op::Advance: exact.advance(e.t); bic.advance(e.t); break;
            case Op::Insert: exact.insert(e.a, e.b, e.t); bic.insert(e.a, e.b, e.t); break;
            case Op::Mark: break;
            case Op::Risk: break;
            case Op::Connected: {
                bool x = exact.connected(e.a, e.b), y = bic.connected(e.a, e.b);
                ++q; pos += x; fp += (!x && y); fn += (x && !y);
                break;
            }
        }
    }
    long long neg = q - pos;
    std::printf("%d,\"%s\",%lld,%lld,%lld,%lld,%.6f,%.6f,%.4f,%.4f\n", range, w.name.c_str(), q, pos, fp, fn,
                neg ? double(fp) / neg : 0.0, pos ? double(fn) / pos : 0.0,
                (pos - fn + fp) ? double(pos - fn) / double(pos - fn + fp) : 1.0, pos ? double(pos - fn) / pos : 1.0);
    return 0;
}
