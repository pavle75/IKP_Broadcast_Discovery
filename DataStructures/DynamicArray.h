#ifndef DATASTRUCTURES_DYNAMICARRAY_H
#define DATASTRUCTURES_DYNAMICARRAY_H

#include <stddef.h>

template <typename T>
class DynamicArray {
public:
    DynamicArray() : data_(0), size_(0), capacity_(0) {}
    ~DynamicArray() { delete[] data_; }

    DynamicArray(const DynamicArray&) = delete;
    DynamicArray& operator=(const DynamicArray&) = delete;

    bool Initialize(int initialCapacity = 4) 
    {
        if (initialCapacity < 0 || data_ != 0) 
            return false;
        if (initialCapacity == 0)
            return true;
        try 
        {
            data_ = new T[initialCapacity];
        }
        catch (...) 
        {
            data_ = 0; return false;
        }
        capacity_ = initialCapacity;

        return true;
    }

    void Clear() 
    { 
        delete[] data_;
        data_ = 0; 
        size_ = 0; 
        capacity_ = 0;
    }
    
    bool Append(const T& value) 
    {
        if (size_ == capacity_ && !Grow())
            return false;
        data_[size_++] = value;

        return true;
    }

    T* Get(int index) 
    {
        return (index < 0 || index >= size_) ? 0 : &data_[index]; 
    }

    const T* Get(int index) const
    {
        return (index < 0 || index >= size_) ? 0 : &data_[index]; 
    }
    
    int Size() const 
    {
        return size_; 
    }

    int Capacity() const 
    { 
        return capacity_; 
    }

    bool IsEmpty() const 
    { 
        return size_ == 0;
    }

private:
    bool Grow() 
    {
        int next = capacity_ == 0 ? 4 : capacity_ * 2;
        if (next < capacity_)
            return false;

        T* replacement = 0;
        try 
        { 
            replacement = new T[next]; 
        }
        catch (...) 
        {
            return false; 
        }

        for (int i = 0; i < size_; ++i)
            replacement[i] = data_[i];
        delete[] data_;
        data_ = replacement;
        capacity_ = next;

        return true;
    }
    
    T* data_;
    int size_;
    int capacity_;
};

#endif
