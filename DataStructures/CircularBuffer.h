#ifndef DATASTRUCTURES_CIRCULARBUFFER_H
#define DATASTRUCTURES_CIRCULARBUFFER_H

class CircularBuffer {
public:
	CircularBuffer();
	~CircularBuffer();

	bool Initialize(int capacity, int elementSize);
	void Clear();

	bool Push(const void* value);
	bool Pop(void* value);
	bool Peek(void* value) const;

	int Size() const;
	int Capacity() const;
	int ElementSize() const;

	bool IsEmpty() const;
	bool IsFull() const;

	CircularBuffer(const CircularBuffer&) = delete;
	CircularBuffer& operator=(const CircularBuffer&) = delete;

private:
	char* ElementAt(int index);
	const char* ElementAt(int index) const;

	char* data_;
	int capacity_;
	int elementSize_;
	int head_;
	int tail_;
	int size_;
};

#endif