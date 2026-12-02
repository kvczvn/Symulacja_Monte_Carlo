#pragma once
#include <cstdint>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>
#include "mcx/Factory.hpp"

namespace mcx {

struct Summary {
    std::size_t n = 0;
    double mean = 0, stddev = 0, min = 0, max = 0, p05 = 0, p50 = 0, p95 = 0;
};

Summary summarize(std::vector<double> values);   // rzuca SimulationError dla pustego wektora

struct MonteCarloResult {
    std::size_t runs = 0;
    std::map<std::string, std::vector<double>> finalPrices;      // ticker -> cena końcowa w każdym przebiegu
    std::map<std::string, std::vector<double>> finalPortfolio;   // trader -> wartość końcowa
    std::vector<double> finalIndex;
};

class MonteCarloEngine {
public:
    MonteCarloEngine(SimulationConfig config, std::size_t runs, std::size_t ticks, std::uint64_t baseSeed,
                     unsigned threads);

    MonteCarloResult run() const;

private:
    SimulationConfig config_;
    std::size_t runs_;
    std::size_t ticks_;
    std::uint64_t baseSeed_;
    unsigned threads_;
};

}  // namespace mcx
