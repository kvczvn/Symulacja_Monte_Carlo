#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "mcx/Observers.hpp"
#include <algorithm>
#include <iomanip>
#include <ostream>
#include <sstream>
#include "mcx/Exceptions.hpp"
#ifdef _WIN32
#include <windows.h>
#endif

namespace mcx {

namespace {
constexpr const char* kReset = "\033[0m";
constexpr const char* kGreen = "\033[32m";
constexpr const char* kRed = "\033[31m";
constexpr const char* kBold = "\033[1m";
constexpr const char* kDim = "\033[2m";
constexpr const char* kYellow = "\033[33m";
constexpr const char* kClearEol = "\033[K";

void enableAnsiOnWindows() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | 0x0004);   // ENABLE_VIRTUAL_TERMINAL_PROCESSING
#endif
}

std::string signedPct(double pct) {
    std::ostringstream os;
    os << std::showpos << std::fixed << std::setprecision(2) << pct << '%';
    return os.str();
}
}  // namespace

ConsoleView::ConsoleView(std::ostream& out, bool color, std::size_t sparkWidth)
    : out_(out), color_(color), sparkWidth_(sparkWidth), indexHistory_(120) {
    enableAnsiOnWindows();
}

std::string ConsoleView::paint(const std::string& text, const char* code) const {
    return color_ ? std::string(code) + text + kReset : text;
}

std::string ConsoleView::sparkline(const RingBuffer<double>& h, std::size_t width) {
    static const char* const blocks[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    if (h.empty()) return "";
    const std::size_t n = std::min(width, h.size());
    const std::size_t start = h.size() - n;
    double lo = h[start], hi = h[start];
    for (std::size_t i = start; i < h.size(); ++i) {
        lo = std::min(lo, h[i]);
        hi = std::max(hi, h[i]);
    }
    std::string out;
    for (std::size_t i = start; i < h.size(); ++i) {
        const int level = hi > lo ? static_cast<int>((h[i] - lo) / (hi - lo) * 7.0 + 0.5) : 3;
        out += blocks[level];
    }
    return out;
}

void ConsoleView::onTick(const Simulation& sim) {
    const Market& m = sim.market();
    const Index* idx = m.index();
    indexHistory_.push(idx->price());

    std::ostringstream o;
    auto line = [&](const std::string& s) { o << s << kClearEol << '\n'; };

    if (firstFrame_) {
        o << "\033[2J\033[?25l";
        firstFrame_ = false;
    }
    o << "\033[H";

    line(paint("=== MONTE CARLO EXCHANGE  |  dzien " + std::to_string(sim.tick()) + "  |  seed " +
                   std::to_string(sim.seed()) + " ===", kBold));
    line("");
    line(paint("Ticker     Cena    Zmiana     Wykres (ostatnie dni)", kDim));

    for (const Stock* s : m.stocks()) {
        const double pct = s->changePct();
        std::ostringstream row;
        row << std::left << std::setw(7) << s->ticker() << std::right << std::fixed << std::setprecision(2)
            << std::setw(9) << s->price() << "  ";
        const std::string arrow = pct >= 0 ? "▲ " : "▼ ";
        std::ostringstream chg;
        chg << arrow << std::setw(8) << signedPct(pct);
        row << paint(chg.str(), pct >= 0 ? kGreen : kRed) << "  " << sparkline(s->history(), sparkWidth_);
        line(row.str());
    }

    const double idxPct = idx->price() - 100.0;
    std::ostringstream irow;
    irow << std::left << std::setw(7) << idx->ticker() << std::right << std::fixed << std::setprecision(2)
         << std::setw(9) << idx->price() << "  " << paint(std::string(idxPct >= 0 ? "▲ " : "▼ ") + signedPct(idxPct),
                                                          idxPct >= 0 ? kGreen : kRed)
         << "   " << sparkline(indexHistory_, sparkWidth_);
    line(paint("----------------------------------------------------------------", kDim));
    line(irow.str());

    line("");
    line(paint("Ranking traderow (wartosc portfela)", kDim));
    std::vector<const Trader*> ranking;
    for (const auto& t : sim.traders()) ranking.push_back(t.get());
    std::sort(ranking.begin(), ranking.end(), [&](const Trader* a, const Trader* b) {
        return a->portfolio().totalValue(m) > b->portfolio().totalValue(m);
    });
    int place = 1;
    for (const Trader* t : ranking) {
        const double value = t->portfolio().totalValue(m);
        const double ret = (value / t->portfolio().initialCash() - 1.0) * 100.0;
        std::ostringstream row;
        row << place++ << ". " << std::left << std::setw(20) << t->name() << std::right << std::fixed
            << std::setprecision(2) << std::setw(12) << value << "  "
            << paint(signedPct(ret), ret >= 0 ? kGreen : kRed) << "   zlecenia ok/odrz: " << t->acceptedOrders()
            << "/" << t->rejectedOrders();
        line(row.str());
    }

    line("");
    line(paint("Zdarzenia rynkowe", kDim));
    if (m.recentEvents().empty()) line("  (brak)");
    const auto& events = m.recentEvents();
    for (std::size_t i = events.size() > 4 ? events.size() - 4 : 0; i < events.size(); ++i)
        line(paint("  " + events[i], kYellow));
    line("");
    line(paint("Ctrl+C = zakoncz", kDim));
    o << "\033[J";
    out_ << o.str() << std::flush;
}

void ConsoleView::onFinish(const Simulation&) {
    out_ << "\033[?25h" << "\nSymulacja zakonczona.\n" << std::flush;
}

CsvLogger::CsvLogger(const std::string& path) : file_(path) {
    if (!file_) throw ConfigError("Nie mozna otworzyc pliku CSV: " + path);
}

void CsvLogger::onTick(const Simulation& sim) {
    const Market& m = sim.market();
    if (!headerWritten_) {
        file_ << "tick,MCX5";
        for (const Stock* s : m.stocks()) file_ << ',' << s->ticker();
        for (const auto& t : sim.traders()) file_ << ",\"" << t->name() << '"';
        file_ << '\n';
        headerWritten_ = true;
    }
    file_ << sim.tick() << ',' << m.index()->price();
    for (const Stock* s : m.stocks()) file_ << ',' << s->price();
    for (const auto& t : sim.traders()) file_ << ',' << t->portfolio().totalValue(m);
    file_ << '\n';
}


}  // namespace mcx
