#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace cfg
{
struct KeyValuePair
{
	std::string key;
	std::string value;
};

struct Node
{
	std::string               name;
	std::string               type_string;
	uint32_t                  type;
	std::vector<KeyValuePair> settings;
};

struct ParserState
{
	std::string filename;
	uint32_t    line;
	uint32_t    col;
	uint32_t    i;
};

void             parse_file(std::string filename, std::vector<Node> &nodes);
bool             parse_bool(std::string_view val);
bool             is_end_of_token(char c);
bool             consume_comment(std::string_view str, size_t &i);
bool             consume_whitespace(std::string_view str, size_t &i);
void             consume_all_ignorable(std::string_view str, size_t &i);
std::string_view parse_next_token(std::string_view str, size_t &i);
std::string_view strip_end(std::string_view v);
std::string_view parse_until(std::string_view str, size_t &i, char c);
std::string_view parse_until_space(std::string_view str, size_t &i);
void             parse_key_values(std::string_view str, Node &node, size_t &i);
}
