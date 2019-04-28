#ifndef DEBUGLOG_H_D34UWMN6
#define DEBUGLOG_H_D34UWMN6

#include <vector>
#include "glm_include.h"
#include <tinyformat/tinyformat.h>
#include "iostream"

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

#define dbreached tfm::printf("reached %s:%s\n", __PRETTY_FUNCTION__, __LINE__)

#define dbarg(x) tfm::format("%s: %s", #x, x)
#ifdef DEBUG
#define dbout(...)                                                     \
	do {                                                               \
		std::cout << __PRETTY_FUNCTION__ << ":" << __LINE__ << "\n\t"; \
		print_helper(__VA_ARGS__);                                     \
		std::cout << std::endl;                                        \
	} while (0)
#else
#define dbout(...) /**/
#endif

#endif /* end of include guard: DEBUGLOG_H_D34UWMN6 */
