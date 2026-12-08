// HDT (Holm, de Lichtenberg y Thorup, J. ACM 2001): conectividad totalmente
// dinámica en O(log^2 n) amortizado por actualización.
//
// Implementación propia (no es port de la versión Java del repositorio de
// BIC, que recorre todos los vecinos del lado pequeño sin banderas y por
// tanto no tiene la garantía polilogarítmica):
//   - nivel l(e) por arista; F_i = bosque generador de las aristas de nivel
//     >= i, representado con Euler tour trees (ETT) sobre árboles splay;
//   - cada nodo del ETT guarda dos banderas propias y su OR en el subárbol:
//     T = "nodo-arista de una arista del árbol de nivel exactamente i",
//     N = "vértice con aristas no del árbol de nivel i"; así se encuentran
//     las aristas a subir de nivel sin recorrer todo el árbol pequeño.
// Extensión de la tesis: los nodos-vértice de F_0 llevan cuenta (acc) y
// marca (mk), y cada nodo suma su subárbol splay: RIESGO(u) = suma de la
// raíz splay del ETT de u en F_0. Expiraciones -> borrados con ExpiryClock.
#pragma once
#include <cassert>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "tce/common.hpp"
#include "tce/expiry.hpp"

namespace tce {

class Hdt {
public:
    explicit Hdt(const std::vector<bool>& is_account) : n_(static_cast<int32_t>(is_account.size())) {
        L_ = 1;
        while ((1LL << L_) < n_) ++L_;
        ++L_;  // niveles 0..L_-1 con L_-1 >= log2 n
        own_acc_.resize(n_);
        own_mk_.assign(n_, 0);
        for (int32_t v = 0; v < n_; ++v) own_acc_[v] = is_account[v] ? 1 : 0;
        vnode_.assign(static_cast<size_t>(L_), std::vector<int32_t>(n_, 0));
        edge_node_.resize(L_);
        new_node();  // índice 0 = nulo
        for (int32_t v = 0; v < n_; ++v) vertex_node(0, v);
    }

    void advance(Time t) {
        now_ = t;
        clock_.expire(t, [this](Vertex u, Vertex v) { delete_edge(u, v); });
    }

    void insert(Vertex u, Vertex v, Time exp) {
        if (exp <= now_ || u == v) return;
        if (clock_.add(u, v, exp)) insert_edge(u, v);
    }

    void mark(Vertex u) {
        if (!own_acc_[u] || own_mk_[u]) return;
        own_mk_[u] = 1;
        int32_t x = vnode_[0][u];
        splay(x);
        N[x].mk += 1;
        pull(x);
    }

    bool connected(Vertex u, Vertex v) {
        if (u == v) return true;
        return same_tree(vnode_[0][u], vnode_[0][v]);
    }

    Risk risk(Vertex u) {
        int32_t x = vnode_[0][u];
        splay(x);
        return Risk{N[x].sacc, N[x].smk};
    }

private:
    struct Node {
        int32_t ch[2] = {0, 0}, p = 0;
        int32_t cnt = 0;  // nodos en el subárbol splay (posición en el tour)
        int32_t sz = 0;   // nodos-vértice en el subárbol (tamaño del árbol)
        int64_t acc = 0, mk = 0, sacc = 0, smk = 0;
        uint8_t own = 0, agg = 0;  // bit 0 = T, bit 1 = N
        Vertex v = -1;             // vértice (nodo-vértice) o -1 (nodo-arista)
        Vertex a = -1, b = -1;     // nodo-arista: dirección a -> b
    };
    struct EdgeInfo {
        int8_t level;
        bool tree;
    };
    static constexpr uint8_t kT = 1, kN = 2;

    int32_t n_, L_;
    Time now_ = std::numeric_limits<Time>::min();
    std::vector<uint8_t> own_acc_, own_mk_;
    std::vector<Node> N;
    std::vector<int32_t> free_;
    std::vector<std::vector<int32_t>> vnode_;                        // [nivel][vértice]
    std::vector<std::unordered_map<uint64_t, int32_t>> edge_node_;   // [nivel][a<<32|b]
    std::unordered_map<uint64_t, EdgeInfo> info_;                    // arista no dirigida
    std::unordered_map<uint64_t, std::unordered_set<Vertex>> nt_;    // (nivel, vértice) -> vecinos no del árbol
    ExpiryClock clock_;
    std::vector<int32_t> stk_, found_;

    static uint64_t ukey(Vertex u, Vertex v) {
        if (u > v) std::swap(u, v);
        return (uint64_t(uint32_t(u)) << 32) | uint32_t(v);
    }
    static uint64_t dkey(Vertex a, Vertex b) { return (uint64_t(uint32_t(a)) << 32) | uint32_t(b); }
    static uint64_t lvkey(int l, Vertex v) { return (uint64_t(uint32_t(l)) << 32) | uint32_t(v); }

