#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <map>
#include <random>
#include <thread>
#include "mcx/Exceptions.hpp"
#include "mcx/Factory.hpp"
#include "mcx/MonteCarlo.hpp"
#include "mcx/Observers.hpp"

namespace {

std::atomic<bool> g_stop{false};
void onSignal(int) { g_stop = true; }

// Prosty parser argumentów: --klucz wartosc  |  --flaga
class CliOptions {
public:
    CliOptions(int argc, char** argv, int first) {
        for (int i = first; i < argc; ++i) {
            const std::string token = argv[i];
            if (token.rfind("--", 0) != 0) throw mcx::ConfigError("Nieoczekiwany argument: " + token);
            const std::string key = token.substr(2);
            if (i + 1 < argc && std::string(argv[i + 1]).rfind("--", 0) != 0) values_[key] = argv[++i];
            else values_[key] = "true";
        }
    }
    bool has(const std::string& k) const { return values_.count(k) > 0; }
    std::string get(const std::string& k, const std::string& def) const {
        auto it = values_.find(k);
        return it == values_.end() ? def : it->second;
    }
    long long getInt(const std::string& k, long long def) const {
        auto it = values_.find(k);
        if (it == values_.end()) return def;
        try { return std::stoll(it->second); }
        catch (const std::exception&) { throw mcx::ConfigError("Opcja --" + k + " wymaga liczby calkowitej"); }
    }
private:
    std::map<std::string, std::string> values_;
};

void printHelp() {
    std::cout <<
        "Monte Carlo Exchange - symulator gieldy\n\n"
        "Uzycie:\n"
        "  mcx live [--ticks N] [--delay MS] [--seed S] [--csv plik] [--no-color] [--no-events]\n"
        "      Gielda na zywo w terminalu. --ticks 0 = bez konca, Ctrl+C konczy.\n"
        "  mcx mc   [--runs N] [--ticks N] [--seed S] [--threads T] [--csv plik] [--no-events]\n"
        "      Symulacja Monte Carlo: N niezaleznych przebiegow + statystyki i VaR.\n"
        "  mcx help\n";
}

int runLive(const CliOptions& opt) {
    mcx::SimulationConfig cfg = mcx::SimulationConfig::defaults();
    cfg.enableEvents = !opt.has("no-events");
    const auto seed = static_cast<std::uint64_t>(opt.getInt("seed", std::random_device{}()));
    const long long ticks = opt.getInt("ticks", 300);
    const long long delay = opt.getInt("delay", 150);

    auto sim = mcx::buildSimulation(cfg, seed);
    sim->attach(std::make_shared<mcx::ConsoleView>(std::cout, !opt.has("no-color")));
    if (opt.has("csv")) sim->attach(std::make_shared<mcx::CsvLogger>(opt.get("csv", "live.csv")));

    std::signal(SIGINT, onSignal);
    for (long long i = 0; (ticks == 0 || i < ticks) && !g_stop; ++i) {
        sim->step();
        if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }
    sim->finish();
    return 0;
}

int runMonteCarlo(const CliOptions& opt) {
    mcx::SimulationConfig cfg = mcx::SimulationConfig::defaults();
    cfg.enableEvents = !opt.has("no-events");
    const auto runs = static_cast<std::size_t>(opt.getInt("runs", 1000));
    const auto ticks = static_cast<std::size_t>(opt.getInt("ticks", 252));
    const auto seed = static_cast<std::uint64_t>(opt.getInt("seed", 12345));
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    const auto threads = static_cast<unsigned>(opt.getInt("threads", hw));

    std::cout << "Liczenie " << runs << " przebiegow na " << threads << " watkach...\n";
    const auto t0 = std::chrono::steady_clock::now();
    mcx::MonteCarloEngine engine(cfg, runs, ticks, seed, threads);
    const mcx::MonteCarloResult result = engine.run();
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    mcx::printReport(std::cout, result, cfg, ticks);
    std::cout << "Czas obliczen: " << secs << " s\n";
    if (opt.has("csv")) {
        mcx::exportCsv(opt.get("csv", "mc.csv"), result);
        std::cout << "Zapisano: " << opt.get("csv", "mc.csv") << '\n';
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string cmd = argc > 1 ? argv[1] : "help";
        if (cmd == "help" || cmd == "--help" || cmd == "-h") { printHelp(); return 0; }
        const CliOptions opt(argc, argv, 2);
        if (cmd == "live") return runLive(opt);
        if (cmd == "mc") return runMonteCarlo(opt);
        throw mcx::ConfigError("Nieznana komenda: " + cmd);
    } catch (const mcx::SimulationError& e) {
        std::cout << "\033[?25h";
        std::cerr << "Blad: " << e.what() << "\n\n";
        printHelp();
        return 1;
    } catch (const std::exception& e) {
        std::cout << "\033[?25h";
        std::cerr << "Nieoczekiwany blad: " << e.what() << '\n';
        return 2;
    }
}
