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


}  // namespace mcx