    // ---------------- árbol splay (secuencia del Euler tour) ----------------
    int32_t new_node() {
        int32_t x;
        if (!free_.empty()) { x = free_.back(); free_.pop_back(); N[x] = Node{}; }
        else { x = static_cast<int32_t>(N.size()); N.emplace_back(); }
        return x;
    }
    void pull(int32_t x) {
        Node& t = N[x];
        const Node &l = N[t.ch[0]], &r = N[t.ch[1]];
        t.cnt = l.cnt + r.cnt + 1;
        t.sz = l.sz + r.sz + (t.v >= 0);
        t.sacc = l.sacc + r.sacc + t.acc;
        t.smk = l.smk + r.smk + t.mk;
        t.agg = l.agg | r.agg | t.own;
    }
    bool is_right(int32_t x) const { return N[N[x].p].ch[1] == x; }
    void rotate(int32_t x) {
        int32_t y = N[x].p, z = N[y].p;
        bool d = is_right(x);
        int32_t b = N[x].ch[!d];
        if (z) N[z].ch[is_right(y)] = x;
        N[x].p = z;
        N[x].ch[!d] = y; N[y].p = x;
        N[y].ch[d] = b; if (b) N[b].p = y;
        pull(y);
        pull(x);
    }
    void splay(int32_t x) {
        while (N[x].p) {
            int32_t y = N[x].p;
            if (N[y].p) rotate(is_right(x) == is_right(y) ? y : x);
            rotate(x);
        }
    }
    int32_t join(int32_t a, int32_t b) {  // raíces splay
        if (!a) return b;
        if (!b) return a;
        while (N[a].ch[1]) a = N[a].ch[1];
        splay(a);
        N[a].ch[1] = b; N[b].p = a;
        pull(a);
        return a;
    }
    int32_t cut_left(int32_t x) {  // separa lo anterior a x; devuelve esa raíz
        splay(x);
        int32_t l = N[x].ch[0];
        if (l) { N[l].p = 0; N[x].ch[0] = 0; pull(x); }
        return l;
    }
    int32_t cut_right(int32_t x) {
        splay(x);
        int32_t r = N[x].ch[1];
        if (r) { N[r].p = 0; N[x].ch[1] = 0; pull(x); }
        return r;
    }
    int32_t position(int32_t x) { splay(x); return N[N[x].ch[0]].cnt; }
    bool same_tree(int32_t x, int32_t y) {
        if (x == y) return true;
        splay(x);
        splay(y);
        return N[x].p != 0;
    }
    int32_t root_of(int32_t x) { splay(x); return x; }

    // ---------------- Euler tour trees por nivel ----------------
    int32_t vertex_node(int l, Vertex v) {
        int32_t& x = vnode_[l][v];
        if (!x) {
            int32_t y = new_node();  // puede reubicar N, no vnode_
            N[y].v = v;
            if (l == 0) { N[y].acc = own_acc_[v]; N[y].mk = own_mk_[v]; }
            auto it = nt_.find(lvkey(l, v));
            if (it != nt_.end() && !it->second.empty()) N[y].own |= kN;
            pull(y);
            vnode_[l][v] = y;
            return y;
        }
        return x;
    }
    void reroot(int32_t x) {
        int32_t l = cut_left(x);
        join(x, l);
    }
    // Enlaza u y v en F_l (deben estar en árboles distintos).
    void ett_link(int l, Vertex u, Vertex v, bool tree_flag) {
        int32_t xu = vertex_node(l, u), xv = vertex_node(l, v);
        reroot(xu);
        reroot(xv);
        int32_t e1 = new_node(), e2 = new_node();
        N[e1].a = u; N[e1].b = v; N[e2].a = v; N[e2].b = u;
        if (tree_flag) N[u < v ? e1 : e2].own |= kT;  // una sola copia marcada
        pull(e1); pull(e2);
        edge_node_[l][dkey(u, v)] = e1;
        edge_node_[l][dkey(v, u)] = e2;
        splay(xu);
        splay(xv);
        join(join(join(xu, e1), xv), e2);
    }
    // Corta (u, v) en F_l; devuelve las raíces splay de los dos árboles.
    std::pair<int32_t, int32_t> ett_cut(int l, Vertex u, Vertex v) {
        auto& m = edge_node_[l];
        auto i1 = m.find(dkey(u, v)), i2 = m.find(dkey(v, u));
        int32_t e1 = i1->second, e2 = i2->second;
        m.erase(i1);
        m.erase(i2);
        if (position(e1) > position(e2)) std::swap(e1, e2);
        int32_t a = cut_left(e1);
        int32_t c = cut_right(e2);
        // queda e1 ... e2
        cut_right(e1);             // queda B e2
        int32_t b = cut_left(e2);  // b = B
        free_.push_back(e1);
        free_.push_back(e2);
        return {join(a, c), b};
    }
    void set_own(int32_t x, uint8_t bit, bool on) {
        splay(x);
        if (on) N[x].own |= bit; else N[x].own &= static_cast<uint8_t>(~bit);
        pull(x);
    }
    // Junta los nodos con la bandera `bit` en el árbol splay de raíz r.
    void collect(int32_t r, uint8_t bit) {
        found_.clear();
        if (!r || !(N[r].agg & bit)) return;
        stk_.assign(1, r);
        while (!stk_.empty()) {
            int32_t x = stk_.back();
            stk_.pop_back();
            if (N[x].own & bit) found_.push_back(x);
            for (int32_t c : N[x].ch) if (c && (N[c].agg & bit)) stk_.push_back(c);
        }
    }

