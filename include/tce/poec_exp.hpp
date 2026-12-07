// POEC-exp: OEC-Forest de Song et al. (SIGMOD 2024, Algoritmos 4 y 5) con la
// fecha de expiración como etiqueta de cada arista.
//
// Invariantes del OEC-Forest:
//   - parent(v) ≺ v según un orden total aleatorio de los vértices (rank_),
//     por lo que v nunca es ancestro de un vértice con mejor rango;
//   - para todo par u, v: max sobre caminos del grafo de la mínima
//     expiración = mínima expiración del camino u..v en el bosque.
// Por eso u y v están conectados en `now` si el camino del bosque entre
// ellos solo tiene aristas con exp > now.
//
// Diferencias con el pseudocódigo publicado (documentadas en la tesis):
//   1. Raíz = NIL (no parent(v) = v), con tau = -inf. Una arista hacia NIL no
//      existe, por lo que propagar hacia NIL termina la actualización (con
//      parent(v)=v la línea 4 del Algoritmo 5 no termina).
//   2. Se corta en cuanto la etiqueta propagada ya expiró (t <= now): es la
//      optimización de ventana deslizante de la Sección 6 del artículo.
//   3. RIESGO no existe en el artículo. Se responde bajo demanda: subir hasta
//      el tope de la pieza vigente y recorrerla hacia abajo, O(|C|). Para eso
//      se mantienen listas intrusivas de hijos; las aristas expiradas
//      encontradas en el recorrido se desenganchan (v queda como raíz). Esto
//      no altera actualizaciones futuras: toda etiqueta nueva t > now >= tau,
//      así que una arista expirada siempre se reemplaza y su propagación se
//      corta por (2), igual que con parent = NIL.
#pragma once
#include <algorithm>
#include <numeric>
#include <random>
#include <vector>

#include "tce/common.hpp"

namespace tce {

class PoecExp {
public:
    explicit PoecExp(const std::vector<bool>& is_account, uint64_t seed = 12345)
        : n_(static_cast<int32_t>(is_account.size())),
          parent_(n_, kNil), tau_(n_, kNegInf), rank_(n_),
          first_child_(n_, kNil), next_(n_, kNil), prev_(n_, kNil),
          account_(is_account.begin(), is_account.end()), marked_(n_, 0) {
        // Orden total aleatorio, como en la implementación de los autores.
        std::vector<int32_t> perm(n_);
        std::iota(perm.begin(), perm.end(), 0);
        std::mt19937_64 rng(seed);
        std::shuffle(perm.begin(), perm.end(), rng);
        for (int32_t i = 0; i < n_; ++i) rank_[perm[i]] = i;
    }

    void advance(Time t) { now_ = t; }  // sin trabajo: las aristas expiran solas

    // Algoritmo 5, iterativo.
    void insert(Vertex u, Vertex v, Time t) {
        while (true) {
            if (t <= now_ || u == v) return;
            if (u == kNil || v == kNil) return;
            if (rank_[u] > rank_[v]) std::swap(u, v);  // v = peor rango: el más bajo del ciclo
            if (t >= tau_[v]) {
                // Caso izquierdo de la Fig. 5: (v, parent(v)) se reemplaza por
                // (v, u) y la arista vieja se propaga como (u, parent(v)).
                Vertex p = parent_[v];
                Time tp = tau_[v];
                set_parent(v, u, t);
                v = p;
                t = tp;
            } else {
                v = parent_[v];  // caso derecho: seguir subiendo desde v
            }
        }
    }

    void mark(Vertex u) {
        if (account_[u]) marked_[u] = 1;
    }

    // Algoritmo 4: sube siempre desde el vértice de peor rango hasta el LCA.
    bool connected(Vertex u, Vertex v) const {
        while (true) {
            if (u == v) return true;
            if (rank_[u] > rank_[v]) std::swap(u, v);
            if (parent_[v] == kNil || tau_[v] <= now_) return false;
            v = parent_[v];
        }
    }

    Risk risk(Vertex u) {
        Vertex top = u;
        while (parent_[top] != kNil && tau_[top] > now_) top = parent_[top];
        Risk r;
        stack_.clear();
        stack_.push_back(top);
        while (!stack_.empty()) {
            Vertex x = stack_.back();
            stack_.pop_back();
            r.accounts += account_[x];
            r.marked += marked_[x];
            for (Vertex c = first_child_[x]; c != kNil;) {
                Vertex nxt = next_[c];
                if (tau_[c] > now_) stack_.push_back(c);
                else set_parent(c, kNil, kNegInf);  // desenganche perezoso
                c = nxt;
            }
        }
        return r;
    }

    // Profundidad de v en el bosque (aristas vigentes o no); para análisis.
    int32_t depth(Vertex v) const {
        int32_t d = 0;
        while (parent_[v] != kNil) { v = parent_[v]; ++d; }
        return d;
    }

private:
    static constexpr Vertex kNil = -1;
    static constexpr Time kNegInf = std::numeric_limits<Time>::min();

    int32_t n_;
    Time now_ = kNegInf;
    std::vector<Vertex> parent_;
    std::vector<Time> tau_;  // expiración de la arista (v, parent(v))
    std::vector<int32_t> rank_;
    std::vector<Vertex> first_child_, next_, prev_;
    std::vector<uint8_t> account_, marked_;
    std::vector<Vertex> stack_;

    void set_parent(Vertex v, Vertex p, Time t) {
        Vertex old = parent_[v];
        if (old != p) {
            if (old != kNil) {  // desenlazar de la lista de hijos de old
                if (prev_[v] != kNil) next_[prev_[v]] = next_[v];
                else first_child_[old] = next_[v];
                if (next_[v] != kNil) prev_[next_[v]] = prev_[v];
            }
            prev_[v] = kNil;
            next_[v] = kNil;
            if (p != kNil) {
                next_[v] = first_child_[p];
                if (first_child_[p] != kNil) prev_[first_child_[p]] = v;
                first_child_[p] = v;
            }
            parent_[v] = p;
        }
        tau_[v] = t;
    }
};

static_assert(Structure<PoecExp>);

}  // namespace tce
