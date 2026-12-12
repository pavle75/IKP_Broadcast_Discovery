#ifndef DISCOVERY_DISCOVERYCLIENT_H
#define DISCOVERY_DISCOVERYCLIENT_H

#include "..\\Common\\IDatagramTransport.h"
#include "..\\Protocol\\Protocol.h"
#include "ResponseCollector.h"
#include "InstanceSelector.h"

enum class DiscoveryResultCode { Success, NoInstancesFound, InvalidArgument, SerializationFailed, SendFailed, ReceiveFailed };

struct DiscoveryResult {
    DiscoveryResultCode code;
    int instanceCount;
    bool hasSelection;
    DiscoverResponse selected;
};

class DiscoveryClient {
public:
    DiscoveryClient();

    void SetBroadcastAddress(const char* address);
    void SetDiscoveryPort(unsigned short port);
    void SetRequestIdSeed(unsigned int seed);

    DiscoveryResult Discover(IDatagramTransport* transport, const char* serviceName,
        unsigned timeoutMs, SelectionPolicy policy, bool collectAll = true);

private:
    unsigned int NextRequestId();
    char broadcastAddress_[16];
    unsigned short discoveryPort_;
    unsigned int requestIdState_;
    InstanceSelector selector_;
};
#endif
