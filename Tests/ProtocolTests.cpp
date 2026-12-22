#include "..\\Protocol\\Protocol.h"
#include <stdio.h>
#include <string.h>

static int passed = 0, failed = 0;

static void Check(bool ok, const char* name) 
{
    if (ok) 
    { 
        ++passed;
        printf("[PASS] %s\n", name);
    } 
    else 
    { 
        ++failed;
        printf("[FAIL] %s\n", name);
    }
}

int RunProtocolTests() 
{
    printf("\n--- Protocol tests ---\n");
    char buffer[MAX_DATAGRAM + 1];
    DiscoverRequest request = {}; 
    strcpy_s(request.service, "WeatherService"); 
    request.requestId = 1024;
    int n = SerializeDiscoverRequest(request, buffer, sizeof(buffer));
    Check(n > 0, "Serialize request");
    
    DiscoverRequest parsed = {}; 
    Check(ParseDiscoverRequest(buffer, n, &parsed) == ParseStatus::Ok, "Parse valid request");
    Check(parsed.requestId == 1024 && strcmp(parsed.service, "WeatherService") == 0, "Request fields round trip");
    
    DiscoverResponse response = {};
    strcpy_s(response.service, "WeatherService"); 
    strcpy_s(response.host, "192.168.1.15"); 
    response.port = 5001;
    response.requestId = 1024;
    n = SerializeDiscoverResponse(response, buffer, sizeof(buffer)); 
    Check(n > 0, "Serialize response");

    DiscoverResponse parsedResponse = {}; 
    Check(ParseDiscoverResponse(buffer, n, &parsedResponse) == ParseStatus::Ok, "Parse valid response");
    Check(parsedResponse.port == 5001 && strcmp(parsedResponse.host, "192.168.1.15") == 0, "Response fields round trip");
    
    const char* bad[] = { "DISCOVER|service=|requestId=1","DISCOVER|service=A|requestId=x","DISCOVER|service=A|requestId=1|extra=x","DISCOVER|service=A|service=B|requestId=1","OTHER|service=A|requestId=1" };
    for (int i = 0; i < 5; ++i) 
        Check(ParseDiscoverRequest(bad[i], static_cast<int>(strlen(bad[i])), &parsed) != ParseStatus::Ok, "Reject malformed request variant");
    Check(!IsValidServiceName("bad name"), "Reject invalid service name");
    Check(!IsValidServiceName(""), "Reject empty service name");
    
    const char* badHost = "DISCOVER_RESPONSE|service=A|host=999.1.1.1|port=2|requestId=1";
    Check(ParseDiscoverResponse(badHost, static_cast<int>(strlen(badHost)), &parsedResponse) == ParseStatus::InvalidField, "Reject invalid IPv4 address");
    const char* invalidRequests[] = {
        "DISCOVER|requestId=1", "DISCOVER|service=A",
        "DISCOVER|service=A|requestId=4294967296",
        "DISCOVER||service=A|requestId=1",
        "DISCOVER|service=A|requestId=1|"
    };
    for (int i = 0; i < 5; ++i)
        Check(ParseDiscoverRequest(invalidRequests[i], static_cast<int>(strlen(invalidRequests[i])), &parsed) != ParseStatus::Ok,
            "Reject missing field, overflow or invalid delimiter");
    const char* invalidResponses[] = {
        "DISCOVER_RESPONSE|service=A|host=127.0.0.1|port=0|requestId=1",
        "DISCOVER_RESPONSE|service=A|host=127.0.0.1|port=65536|requestId=1",
        "DISCOVER_RESPONSE|service=A|host=127.0.0.1|port=x|requestId=1",
        "DISCOVER_RESPONSE|service=A|host=127.0.0.1|host=127.0.0.2|port=1|requestId=1"
    };
    for (int i = 0; i < 4; ++i)
        Check(ParseDiscoverResponse(invalidResponses[i], static_cast<int>(strlen(invalidResponses[i])), &parsedResponse) != ParseStatus::Ok,
            "Reject invalid port or duplicate response field");
    char oversized[MAX_DATAGRAM + 1];
    memset(oversized, 'x', sizeof(oversized));
    Check(ParseDiscoverRequest(oversized, sizeof(oversized), &parsed) != ParseStatus::Ok,
        "Reject oversized request");
    printf("\nProtocol tests: %d passed, %d failed\n", passed, failed);
    return failed;
}
