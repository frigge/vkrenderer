#include <cctype>
#include <string>
#include <fstream>
#include <fmt/format.h>
#include "parser_base.h"

//TODO: refactor parser to respect ParserInfo for column/line info
//TODO: token type to be able to add meta info to tokens, like column/line info

namespace cfg
{
bool parse_bool(std::string_view val)
{
	if (val == "true") return true;
	return false;
}

bool is_end_of_token(char c)
{
	return isspace(c) || iscntrl(c) || c == ';' || c == ':' || c == ']' ||
	       c == '[';
};

bool consume_comment(std::string_view str, size_t &i)
{
	if (str[i] != '#') return false;
	while (i < str.size() && str[i++] != '\n');
	return true;
}

bool consume_whitespace(std::string_view str, size_t &i)
{
	if (!isspace(str[i]) && !iscntrl(str[i])) return false;
	for (; i < str.size() && isspace(str[i]) || iscntrl(str[i]); ++i);
	return true;
}

void consume_all_ignorable(std::string_view str, size_t &i)
{
	while (consume_comment(str, i) || consume_whitespace(str, i));
}

std::string_view parse_next_token(std::string_view str, size_t &i)
{
	consume_all_ignorable(str, i);
	const char *token_start = &str[i];
	size_t      cnt         = 0;
	for (; i < str.size() && !is_end_of_token(str[i]); ++i, ++cnt);

	return std::string_view(token_start, cnt);
}

std::string_view parse_until_space(std::string_view str, size_t &i)
{
	consume_all_ignorable(str, i);
	const char *token_start = &str[i];
	size_t      cnt         = 0;
	for (; i < str.size() && !isspace(str[i]); ++i, ++cnt);

	return std::string_view(token_start, cnt);
}

std::string_view strip_end(std::string_view v)
{
	while (isspace(v[v.size() - 1])) v.remove_suffix(1);
	return v;
}

std::string_view parse_until(std::string_view str, size_t &i, char c)
{
	size_t      cnt   = 0;
	const char *start = &str[i];
	for (; i < str.size() && str[i] != c; ++i, ++cnt);
	return std::string_view(start, cnt);
}

void parse_module_node(std::vector<Node> &nodes, const Node &node)
{
	const auto &settings = node.settings;
	for (const auto &kv : node.settings) {
		if (kv.key == "path") {
			parse_file(kv.value, nodes);
		}
	}
}

void parse_file(std::string filename, std::vector<Node> &nodes)
{
	std::ifstream graph_file(filename, std::ios_base::ate);

	if (!graph_file) {
		auto err = fmt::format("Graph file \"{}\" not found", filename);
		throw std::runtime_error(err);
	}

	size_t end = graph_file.tellg();
	graph_file.seekg(0);

	std::vector<char> file_content(end + 1);
	graph_file.read(file_content.data(), file_content.size());

	std::string_view str(file_content.data(), file_content.size());

	ParserState state{filename, 0, 0};
	for (size_t i = 0; i < str.size(); ++i) {
		consume_all_ignorable(str, i);
		switch (str[i]) {
		case '[': {
			std::string_view node_type = parse_next_token(str, ++i);
			std::string_view node_name = parse_next_token(str, ++i);

			if (node_type == "Module") {
				Node moduleNode;
				moduleNode.name        = node_name;
				moduleNode.type_string = node_type;
				parse_key_values(str, moduleNode, ++i);
				parse_module_node(nodes, moduleNode);
			}
			else {
				nodes.emplace_back();
				nodes.back().name        = node_name;
				nodes.back().type_string = node_type;

				parse_key_values(str, nodes.back(), ++i);
			}
			break;
		}
		default: break;
		}
	}

}

void parse_key_values(std::string_view str, Node &node, size_t &i)
{
	for (; i < str.size() && str[i] != '['; ++i) {
		consume_all_ignorable(str, i);
		if (str[i] == '[' || i >= str.size()) {
			// step one char back because node headers are identified
			// by the bracket and the main parser loop advances one
			// step after this function finished, missing the bracket
			--i;
			return;
		}
		node.settings.emplace_back();
		node.settings.back().key = parse_next_token(str, i);

		auto t = parse_next_token(str, ++i);
		if (t != "=") {
			std::string err = fmt::format(
			    "Rendergraph Parser ERROR: Unexpected token; expected '=', "
			    "but got '%s', (i is at char '%c')",
			    t,
			    str[i]);
			throw std::runtime_error(err);
		}
		++i;  // jump over '='
		consume_all_ignorable(str, i);
		node.settings.back().value = strip_end(parse_until(str, i, ';'));
		++i;  // jump over ';'
	}
}
}
