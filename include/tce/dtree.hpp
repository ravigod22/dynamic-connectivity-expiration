// D-Tree (Chen, Lachish, Helmer y Böhlen, PVLDB 2022): conectividad totalmente dinámica
// con un árbol generador por componente, enraizado cerca de su centroide, y
// búsqueda de arista de reemplazo por BFS sobre el lado pequeño.
//
// Port a C++ de la versión Java del repositorio de BIC
// (github.com/chaozhang-cs/bic, baselines/dtree/DTreeUtils.java), que a su vez
// sigue el código Python de los autores y corrige un error de su consulta
// (doble re-enraizado que produce falsos negativos).
//
// Extensión de la tesis: junto con `size`, cada nodo mantiene en su subárbol
// el número de cuentas (acc) y de cuentas marcadas (mk), actualizados en los
// mismos puntos que `size`. RIESGO(u) = agregados de la raíz del árbol de u.
// Las expiraciones se convierten en borrados con ExpiryClock.
#pragma once
#include <algorithm>
#include <cassert>
#include <climits>
#include <vector>

#include "tce/common.hpp"
#include "tce/expiry.hpp"

namespace tce {

class DTree {
public:
    explicit DTree(const std::vector<bool>& is_account) : n_(static_cast<int32_t>(is_account.size())) {
        parent_.assign(n_, kNone);
        size_.assign(n_, 1);
        acc_.resize(n_);
        mk_.assign(n_, 0);
        own_acc_.resize(n_);
        own_mk_.assign(n_, 0);
        children_.resize(n_);
        nte_.resize(n_);
        for (int32_t v = 0; v < n_; ++v) acc_[v] = own_acc_[v] = is_account[v] ? 1 : 0;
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
        if (!own_acc_[u] || own_mk_[u]) return;  // solo cuentas, una vez
        own_mk_[u] = 1;
        for (Vertex c = u; c != kNone; c = parent_[c]) ++mk_[c];
    }

    bool connected(Vertex u, Vertex v) {
        if (u == v) return true;
        return query(u, v);
    }

    Risk risk(Vertex u) {
        Vertex r = u;
        while (parent_[r] != kNone) r = parent_[r];
        return Risk{acc_[r], mk_[r]};
    }

private:
    static constexpr Vertex kNone = -1;
    int32_t n_;
    Time now_ = std::numeric_limits<Time>::min();
    std::vector<Vertex> parent_;
    std::vector<int32_t> size_;
    std::vector<int64_t> acc_, mk_;          // agregados del subárbol
    std::vector<uint8_t> own_acc_, own_mk_;  // valores propios
    std::vector<std::vector<Vertex>> children_, nte_;
    ExpiryClock clock_;
    std::vector<Vertex> q_, nq_;

    static void erase_val(std::vector<Vertex>& v, Vertex x) {
        auto it = std::find(v.begin(), v.end(), x);
        assert(it != v.end());
        *it = v.back();
        v.pop_back();
    }
    static bool contains(const std::vector<Vertex>& v, Vertex x) {
        return std::find(v.begin(), v.end(), x) != v.end();
    }
    // Suma/resta los agregados del subárbol de `from` en `to`.
    void add_agg(Vertex to, Vertex from) { size_[to] += size_[from]; acc_[to] += acc_[from]; mk_[to] += mk_[from]; }
    void sub_agg(Vertex to, Vertex from) { size_[to] -= size_[from]; acc_[to] -= acc_[from]; mk_[to] -= mk_[from]; }

    std::pair<Vertex, int> find_root(Vertex x) const {
        int d = 0;
        while (parent_[x] != kNone) { x = parent_[x]; ++d; }
        return {x, d};
    }

    bool query(Vertex u, Vertex v) {
        Vertex du = kNone, dv = kNone;
        while (parent_[u] != kNone) { du = u; u = parent_[u]; }
        while (parent_[v] != kNone) { dv = v; v = parent_[v]; }
        bool ret = u == v;
        if (du != kNone && size_[du] > size_[u] / 2) reroot(du);
        if (dv != kNone && size_[dv] > size_[v] / 2) reroot(dv);
        return ret;
    }

