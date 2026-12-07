// Link-Cut Tree que mantiene el bosque generador máximo según la fecha de
// expiración (MSF por expiración), con agregados en subárboles virtuales
// para responder RIESGO (cuentas y cuentas marcadas de la componente).
//
// Idea: si toda arista no del bosque expira antes o al mismo tiempo que
// cada arista del bosque en su ciclo, la expiración de una arista del bosque
// nunca tiene reemplazo vigente; basta con cortarla. Al insertar (u,v,e):
//   - si u y v están desconectados, se enlaza;
//   - si no, se busca la arista de menor expiración en el camino u..v; si
//     expira antes que e, se reemplaza; si no, la nueva se descarta (nunca
//     será necesaria: el camino sobrevive mientras ella esté vigente).
//
// Representación: cada arista del bosque es un nodo del LCT con valor = exp;
// los vértices tienen valor +inf. Índice 0 = nulo.
#pragma once
#include <algorithm>
#include <cassert>
#include <queue>
#include <vector>

#include "tce/common.hpp"

namespace tce {

class LctMsf {
public:
    // is_account[v] = true si v es una cuenta (cuenta para RIESGO);
    // los atributos (teléfono, dispositivo, ...) usan false.
    explicit LctMsf(const std::vector<bool>& is_account) : n_(static_cast<int32_t>(is_account.size())) {
        const size_t cap = static_cast<size_t>(n_) + 1;
        resize(cap + n_);  // reserva inicial para ~n aristas del bosque
        for (int32_t v = 0; v < n_; ++v) {
            int32_t x = v + 1;
            val_[x] = kInfTime;
            own_[x] = Agg{is_account[v] ? 1 : 0, 0};
            pull(x);
        }
        next_free_ = static_cast<int32_t>(cap);
    }

    void advance(Time t) {
        assert(t >= now_);
        now_ = t;
        while (!heap_.empty() && heap_.top().exp <= t) {
            HeapItem it = heap_.top();
            heap_.pop();
            if (gen_[it.node] != it.gen) continue;  // ya fue reemplazada
            remove_tree_edge(it.node);
        }
    }

    // 2 access por inserción (antes ~6-10): make_root(a) + access(b), y la
    // prueba de conectividad, el mínimo del camino, el corte y el enlace
    // reutilizan el mismo árbol auxiliar (idea tomada del OMST LC-Tree de
    // Zhang et al., github.com/chaozhang-cs/lswc, adaptada a nodos-arista).
    void insert(Vertex u, Vertex v, Time exp) {
        if (exp <= now_ || u == v) return;
        int32_t a = u + 1, b = v + 1;
        make_root(a);
        access(b);
        splay(b);
        splay(a);  // si están conectados, b queda debajo de a
        if (p_[b]) {
            // El árbol auxiliar de a es exactamente el camino a..b.
            int32_t m = mn_[a];
            if (val_[m] >= exp) return;  // la nueva expira primero: descartar
            detach_path_edge(m);         // parte el camino en a..eu | ev..b
            splay(a);
            splay(b);
        }
        // a: raíz representada y raíz splay de su árbol (l_[a] == 0);
        // b: raíz splay del árbol auxiliar raíz de su árbol.
        int32_t e = new_edge_node(a, b, exp);
        r_[e] = a;  // e pasa a ser la nueva raíz representada, sobre a
        p_[a] = e;
        pull(e);
        p_[e] = b;  // e cuelga de b como hijo virtual
        virt_[b] += sum_[e];
        pull(b);
        heap_.push({exp, e, gen_[e]});
    }

    void mark(Vertex u) {
        int32_t x = u + 1;
        access(x);
        splay(x);
        if (own_[x].marked || !own_[x].acc) return;  // solo se marcan cuentas
        own_[x].marked = 1;
        pull(x);
    }

    bool connected(Vertex u, Vertex v) {
        if (u == v) return true;
        // Tras access(x)+splay(x), x no tiene padre; access(y)+splay(y) en
        // el mismo árbol lo deja debajo de y. En otro árbol, x no se toca.
        int32_t x = u + 1, y = v + 1;
        access(x);
        splay(x);
        access(y);
        splay(y);
        return p_[x] != 0;
    }

    Risk risk(Vertex u) {
        int32_t x = u + 1;
        access(x);
        splay(x);  // x es raíz del árbol auxiliar raíz: sum = toda la componente
        return Risk{sum_[x].acc, sum_[x].marked};
    }

    Time now() const { return now_; }
    size_t tree_edges() const { return live_edges_; }

private:
    struct Agg {
        int64_t acc = 0, marked = 0;
        Agg& operator+=(const Agg& o) { acc += o.acc; marked += o.marked; return *this; }
        Agg& operator-=(const Agg& o) { acc -= o.acc; marked -= o.marked; return *this; }
    };
    struct HeapItem {
        Time exp;
        int32_t node;
        uint32_t gen;
        bool operator>(const HeapItem& o) const { return exp > o.exp; }
    };

