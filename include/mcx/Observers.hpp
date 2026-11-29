#pragma once
#include <fstream>
#include <iosfwd>
#include <string>
#include "mcx/RingBuffer.hpp"
#include "mcx/Simulation.hpp"

namespace mcx {

class ConsoleView final : public SimulationObserver {
public:
    explicit ConsoleView(std::ostream& out, bool color = true, std::size_t sparkWidth = 40);
    void onTick(const Simulation& sim) override;
    void onFinish(const Simulation& sim) override;

    static std::string sparkline(const RingBuffer<double>& history, std::size_t width);

private:
    std::string paint(const std::string& text, const char* code) const;

    std::ostream& out_;
    bool color_;
    std::size_t sparkWidth_;
    bool firstFrame_ = true;
    RingBuffer<double> indexHistory_;
};

}  // namespace mcx
