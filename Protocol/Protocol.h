#ifndef PROTOCOL_PROTOCOL_H
#define PROTOCOL_PROTOCOL_H

#include <stdint.h>

const int MAX_SERVICE_NAME = 64;
const int MAX_DATAGRAM = 512;

struct DiscoverRequest {
	char service[MAX_SERVICE_NAME + 1];
	uint32_t requestId;
};

struct DiscoverResponse {
	char service[MAX_SERVICE_NAME + 1];
	char host[16];
	uint16_t port;
	uint32_t requestId;
};

enum class ParseStatus {
	Ok,
	Malformed,
	WrongType,
	InvalidField
};

bool IsValidServiceName(const char* name);
int SerializeDiscoverRequest(const DiscoverRequest&, char* buf, int cap);
int SerializeDiscoverResponse(const DiscoverResponse&, char* buf, int cap);
ParseStatus ParseDiscoverRequest(const char* data, int len, DiscoverRequest* out);
ParseStatus ParseDiscoverResponse(const char* data, int len, DiscoverResponse* out);

#endif
