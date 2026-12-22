cmake_minimum_required(VERSION 3.16)
project(AlgoTradingEngine VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(algo_core STATIC
    src/indicators.cpp
    src/http_client.cpp
    src/alpaca_adapter.cpp
    src/metaapi_adapter.cpp
    src/mql5_bridge_adapter.cpp
    src/account_manager.cpp
    src/risk_manager.cpp
    src/vault.cpp
    src/data_hygiene.cpp
    src/market_data.cpp
    src/portfolio_math.cpp
    src/telemetry_ledger.cpp
    src/validation_engine.cpp
    src/universe.cpp
    src/scanner.cpp
    src/strategies/regime_classifier.cpp
    src/strategies/strategy_matrix.cpp
    src/http_server.cpp
)

target_include_directories(algo_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(algo_core PUBLIC
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
)

add_executable(algo_engine src/main.cpp)
target_link_libraries(algo_engine PRIVATE algo_core)

enable_testing()
add_executable(algo_tests tests/test_engine.cpp)
target_link_libraries(algo_tests PRIVATE algo_core)
add_test(NAME AlgoEngineTests COMMAND algo_tests)
