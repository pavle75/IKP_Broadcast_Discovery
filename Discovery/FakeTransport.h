#ifndef DISCOVERY_FAKETRANSPORT_H
#define DISCOVERY_FAKETRANSPORT_H

#include "..\\Common\\IDatagramTransport.h"
#include "..\\Protocol\\Protocol.h"

class FakeTransport : public IDatagramTransport {
public:
    FakeTransport();

    bool QueueResponse(const DiscoverResponse& response, const Endpoint& sender);
    bool QueueRaw(const char* data, int length, const Endpoint& sender);
    void SetReceiveError(bool enabled);

    int SendTo(const Endpoint& to, const char* data, int len) override;
    int ReceiveFrom(char* buf, int capacity, Endpoint* from, unsigned timeoutMs) override;

    const char* LastSentData() const;
    int LastSentLength() const;
    int QueuedCount() const;

private:
    struct Item { char data[MAX_DATAGRAM + 1]; int length; Endpoint sender; };
    Item items_[128];
    int head_, count_;
    char lastSent_[MAX_DATAGRAM + 1];
    int lastSentLength_;
    bool receiveError_;
};
#endif
