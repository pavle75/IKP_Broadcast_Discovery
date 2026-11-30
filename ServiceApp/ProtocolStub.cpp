#include "..\Protocol\Protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

	bool CopyText(const char* source, char* destination, int capacity) {
		if (source == 0 || destination == 0 || capacity <= 0) {
			return false;
		}

		const size_t length = strlen(source);
		if (length >= static_cast<size_t>(capacity)) {
			return false;
		}

		memcpy(destination, source, length + 1);
		return true;
	}

	bool ParseUint32(const char* text, uint32_t* value) {
		if (text == 0 || text[0] == '\0' || value == 0) {
			return false;
		}

		char* end = 0;
		const unsigned long long parsed = strtoull(text, &end, 10);
		if (*end != '\0' || parsed > 0xffffffffULL) {
			return false;
		}

		*value = static_cast<uint32_t>(parsed);
		return true;
	}

	bool ParseField(
		const char* data,
		const char* fieldName,
		char* value,
		int valueCapacity) {
		const size_t fieldLength = strlen(fieldName);
		const char* start = data;

		for (;;) {
			if (strncmp(start, fieldName, fieldLength) == 0 &&
				start[fieldLength] == '=') {
				const char* fieldStart = start + fieldLength + 1;
				const char* fieldEnd = strchr(fieldStart, '|');
				const size_t fieldSize =
					fieldEnd == 0
						? strlen(fieldStart)
						: static_cast<size_t>(fieldEnd - fieldStart);

				if (fieldSize <= 0 ||
					fieldSize >= static_cast<size_t>(valueCapacity)) {
					return false;
				}

				memcpy(value, fieldStart, fieldSize);
				value[fieldSize] = '\0';
				return true;
			}

			const char* separator = strchr(start, '|');
			if (separator == 0) {
				return false;
			}

			start = separator + 1;
		}
	}

}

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
		return strncmp(data, "DISCOVER_RESPONSE|", 18) == 0
			? ParseStatus::WrongType
			: ParseStatus::Malformed;
	}

	memset(out, 0, sizeof(DiscoverRequest));

	char requestIdText[16];
	if (!ParseField(data, "service", out->service, sizeof(out->service)) ||
		!ParseField(data, "requestId", requestIdText, sizeof(requestIdText)) ||
		!ParseUint32(requestIdText, &out->requestId) ||
		!IsValidServiceName(out->service)) {
		return ParseStatus::InvalidField;
	}

	return ParseStatus::Ok;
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
