#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include "DiscoveryClient.h"
#include "..\\Common\\Logger.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

DiscoveryClient::DiscoveryClient() : discoveryPort_(9000), requestIdState_(1), selector_(1) 
{
    strcpy_s(broadcastAddress_, "255.255.255.255"); 
}

void DiscoveryClient::SetBroadcastAddress(const char* address) 
{
    if (address && strlen(address) < sizeof(broadcastAddress_)) 
        strcpy_s(broadcastAddress_, address); 
}

void DiscoveryClient::SetDiscoveryPort(unsigned short port) 
{
    if (port) 
        discoveryPort_ = port; 
}

void DiscoveryClient::SetRequestIdSeed(unsigned int seed) 
{
    requestIdState_ = seed ? seed : 1;
    selector_.SetSeed(seed);
}

unsigned int DiscoveryClient::NextRequestId()
{
    requestIdState_ = requestIdState_ * 1664525u + 1013904223u;
    return requestIdState_;
}

DiscoveryResult DiscoveryClient::Discover(IDatagramTransport* transport, const char* serviceName,
    unsigned timeoutMs, SelectionPolicy policy, bool collectAll) 
{
    DiscoveryResult result = {}; result.code = DiscoveryResultCode::InvalidArgument;
    if (!transport || !IsValidServiceName(serviceName) || timeoutMs == 0 || broadcastAddress_[0] == '\0' || discoveryPort_ == 0) 
        return result;
    DiscoverRequest request = {}; strcpy_s(request.service, serviceName); request.requestId = NextRequestId();
    char outgoing[MAX_DATAGRAM + 1]; int outgoingLength = SerializeDiscoverRequest(request, outgoing, sizeof(outgoing));

    if (outgoingLength < 0) 
    { 
        result.code = DiscoveryResultCode::SerializationFailed; return result; 
    }

    Endpoint destination = {};
    strcpy_s(destination.host, broadcastAddress_);
    destination.port = discoveryPort_;

    int sent = transport->SendTo(destination, outgoing, outgoingLength);
    if (sent != outgoingLength) 
    { 
        result.code = DiscoveryResultCode::SendFailed; 
        return result; 
    }

    LogInfo("Sent DISCOVER requestId=%u", static_cast<unsigned>(request.requestId));
    ResponseCollector collector;
    if (!collector.Initialize(serviceName, request.requestId)) 
    {
        result.code = DiscoveryResultCode::InvalidArgument;
        return result; 
    }

    const ULONGLONG start = GetTickCount64(); const ULONGLONG deadline = start + timeoutMs;
    bool receiveError = false;
    while (true) 
    {
        ULONGLONG now = GetTickCount64();
        if (now >= deadline) 
            break;

        unsigned remaining = static_cast<unsigned>(deadline - now);
        char incoming[MAX_DATAGRAM + 1];
        Endpoint sender = {};
        int received = transport->ReceiveFrom(incoming, MAX_DATAGRAM, &sender, remaining);
        if (received == 0)
            break;

        if (received < 0) 
        {
            receiveError = true;
            break;
        }

        if (received > MAX_DATAGRAM) 
        { 
            LogWarn("Ignored oversized discovery response"); 
            continue; 
        }

        DiscoverResponse response = {};
        ParseStatus status = ParseDiscoverResponse(incoming, received, &response);
        if (status != ParseStatus::Ok) 
        {
            LogWarn("Ignored invalid discovery response");
            continue;
        }

        if (collector.Add(response))
        {
            LogInfo("Received instance %s:%u", response.host, static_cast<unsigned>(response.port));
            if (policy == SelectionPolicy::FirstResponse && !collectAll) 
                break;
        }
    }
    result.instanceCount = collector.Count();
    if (receiveError) 
    { 
        result.code = DiscoveryResultCode::ReceiveFailed; 
        return result; 
    }
    if (result.instanceCount == 0) 
    { 
        result.code = DiscoveryResultCode::NoInstancesFound;
        return result; 
    }
    if (selector_.Select(collector, policy, &result.selected)) 
    {
        result.hasSelection = true; result.code = DiscoveryResultCode::Success;
        LogInfo("Discovery complete: %d unique instances", result.instanceCount);
        LogInfo("Selected: %s:%u", result.selected.host, static_cast<unsigned>(result.selected.port));
    }
    return result;
}
