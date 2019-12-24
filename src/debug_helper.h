#ifndef DEBUGLOG_H_D34UWMN6
#define DEBUGLOG_H_D34UWMN6

#include <vector>
#include "list.h"
#include "hashmap.h"
#include "hashset.h"
#include "glm_include.h"
#include <fmt/core.h>
#include "iostream"

template<typename Key, typename Value, size_t buffersize>
std::ostream &operator<<(std::ostream &stream, const hashmap<Key, Value, buffersize> &map)
{
	stream << "hashmap of size " << map.size() << " {";

	auto   size = std::min(10ul, map.size());
	size_t i    = 0;

	for (typename hashmap<Key, Value, buffersize>::iterator it = map.begin();
	     it != map.end();
	     ++it, ++i) {
		auto [key, value] = *it;
		stream << key << " : " << value;
		if (i < size - 1) stream << ", "; 
	}
	stream << ((map.size() > size) ? ", ... }" : "}");

	return stream;
}

template<typename Key, size_t buffersize>
std::ostream &operator<<(std::ostream &stream, const hashset<Key, buffersize> &map)
{
	stream << "hashset of size " << map.size() << " {";

	auto   size = std::min(10ul, map.size());
	size_t i    = 0;

	for (typename hashset<Key, buffersize>::iterator it = map.begin();
	     it != map.end();
	     ++it, ++i) {
		auto key = *it;
		stream << key;
		if (i < size - 1) stream << ", "; 
	}
	stream << ((map.size() > size) ? ", ... }" : "}");

	return stream;
}

template<typename T, size_t buffersize>
std::ostream &operator<<(std::ostream &stream, const Array<T, buffersize> &vec)
{
	stream << "Array of size " << vec.size() << " [";
	auto size = std::min(10ul, vec.size());
	for (size_t i = 0; i < size; ++i) {
		stream << vec[i];
		if (i < size - 1) stream << ", "; 
	}
	stream << ((vec.size() > size) ? ", ... ]" : "]");

	return stream;
}

template<typename T>
std::ostream &operator<<(std::ostream &stream, const std::vector<T> &vec)
{
	stream << "vector of size " << vec.size() << " [";
	auto size = std::min(10ul, vec.size());
	for (size_t i = 0; i < size; ++i) {
		stream << vec[i];
		if (i < size - 1) stream << ", "; 
	}
	stream << ((vec.size() > size) ? ", ... ]" : "]");

	return stream;
}

inline std::ostream& operator<<(std::ostream &stream, const glm::vec3 &vec)
{
	stream << "(" << vec.x << ", " << vec.y << ", " << vec.z << ")";
	return stream;
}

struct newline_t {};
extern newline_t DBNL;

#ifdef DEFINE_DBNL
newline_t DBNL;
#endif

template<typename T>
void print_helper(const T &last)
{
	std::cout << last;
}

template<typename T>
struct print_helper_t
{
	static inline void print(const T &value);
};

template<>
inline void print_helper_t<newline_t>::print(const newline_t &value)
{
	std::cout << "\n\t";
};

template<typename T>
inline void print_helper_t<T>::print(const T &value)
{
	std::cout << value << ", ";
}

template<typename T, typename... Args>
void print_helper(const T &first, const Args&... tail)
{
	print_helper_t<T>::print(first);
	print_helper(tail...);
}

#define dbreached fmt::print("reached {}:{}\n", __PRETTY_FUNCTION__, __LINE__)

#define dbarg(x) fmt::format("{}: {}", #x, x)

#ifdef WIN32
#define FUNCTION_SIGNATURE __FUNCSIG__
#else
#define FUNCTION_SIGNATURE __PRETTY_FUNCTION__
#endif
#ifdef DEBUG
#define dbout(...)                                                     \
	do {                                                               \
		fmt::print("{}:{}\n\t", FUNCTION_SIGNATURE , __LINE__);	   \
		print_helper(__VA_ARGS__);                                     \
		fmt::print("\n");	   \
	} while (0)
#else
#define dbout(...) /**/
#endif

#endif /* end of include guard: DEBUGLOG_H_D34UWMN6 */