    // ---------------- aristas no del árbol ----------------
    void nt_add(int l, Vertex u, Vertex v) {
        for (int k = 0; k < 2; ++k) {
            auto& s = nt_[lvkey(l, u)];
            s.insert(v);
            if (s.size() == 1 && vnode_[l][u]) set_own(vnode_[l][u], kN, true);
            std::swap(u, v);
        }
    }
    void nt_remove(int l, Vertex u, Vertex v) {
        for (int k = 0; k < 2; ++k) {
            auto it = nt_.find(lvkey(l, u));
            it->second.erase(v);
            if (it->second.empty()) {
                nt_.erase(it);
                if (vnode_[l][u]) set_own(vnode_[l][u], kN, false);
            }
            std::swap(u, v);
        }
    }

    // ---------------- HDT ----------------
    void insert_edge(Vertex u, Vertex v) {
        uint64_t k = ukey(u, v);
        if (same_tree(vnode_[0][u], vnode_[0][v])) {
            info_[k] = {0, false};
            nt_add(0, u, v);
        } else {
            info_[k] = {0, true};
            ett_link(0, u, v, true);
        }
    }

    void delete_edge(Vertex u, Vertex v) {
        auto it = info_.find(ukey(u, v));
        assert(it != info_.end());
        EdgeInfo e = it->second;
        info_.erase(it);
        if (!e.tree) { nt_remove(e.level, u, v); return; }
        for (int i = e.level; i >= 0; --i) ett_cut(i, u, v);
        for (int i = e.level; i >= 0; --i)
            if (replace(i, u, v)) return;
    }

    // Busca reemplazo en el nivel i tras cortar (u, v). true si lo encontró.
    bool replace(int i, Vertex u, Vertex v) {
        int32_t ru = root_of(vertex_node(i, u)), rv = root_of(vertex_node(i, v));
        int32_t small = N[ru].sz <= N[rv].sz ? ru : rv;
        // 1) Sube a i+1 las aristas del árbol de nivel i del lado pequeño.
        collect(small, kT);
        std::vector<int32_t> tree_edges(found_);
        for (int32_t x : tree_edges) {
            Vertex a = N[x].a, b = N[x].b;
            set_own(x, kT, false);
            info_[ukey(a, b)].level = static_cast<int8_t>(i + 1);
            assert(i + 1 < L_);
            ett_link(i + 1, a, b, true);
        }
        // 2) Recorre las aristas no del árbol de nivel i del lado pequeño.
        int32_t sroot = root_of(small);
        collect(sroot, kN);
        std::vector<int32_t> verts(found_);
        for (int32_t x : verts) {
            Vertex a = N[x].v;
            for (;;) {
                auto it = nt_.find(lvkey(i, a));
                if (it == nt_.end() || it->second.empty()) break;
                Vertex b = *it->second.begin();
                if (same_tree(x, vertex_node(i, b))) {  // ambos extremos en el lado pequeño
                    nt_remove(i, a, b);
                    info_[ukey(a, b)].level = static_cast<int8_t>(i + 1);
                    assert(i + 1 < L_);
                    nt_add(i + 1, a, b);
                } else {  // reemplazo: pasa a ser arista del árbol de nivel i
                    nt_remove(i, a, b);
                    info_[ukey(a, b)] = {static_cast<int8_t>(i), true};
                    for (int j = i; j >= 0; --j) ett_link(j, a, b, j == i);
                    return true;
                }
            }
        }
        return false;
    }
};

static_assert(Structure<Hdt>);

}  // namespace tce
