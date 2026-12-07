// Oráculo: guarda todas las aristas y responde cada consulta con un BFS
// sobre el grafo vigente (aristas con exp > now). Lento pero obviamente
// correcto; solo para validación.
#pragma once
#include <vector>

#include "tce/common.hpp"

namespace tce {

class Oracle {
public:
    explicit Oracle(const std::vector<bool>& is_account)
        : is_account_(is_account), marked_(is_account.size(), false), seen_(is_account.size(), 0) {}

    void advance(Time t) {
        now_ = t;
        std::erase_if(edges_, [t](const E& e) { return e.exp <= t; });
    }
    void insert(Vertex u, Vertex v, Time exp) {
        if (exp <= now_ || u == v) return;
        edges_.push_back({u, v, exp});
    }
    void mark(Vertex u) { marked_[u] = true; }
    bool connected(Vertex u, Vertex v) {
        bfs(u);
        return seen_[v] == stamp_;
    }
    Risk risk(Vertex u) {
        Risk r;
        for (Vertex x : bfs(u)) {
            r.accounts += is_account_[x];
            r.marked += is_account_[x] && marked_[x];
        }
        return r;
    }

private:
    struct E { Vertex u, v; Time exp; };
    std::vector<bool> is_account_, marked_;
    std::vector<E> edges_;
    std::vector<uint32_t> seen_;
    uint32_t stamp_ = 0;
    Time now_ = std::numeric_limits<Time>::min();

    std::vector<Vertex> bfs(Vertex s) {
        const size_t n = is_account_.size();
        std::vector<std::vector<Vertex>> adj(n);
        for (const E& e : edges_) {
            adj[e.u].push_back(e.v);
            adj[e.v].push_back(e.u);
        }
        ++stamp_;
        std::vector<Vertex> q{s};
        seen_[s] = stamp_;
        for (size_t i = 0; i < q.size(); ++i)
            for (Vertex y : adj[q[i]])
                if (seen_[y] != stamp_) { seen_[y] = stamp_; q.push_back(y); }
        return q;
    }
};

static_assert(Structure<Oracle>);

}  // namespace tce
