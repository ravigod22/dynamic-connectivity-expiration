// BIC (Bidirectional Incremental Computation; Zhang, Bonifati y Özsu, VLDB
// 2024): conectividad en ventana deslizante de tamaño fijo.
//
// Port a C++ del código Java de los autores (github.com/chaozhang-cs/bic,
// paquete ca.uw.dsg.swc.bic): BackwardBuffer (union-find con aristas
// etiquetadas por índice, calculado hacia atrás sobre el chunk anterior),
// ForwardBuffer (union-find incremental sobre el chunk actual) y
// BridgingViewStore (grafo bipartito de raíces con intervalos, consultado con
// BFS bidireccional). Se usa la ruta de consulta arbitraria (source, target)
// del código original, porque aquí las consultas no se conocen de antemano.
//
// Adaptador temporal: el tiempo está cuantizado en días (time_quantum del
// generador), slide = 1 día y rango = k días. En el día D la ventana es
// [D-k+1, D]; con TTL uniforme de k días coincide con el grafo vigente. Con
// TTL heterogéneo, BIC usa un único k (máximo o mínimo) y se equivoca; ese
// error es lo que mide la pregunta P1. BIC solo responde CONECTADOS: risk()
// devuelve {-1, -1}.
#pragma once
#include <algorithm>
#include <cassert>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "tce/common.hpp"

namespace tce {

class Bic {
public:
    Bic(const std::vector<bool>& is_account, int32_t range_days, Time day = 86400)
        : n_(static_cast<int32_t>(is_account.size())), k_(range_days), day_(day) {
        assert(k_ >= 1);
        f_parent_.assign(n_, kEmpty);
        f_size_.assign(n_, 1);
        f_stamp_.assign(n_, 0);
        b_parent_.assign(n_, kEmpty);
        b_size_.assign(n_, 1);
        b_edge_label_.assign(n_, kDefault);
        b_vertex_label_.assign(n_, kDefault);
        b_start_.assign(n_, kDefault);
        b_end_.assign(n_, kDefault);
        b_has_interval_.assign(n_, 0);
        b_stamp_.assign(n_, 0);
        cur_.resize(k_);
        prev_.resize(k_);
    }

    void advance(Time t) {
        now_ = t;
        roll_to(day_of(t));
    }

    void insert(Vertex u, Vertex v, Time exp) {
        (void)exp;  // BIC ignora la expiración: la ventana es fija
        if (u == v) return;
        int64_t d = day_of(now_);
        roll_to(d);
        cur_[static_cast<size_t>(d - chunk_ * k_)].push_back({u, v});
        // ForwardBuffer::insertEdgeAndGetRoots
        Vertex ru = f_find(f_node(u)), rv = f_find(f_node(v));
        Vertex root, child = kEmpty;
        if (ru != rv) {
            root = f_union(ru, rv);
            child = root == ru ? rv : ru;
        } else {
            root = ru;
        }
        int idx = index_of(d);
        if (idx == 0 || !has_b_) return;
        if (child != kEmpty) update_forward_v(child, root);
        insert_bg_edge_with_inter_vertex(u, root, idx);
        insert_bg_edge_with_inter_vertex(v, root, idx);
    }

    void mark(Vertex) {}

    bool connected(Vertex s, Vertex t) {
        if (s == t) return true;
        int64_t d = day_of(now_);
        roll_to(d);
        int idx = index_of(d);
        // ForwardBuffer::intraConnected(source, target, rootsInF)
        Vertex fs = f_present(s) ? f_find(s) : kEmpty;
        Vertex ft = f_present(t) ? f_find(t) : kEmpty;
        if (fs != kEmpty && fs == ft) return true;
        if (idx == 0 || !has_b_) return false;  // ventana = chunk actual completo
        // BackwardBuffer::intraConnected(source, target, index, rootsInB)
        Vertex bs = (b_present(s) && idx <= b_vertex_label_[s]) ? b_find(s, idx) : kEmpty;
        Vertex bt = (b_present(t) && idx <= b_vertex_label_[t]) ? b_find(t, idx) : kEmpty;
        if (bs != kEmpty && bs == bt) return true;
        int empty = (fs == kEmpty) + (ft == kEmpty) + (bs == kEmpty) + (bt == kEmpty);
        if (empty >= 3) return false;
        if ((fs == kEmpty && bs == kEmpty) || (ft == kEmpty && bt == kEmpty)) return false;
        return bridge_query(bs, fs, bt, ft, idx);
    }

