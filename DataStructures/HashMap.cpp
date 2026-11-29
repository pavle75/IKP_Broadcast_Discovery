#include "HashMap.h"

#include <stdlib.h>
#include <string.h>

namespace {

	const int DEFAULT_BUCKET_COUNT = 16;
	const int MAX_LOAD_PERCENT = 75;

	char* DuplicateKey(const char* key) {
		if (key == 0) {
			return 0;
		}

		const size_t length = strlen(key);
		char* copy = static_cast<char*>(malloc(length + 1));

		if (copy == 0) {
			return 0;
		}

		memcpy(copy, key, length + 1);
		return copy;
	}

}

HashMap::HashMap()
	: buckets_(0),
	bucketCount_(0),
	size_(0) {
}

HashMap::~HashMap() {
	Clear();
}

bool HashMap::Initialize(int bucketCount) {
	Clear();

	if (bucketCount <= 0) {
		bucketCount = DEFAULT_BUCKET_COUNT;
	}

	buckets_ = static_cast<HashMapEntry**>(
		calloc(
			static_cast<size_t>(bucketCount),
			sizeof(HashMapEntry*)));

	if (buckets_ == 0) {
		return false;
	}

	bucketCount_ = bucketCount;
	size_ = 0;
	return true;
}

void HashMap::Clear() {
	if (buckets_ == 0) {
		return;
	}

	for (int i = 0; i < bucketCount_; ++i) {
		HashMapEntry* entry = buckets_[i];

		while (entry != 0) {
			HashMapEntry* next = entry->next;
			free(entry->key);
			free(entry);
			entry = next;
		}
	}

	free(buckets_);
	buckets_ = 0;
	bucketCount_ = 0;
	size_ = 0;
}

bool HashMap::Insert(const char* key, void* value) {
	if (buckets_ == 0 || key == 0 || key[0] == '\0') {
		return false;
	}

	const unsigned int index =
		Hash(key) % static_cast<unsigned int>(bucketCount_);

	HashMapEntry* entry = buckets_[index];

	while (entry != 0) {
		if (strcmp(entry->key, key) == 0) {
			entry->value = value;
			return true;
		}

		entry = entry->next;
	}

	HashMapEntry* newEntry =
		static_cast<HashMapEntry*>(malloc(sizeof(HashMapEntry)));

	if (newEntry == 0) {
		return false;
	}

	newEntry->key = DuplicateKey(key);
	if (newEntry->key == 0) {
		free(newEntry);
		return false;
	}

	newEntry->value = value;
	newEntry->next = buckets_[index];
	buckets_[index] = newEntry;
	++size_;

	if (size_ * 100 >= bucketCount_ * MAX_LOAD_PERCENT) {
		Resize(bucketCount_ * 2);
	}

	return true;
}

void* HashMap::Find(const char* key) const {
	if (buckets_ == 0 || key == 0) {
		return 0;
	}

	const unsigned int index =
		Hash(key) % static_cast<unsigned int>(bucketCount_);

	HashMapEntry* entry = buckets_[index];

	while (entry != 0) {
		if (strcmp(entry->key, key) == 0) {
			return entry->value;
		}

		entry = entry->next;
	}

	return 0;
}

bool HashMap::Remove(const char* key) {
	if (buckets_ == 0 || key == 0) {
		return false;
	}

	const unsigned int index =
		Hash(key) % static_cast<unsigned int>(bucketCount_);

	HashMapEntry* previous = 0;
	HashMapEntry* entry = buckets_[index];

	while (entry != 0) {
		if (strcmp(entry->key, key) == 0) {
			if (previous == 0) {
				buckets_[index] = entry->next;
			}
			else {
				previous->next = entry->next;
			}

			free(entry->key);
			free(entry);
			--size_;
			return true;
		}

		previous = entry;
		entry = entry->next;
	}

	return false;
}

int HashMap::Size() const {
	return size_;
}

int HashMap::BucketCount() const {
	return bucketCount_;
}

unsigned int HashMap::Hash(const char* key) const {
	unsigned int hash = 2166136261u;

	while (*key != '\0') {
		hash ^= static_cast<unsigned char>(*key);
		hash *= 16777619u;
		++key;
	}

	return hash;
}

bool HashMap::Resize(int newBucketCount) {
	if (newBucketCount <= bucketCount_) {
		return true;
	}

	HashMapEntry** newBuckets =
		static_cast<HashMapEntry**>(
			calloc(
				static_cast<size_t>(newBucketCount),
				sizeof(HashMapEntry*)));

	if (newBuckets == 0) {
		return false;
	}

	for (int i = 0; i < bucketCount_; ++i) {
		HashMapEntry* entry = buckets_[i];

		while (entry != 0) {
			HashMapEntry* next = entry->next;
			const unsigned int index =
				Hash(entry->key) %
				static_cast<unsigned int>(newBucketCount);

			entry->next = newBuckets[index];
			newBuckets[index] = entry;
			entry = next;
		}
	}

	free(buckets_);
	buckets_ = newBuckets;
	bucketCount_ = newBucketCount;
	return true;
}