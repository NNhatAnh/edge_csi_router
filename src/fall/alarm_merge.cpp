#include "fall/alarm_merge.hpp"

#include <algorithm>
#include <cmath>

namespace fall {

AlarmMerger::AlarmMerger(double merge_s) : merge_s_(merge_s) {}

bool AlarmMerger::add(const std::string &mac, double t) {
    if (events_.empty() || std::abs(t - events_.back().t_last) > merge_s_) {
        events_.push_back({t, t, {mac}, 0});
        return true;
    }

    Event &event = events_.back();
    event.t_first = std::min(event.t_first, t);
    event.t_last = std::max(event.t_last, t);
    if (std::find(event.macs.begin(), event.macs.end(), mac) == event.macs.end())
        event.macs.push_back(mac);
    ++event.duplicates;
    return false;
}

}  // namespace fall
