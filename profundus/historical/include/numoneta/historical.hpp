#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

namespace numoneta::historical {
using Amount = std::int64_t;
inline constexpr Amount COIN = 100000000;
inline constexpr Amount MAX_MONEY = 200000000LL * COIN;
inline constexpr Amount PREMINE = 145000000LL * COIN;
inline constexpr std::int64_t INTERVAL = 800000;
inline constexpr std::int64_t MATURITY = 20;
inline constexpr std::int64_t TIP_HEIGHT = 175168;
inline constexpr std::string_view GENESIS =
    "00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538";
inline constexpr std::string_view TIP =
    "000000008be329b7f5186e61c86367ece62db781374cc7c4fee46ba296b40025";
// Reference arithmetic only, from the operator-observed reconstructed rule.
// Includes the serialized genesis reward, not a spendable genesis output.
constexpr std::optional<Amount> LegacySubsidy(std::int64_t height) {
    if (height < 0) return std::nullopt;
    if (height == 1) return PREMINE;
    return height / INTERVAL <= 63 ? Amount{100} : Amount{0};
}
constexpr bool MoneyRange(Amount value) {
    return value >= 0 && value <= MAX_MONEY;
}
constexpr bool Mature(std::int64_t origin, std::int64_t spend) {
    return origin >= 0 && spend >= origin && spend - origin >= MATURITY;
}
// Historical upper bound, excludes the genesis reward. Not a UTXO audit.
constexpr std::optional<Amount> HistoricalUpperBound(std::int64_t height) {
    if (height < 0 || height > TIP_HEIGHT) return std::nullopt;
    if (height == 0) return Amount{0};
    return PREMINE + (height - 1) * 100;
}
enum class Era { Invalid, Historical, RevivalDisabled };
constexpr Era Classify(std::int64_t height) {
    if (height < 0) return Era::Invalid;
    return height <= TIP_HEIGHT ? Era::Historical : Era::RevivalDisabled;
}
// Exact boundary identity contract; not a replacement for full ancestry,
// header proof, chainwork or validation of a candidate chain.
constexpr bool BoundaryMatches(std::int64_t height, std::string_view genesis,
                               std::string_view tip) {
    return height == TIP_HEIGHT && genesis == GENESIS && tip == TIP;
}
} // namespace numoneta::historical
