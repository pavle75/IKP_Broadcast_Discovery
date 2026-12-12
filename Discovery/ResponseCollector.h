#ifndef DISCOVERY_RESPONSECOLLECTOR_H
#define DISCOVERY_RESPONSECOLLECTOR_H

#include "..\\Protocol\\Protocol.h"
#include "..\\DataStructures\\DynamicArray.h"

class ResponseCollector {
public:
    ResponseCollector();

    bool Initialize(const char* expectedService, unsigned int requestId);
    void Clear();

    bool Add(const DiscoverResponse& response);
    int Count() const;
    const DiscoverResponse* Get(int index) const;

private:
    char expectedService_[MAX_SERVICE_NAME + 1];
    unsigned int requestId_;
    bool initialized_;
    DynamicArray<DiscoverResponse> responses_;
};
#endif
