#ifndef DATASTRUCTURES_HASHMAP_H
#define DATASTRUCTURES_HASHMAP_H

struct HashMapEntry {
	char* key;
	void* value;
	HashMapEntry* next;
};

class HashMap {
public:
	HashMap();
	~HashMap();

	bool Initialize(int bucketCount);
	void Clear();

	bool Insert(const char* key, void* value);
	void* Find(const char* key) const;
	bool Remove(const char* key);

	int Size() const;
	int BucketCount() const;

	HashMap(const HashMap&) = delete;
	HashMap& operator=(const HashMap&) = delete;

private:
	unsigned int Hash(const char* key) const;
	bool Resize(int newBucketCount);

	HashMapEntry** buckets_;
	int bucketCount_;
	int size_;
};

#endif