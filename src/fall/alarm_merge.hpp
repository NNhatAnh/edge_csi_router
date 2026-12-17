#ifndef FALL_ALARM_MERGE_HPP
#define FALL_ALARM_MERGE_HPP

#include <string>
#include <vector>

namespace fall {

class AlarmMerger {
  public:
    explicit AlarmMerger(double merge_s = 10.0);

    struct Event {
        double t_first;
        double t_last;
        std::vector<std::string> macs;
        int duplicates;
    };

    bool add(const std::string &mac, double t);
    const std::vector<Event> &events() const { return events_; }

  private:
    double merge_s_;
    std::vector<Event> events_;
};

}  // namespace fall

#endif
