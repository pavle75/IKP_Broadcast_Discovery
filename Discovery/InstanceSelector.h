#ifndef DISCOVERY_INSTANCESELECTOR_H
#define DISCOVERY_INSTANCESELECTOR_H

#include "ResponseCollector.h"

enum class SelectionPolicy { FirstResponse, Random };

class InstanceSelector {
public:
    explicit InstanceSelector(unsigned int seed = 0xA341316Cu);
    void SetSeed(unsigned int seed);
    bool Select(const ResponseCollector& collector, SelectionPolicy policy, DiscoverResponse* selected);

private:
    unsigned int NextRandom();
    unsigned int state_;
};
#endif
