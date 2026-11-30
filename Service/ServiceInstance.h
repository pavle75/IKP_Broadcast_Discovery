#ifndef SERVICE_SERVICEINSTANCE_H
#define SERVICE_SERVICEINSTANCE_H

#include "..\Protocol\Protocol.h"

class ServiceInstance {
public:
	ServiceInstance();

	bool Initialize(
		const char* serviceName,
		const char* advertisedHost,
		unsigned short servicePort);

	bool Matches(const DiscoverRequest& request) const;

	bool CreateResponse(
		const DiscoverRequest& request,
		DiscoverResponse* response) const;

	bool HasAdvertisedHost() const;

	const char* GetServiceName() const;
	const char* GetAdvertisedHost() const;
	unsigned short GetServicePort() const;
	bool IsInitialized() const;

private:
	char serviceName_[MAX_SERVICE_NAME + 1];
	char advertisedHost_[16];
	unsigned short servicePort_;
	bool initialized_;
};

#endif