    Vertex reroot(Vertex w) {
        if (parent_[w] == kNone) return w;
        Vertex ch = w, cur = parent_[w];
        parent_[w] = kNone;
        while (cur != kNone) {
            Vertex g = parent_[cur];
            parent_[cur] = ch;
            erase_val(children_[cur], ch);
            children_[ch].push_back(cur);
            ch = cur;
            cur = g;
        }
        // Recorre de la raíz vieja hacia w corrigiendo los agregados.
        while (parent_[ch] != kNone) {
            Vertex p = parent_[ch];
            sub_agg(ch, p);
            add_agg(p, ch);
            ch = p;
        }
        return w;
    }

    void link(Vertex u, Vertex ru, Vertex v) {
        parent_[v] = u;
        children_[u].push_back(v);
        Vertex new_root = kNone;
        const int32_t total = size_[ru] + size_[v];
        for (Vertex c = u; c != kNone; c = parent_[c]) {
            add_agg(c, v);
            if (size_[c] > total / 2 && new_root == kNone && parent_[c] != kNone) new_root = c;
        }
        if (new_root != kNone) reroot(new_root);
    }

    // v no es raíz; devuelve la raíz del árbol que queda sin v.
    Vertex unlink(Vertex v) {
        Vertex c = v;
        while (parent_[c] != kNone) {
            c = parent_[c];
            sub_agg(c, v);
        }
        erase_val(children_[parent_[v]], v);
        parent_[v] = kNone;
        return c;
    }

    void insert_te(Vertex u, Vertex v, Vertex ru, Vertex rv) {
        if (size_[rv] < size_[ru]) link(u, ru, reroot(v));
        else link(v, rv, reroot(u));
    }

    void insert_nte(Vertex r, Vertex u, int du, Vertex v, int dv) {
        if (contains(nte_[u], v) && contains(nte_[v], u)) return;
        if (std::abs(du - dv) < 2) {
            nte_[u].push_back(v);
            nte_[v].push_back(u);
            return;
        }
        Vertex h = du < dv ? v : u, l = du < dv ? u : v;
        int delta = std::abs(du - dv) - 2;
        Vertex c = h;
        for (int i = 1; i < delta; ++i) c = parent_[c];
        nte_[parent_[c]].push_back(c);
        nte_[c].push_back(parent_[c]);
        unlink(c);
        link(l, r, reroot(h));
    }

    void insert_edge(Vertex s, Vertex t) {
        auto [rs, ds] = find_root(s);
        auto [rt, dt] = find_root(t);
        if (rs != rt) insert_te(s, t, rs, rt);
        else if (!(parent_[s] == t || parent_[t] == s)) insert_nte(rs, s, ds, t, dt);
    }

    void delete_edge(Vertex s, Vertex t) {
        if (parent_[s] == t || parent_[t] == s) delete_te(s, t);
        else {
            erase_val(nte_[s], t);
            erase_val(nte_[t], s);
        }
    }

    void delete_te(Vertex u, Vertex v) {
        Vertex ch = parent_[u] == v ? u : v;
        Vertex root = unlink(ch);
        Vertex rs = size_[ch] < size_[root] ? ch : root;
        Vertex rl = rs == ch ? root : ch;
        // BFS sobre el árbol pequeño buscando la arista no del árbol que
        // llega más cerca de la raíz del árbol grande.
        Vertex new_root = kNone, nrs = kNone, nrl = kNone;
        const int32_t s = size_[rs];
        int best = INT_MAX;
        q_.clear();
        q_.push_back(rs);
        for (size_t i = 0; i < q_.size(); ++i) {
            Vertex x = q_[i];
            if (s > size_[x] && size_[x] > s / 2 && new_root == kNone) new_root = x;
            for (Vertex y : nte_[x]) {
                auto [ry, dy] = find_root(y);
                if (ry == rs) continue;
                if (dy < best) { best = dy; nrl = y; nrs = x; }
            }
            for (Vertex c : children_[x]) q_.push_back(c);
        }
        if (nrs == kNone) {
            if (new_root != kNone) reroot(new_root);
        } else {
            erase_val(nte_[nrs], nrl);
            erase_val(nte_[nrl], nrs);
            insert_te(nrs, nrl, rs, rl);
        }
    }
};

static_assert(Structure<DTree>);

}  // namespace tce
