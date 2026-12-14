// SPDX-License-Identifier: MIT
#pragma once
#include <consensus/amount.h>
#include <numoneta/policy.hpp>
#include <uint256.h>
#include <boost/multiprecision/cpp_int.hpp>
#include <algorithm>
#include <map>
#include <optional>
#include <vector>

namespace numoneta::candidate {
// Allocation only, not ownership verification or claim admission. Input must
// be a globally reconciled, non-overlapping entitlement universe across
// HRR-A/B, authenticated before any oversubscribed allocation is finalised.
// Claimants may redeem their fixed entitlements indefinitely.
inline std::optional<std::map<uint256,CAmount>> AllocateRestitutionManifest(
    const std::map<uint256,CAmount>& authenticated,
    CAmount reserve=profundus::RESERVE)
{
    using Wide=boost::multiprecision::cpp_int;
    if (reserve<0 || reserve>profundus::RESERVE) return {};
    Wide total=0;
    for (const auto& [id,value]:authenticated) {
        if (id.IsNull() || value<=0 || value>profundus::CAP) return {};
        total+=value;
    }
    if (total<=reserve) return authenticated;
    std::map<uint256,CAmount> result;
    struct Remainder { uint256 id; Wide remainder; };
    std::vector<Remainder> residual;
    CAmount used=0;
    for (const auto& [id,value]:authenticated) {
        const Wide scaled=Wide(value)*reserve;
        const CAmount share=(scaled/total).convert_to<CAmount>();
        result.emplace(id,share);
        used+=share;
        residual.push_back({id,scaled%total});
    }
    std::sort(residual.begin(),residual.end(),[](const auto& a,const auto& b) {
        if (a.remainder!=b.remainder) return a.remainder>b.remainder;
        return a.id<b.id;
    });
    const CAmount remaining=reserve-used;
    if (remaining<0 || Wide(remaining)>residual.size()) return {};
    for (CAmount i=0;i<remaining;++i) ++result.at(residual[static_cast<size_t>(i)].id);
    return result;
}
} // namespace numoneta::candidate
