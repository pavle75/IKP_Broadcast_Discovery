#include "..\\Discovery\\DiscoveryClient.h"
#include "..\\Discovery\\FakeTransport.h"
#include "..\\DataStructures\\DynamicArray.h"

#include <stdio.h>
#include <string.h>

static int clientPassed = 0;
static int clientFailed = 0;

static void ClientCheck(bool condition, const char* label) 
{
    if (condition) 
    { 
        ++clientPassed;
        printf("[PASS] %s\n", label);
    }
    else 
    {
        ++clientFailed; 
        printf("[FAIL] %s\n", label);
    }
}

int RunClientTests() 
{
    DynamicArray<int> values;
    ClientCheck(values.Initialize(1), "DynamicArray initialize");
    ClientCheck(values.Append(10), "DynamicArray first append");
    ClientCheck(values.Append(20), "DynamicArray grows when full");
    ClientCheck(values.Size() == 2 && values.Capacity() >= 2, "DynamicArray size and capacity");
    ClientCheck(values.Get(1) != 0 && *values.Get(1) == 20, "DynamicArray indexed access");
    ClientCheck(values.Get(2) == 0, "DynamicArray bounds check");
    values.Clear();
    ClientCheck(values.IsEmpty(), "DynamicArray clear");

    FakeTransport transport;
    DiscoverResponse response = {};
    strcpy_s(response.service, "WeatherService");
    strcpy_s(response.host, "192.168.1.15");
    response.port = 5001;
    response.requestId = 1015568748u;
    Endpoint sender = {};
    strcpy_s(sender.host, "192.168.1.10"); sender.port = 40000;
    ClientCheck(transport.QueueResponse(response, sender), "FakeTransport queue response");

    DiscoveryClient client;
    client.SetRequestIdSeed(1);
    DiscoveryResult result = client.Discover(&transport, "WeatherService", 1500,SelectionPolicy::FirstResponse, true);
    ClientCheck(result.code == DiscoveryResultCode::Success, "DiscoveryClient accepts matching response");
    ClientCheck(result.instanceCount == 1 && result.hasSelection, "DiscoveryClient returns selected instance");
    ClientCheck(strcmp(result.selected.host, "192.168.1.15") == 0 && result.selected.port == 5001,"DiscoveryClient selected endpoint");
    ClientCheck(strncmp(transport.LastSentData(), "DISCOVER|service=WeatherService|requestId=", 42) == 0,"DiscoveryClient broadcasts serialized request");

    printf("Client tests: %d passed, %d failed\n", clientPassed, clientFailed);
    return clientFailed;
}
