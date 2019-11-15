#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace cfg
{
struct ParserState
{
	std::string      filename;
	std::string_view str;
	uint32_t         line;
	uint32_t         col;
	int32_t          i;
};

struct KeyValuePair
{
	std::string key;
	ParserState value_parser;
	std::string value;
};
	
struct Node
{
	ParserState               parser_state;
	std::string               name;
	std::string               type_string;
	uint32_t                  type;
	std::vector<KeyValuePair> settings;
};

std::string report_parser_error(const ParserState &state, const std::string msg);
ParserState &    advance(ParserState &state);
void             parse_file(std::string filename, std::vector<Node> &nodes);
bool             parse_bool(std::string_view val);
bool             is_end_of_token(char c);
bool             consume_comment(ParserState &state);
bool             consume_whitespace(ParserState &state);
void             consume_all_ignorable(ParserState &state);
std::string_view parse_next_token(ParserState &state);
std::string_view strip_end(std::string_view v);
std::string_view parse_until(ParserState &state, char c);
std::string_view parse_until_space(ParserState &state);
void             parse_key_values(ParserState &state, Node &node);
}  // namespace cfg
