// Traduce expiraciones a borrados para estructuras de conectividad totalmente
// dinámica (D-Tree, HDT), que solo entienden insertar y borrar aristas.
//
// Una relación (u, v) puede reinsertarse antes de vencer. Se guarda la
// expiración máxima por par: la arista física existe mientras esa máxima sea
// mayor que el instante actual. El montículo es perezoso: una entrada cuya
// expiración ya no es la máxima del par se ignora al extraerla.
#pragma once
#include <queue>
#include <unordered_map>
#include <vector>

#include "tce/common.hpp"

namespace tce {

class ExpiryClock {
public:
    // Devuelve true si la arista física (u, v) es nueva (hay que insertarla).
    bool add(Vertex u, Vertex v, Time exp) {
        uint64_t k = key(u, v);
        auto [it, fresh] = max_exp_.try_emplace(k, exp);
        if (!fresh) {
            if (exp <= it->second) return false;  // ya vigente hasta más tarde
            it->second = exp;
        }
        heap_.push({exp, k});
        return fresh;
    }

    // Llama del(u, v) por cada arista física que vence en t o antes.
    template <class F>
    void expire(Time t, F&& del) {
        while (!heap_.empty() && heap_.top().exp <= t) {
            Item it = heap_.top();
            heap_.pop();
            auto m = max_exp_.find(it.k);
            if (m == max_exp_.end() || m->second != it.exp) continue;  // renovada
            max_exp_.erase(m);
            del(static_cast<Vertex>(it.k >> 32), static_cast<Vertex>(it.k & 0xffffffffu));
        }
    }

    size_t live() const { return max_exp_.size(); }

private:
    struct Item {
        Time exp;
        uint64_t k;
        bool operator>(const Item& o) const { return exp > o.exp; }
    };
    static uint64_t key(Vertex u, Vertex v) {
        if (u > v) std::swap(u, v);
        return (static_cast<uint64_t>(static_cast<uint32_t>(u)) << 32) | static_cast<uint32_t>(v);
    }
    std::unordered_map<uint64_t, Time> max_exp_;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> heap_;
};

}  // namespace tce