    Risk risk(Vertex) { return Risk{-1, -1}; }

private:
    static constexpr Vertex kEmpty = -1;
    static constexpr int kDefault = -1;
    struct E { Vertex u, v; };

    int32_t n_, k_;
    Time day_;
    Time now_ = 0;
    int64_t chunk_ = 0;        // índice del chunk actual (días [chunk*k, chunk*k+k-1])
    bool has_b_ = false;       // existe un chunk anterior con backward buffer
    std::vector<std::vector<E>> cur_, prev_;

    // ForwardBuffer (union-find con tamaño y compresión como en el original).
    std::vector<Vertex> f_parent_;
    std::vector<int32_t> f_size_;
    std::vector<uint32_t> f_stamp_;
    uint32_t f_epoch_ = 1;
    std::vector<Vertex> path_;

    // BackwardBuffer (árbol aumentado: etiqueta de arista, etiqueta de vértice, intervalo).
    std::vector<Vertex> b_parent_;
    std::vector<int32_t> b_size_, b_edge_label_, b_vertex_label_, b_start_, b_end_;
    std::vector<uint8_t> b_has_interval_;
    std::vector<uint32_t> b_stamp_;
    uint32_t b_epoch_ = 1;

    // BridgingViewStore: f2b[vf][vb] y b2f[vb][vf] comparten el mismo intervalo.
    struct BEdge { std::vector<uint8_t> iv; };
    std::unordered_map<Vertex, std::unordered_map<Vertex, BEdge*>> f2b_, b2f_;
    std::vector<BEdge*> pool_;

    int64_t day_of(Time t) const { return t >= 0 ? t / day_ : -((-t + day_ - 1) / day_); }
    int index_of(int64_t d) const { return static_cast<int>((d - chunk_ * k_ + 1) % k_); }

    // Cambia de chunk: el chunk actual pasa a ser el anterior y se calcula su
    // backward buffer; si se saltó más de un chunk, el anterior está vacío.
    void roll_to(int64_t d) {
        int64_t c = d >= 0 ? d / k_ : -((-d + k_ - 1) / k_);
        if (c <= chunk_) return;
        if (c == chunk_ + 1) {
            std::swap(prev_, cur_);
        } else {
            for (auto& el : prev_) el.clear();
        }
        for (auto& el : cur_) el.clear();
        chunk_ = c;
        ++f_epoch_;
        clear_bridge();
        compute_backward();
    }

    // ---- ForwardBuffer ----
    bool f_present(Vertex v) const { return f_stamp_[v] == f_epoch_; }
    Vertex f_node(Vertex v) {
        if (!f_present(v)) { f_stamp_[v] = f_epoch_; f_parent_[v] = kEmpty; f_size_[v] = 1; }
        return v;
    }
    Vertex f_find(Vertex x) {
        if (f_parent_[x] == kEmpty) return x;
        Vertex p = f_parent_[x];
        if (f_parent_[p] == kEmpty) return p;
        path_.clear();
        path_.push_back(x);
        path_.push_back(p);
        Vertex t = f_parent_[p];
        while (f_parent_[t] != kEmpty) { path_.push_back(t); t = f_parent_[t]; }
        Vertex root = t;
        path_.pop_back();  // el hijo directo de la raíz no cambia
        for (Vertex y : path_) {
            f_size_[f_parent_[y]] -= f_size_[y];
            f_parent_[y] = root;
        }
        return root;
    }
    Vertex f_union(Vertex a, Vertex b) {
        if (f_size_[a] < f_size_[b]) { f_parent_[a] = b; f_size_[b] += f_size_[a]; return b; }
        f_parent_[b] = a; f_size_[a] += f_size_[b]; return a;
    }

