#include "riskgate/config.hpp"

#include <gtest/gtest.h>

#include <sstream>

using namespace riskgate;

TEST(Config, PerSymbolSectionsInheritDefaultsRegardlessOfOrder) {
    // [symbol AAPL] appears before [symbol_defaults]: it must still inherit.
    std::istringstream in(R"(
[symbol AAPL]
max_order_qty = 500

[symbol_defaults]
max_order_qty = 1000
max_position = 9000
price_band_bps = 250

[engine]
allow_market_orders = true
kill_switch_reject_threshold = 5
kill_switch_window_ms = 200
)");
    const auto cfg = EngineConfig::from_ini(in);
    ASSERT_EQ(cfg.symbols.count("AAPL"), 1u);
    const auto& aapl = cfg.symbols.at("AAPL");
    EXPECT_EQ(aapl.max_order_qty, 500);
    EXPECT_EQ(aapl.max_position, 9000);
    EXPECT_EQ(aapl.price_band_bps, 250u);
    EXPECT_TRUE(cfg.allow_market_orders);
    EXPECT_EQ(cfg.kill_switch_reject_threshold, 5u);
    EXPECT_EQ(cfg.kill_switch_window_ns, 200'000'000ULL);
}

TEST(Config, ParsesDecimalsExactly) {
    std::istringstream in(R"(
[symbol_defaults]
max_order_notional = 1_000_000.25   # inline comment
[symbol X]
reference_price = 0.0001
)");
    const auto cfg = EngineConfig::from_ini(in);
    EXPECT_EQ(cfg.symbol_defaults.max_order_notional, 10'000'002'500);
    EXPECT_EQ(cfg.symbols.at("X").reference_price, 1);
}

TEST(Config, OutOfRangeDecimalsAreRejectedNotWrapped) {
    // Largest value that fits in 1/10,000 units of an int64.
    std::istringstream ok("[account_defaults]\nmax_open_notional = 922337203685477.5807\n");
    EXPECT_EQ(EngineConfig::from_ini(ok).account_defaults.max_open_notional, INT64_MAX);

    for (const char* text : {"[account_defaults]\nmax_open_notional = 1000000000000000\n",
                             "[account_defaults]\nmax_open_notional = 922337203685477.5808\n",
                             "[symbol_defaults]\nmax_order_notional = 99999999999999999999\n"}) {
        std::istringstream in(text);
        EXPECT_THROW((void)EngineConfig::from_ini(in), std::runtime_error) << text;
    }
}

TEST(Config, RejectsUnknownKeysWithLineNumber) {
    std::istringstream in("[engine]\nmax_ordrs = 10\n");
    try {
        (void)EngineConfig::from_ini(in);
        FAIL() << "expected exception";
    } catch (const std::runtime_error& e) {
        EXPECT_NE(std::string(e.what()).find("line 2"), std::string::npos) << e.what();
    }
}

TEST(Config, NegativeLimitsAreRejectedNotTreatedAsNoLimit) {
    // Every limit uses "0 = no limit" and is only enforced when > 0, so a
    // negative value would silently disable the check: fail closed instead.
    for (const char* text : {"[symbol_defaults]\nmax_order_qty = -100\n",
                             "[symbol_defaults]\nmax_position = -1\n",
                             "[symbol_defaults]\nmax_order_notional = -1000000\n",
                             "[symbol X]\nreference_price = -150.00\n",
                             "[account_defaults]\nmax_open_notional = -5000000\n"}) {
        std::istringstream in(text);
        EXPECT_THROW((void)EngineConfig::from_ini(in), std::runtime_error) << text;
    }
}

TEST(Config, LoadsExampleFile) {
    const auto cfg = EngineConfig::from_file(std::string(RISKGATE_SOURCE_DIR) + "/config/example.ini");
    EXPECT_TRUE(cfg.symbols.at("GME").restricted);
    EXPECT_EQ(cfg.symbols.at("AAPL").reference_price, 1'500'000);
    EXPECT_EQ(cfg.accounts.at("DESK1").orders_per_second, 500u);
    EXPECT_EQ(cfg.accounts.at("DESK1").max_open_orders, 500u) << "inherits account_defaults";
}
