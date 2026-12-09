#include "mcx/MonteCarlo.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <future>
#include <iomanip>
#include <numeric>
#include <ostream>
#include "mcx/Exceptions.hpp"

namespace mcx {

namespace {
double percentile(const std::vector<double>& sorted, double p) {
    const double pos = p * static_cast<double>(sorted.size() - 1);
    const auto lo = static_cast<std::size_t>(std::floor(pos));
    const auto hi = static_cast<std::size_t>(std::ceil(pos));
    return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - static_cast<double>(lo));
}
}  // namespace

Summary summarize(std::vector<double> v) {
    if (v.empty()) throw SimulationError("summarize: pusty zbior danych");
    std::sort(v.begin(), v.end());
    Summary s;
    s.n = v.size();
    s.mean = std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
    double sq = 0.0;
    for (double x : v) sq += (x - s.mean) * (x - s.mean);
    s.stddev = v.size() > 1 ? std::sqrt(sq / static_cast<double>(v.size() - 1)) : 0.0;
    s.min = v.front();
    s.max = v.back();
    s.p05 = percentile(v, 0.05);
    s.p50 = percentile(v, 0.50);
    s.p95 = percentile(v, 0.95);
    return s;
}

MonteCarloEngine::MonteCarloEngine(SimulationConfig config, std::size_t runs, std::size_t ticks,
                                   std::uint64_t baseSeed, unsigned threads)
    : config_(std::move(config)), runs_(runs), ticks_(ticks), baseSeed_(baseSeed), threads_(std::max(1u, threads)) {
    if (runs == 0 || ticks == 0) throw ConfigError("MonteCarlo: runs i ticks musza byc > 0");
}

MonteCarloResult MonteCarloEngine::run(std::atomic<std::size_t>* progress, const std::atomic<bool>* cancel) const {
    MonteCarloResult res;
    res.runs = runs_;
    {   // "próbna" symulacja tylko po to, by poznać klucze (tickery i nazwy traderów)
        auto probe = buildSimulation(config_, baseSeed_);
        for (const Stock* s : probe->market().stocks()) res.finalPrices[s->ticker()].assign(runs_, 0.0);
        for (const auto& t : probe->traders()) res.finalPortfolio[t->name()].assign(runs_, 0.0);
        res.finalIndex.assign(runs_, 0.0);
    }

    // Każdy wątek pisze do ROZŁĄCZNYCH indeksów i, więc nie ma wyścigu danych.
    auto worker = [&](std::size_t first) {
        for (std::size_t i = first; i < runs_; i += threads_) {
            auto sim = buildSimulation(config_, baseSeed_ + i);
            sim->run(ticks_);
            for (const Stock* s : sim->market().stocks()) res.finalPrices.at(s->ticker())[i] = s->price();
            for (const auto& t : sim->traders())
                res.finalPortfolio.at(t->name())[i] = t->portfolio().totalValue(sim->market());
            res.finalIndex[i] = sim->market().index()->price();
        }
    };

    std::vector<std::future<void>> futures;
    for (unsigned t = 0; t < threads_; ++t) futures.push_back(std::async(std::launch::async, worker, t));
    for (auto& f : futures) f.get();   // propaguje wyjątki z wątków
    return res;
}


}