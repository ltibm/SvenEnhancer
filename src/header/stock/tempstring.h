#pragma once
#include <cstring>
#include <string>
#include "asext_api.h"

// Storage for strings returned to scripts as string&. The script copies the value
// right away, so a ring of reused buffers is enough and nothing is allocated per call.
// Never keep or free the returned pointer.
inline CString* TempString(const char* text, size_t length)
{
	static thread_local CString ring[256]{};
	static thread_local unsigned int next = 0;
	CString* str = &ring[next++ % 256];
	str->assign(text ? text : "", text ? length : 0);
	return str;
}
inline CString* TempString(const char* text)
{
	return TempString(text, text ? strlen(text) : 0);
}
inline CString* TempString(const std::string& text)
{
	return TempString(text.c_str(), text.size());
}
// A string that lives only as long as the C++ scope, e.g. a by-value argument.
struct ScopedString
{
	CString value{};
	ScopedString(const char* text, size_t length) { value.assign(text, length); }
	explicit ScopedString(const std::string& text) : ScopedString(text.c_str(), text.size()) {}
	ScopedString(const ScopedString&) = delete;
	ScopedString& operator=(const ScopedString&) = delete;
	~ScopedString() { value.dtor(); }
	CString* get() { return &value; }
};
