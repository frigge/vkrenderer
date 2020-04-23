#include <cctype>
#include <string>
#include <fstream>
#include <cassert>
#include "rendergraph.h"
#include "rendergraph_parser.h"
#include "parser_base.h"

namespace cfg
{
std::string_view extract_folder(std::string_view filepath)
{
	size_t i = filepath.size();
	for (; i > 0; --i) {
		if (filepath[i - 1] == '/') break;
	}
	return std::string_view(filepath.data(), i);
}

bool is_relative_path(std::string_view filepath)
{
	return filepath[0] != '/';
}

ParserState& advance(ParserState &state)
{
	if (state.i < state.str.size() && state.str[state.i] == '\n') {
		state.col = 0;
	}

	++state.i;
	++state.col;
	if (state.i < state.str.size() && state.str[state.i] == '\n') {
		++state.line;
	}

	return state;
}

String report_parser_error(const ParserState &state, const std::string msg)
{
	StringBuilder module_msg_builder;
	uint32_t prev = state.prev_state_idx;
	while (prev != ~0u && !state.parser->parser_states[prev].filename.empty()) {
		const ParserState &ps = state.parser->parser_states[prev];
		String msg;
		msg.format(
		    "module included at: %s:%i:%i\n", ps.filename, ps.line, ps.col);
		module_msg_builder.list.add(msg);
		prev = ps.prev_state_idx;
	}

	String module_msg = module_msg_builder.build();
	String ret;
	ret.resize(128);
	ret.format("\n%s[%s:%i:%i] ERROR: %s\n",
	           module_msg.begin(),
	           state.filename.c_str(),
	           state.line,
	           state.col,
	           msg.c_str());
	return ret;
}

void report_error_and_exit(const String &str)
{
	printf("%s\n", str.begin());
	exit(EXIT_FAILURE);
}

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

bool consume_comment(ParserState &state)
{
	if (state.i >= state.str.size()) return false;
	if (state.str[state.i] != '#') return false;
	while (state.i < state.str.size() && state.str[state.i] != '\n')
		advance(state);
	return true;
}

bool consume_whitespace(ParserState &state)
{
	if (state.i >= state.str.size()) return false;
	if (!isspace(state.str[state.i]) && !iscntrl(state.str[state.i]))
		return false;
	for (; state.i < state.str.size() &&
	       (isspace(state.str[state.i]) || iscntrl(state.str[state.i]));
	     advance(state));

	return true;
}

void consume_all_ignorable(ParserState &state)
{
	assert(state.i < state.str.size());
	while (consume_comment(state) || consume_whitespace(state));
}

std::string_view peek_next_token(ParserState state)
{
	if (state.i >= state.str.size()) return "";
	return parse_next_token(state);
}

std::string_view parse_next_token(ParserState &state)
{
	if (state.i >= state.str.size()) {
		report_error_and_exit(report_parser_error(state, "Unexpected end of parser input"));
	}
	assert(state.i < state.str.size());
	consume_all_ignorable(state);
	const char *token_start = &state.str[state.i];
	size_t      cnt         = 0;
	for (; state.i < state.str.size() && !is_end_of_token(state.str[state.i]);
	     advance(state), ++cnt);

	return std::string_view(token_start, cnt);
}

std::string_view parse_until_space(ParserState &state)
{
	consume_all_ignorable(state);
	const char *token_start = &state.str[state.i];
	size_t      cnt         = 0;
	for (; state.i < state.str.size() && !isspace(state.str[state.i]);
	     advance(state), ++cnt);

	return std::string_view(token_start, cnt);
}

std::string_view strip_end(std::string_view v)
{
	while (isspace(v[v.size() - 1])) v.remove_suffix(1);
	return v;
}

std::string_view parse_until(ParserState &state, char c)
{
	size_t      cnt   = 0;
	const char *start = &state.str[state.i];
	for (; state.i < state.str.size() && state.str[state.i] != c;
	     advance(state), ++cnt);
	return std::string_view(start, cnt);
}

void parse_file_(Parser &           parser,
                 uint32_t           prev_state_idx,
                 std::string        filename,
                 std::string        module_prefix,
                 std::vector<Node> &nodes);

void parse_module_node(Parser &           parser,
                       ParserState &      state,
                       std::vector<Node> &nodes,
                       const Node &       node)
{
	const auto &settings = node.settings;
	for (const auto &kv : node.settings) {
		if (kv.key == "path") {
			std::string path = kv.value;
			if (is_relative_path(kv.value)) {
				path = std::string(extract_folder(state.filename)) + path;
			}
			parse_file_(parser, state.idx, path, node.module_prefix, nodes);
		}
	}
}

void Parser::parse_file(std::string filename, std::vector<Node> &nodes)
{
    {
        ParserState ps;
        ps.parser = this;
        ps.idx = 0;
        ps.prev_state_idx = ~0u;
        ps.filename = "";
        ps.str = "";
        ps.line = 1;
        ps.col = 1;
        ps.i = 0;

        parser_states.emplace_back(ps);
    }
	parse_file_(*this, 0, filename, "", nodes);
}

void parse_file_(Parser &           parser,
                 uint32_t           prev_state_idx,
                 std::string        filename,
                 std::string        module_prefix,
                 std::vector<Node> &nodes)
{
	std::ifstream graph_file(filename, std::ios_base::ate);

	if (!graph_file) {
		String err;
		err.resize(128);
		err.format("Graph file \"%s\" not found", filename.c_str());
		report_error_and_exit(report_parser_error(
		    parser.parser_states[prev_state_idx], err.begin()));
	}

	size_t end = graph_file.tellg();
	graph_file.seekg(0);

	std::vector<char> file_content(end + 1);
	graph_file.read(file_content.data(), file_content.size());

	std::string_view str(file_content.data(), file_content.size());

	uint32_t prev_idx{~0u};
	if (!parser.parser_states[prev_state_idx].filename.empty())
		prev_idx = prev_state_idx;

	uint32_t idx = parser.parser_states.size();
	parser.parser_states.emplace_back(
	    ParserState{&parser, idx, prev_idx, filename, str, 1, 1, 0});
	auto state = parser.parser_states.back();
	for (; state.i < state.str.size(); advance(state)) {
		consume_all_ignorable(state);
		switch (state.str[state.i]) {
		case '[': {
			// skip over '['
			advance(state);
			//snapshot of state for error messages in node type parsing
			ParserState node_state = state;
			std::string_view node_type = parse_next_token(state);
			// skip over ':'
			std::string_view node_name = parse_next_token(advance(state));

			if (node_type == "Module") {
				Node moduleNode;
				moduleNode.name          = node_name;
				moduleNode.type_string   = node_type;
				moduleNode.module_prefix =
				    module_prefix + moduleNode.name + "/";
				parse_key_values(advance(state), moduleNode);
				parse_module_node(parser, state, nodes, moduleNode);
			} else {
				nodes.emplace_back();
				nodes.back().parser_state = node_state;
				nodes.back().name = module_prefix + std::string(node_name);
				nodes.back().type_string   = node_type;
				nodes.back().module_prefix = module_prefix;
				nodes.back().is_override =
				    node_name.find("/") != std::string::npos;

				parse_key_values(advance(state), nodes.back());
			}
			break;
		}
		default: break;
		}
	}

}

void parse_key_values(ParserState &state, Node &node)
{
	assert(state.i < state.str.size());
	for (; state.i < state.str.size() && state.str[state.i] != '[';
	     advance(state)) {
		consume_all_ignorable(state);
		if (state.i >= state.str.size()) return;
		if (state.str[state.i] == '[' || state.i >= state.str.size()) {
			// step one char back because node headers are identified
			// by the bracket and the main parser loop advances one
			// step after this function finished, missing the bracket
			--state.i;
			return;
		}
		node.settings.emplace_back();
		node.settings.back().key = parse_next_token(state);

		advance(state);
		auto t = parse_next_token(state);
		if (t != "=") {
			state.i -= t.size();
			state.col -= t.size();
			String err;
			err.format(
			    "Unexpected token; expected '=', "
			    "but got '%c'",
			    t);
			report_error_and_exit(report_parser_error(state, err.begin()));
		}
		advance(state);  // jump over '='
		consume_all_ignorable(state);
		node.settings.back().value = strip_end(parse_until(state, ';'));
		node.settings.back().value_parser = ParserState{state.parser,
														state.idx,
		                                                state.prev_state_idx,
		                                                state.filename,
		                                                "",
		                                                state.line,
		                                                state.col,
		                                                0};
		// advance(state);  // jump over ';'
	}
}
}

RenderGraph::Graph cfg::load_render_graph(std::string filename, uint32_t width, uint32_t height)
{
	std::vector<Node> nodes;
	Parser parser;
	parser.parse_file(filename, nodes);

	RenderGraph::Graph graph;
	cfg::parse_render_graph(graph, nodes, width, height);
	return graph;
}
