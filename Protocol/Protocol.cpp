#include "Protocol.h"

#include <stdio.h>
#include <string.h>

namespace {
    bool IsDigit(char c) 
    {
        return c >= '0' && c <= '9'; 
    }

    bool ParseUnsigned32(const char* text, uint32_t* value) 
    {
        if (!text || !value || !text[0])
            return false;

        uint64_t result = 0;
        for (const char* p = text; *p; ++p) 
        {
            if (!IsDigit(*p)) 
                return false;

            result = result * 10u + static_cast<unsigned>(*p - '0');
            if (result > 0xFFFFFFFFull) 
                return false;
        }
        *value = static_cast<uint32_t>(result);
        return true;
    }

    bool ParsePort(const char* text, uint16_t* port) 
    {
        uint32_t value = 0;
        if (!ParseUnsigned32(text, &value) || value == 0 || value > 65535u) 
            return false;

        *port = static_cast<uint16_t>(value);
        return true;
    }

    bool IsValidIpv4(const char* host) 
    {
        if (!host) 
            return false;

        unsigned parts = 0;
        const char* p = host;
        unsigned totalLength = 0;
        while (*p) 
        {
            if (++totalLength >= 16) 
                return false;

            if (parts == 4) 
                return false;

            unsigned value = 0, digits = 0;
            while (*p && *p != '.') 
            {
                if (!IsDigit(*p) || digits == 3) 
                    return false;

                value = value * 10u + static_cast<unsigned>(*p - '0');

                if (value > 255u)
                    return false;

                ++digits; ++p;

                if (++totalLength >= 16 && *p) 
                    return false;
            }
            if (digits == 0)
                return false;
            ++parts;
            if (*p == '.') 
            {
                ++p; 
                if (!*p) 
                    return false; 
            }
        }
        return parts == 4;
    }

    bool CopyField(char* destination, size_t capacity, const char* source) {
        if (!destination || !source || capacity == 0) 
            return false;
        size_t n = strlen(source);
        if (n >= capacity) 
            return false;
        memcpy(destination, source, n + 1);
        return true;
    }

    bool ParseFields(const char* data, int len, const char* expectedType,
        bool response, char* service, char* host,
        uint16_t* port, uint32_t* requestId, ParseStatus* status) 
    {
        if (!data || len <= 0 || len > MAX_DATAGRAM || !service || !requestId || !status)
        {
            if (status) *status = ParseStatus::Malformed;
            return false;
        }

        if (memchr(data, '\0', static_cast<size_t>(len)) != 0) 
        { 
            *status = ParseStatus::Malformed; return false; 
        }

        char buffer[MAX_DATAGRAM + 1];
        memcpy(buffer, data, static_cast<size_t>(len)); buffer[len] = '\0';
        char* cursor = buffer;
        char* firstEnd = strchr(cursor, '|');

        if (firstEnd)
            *firstEnd = '\0';

        if (strcmp(cursor, expectedType) != 0) 
        { 
            *status = ParseStatus::WrongType;
            return false;
        }
        if (!firstEnd || firstEnd[1] == '\0') 
        { 
            *status = ParseStatus::Malformed;
            return false; 
        }

        cursor = firstEnd + 1;
        bool seenService = false, seenRequest = false, seenHost = false, seenPort = false;
        while (*cursor) 
        {
            char* tokenEnd = strchr(cursor, '|');
            if (tokenEnd) 
                *tokenEnd = '\0';

            if (cursor[0] == '\0') 
            {
                *status = ParseStatus::Malformed;
                return false; 
            }

            char* equals = strchr(cursor, '=');

            if (!equals || equals == cursor || equals[1] == '\0' || strchr(equals + 1, '=') != 0) 
            {
                *status = ParseStatus::Malformed; 
                return false; 
            }

            *equals = '\0'; const char* value = equals + 1;
            if (strcmp(cursor, "service") == 0) 
            {
                if (seenService) 
                {
                    *status = ParseStatus::Malformed; 
                    return false; 
                }
                seenService = true;
                if (!IsValidServiceName(value) || !CopyField(service, MAX_SERVICE_NAME + 1, value)) 
                {
                    *status = ParseStatus::InvalidField; 
                    return false; 
                }
            }
            else if (strcmp(cursor, "requestId") == 0) 
            {
                if (seenRequest) 
                {
                    *status = ParseStatus::Malformed;
                    return false;
                }

                seenRequest = true;

                if (!ParseUnsigned32(value, requestId))
                { 
                    *status = ParseStatus::InvalidField; 
                    return false; 
                }
            }
            else if (response && strcmp(cursor, "host") == 0) 
            {
                if (seenHost) 
                {
                    *status = ParseStatus::Malformed;
                    return false; 
                }
                seenHost = true;
                if (!IsValidIpv4(value) || !CopyField(host, 16, value) || strcmp(value, "0.0.0.0") == 0) 
                {
                    *status = ParseStatus::InvalidField;
                    return false;
                }
            }
            else if (response && strcmp(cursor, "port") == 0) 
            {
                if (seenPort) 
                {
                    *status = ParseStatus::Malformed;
                    return false;
                }

                seenPort = true;

                if (!ParsePort(value, port))
                { 
                    *status = ParseStatus::InvalidField;
                    return false; 
                }
            }

            else 
            { 
                *status = ParseStatus::Malformed; 
                return false; 
            }

            if (!tokenEnd) 
                break;
            cursor = tokenEnd + 1;
            if (*cursor == '\0')
            { 
                *status = ParseStatus::Malformed; 
                return false; 
            }
        }
        if (!seenService || !seenRequest || (response && (!seenHost || !seenPort)))
        { 
            *status = ParseStatus::Malformed; 
            return false;
        }
        *status = ParseStatus::Ok;
        return true;
    }
}

