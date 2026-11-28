#ifndef NETWORKING_UDPSOCKET_H
#define NETWORKING_UDPSOCKET_H

#include <winsock2.h>

#include "..\Common\IDatagramTransport.h"

class UdpSocket : public IDatagramTransport {
public:
	UdpSocket();
	~UdpSocket();

	bool OpenClient();
	bool OpenService(unsigned short port);
	void Close();

	int SendTo(const Endpoint&, const char*, int) override;
	int ReceiveFrom(char*, int, Endpoint*, unsigned) override;

	UdpSocket(const UdpSocket&) = delete;
	UdpSocket& operator=(const UdpSocket&) = delete;

private:
	SOCKET socket_;
	bool open_;
};

#endif