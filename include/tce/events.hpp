// Secuencia de eventos común a todas las estructuras, y su ejecución.
#pragma once
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

#include "tce/common.hpp"

namespace tce {

enum class Op : uint8_t { Advance, Insert, Mark, Connected, Risk };

// Advance: a = instante. Insert: (a, b) arista, t = expiración.
// Mark / Risk: a = vértice. Connected: (a, b).
struct Event {
    Op op;
    Vertex a = 0, b = 0;
    Time t = 0;
};

struct Workload {
    std::string name;
    std::vector<bool> is_account;  // tamaño = número de vértices
    std::vector<Event> events;
};

// Ejecuta un evento; acumula las respuestas en `checksum` para que el
// compilador no elimine consultas y para comparar estructuras entre sí.
template <class S>
inline void apply(S& s, const Event& e, uint64_t& checksum) {
    switch (e.op) {
        case Op::Advance: s.advance(e.t); break;
        case Op::Insert: s.insert(e.a, e.b, e.t); break;
        case Op::Mark: s.mark(e.a); break;
        case Op::Connected: checksum = checksum * 31 + (s.connected(e.a, e.b) ? 1 : 2); break;
        case Op::Risk: {
            Risk r = s.risk(e.a);
            checksum = checksum * 1000003 + static_cast<uint64_t>(r.accounts) * 7919 + static_cast<uint64_t>(r.marked);
            break;
        }
    }
}

// Formato de texto (una línea por evento):
//   V <n> <cadena de 0/1 por vértice: 1 = cuenta>   (primera línea)
//   A <t> | I <u> <v> <exp> | M <u> | C <u> <v> | R <u>
inline void save(const Workload& w, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) throw std::runtime_error("no se pudo escribir " + path);
    std::fprintf(f, "V %zu ", w.is_account.size());
    for (bool b : w.is_account) std::fputc(b ? '1' : '0', f);
    std::fputc('\n', f);
    for (const Event& e : w.events) {
        switch (e.op) {
            case Op::Advance: std::fprintf(f, "A %lld\n", static_cast<long long>(e.t)); break;
            case Op::Insert: std::fprintf(f, "I %d %d %lld\n", e.a, e.b, static_cast<long long>(e.t)); break;
            case Op::Mark: std::fprintf(f, "M %d\n", e.a); break;
            case Op::Connected: std::fprintf(f, "C %d %d\n", e.a, e.b); break;
            case Op::Risk: std::fprintf(f, "R %d\n", e.a); break;
        }
    }
    std::fclose(f);
}

inline Workload load(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) throw std::runtime_error("no se pudo leer " + path);
    Workload w;
    w.name = path;
    size_t n = 0;
    if (std::fscanf(f, " V %zu ", &n) != 1) throw std::runtime_error("cabecera inválida en " + path);
    w.is_account.resize(n);
    for (size_t i = 0; i < n; ++i) w.is_account[i] = std::fgetc(f) == '1';
    char c;
    long long x;
    Event e;
    while (std::fscanf(f, " %c", &c) == 1) {
        int ok = 1;
        switch (c) {
            case 'A': ok = std::fscanf(f, "%lld", &x) == 1; e = {Op::Advance, 0, 0, x}; break;
            case 'I': ok = std::fscanf(f, "%d %d %lld", &e.a, &e.b, &x) == 3; e.op = Op::Insert; e.t = x; break;
            case 'M': ok = std::fscanf(f, "%d", &e.a) == 1; e.op = Op::Mark; break;
            case 'C': ok = std::fscanf(f, "%d %d", &e.a, &e.b) == 2; e.op = Op::Connected; break;
            case 'R': ok = std::fscanf(f, "%d", &e.a) == 1; e.op = Op::Risk; break;
            default: ok = 0;
        }
        if (!ok) throw std::runtime_error(std::string("evento inválido en ") + path + ": " + c);
        w.events.push_back(e);
    }
    std::fclose(f);
    return w;
}

}  // namespace tce
