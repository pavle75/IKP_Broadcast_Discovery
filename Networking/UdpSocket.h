#ifndef NETWORKING_UDPSOCKET_H
#define NETWORKING_UDPSOCKET_H

#include "..\Common\IDatagramTransport.h"

class UdpSocket : public IDatagramTransport {
public:
	bool OpenClient();
	bool OpenService(unsigned short port);
	void Close();
	int SendTo(const Endpoint&, const char*, int) override;
	int ReceiveFrom(char*, int, Endpoint*, unsigned) override;
};

#endif
