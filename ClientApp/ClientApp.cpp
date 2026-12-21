#include "..\\Networking\\WinsockManager.h"
#include "..\\Networking\\UdpSocket.h"
#include "..\\Discovery\\DiscoveryClient.h"
#include "..\\Common\\Logger.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 5)
    {
        printf("Usage: ClientApp <service-name> [first|random] [timeout-ms] [--quiet]\n");
        return 1;
    }

    const char* serviceName = argv[1];
    SelectionPolicy policy = SelectionPolicy::FirstResponse;

    if (argc >= 3) 
    {
        if (strcmp(argv[2], "random") == 0)
            policy = SelectionPolicy::Random;
        else if (strcmp(argv[2], "first") != 0) 
        { 
            printf("Invalid selection policy\n"); 
            return 1; 
        }
    }

    unsigned timeout = 1500;

    if (argc >= 4) 
    { 
        char* end = 0; 
        unsigned long parsed = strtoul(argv[3], &end, 10); 
        if (!end || *end || parsed == 0 || parsed > 60000) 
        { 
            printf("Invalid timeout\n"); 
            return 1; 
        } 

        if (argc == 5) {
            if (strcmp(argv[4], "--quiet") != 0) {
                printf("Invalid option: %s\n", argv[4]);
                return 1;
            }
            SetQuietMode(true);
        }
        timeout = static_cast<unsigned>(parsed); 
    }

    WinsockManager winsock;

    if (!winsock.IsInitialized()) 
        return 2;

    UdpSocket socket;

    if (!socket.OpenClient())
        return 3;

    DiscoveryClient client;

    LogInfo("Discovering %s...", serviceName);
    DiscoveryResult result = client.Discover(&socket, serviceName, timeout, policy, true);
    if (result.code == DiscoveryResultCode::NoInstancesFound) 
    { 
        LogWarn("No instances found");
        return 4;
    }

    if (result.code != DiscoveryResultCode::Success) 
    {
        LogError("Discovery failed (code=%d)", static_cast<int>(result.code)); 
        return 5;
    }

    return 0;
}
