#include "ResponseCollector.h"
#include <string.h>

ResponseCollector::ResponseCollector() : requestId_(0), initialized_(false) 
{
    expectedService_[0] = '\0'; 
}

bool ResponseCollector::Initialize(const char* service, unsigned int requestId) 
{
    if (!IsValidServiceName(service)) 
        return false;
    Clear();
    size_t n = strlen(service); 
    memcpy(expectedService_, service, n + 1);

    if (!responses_.Initialize(4)) 
    {
        expectedService_[0] = '\0';
        return false; 
    }

    requestId_ = requestId;
    initialized_ = true; 
    return true;
}

void ResponseCollector::Clear()
{
    responses_.Clear(); 
    expectedService_[0] = '\0'; 
    requestId_ = 0;
    initialized_ = false; 
}

bool ResponseCollector::Add(const DiscoverResponse& response) 
{
    if (!initialized_ || response.requestId != requestId_ || strcmp(response.service, expectedService_) != 0)
        return false;

    for (int i = 0; i < responses_.Size(); ++i)
    {
        const DiscoverResponse* existing = responses_.Get(i);
        if (existing && existing->port == response.port && strcmp(existing->host, response.host) == 0) 
            return false;
    }

    return responses_.Append(response);
}

int ResponseCollector::Count() const 
{
    return responses_.Size();
}

const DiscoverResponse* ResponseCollector::Get(int index) const 
{
    return responses_.Get(index);
}
