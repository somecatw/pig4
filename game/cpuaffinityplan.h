#pragma once

#include <iterator>
#include <map>
#include <vector>

// Numeric values are persisted in settings.json.
enum class CpuMode { System = 0, Split = 1, Dedicated = 2, BigMain = 3 };

struct CpuAffinityPlan {
    std::vector<int> gui;
    std::vector<int> render; // Empty leaves workers under system scheduling.
};

// Use the two highest performance tiers. CPU numbers need not be contiguous
// or ordered by performance. Never choose a lower tier as a missing prime core.
inline CpuAffinityPlan planAffinity(CpuMode mode, const std::map<int, int> &ratings)
{
    std::map<int, std::vector<int>> tiers;
    for (const auto &[id, rating] : ratings) {
        if (rating <= 0)
            return {};
        tiers[rating].push_back(id);
    }
    if (tiers.size() < 2)
        return {};
    const auto &prime = tiers.rbegin()->second;
    const auto &big = std::next(tiers.rbegin())->second;
    switch (mode) {
    case CpuMode::Split:
        return {prime, big};
    case CpuMode::Dedicated: {
        CpuAffinityPlan plan{{prime.back()}, {}};
        for (const auto &[id, rating] : ratings)
            if (id != prime.back())
                plan.render.push_back(id);
        return plan;
    }
    case CpuMode::BigMain:
        return {big, {}};
    case CpuMode::System:
        return {};
    }
    return {};
}
