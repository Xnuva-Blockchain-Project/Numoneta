#include <numoneta/policy.hpp>
#include <array>
#include <limits>
using namespace numoneta::profundus;
static_assert(CAP == 555000000LL * COIN);
static_assert(RESERVE == 255000000LL * COIN);
static_assert(ORDINARY_CAP == 300000000LL * COIN);
static_assert(FUTURE == 15499999982483300LL);
static_assert(!MAINNET_ACTIVATION && !POS_ACTIVATION && !HRR_ACTIVATION);
static_assert(SplitSubsidy(HISTORICAL, 100 * COIN)->development == 5 * COIN);
static_assert(SplitSubsidy(HISTORICAL, 100 * COIN)->public_reward == 95 * COIN);
static_assert(SplitSubsidy(HISTORICAL, 19)->development == 0);
static_assert(!SplitSubsidy(HISTORICAL, FUTURE + 1));
static_assert(SplitSubsidy(ORDINARY_CAP-1, 1)->public_reward == 1);
static_assert(!SplitSubsidy(ORDINARY_CAP, 1));
static_assert(!SplitSubsidy(HISTORICAL-1, 0));
static_assert(!SplitSubsidy(HISTORICAL, -1));
int main() {
    const std::array<Value,2> mixed{{{1000,0},{500,500}}};
    const std::array<Amount,2> split{{600,900}};
    auto result = Allocate(mixed, split);
    if (!result || (*result)[0].eligible != 500 || (*result)[1].eligible != 0) return 1;
    const std::array<Amount,1> fee{{400}};
    result = Allocate(mixed, fee);
    if (!result || (*result)[0].eligible != 400) return 2;
    const std::array<Value,1> historical{{{1000,0}}};
    result = Allocate(historical, fee);
    if (!result || (*result)[0].eligible != 0) return 3;
    const std::array<Amount,1> excess{{1501}}, negative{{-1}};
    if (Allocate(mixed, excess) || Allocate(mixed, negative)) return 4;
    const std::array<Value,1> forged{{{100,101}}};
    if (Allocate(forged, fee)) return 5;
    const std::array<Value,2> overflow{{{CAP,0},{1,0}}};
    if (Allocate(overflow, fee)) return 6;
    // Exhaustively exercise small mixed values, outputs and fee amounts.
    for (Amount v=0; v<=20; ++v) for (Amount e=0; e<=v; ++e)
        for (Amount a=0; a<=v; ++a) for (Amount b=0; b<=v-a; ++b) {
            const std::array<Value,1> in{{{v,e}}};
            const std::array<Amount,2> out{{a,b}};
            const auto r = Allocate(in,out);
            if (!r || !Valid((*r)[0]) || !Valid((*r)[1]) ||
                (*r)[0].eligible + (*r)[1].eligible > e ||
                (*r)[0].eligible + (*r)[1].eligible != (e < a+b ? e : a+b))
                return 7;
        }
    return 0;
}