    // ---- BackwardBuffer ----
    bool b_present(Vertex v) const { return b_stamp_[v] == b_epoch_; }
    void b_node(Vertex v, int label) {
        if (b_present(v)) return;
        b_stamp_[v] = b_epoch_;
        b_parent_[v] = kEmpty;
        b_size_[v] = 1;
        b_vertex_label_[v] = label;
        b_has_interval_[v] = 0;
        b_edge_label_[v] = b_start_[v] = b_end_[v] = kDefault;
    }
    Vertex b_root(Vertex x) const { while (b_parent_[x] != kEmpty) x = b_parent_[x]; return x; }
    Vertex b_find(Vertex x, int idx) const {
        while (b_parent_[x] != kEmpty && b_edge_label_[x] >= idx) x = b_parent_[x];
        return x;
    }
    void b_union(Vertex child, Vertex parent, int idx) {
        b_parent_[child] = parent;
        b_size_[parent] += b_size_[child];
        b_edge_label_[child] = idx;
        if (!b_has_interval_[parent]) {
            b_has_interval_[parent] = 1;
            b_start_[parent] = 1;
            b_end_[parent] = idx;
        }
        if (b_has_interval_[child]) {
            if (b_end_[child] == idx) {
                b_has_interval_[child] = 0;
                b_start_[child] = b_end_[child] = kDefault;
            } else {
                b_start_[child] = idx + 1;
            }
        }
    }
    void compute_backward() {
        ++b_epoch_;
        has_b_ = false;
        for (int i = k_ - 1; i > 0; --i) {
            const auto& el = prev_[static_cast<size_t>(i)];
            for (size_t j = el.size(); j-- > 0;) {
                has_b_ = true;
                Vertex s = el[j].u, t = el[j].v;
                b_node(s, i);
                b_node(t, i);
                Vertex rs = b_root(s), rt = b_root(t);
                if (rs != rt) {
                    if (b_size_[rs] < b_size_[rt]) b_union(rs, rt, i);
                    else b_union(rt, rs, i);
                }
            }
        }
    }

