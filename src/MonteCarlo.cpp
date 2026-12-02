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

}