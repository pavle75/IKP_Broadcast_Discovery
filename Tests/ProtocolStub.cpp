#include "..\Protocol\Protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool IsValidServiceName(const char* name) {
	if (name == 0) {
		return false;
	}

	const size_t length = strlen(name);
	if (length < 1 || length > MAX_SERVICE_NAME) {
		return false;
	}

	for (size_t i = 0; i < length; ++i) {
		const char c = name[i];
		if (!((c >= 'A' && c <= 'Z') ||
			  (c >= 'a' && c <= 'z') ||
			  (c >= '0' && c <= '9') ||
			  c == '_' || c == '.' || c == '-')) {
			return false;
		}
	}

	return true;
}

int SerializeDiscoverRequest(
	const DiscoverRequest& request,
	char* buf,
	int cap) {
	if (buf == 0 || cap <= 0 || !IsValidServiceName(request.service)) {
		return -1;
	}

	const int written = snprintf(
		buf,
		cap,
		"DISCOVER|service=%s|requestId=%u",
		request.service,
		request.requestId);

	return written >= 0 && written < cap ? written : -1;
}

int SerializeDiscoverResponse(
	const DiscoverResponse& response,
	char* buf,
	int cap) {
	if (buf == 0 || cap <= 0 ||
		!IsValidServiceName(response.service) ||
		response.port == 0) {
		return -1;
	}

	const int written = snprintf(
		buf,
		cap,
		"DISCOVER_RESPONSE|service=%s|host=%s|port=%u|requestId=%u",
		response.service,
		response.host,
		response.port,
		response.requestId);

	return written >= 0 && written < cap ? written : -1;
}

ParseStatus ParseDiscoverRequest(
	const char* data,
	int len,
	DiscoverRequest* out) {
	if (data == 0 || out == 0 || len <= 0 || len > MAX_DATAGRAM) {
		return ParseStatus::Malformed;
	}

	if (strncmp(data, "DISCOVER|", 9) != 0) {
		return ParseStatus::WrongType;
	}

	memset(out, 0, sizeof(DiscoverRequest));

	const char* serviceStart = strstr(data, "service=");
	const char* requestIdStart = strstr(data, "requestId=");
	if (serviceStart == 0 || requestIdStart == 0) {
		return ParseStatus::InvalidField;
	}

	serviceStart += strlen("service=");
	const char* serviceEnd = strchr(serviceStart, '|');
	if (serviceEnd == 0 ||
		static_cast<size_t>(serviceEnd - serviceStart) >
			MAX_SERVICE_NAME) {
		return ParseStatus::InvalidField;
	}

	memcpy(
		out->service,
		serviceStart,
		static_cast<size_t>(serviceEnd - serviceStart));
	out->service[serviceEnd - serviceStart] = '\0';

	requestIdStart += strlen("requestId=");
	char* end = 0;
	const unsigned long value = strtoul(requestIdStart, &end, 10);
	if (*end != '\0' && *end != '|') {
		return ParseStatus::InvalidField;
	}
	if (value > 0xffffffffUL) {
		return ParseStatus::InvalidField;
	}

	out->requestId = static_cast<uint32_t>(value);
	return IsValidServiceName(out->service)
		? ParseStatus::Ok
		: ParseStatus::InvalidField;
}

ParseStatus ParseDiscoverResponse(
	const char* data,
	int len,
	DiscoverResponse* out) {
	(void)data;
	(void)len;
	(void)out;
	return ParseStatus::WrongType;
}
