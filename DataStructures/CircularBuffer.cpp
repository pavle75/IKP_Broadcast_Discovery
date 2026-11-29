#include "CircularBuffer.h"

#include <stdlib.h>
#include <string.h>

CircularBuffer::CircularBuffer()
	: data_(0),
	capacity_(0),
	elementSize_(0),
	head_(0),
	tail_(0),
	size_(0) {
}

CircularBuffer::~CircularBuffer() {
	Clear();
}

bool CircularBuffer::Initialize(int capacity, int elementSize) {
	Clear();

	if (capacity <= 0 || elementSize <= 0) {
		return false;
	}

	const size_t totalSize =
		static_cast<size_t>(capacity) *
		static_cast<size_t>(elementSize);

	data_ = static_cast<char*>(malloc(totalSize));
	if (data_ == 0) {
		return false;
	}

	capacity_ = capacity;
	elementSize_ = elementSize;
	head_ = 0;
	tail_ = 0;
	size_ = 0;

	return true;
}

void CircularBuffer::Clear() {
	if (data_ != 0) {
		free(data_);
	}

	data_ = 0;
	capacity_ = 0;
	elementSize_ = 0;
	head_ = 0;
	tail_ = 0;
	size_ = 0;
}

bool CircularBuffer::Push(const void* value) {
	if (data_ == 0 || value == 0) {
		return false;
	}

	memcpy(
		ElementAt(tail_),
		value,
		static_cast<size_t>(elementSize_));

	tail_ = (tail_ + 1) % capacity_;

	if (size_ == capacity_) {
		head_ = (head_ + 1) % capacity_;
	}
	else {
		++size_;
	}

	return true;
}

bool CircularBuffer::Pop(void* value) {
	if (IsEmpty()) {
		return false;
	}

	if (value != 0) {
		memcpy(
			value,
			ElementAt(head_),
			static_cast<size_t>(elementSize_));
	}

	head_ = (head_ + 1) % capacity_;
	--size_;

	return true;
}

bool CircularBuffer::Peek(void* value) const {
	if (IsEmpty() || value == 0) {
		return false;
	}

	memcpy(
		value,
		ElementAt(head_),
		static_cast<size_t>(elementSize_));

	return true;
}

int CircularBuffer::Size() const {
	return size_;
}

int CircularBuffer::Capacity() const {
	return capacity_;
}

int CircularBuffer::ElementSize() const {
	return elementSize_;
}

bool CircularBuffer::IsEmpty() const {
	return size_ == 0;
}

bool CircularBuffer::IsFull() const {
	return capacity_ > 0 && size_ == capacity_;
}

char* CircularBuffer::ElementAt(int index) {
	return data_ +
		(static_cast<size_t>(index) *
			static_cast<size_t>(elementSize_));
}

const char* CircularBuffer::ElementAt(int index) const {
	return data_ +
		(static_cast<size_t>(index) *
			static_cast<size_t>(elementSize_));
}