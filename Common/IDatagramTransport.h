#ifndef COMMON_IDATAGRAMTRANSPORT_H
#define COMMON_IDATAGRAMTRANSPORT_H

#include "Endpoint.h"

class IDatagramTransport {
public:
	virtual ~IDatagramTransport() {}
	virtual int SendTo(const Endpoint& to, const char* data, int len) = 0;
	virtual int ReceiveFrom(char* buf, int capacity, Endpoint* from,
							unsigned timeoutMs) = 0;
};

#endif
