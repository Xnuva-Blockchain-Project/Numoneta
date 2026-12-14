#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace numoneta::profundus {
using Amount = std::int64_t;
inline constexpr Amount COIN = 100000000;
inline constexpr Amount CAP = 555000000LL * COIN;
inline constexpr Amount RESERVE = 255000000LL * COIN;
inline constexpr Amount ORDINARY_CAP = CAP - RESERVE;
inline constexpr Amount HISTORICAL = 14500000017516700LL;
inline constexpr Amount FUTURE = ORDINARY_CAP - HISTORICAL;
inline constexpr bool MAINNET_ACTIVATION = false;
inline constexpr bool POS_ACTIVATION = false;
inline constexpr bool HRR_ACTIVATION = false;

struct Reward { Amount public_reward; Amount development; };
// Candidate: round development share down to an atomic unit per subsidy.
constexpr std::optional<Reward> SplitSubsidy(Amount issued, Amount subsidy) {
    if (issued < HISTORICAL || issued > ORDINARY_CAP || subsidy < 0 ||
        subsidy > ORDINARY_CAP - issued) return std::nullopt;
    const Amount development = subsidy / 20;
    return Reward{subsidy - development, development};
}
struct Value { Amount total; Amount eligible; };
constexpr bool Valid(Value v) {
    return v.total >= 0 && v.total <= CAP && v.eligible >= 0 &&
           v.eligible <= v.total;
}
// Candidate ordinary-transaction allocation, NOT native consensus:
// eligible value assigned to outputs in serialized order; any remainder
// consumed by fees loses eligibility. Fee payouts cannot create eligibility.
inline std::optional<std::vector<Value>> Allocate(
    std::span<const Value> inputs, std::span<const Amount> outputs) {
    Amount value = 0, eligible = 0;
    for (const auto input : inputs) {
        if (!Valid(input) || input.total > CAP - value) return std::nullopt;
        value += input.total;
        eligible += input.eligible;
    }
    std::vector<Value> result;
    result.reserve(outputs.size());
    for (const auto output : outputs) {
        if (output < 0 || output > value) return std::nullopt;
        const auto e = eligible < output ? eligible : output;
        result.push_back({output, e});
        eligible -= e;
        value -= output;
    }
    return result;
}
} // namespace numoneta::profundus
