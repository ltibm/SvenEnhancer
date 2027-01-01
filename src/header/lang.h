#pragma once
#include <svenenhancer.h>
#include <string>

// {name}, {{name}} and {name:.2f} replaced from the dictionary in one pass: an inserted value
// is never scanned again.
std::string InterpolateText(const std::string& input, void* dict);

// Translated texts: "inline" ones are seen only by the module that added them, the others by all.
class SvenEnhancerLang
{
public:
	bool Load(CString& path, bool isInline);
	void Set(CString& lang, CString& key, CString& text, bool isInline);
	CString* Get(void* player, CString& key, void* params);
	CString* GetLang(CString& lang, CString& key, void* params);
	void SetDefaultLanguage(CString& lang);
	CString* GetDefaultLanguage();
	void SetPlayerLanguage(void* player, CString& lang);
	CString* GetPlayerLanguage(void* player);
	void ForgetPlayer(int index);
	void ForgetModule(asIScriptModule* module);
};
extern SvenEnhancerLang g_SELang;
