// Tipos comunes a todas las estructuras de la tesis.
#pragma once
#include <concepts>
#include <cstdint>
#include <limits>

namespace tce {

using Vertex = int32_t;
using Time = int64_t;

inline constexpr Time kInfTime = std::numeric_limits<Time>::max();

// Respuesta de RIESGO: número de cuentas y de cuentas marcadas en la
// componente vigente del vértice consultado.
struct Risk {
    int64_t accounts = 0;
    int64_t marked = 0;
    friend bool operator==(const Risk&, const Risk&) = default;
};

// Contrato que cumplen todas las estructuras (LCT, POEC-exp, oráculo, ...).
// Semántica: una arista con expiración `exp` está vigente en el instante
// `now` si y solo si exp > now. advance(t) mueve el reloj (no decreciente)
// y elimina todo lo que expira en t o antes.
template <class S>
concept Structure = requires(S s, Vertex u, Vertex v, Time t) {
    { s.advance(t) };
    { s.insert(u, v, t) };   // t = instante de expiración de la arista
    { s.mark(u) };
    { s.connected(u, v) } -> std::same_as<bool>;
    { s.risk(u) } -> std::same_as<Risk>;
};

}  // namespace tce
