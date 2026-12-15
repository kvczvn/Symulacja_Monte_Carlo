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

void printHistogram(std::ostream& os, const std::vector<double>& values, int bins, int width) {
    if (values.empty() || bins <= 0) return;
    const auto [mn, mx] = std::minmax_element(values.begin(), values.end());
    const double lo = *mn, hi = *mx;
    const double step = (hi - lo) / bins;
    std::vector<int> counts(static_cast<std::size_t>(bins), 0);
    for (double v : values) {
        int b = step > 0.0 ? static_cast<int>((v - lo) / step) : 0;
        counts[static_cast<std::size_t>(std::min(b, bins - 1))]++;
    }
    const int peak = *std::max_element(counts.begin(), counts.end());
    os << std::fixed << std::setprecision(1);
    for (int b = 0; b < bins; ++b) {
        const int bar = peak ? counts[static_cast<std::size_t>(b)] * width / peak : 0;
        os << std::setw(8) << lo + b * step << " - " << std::setw(8) << lo + (b + 1) * step << " | "
           << std::string(static_cast<std::size_t>(bar), '#') << ' ' << counts[static_cast<std::size_t>(b)] << '\n';
    }
}

void printReport(std::ostream& os, const MonteCarloResult& r, const SimulationConfig& cfg, std::size_t ticks) {
    os << "\n=== MONTE CARLO: " << r.runs << " przebiegow x " << ticks << " dni sesyjnych ===\n\n";
    os << "Ceny koncowe spolek\n";
    os << std::left << std::setw(8) << "Ticker" << std::right << std::setw(9) << "start" << std::setw(10) << "srednia"
       << std::setw(9) << "odch." << std::setw(9) << "5%" << std::setw(9) << "mediana" << std::setw(9) << "95%"
       << std::setw(14) << "P(wzrost)" << '\n';
    os << std::fixed << std::setprecision(2);
    for (const StockSpec& spec : cfg.stocks) {
        const auto& v = r.finalPrices.at(spec.ticker);
        const Summary s = summarize(v);
        const double up = static_cast<double>(std::count_if(v.begin(), v.end(), [&](double x) { return x > spec.initialPrice; })) /
                          static_cast<double>(v.size()) * 100.0;
        os << std::left << std::setw(8) << spec.ticker << std::right << std::setw(9) << spec.initialPrice
           << std::setw(10) << s.mean << std::setw(9) << s.stddev << std::setw(9) << s.p05 << std::setw(9) << s.p50
           << std::setw(9) << s.p95 << std::setw(12) << up << " %\n";
    }

    os << "\nWartosc portfela traderow (start: " << cfg.initialCash << ")\n";
    os << std::left << std::setw(22) << "Trader" << std::right << std::setw(11) << "srednia" << std::setw(10) << "odch."
       << std::setw(11) << "5%" << std::setw(11) << "95%" << std::setw(11) << "VaR 95%" << std::setw(11) << "P(zysk)" << '\n';
    for (const auto& [name, v] : r.finalPortfolio) {
        const Summary s = summarize(v);
        const double var95 = std::max(0.0, cfg.initialCash - s.p05);   // Value at Risk: strata w 5% najgorszych scenariuszy
        const double win = static_cast<double>(std::count_if(v.begin(), v.end(), [&](double x) { return x > cfg.initialCash; })) /
                           static_cast<double>(v.size()) * 100.0;
        os << std::left << std::setw(22) << name << std::right << std::setw(11) << s.mean << std::setw(10) << s.stddev
           << std::setw(11) << s.p05 << std::setw(11) << s.p95 << std::setw(11) << var95 << std::setw(9) << win << " %\n";
    }

    os << "\nRozklad koncowej wartosci indeksu MCX5 (start = 100)\n";
    printHistogram(os, r.finalIndex);
    os << '\n';
}

void exportCsv(const std::string& path, const MonteCarloResult& r) {
    std::ofstream f(path);
    if (!f) throw SimulationError("Nie mozna otworzyc pliku: " + path);
    f << "run,index";
    for (const auto& kv : r.finalPrices) f << ',' << kv.first;
    for (const auto& kv : r.finalPortfolio) f << ",\"" << kv.first << '"';
    f << '\n';
    for (std::size_t i = 0; i < r.runs; ++i) {
        f << i << ',' << r.finalIndex[i];
        for (const auto& kv : r.finalPrices) f << ',' << kv.second[i];
        for (const auto& kv : r.finalPortfolio) f << ',' << kv.second[i];
        f << '\n';
    }
}

}