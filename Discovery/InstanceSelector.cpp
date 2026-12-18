#include "InstanceSelector.h"

InstanceSelector::InstanceSelector(unsigned int seed) : state_(seed ? seed : 0xA341316Cu) {}

void InstanceSelector::SetSeed(unsigned int seed) 
{ 
    state_ = seed ? seed : 0xA341316Cu; 
}

unsigned int InstanceSelector::NextRandom() 
{
    unsigned int x = state_;
    x ^= x << 13; x ^= x >> 17;
    x ^= x << 5; state_ = x;

    return x; 
}

bool InstanceSelector::Select(const ResponseCollector& collector, SelectionPolicy policy, DiscoverResponse* selected) 
{
    if (!selected || collector.Count() <= 0) 
        return false;

    int index = 0;
    if (policy == SelectionPolicy::Random) 
        index = static_cast<int>(NextRandom() % static_cast<unsigned int>(collector.Count()));

    const DiscoverResponse* item = collector.Get(index);

    if (!item) 
        return false;

    *selected = *item; 

    return true;
}
