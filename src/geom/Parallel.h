#pragma once
#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

namespace cao::geom {

// Exécute fn(i) pour i de 0 à n-1 sur plusieurs threads (tous les cœurs par défaut) et attend la fin.
// Si cancel passe à vrai, les éléments pas encore commencés sont abandonnés.
// fn ne doit pas laisser échapper d'exception : l'appelant capture et enregistre ses erreurs.
inline void parallelFor(int n, const std::function<void(int)>& fn, int threads = 0,
                        const std::atomic_bool* cancel = nullptr) {
    if (n <= 0) return;
    if (threads <= 0) threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    threads = std::min(threads, n);
    std::atomic_int next{0};
    auto worker = [&] {
        for (;;) {
            if (cancel && cancel->load()) return;
            const int i = next++;
            if (i >= n) return;
            fn(i);
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(worker);
    worker();   // le thread appelant travaille aussi
    for (auto& th : pool) th.join();
}

} // namespace cao::geom