    // ---- BridgingViewStore ----
    BEdge* new_edge() {
        auto* e = new BEdge{std::vector<uint8_t>(static_cast<size_t>(k_), 0)};
        pool_.push_back(e);
        return e;
    }
    void clear_bridge() {
        for (BEdge* e : pool_) delete e;
        pool_.clear();
        f2b_.clear();
        b2f_.clear();
    }
    void edge_insertion(Vertex vf, Vertex vb, int low, int high) {
        auto& adj = f2b_[vf];
        auto it = adj.find(vb);
        BEdge* e;
        if (it == adj.end()) {
            e = new_edge();
            adj.emplace(vb, e);
            b2f_[vb][vf] = e;
        } else {
            e = it->second;
        }
        for (int i = low; i <= high; ++i) e->iv[static_cast<size_t>(i)] = 1;
    }
    void update_forward_v(Vertex old_v, Vertex new_v) {
        auto it = f2b_.find(old_v);
        if (it == f2b_.end()) return;
        auto old_adj = std::move(it->second);
        f2b_.erase(it);
        auto nit = f2b_.find(new_v);
        if (nit != f2b_.end()) {
            auto& new_adj = nit->second;
            for (auto& [vb, e] : old_adj) {
                auto f = new_adj.find(vb);
                auto& vb_adj = b2f_[vb];
                if (f == new_adj.end()) {
                    BEdge* t = new_edge();
                    t->iv = e->iv;
                    new_adj.emplace(vb, t);
                    vb_adj.erase(old_v);
                    vb_adj[new_v] = t;
                } else {
                    for (size_t i = 0; i < e->iv.size(); ++i) f->second->iv[i] |= e->iv[i];
                    vb_adj.erase(old_v);
                }
            }
        } else {
            for (auto& [vb, e] : old_adj) {
                auto& vb_adj = b2f_[vb];
                vb_adj.erase(old_v);
                vb_adj[new_v] = e;
            }
            f2b_.emplace(new_v, std::move(old_adj));
        }
    }
    void insert_bg_edge_with_inter_vertex(Vertex inter_v, Vertex root_f, int idx) {
        if (b_present(inter_v) && idx <= b_vertex_label_[inter_v]) insert_bg_edge(inter_v, root_f, idx);
    }
    void insert_bg_edge(Vertex inter_v, Vertex root_f, int idx) {
        Vertex t = inter_v;
        const int vertex_label = b_vertex_label_[t];
        if (b_parent_[t] == kEmpty) {
            edge_insertion(root_f, t, idx, vertex_label);
            return;
        }
        int next_end = vertex_label;
        if (b_has_interval_[t] && b_start_[t] <= vertex_label) {
            edge_insertion(root_f, t, b_start_[t], next_end);
            next_end = b_start_[t] - 1;
        }
        while (b_parent_[t] != kEmpty && idx <= b_edge_label_[t]) {
            t = b_parent_[t];
            if (b_has_interval_[t] && b_start_[t] <= vertex_label) {
                if (b_parent_[t] == kEmpty) {
                    edge_insertion(root_f, t, idx, next_end);
                    return;
                }
                edge_insertion(root_f, t, b_start_[t], next_end);
                next_end = b_start_[t] - 1;
            }
        }
    }
    // BFS bidireccional sobre el grafo bipartito de raíces (B y F).
    bool bridge_query(Vertex sb, Vertex sf, Vertex tb, Vertex tf, int idx) {
        std::unordered_set<Vertex> svf, svb, tvf, tvb;
        struct QV { Vertex v; bool f; };
        std::vector<QV> sq, tq;
        size_t sh = 0, th = 0;
        if (sb != kEmpty) { svb.insert(sb); sq.push_back({sb, false}); }
        if (sf != kEmpty) { svf.insert(sf); sq.push_back({sf, true}); }
        if (tb != kEmpty) { tvb.insert(tb); tq.push_back({tb, false}); }
        if (tf != kEmpty) { tvf.insert(tf); tq.push_back({tf, true}); }
        auto step = [&](std::vector<QV>& q, size_t& h, std::unordered_set<Vertex>& my_f,
                        std::unordered_set<Vertex>& my_b, const std::unordered_set<Vertex>& other_f,
                        const std::unordered_set<Vertex>& other_b) -> bool {
            QV x = q[h++];
            if (x.f) {
                if (other_f.count(x.v)) return true;
                auto it = f2b_.find(x.v);
                if (it != f2b_.end())
                    for (auto& [vb, e] : it->second)
                        if (!my_b.count(vb) && e->iv[static_cast<size_t>(idx)]) { my_b.insert(vb); q.push_back({vb, false}); }
            } else {
                if (other_b.count(x.v)) return true;
                auto it = b2f_.find(x.v);
                if (it != b2f_.end())
                    for (auto& [vf, e] : it->second)
                        if (!my_f.count(vf) && e->iv[static_cast<size_t>(idx)]) { my_f.insert(vf); q.push_back({vf, true}); }
            }
            return false;
        };
        while (sh < sq.size() && th < tq.size()) {
            if (step(sq, sh, svf, svb, tvf, tvb)) return true;
            if (step(tq, th, tvf, tvb, svf, svb)) return true;
        }
        return false;
    }

public:
    ~Bic() { clear_bridge(); }
    Bic(const Bic&) = delete;
    Bic& operator=(const Bic&) = delete;
};

}  // namespace tce