    int32_t n_;
    Time now_ = std::numeric_limits<Time>::min();
    std::vector<int32_t> l_, r_, p_, mn_, eu_, ev_;
    std::vector<uint8_t> rev_;
    std::vector<Time> val_;
    std::vector<Agg> own_, virt_, sum_;
    std::vector<uint32_t> gen_;
    std::vector<int32_t> free_;
    int32_t next_free_ = 0;
    size_t live_edges_ = 0;
    std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<>> heap_;

    void resize(size_t m) {
        l_.resize(m); r_.resize(m); p_.resize(m); mn_.resize(m);
        eu_.resize(m); ev_.resize(m); rev_.resize(m); val_.resize(m);
        own_.resize(m); virt_.resize(m); sum_.resize(m); gen_.resize(m);
    }

    int32_t new_edge_node(int32_t a, int32_t b, Time exp) {
        int32_t e;
        if (!free_.empty()) {
            e = free_.back();
            free_.pop_back();
        } else {
            e = next_free_++;
            if (static_cast<size_t>(e) >= val_.size()) resize(val_.size() * 2);
        }
        l_[e] = r_[e] = p_[e] = 0;
        rev_[e] = 0;
        val_[e] = exp;
        own_[e] = virt_[e] = Agg{};
        eu_[e] = a;
        ev_[e] = b;
        pull(e);
        ++live_edges_;
        return e;
    }

    void remove_tree_edge(int32_t e) {
        make_root(eu_[e]);
        access(ev_[e]);  // árbol auxiliar raíz = camino eu, e, ev
        detach_path_edge(e);
    }

    // Precondición: e está en el árbol auxiliar raíz y ese árbol contiene a
    // sus dos vecinos (un nodo-arista tiene grado 2, así que virt_[e] = 0).
    void detach_path_edge(int32_t e) {
        splay(e);
        assert(virt_[e].acc == 0 && virt_[e].marked == 0 && l_[e] && r_[e]);
        p_[l_[e]] = 0;
        p_[r_[e]] = 0;
        l_[e] = r_[e] = 0;
        ++gen_[e];  // invalida su entrada en el heap
        free_.push_back(e);
        --live_edges_;
    }

    // ---- splay ----
    bool is_root(int32_t x) const {
        int32_t q = p_[x];
        return q == 0 || (l_[q] != x && r_[q] != x);
    }
    void pull(int32_t x) {
        int32_t m = x;
        if (l_[x] && val_[mn_[l_[x]]] < val_[m]) m = mn_[l_[x]];
        if (r_[x] && val_[mn_[r_[x]]] < val_[m]) m = mn_[r_[x]];
        mn_[x] = m;
        Agg s = own_[x];
        s += virt_[x];
        if (l_[x]) s += sum_[l_[x]];
        if (r_[x]) s += sum_[r_[x]];
        sum_[x] = s;
    }
    void flip(int32_t x) {
        std::swap(l_[x], r_[x]);
        rev_[x] ^= 1;
    }
    void push(int32_t x) {
        if (rev_[x]) {
            if (l_[x]) flip(l_[x]);
            if (r_[x]) flip(r_[x]);
            rev_[x] = 0;
        }
    }
    void rotate(int32_t x) {
        int32_t y = p_[x], z = p_[y];
        bool y_root = is_root(y);
        if (l_[y] == x) {
            l_[y] = r_[x];
            if (r_[x]) p_[r_[x]] = y;
            r_[x] = y;
        } else {
            r_[y] = l_[x];
            if (l_[x]) p_[l_[x]] = y;
            l_[x] = y;
        }
        p_[y] = x;
        p_[x] = z;
        if (!y_root) (l_[z] == y ? l_[z] : r_[z]) = x;
        pull(y);
        pull(x);
    }
    std::vector<int32_t> stk_;
    void splay(int32_t x) {
        stk_.clear();
        for (int32_t y = x;; y = p_[y]) {
            stk_.push_back(y);
            if (is_root(y)) break;
        }
        for (auto it = stk_.rbegin(); it != stk_.rend(); ++it) push(*it);
        while (!is_root(x)) {
            int32_t y = p_[x];
            if (!is_root(y)) {
                int32_t z = p_[y];
                rotate((l_[y] == x) == (l_[z] == y) ? y : x);
            }
            rotate(x);
        }
    }

    // ---- link-cut ----
    void access(int32_t x) {
        for (int32_t y = 0; x; y = x, x = p_[x]) {
            splay(x);
            if (r_[x]) virt_[x] += sum_[r_[x]];
            if (y) virt_[x] -= sum_[y];
            r_[x] = y;
            pull(x);
        }
    }
    void make_root(int32_t x) {
        access(x);
        splay(x);
        flip(x);
    }
};

static_assert(Structure<LctMsf>);

}  // namespace tce
