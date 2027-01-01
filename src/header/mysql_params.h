#pragma once
#include <cctype>
#include <string>
#include <unordered_map>

// One query parameter. Text is escaped and quoted when the query is built,
// anything else (numbers, NULL) is already a finished SQL literal.
struct SqlParam {
	std::string value;
	bool isText = false;
};
// keys: "name" for @name, "1", "2", ... for ? and ?1, ?2, ...
using SqlParams = std::unordered_map<std::string, SqlParam>;

// Puts the parameters into the query. Quoted strings, `identifiers` and comments are left alone.
// An @name without a value stays as it is, because it is a MySQL user variable.
template <class Escape>
bool BuildSqlQuery(const std::string& query, const SqlParams& params, bool backslashEscapes, Escape escape, std::string& out, std::string& error)
{
	out.clear();
	error.clear();
	const size_t length = query.size();
	auto at = [&](size_t i) { return i < length ? query[i] : '\0'; };
	auto isNameChar = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	auto put = [&](const SqlParam& param) {
		if (param.isText)
			out += "'" + escape(param.value) + "'";
		else
		{
			// "x-?" with a negative value must not become a "--" comment
			if (!param.value.empty() && param.value[0] == '-')
				out += ' ';
			out += param.value;
		}
	};

	unsigned long nextNumber = 0;
	size_t i = 0;
	while (i < length)
	{
		const char c = query[i];
		size_t end = i + 1;
		if (c == '\'' || c == '"' || c == '`')
		{
			while (end < length)
			{
				if (query[end] == '\\' && backslashEscapes && c != '`')
					end += 2;
				else if (query[end] == c && at(end + 1) == c)
					end += 2;
				else if (query[end++] == c)
					break;
			}
		}
		else if (c == '#' || (c == '-' && at(i + 1) == '-' && static_cast<unsigned char>(at(i + 2)) <= ' '))
		{
			while (end < length && query[end] != '\n')
				++end;
		}
		else if (c == '/' && at(i + 1) == '*')
		{
			const size_t close = query.find("*/", i + 2);
			end = close == std::string::npos ? length : close + 2;
		}
		else if (c == '?')
		{
			while (std::isdigit(static_cast<unsigned char>(at(end))))
				++end;
			const std::string key = end == i + 1 ? std::to_string(++nextNumber) : query.substr(i + 1, end - i - 1);
			const auto found = params.find(key);
			if (found == params.end())
			{
				error = "no value for parameter ?" + key;
				return false;
			}
			put(found->second);
			i = end;
			continue;
		}
		else if (c == '@')
		{
			// @@name is a server variable
			const bool serverVariable = at(i + 1) == '@';
			if (serverVariable)
				++end;
			while (isNameChar(at(end)))
				++end;
			if (!serverVariable)
			{
				const auto found = params.find(query.substr(i + 1, end - i - 1));
				if (found != params.end())
				{
					put(found->second);
					i = end;
					continue;
				}
			}
		}
		if (end > length)
			end = length;
		out.append(query, i, end - i);
		i = end;
	}
	return true;
}