bool IsValidServiceName(const char* name) {
    if (!name) 
        return false;
    size_t length = 0;
    while (length <= MAX_SERVICE_NAME && name[length] != '\0') 
        ++length;

    if (length < 1 || length > MAX_SERVICE_NAME)
        return false;

    for (size_t i = 0; i < length; ++i)
    {
        char c = name[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) 
            return false;
    }
    return true;
}

int SerializeDiscoverRequest(const DiscoverRequest& request, char* buf, int cap) 
{
    if (!buf || cap <= 0 || !IsValidServiceName(request.service)) 
        return -1;

    char temp[MAX_DATAGRAM + 1];
    int n = snprintf(temp, sizeof(temp), "DISCOVER|service=%s|requestId=%u", request.service, static_cast<unsigned>(request.requestId));

    if (n < 0 || n > MAX_DATAGRAM || n >= cap) 
        return -1;
    memcpy(buf, temp, static_cast<size_t>(n)); 

    return n;
}

int SerializeDiscoverResponse(const DiscoverResponse& response, char* buf, int cap) {
    if (!buf || cap <= 0 || !IsValidServiceName(response.service) || !IsValidIpv4(response.host) ||
        strcmp(response.host, "0.0.0.0") == 0 || response.port == 0) 
        return -1;

    char temp[MAX_DATAGRAM + 1];
    int n = snprintf(temp, sizeof(temp), "DISCOVER_RESPONSE|service=%s|host=%s|port=%u|requestId=%u",
        response.service, response.host, static_cast<unsigned>(response.port), static_cast<unsigned>(response.requestId));
    if (n < 0 || n > MAX_DATAGRAM || n >= cap)
        return -1;

    memcpy(buf, temp, static_cast<size_t>(n)); 

    return n;
}

ParseStatus ParseDiscoverRequest(const char* data, int len, DiscoverRequest* out) 
{
    if (!out)
        return ParseStatus::Malformed;
    DiscoverRequest parsed = {};
    ParseStatus status = ParseStatus::Malformed;

    if (!ParseFields(data, len, "DISCOVER", false, parsed.service, 0, 0, &parsed.requestId, &status))
        return status;

    *out = parsed; 

    return ParseStatus::Ok;
}

ParseStatus ParseDiscoverResponse(const char* data, int len, DiscoverResponse* out) 
{
    if (!out) 
        return ParseStatus::Malformed;
    DiscoverResponse parsed = {};
    ParseStatus status = ParseStatus::Malformed;

    if (!ParseFields(data, len, "DISCOVER_RESPONSE", true, parsed.service, parsed.host, &parsed.port, &parsed.requestId, &status)) 
        return status;

    *out = parsed; 

    return ParseStatus::Ok;
}
