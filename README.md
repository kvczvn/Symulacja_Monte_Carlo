# Symulacja Monte Carlo
[![CI](https://github.com/kvczvn/Symulacja_Monte_Carlo/actions/workflows/ci.yml/badge.svg)](https://github.com/kvczvn/Symulacja_Monte_Carlo/actions/workflows/ci.yml)

Symulator giełdy w C++17: modele stochastyczne cen, boty-traderzy, **giełda na żywo w terminalu**
oraz wielowątkowy silnik **Monte Carlo** (statystyki, percentyle, VaR). Projekt pokazuje programowanie obiektowe
(zob. mapę wymagań w [docs/PLAN.md](docs/PLAN.md)).

## Budowanie
Z CMake:
```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```
Bez CMake (g++ / clang++):
```bash
g++ -std=c++17 -O2 -Iinclude src/*.cpp -o mcx -pthread
g++ -std=c++17 -O2 -Iinclude $(ls src/*.cpp | grep -v main.cpp) tests/test_main.cpp -o mcx_tests -pthread
```
Terminal musi obsługiwać UTF-8 i kody ANSI (Linux/macOS: tak; Windows 10+: włącza się automatycznie w kodzie).


## Użycie (konsola)
```bash
./build/mcx live                           # giełda na żywo (Ctrl+C kończy)
./build/mcx live --delay 50 --seed 7       # szybciej, powtarzalnie
./build/mcx live --ticks 0 --csv live.csv  # bez końca + zapis do CSV
./build/mcx mc --runs 5000 --threads 8     # Monte Carlo: 5000 scenariuszy rocznych
./build/mcx mc --no-events --csv mc.csv    # bez krachów/hoss, eksport wyników
```

## Architektura
```
PriceModel (abstrakcyjna)            Instrument (abstrakcyjna)           Trader (abstrakcyjna)
 ├─ GeometricBrownianMotion           ├─ Stock  --ma--> PriceModel        ├─ BuyAndHoldTrader
 │   └─ JumpDiffusionModel            └─ Index  --agreguje--> Stock       ├─ RandomTrader
 └─ MeanRevertingModel                                                     ├─ MomentumTrader
                                                                           └─ MeanReversionTrader
MarketEvent (abstrakcyjna)           SimulationObserver (abstrakcyjna)
 ├─ CrashEvent                        ├─ ConsoleView  (giełda na żywo)
 └─ RallyEvent                        └─ CsvLogger

Market   : spółki + indeks + zdarzenia          Portfolio : gotówka i pozycje (hermetyzacja)
Simulation: Market + Trader[] + Observer[]      MonteCarloEngine: N x buildSimulation() na wątkach
Factory  : createModel(), buildSimulation()     RingBuffer<T> : szablon, historia cen
```
Przepływ jednego dnia: `Simulation::step()` -> `Market::step()` (ceny + zdarzenia) -> każdy `Trader::decide()` ->
wykonanie zleceń przez `Portfolio` -> `SimulationObserver::onTick()` (rysowanie ekranu).

