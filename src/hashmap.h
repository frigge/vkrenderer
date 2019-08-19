#pragma once

#include <functional>

template<typename Key, typename Value, int smallsize_buffer = 16>
class hashmap
{
public:
	hashmap() : filled_(filled_buffer), data_(data_buffer), keys_(keys_buffer)
	{
		std::memset(filled_, 0, capacity_ * sizeof(Status));
	}

	~hashmap()
	{
		if (data_ && capacity_ > smallsize_buffer) {
			free(filled_);
			free(data_);
			free(keys_);
		}
	}

	hashmap(const hashmap &other) :
	    size_(other.size_),
	    capacity_(other.capacity_)
	{
		if (capacity_ > smallsize_buffer) {
			filled_ = (Status *)malloc(capacity_ * sizeof(Status));
			data_   = (Value *)malloc(capacity_ * sizeof(Value));
			keys_   = (Key *)malloc(capacity_ * sizeof(Key));
		} else {
			filled_ = filled_buffer;
			data_   = data_buffer;
			keys_   = keys_buffer;
		}
		std::memcpy(filled_, other.filled_, capacity_ * sizeof(Status));
		std::memcpy(data_, other.data_, capacity_ * sizeof(Value));
		std::memcpy(keys_, other.keys_, capacity_ * sizeof(Key));
	}

	hashmap(hashmap &&other) :
	    size_(other.size_),
	    capacity_(other.capacity_),
	    filled_(other.filled_),
	    data_(other.data_),
	    keys_(other.keys_)
	{
		if (capacity_ <= smallsize_buffer) {
			data_   = data_buffer;
			filled_ = filled_buffer;
			keys_   = keys_buffer;
			std::memcpy(filled_, other.filled_, capacity_ * sizeof(Status));
			std::memcpy(data_, other.data_, capacity_ * sizeof(Value));
			std::memcpy(keys_, other.keys_, capacity_ * sizeof(Key));
		}

		other.data_   = nullptr;
		other.filled_ = nullptr;
		other.keys_   = nullptr;
	}

	hashmap &operator=(const hashmap &other)
	{
		~hashmap();

		size_     = other.size_;
		capacity_ = other.capacity_;

		if (capacity_ > smallsize_buffer) {
			filled_ = (Status *)malloc(capacity_ * sizeof(Status));
			data_   = (Value *)malloc(capacity_ * sizeof(Value));
			keys_   = (Key *)malloc(capacity_ * sizeof(Key));
		} else {
			filled_ = filled_buffer;
			data_   = data_buffer;
			keys_   = keys_buffer;
		}

		std::memcpy(filled_, other.filled_, capacity_ * sizeof(Status));
		std::memcpy(data_, other.data_, capacity_ * sizeof(Value));
		std::memcpy(keys_, other.keys_, capacity_ * sizeof(Key));

		return *this;
	}

	hashmap &operator=(hashmap &&other)
	{
		size_     = other.size_;
		capacity_ = other.capacity_;
		filled_   = other.filled_;
		data_     = other.data_;
		keys_     = other.keys_;

		if (capacity_ <= smallsize_buffer) {
			data_   = data_buffer;
			filled_ = filled_buffer;
			keys_   = keys_buffer;
			std::memcpy(filled_, other.filled_, capacity_ * sizeof(Status));
			std::memcpy(data_, other.data_, capacity_ * sizeof(Value));
			std::memcpy(keys_, other.keys_, capacity_ * sizeof(Key));
		}

		other.data_   = nullptr;
		other.keys_   = nullptr;
		other.filled_ = nullptr;

		return *this;
	}

	void insert(const Key &k, Value v)
	{
		auto idx = find(k);
		if (idx == ~0ul) {
			idx = find_empty(k);
			++size_;
		}
		
		data_[idx]   = v;
		filled_[idx] = Status::FILLED;
		keys_[idx]   = k;

		if (size_ > capacity_ / 2) {
			auto oldcapacity = capacity_;
			capacity_ *= 2;
			rehash(oldcapacity, capacity_);
		}
	}

	size_t size() const { return size_; }

	bool contains(const Key &k) const
	{
		return find(k) != ~0ul;
	}

	void remove(const Key &k)
	{
		auto idx     = find(k);
		filled_[idx] = Status::TOMBSTONE;
		--size_;
		if (size_ < capacity_ / 2) {
			auto oldcapacity = capacity_;
			capacity_ /= 2;
			rehash(oldcapacity, capacity_);
		}
	}

	Value &operator[](const Key &key)
	{
		auto idx = find(key);
		if (idx == ~0ul) throw std::runtime_error("KeyError");

		return data_[idx];
	}

	const Value &operator[](const Key &key) const
	{
		auto idx = find(key);
		if (idx == ~0ul) throw std::runtime_error("KeyError");

		return data_[idx];
	}

private:
	enum class Status
	{
		EMPTY,
		TOMBSTONE,
		FILLED
	};

	size_t find(const Key &k) const
	{
		size_t idx = get_idx(k);

		// linear probing
		while ((keys_[idx] != k && filled_[idx] == Status::FILLED) ||
		       filled_[idx] == Status::TOMBSTONE)
			idx = (++idx) % capacity_;

		if (keys_[idx] == k && filled_[idx] == Status::FILLED) return idx;
		return ~0ul;
	}

	size_t get_idx(const Key &k) const
	{
		return std::hash<Key>()(k) % capacity_;
	}

	size_t find_empty(const Key &k) const
	{
		size_t idx = get_idx(k);

		// linear probing
		while (filled_[idx] == Status::FILLED) idx = (++idx) % capacity_;

		return idx;
	}

	void rehash(size_t oldcapacity, size_t newcapacity)
	{
		Value * newdata_  = nullptr;
		Key *   newkeys_  = nullptr;
		Status *newfilled = nullptr;
		if (newcapacity > smallsize_buffer) {
			newdata_  = (Value *)malloc(newcapacity * sizeof(Value));
			newkeys_  = (Key *)malloc(newcapacity * sizeof(Key));
			newfilled = (Status *)malloc(newcapacity * sizeof(Status));
		} else {
			newdata_  = data_buffer;
			newkeys_  = keys_buffer;
			newfilled = filled_buffer;
		}
		std::memset(newfilled, 0, newcapacity * sizeof(Status));

		Value * olddata_  = data_;
		Key *   oldkeys_  = keys_;
		Status *oldfilled = filled_;

		data_   = newdata_;
		keys_   = newkeys_;
		filled_ = newfilled;

		for (size_t i = 0; i < oldcapacity; ++i) {
			if (oldfilled[i] == Status::FILLED)
				insert(oldkeys_[i], olddata_[i]);
		}

		if (oldcapacity > smallsize_buffer) {
			free(olddata_);
			free(oldkeys_);
			free(oldfilled);
		}
	}

	size_t  size_{0};
	size_t  capacity_{smallsize_buffer};
	Status *filled_;
	Value * data_;
	Key *   keys_;
	Status  filled_buffer[smallsize_buffer];
	Value   data_buffer[smallsize_buffer];
	Key     keys_buffer[smallsize_buffer];
};
