#include "FakeTransport.h"
#include <string.h>

FakeTransport::FakeTransport() : head_(0), count_(0), lastSentLength_(0), receiveError_(false), items_{}
{
    lastSent_[0] = '\0';
}

bool FakeTransport::QueueResponse(const DiscoverResponse& response, const Endpoint& sender)
{
    char data[MAX_DATAGRAM + 1];
    int n = SerializeDiscoverResponse(response, data, sizeof(data));
    if (n < 0)
        return false;

    return QueueRaw(data, n, sender);
}

bool FakeTransport::QueueRaw(const char* data, int length, const Endpoint& sender)
{
    if (!data || length <= 0 || length > MAX_DATAGRAM || count_ >= 128)
        return false;
    Item& item = items_[(head_ + count_) % 128];
    memcpy(item.data, data, static_cast<size_t>(length));
    item.length = length;
    item.sender = sender;
    ++count_;

    return true;
}

void FakeTransport::SetReceiveError(bool enabled) 
{ 
    receiveError_ = enabled; 
}

int FakeTransport::SendTo(const Endpoint&, const char* data, int len) 
{
    if (!data || len<0 || len>MAX_DATAGRAM)
        return -1;

    memcpy(lastSent_, data, static_cast<size_t>(len)); 
    lastSent_[len] = '\0'; 
    lastSentLength_ = len; 

    return len;
}

int FakeTransport::ReceiveFrom(char* buf, int capacity, Endpoint* from, unsigned) 
{
    if (receiveError_)
        return -1;

    if (!buf || capacity <= 0 || !from) 
        return -1;

    if (count_ == 0)
        return 0;

    Item& item = items_[head_];

    if (item.length > capacity)
        return -1;

    memcpy(buf, item.data, static_cast<size_t>(item.length)); 
    *from = item.sender;
    int n = item.length;
    head_ = (head_ + 1) % 128; --count_;

    return n;
}

const char* FakeTransport::LastSentData() const 
{
    return lastSent_; 
}

int FakeTransport::LastSentLength() const 
{ 
    return lastSentLength_;
}

int FakeTransport::QueuedCount() const 
{ 
    return count_; 
}
