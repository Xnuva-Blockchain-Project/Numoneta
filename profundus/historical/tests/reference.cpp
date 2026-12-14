#include <numoneta/historical.hpp>
#include <limits>
using namespace numoneta::historical;
static_assert(!LegacySubsidy(-1));
static_assert(LegacySubsidy(0) == 100);
static_assert(LegacySubsidy(1) == PREMINE);
static_assert(LegacySubsidy(2) == 100);
static_assert(LegacySubsidy(799999) == 100);
static_assert(LegacySubsidy(800000) == 100);
static_assert(LegacySubsidy(51199999) == 100);
static_assert(LegacySubsidy(51200000) == 0);
static_assert(LegacySubsidy(std::numeric_limits<std::int64_t>::max()) == 0);
static_assert(HistoricalUpperBound(0) == 0);
static_assert(HistoricalUpperBound(1) == PREMINE);
static_assert(HistoricalUpperBound(TIP_HEIGHT) == 14500000017516700LL);
static_assert(!HistoricalUpperBound(TIP_HEIGHT + 1));
static_assert(!HistoricalUpperBound(-1));
static_assert(MoneyRange(MAX_MONEY) && !MoneyRange(MAX_MONEY+1));
static_assert(!MoneyRange(-1));
static_assert(!Mature(1,20) && Mature(1,21));
static_assert(!Mature(21,1) && !Mature(-1,21));
static_assert(!Mature(0,-1));
static_assert(Mature(0,std::numeric_limits<std::int64_t>::max()));
static_assert(Classify(-1) == Era::Invalid);
static_assert(Classify(TIP_HEIGHT) == Era::Historical);
static_assert(Classify(TIP_HEIGHT+1) == Era::RevivalDisabled);
static_assert(BoundaryMatches(TIP_HEIGHT, GENESIS, TIP));
static_assert(!BoundaryMatches(TIP_HEIGHT-1, GENESIS, TIP));
static_assert(!BoundaryMatches(TIP_HEIGHT+1, GENESIS, TIP));
static_assert(!BoundaryMatches(TIP_HEIGHT, TIP, TIP));
static_assert(!BoundaryMatches(TIP_HEIGHT, GENESIS, GENESIS));
int main() {
    Amount sum = 0;
    for (std::int64_t h = 1; h <= TIP_HEIGHT; ++h) {
        const auto subsidy = LegacySubsidy(h);
        if (!subsidy) return 1;
        sum += *subsidy;
        if (HistoricalUpperBound(h) != sum) return 2;
        if (Classify(h) != Era::Historical) return 3;
    }
    if (sum != 14500000017516700LL) return 4;
    return 0;
}
