#include <lang.h>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

SvenEnhancerLang g_SELang;

namespace
{
    // language -> key -> text
    using Table = std::unordered_map<std::string, std::unordered_map<std::string, std::string>>;

    struct ModuleStrings
    {
        asIScriptModule* module;
        Table inlined;
        Table global;
    };

    std::vector<ModuleStrings> g_Strings;
    std::string g_Default = "en";
    std::string g_PlayerLanguage[33];

    std::string Lower(std::string text)
    {
        for (char& c : text)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        return text;
    }

    std::string Trim(const std::string& text)
    {
        const size_t first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            return std::string();
        return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    }

    std::string Str(CString& text)
    {
        return std::string(text.c_str(), text.size());
    }

    asIScriptModule* CurrentModule()
    {
        if (auto context = static_cast<asIScriptContext*>(ASEXT_GetCurrentContext()))
            if (auto function = context->GetFunction())
                return function->GetModule();
        return nullptr;
    }

    ModuleStrings& StringsOf(asIScriptModule* module)
    {
        for (auto& strings : g_Strings)
            if (strings.module == module)
                return strings;
        g_Strings.push_back({ module });
        return g_Strings.back();
    }

    const std::string* Find(const Table& table, const std::string& lang, const std::string& key)
    {
        auto texts = table.find(lang);
        if (texts == table.end())
            return nullptr;
        auto text = texts->second.find(key);
        return text == texts->second.end() ? nullptr : &text->second;
    }

    // own inline, own global, then what other modules made global
    const std::string* Find(const std::string& lang, const std::string& key)
    {
        asIScriptModule* module = CurrentModule();
        for (const auto& strings : g_Strings)
        {
            if (strings.module != module)
                continue;
            if (auto text = Find(strings.inlined, lang, key))
                return text;
            if (auto text = Find(strings.global, lang, key))
                return text;
        }
        for (auto strings = g_Strings.rbegin(); strings != g_Strings.rend(); ++strings)
            if (auto text = Find(strings->global, lang, key))
                return text;
        return nullptr;
    }

    std::string Translate(const std::string& lang, const std::string& key, void* params)
    {
        const std::string* text = Find(lang, key);
        if (!text && lang != g_Default)
            text = Find(g_Default, key);
        return text ? InterpolateText(*text, params) : key;
    }

    // player is a CBasePlayer, 0 when there is none
    int PlayerIndex(void* player)
    {
        if (!player)
            return 0;
        entvars_t* pev = *((entvars_t**)((char*)player + 4));
        if (!pev || !pev->pContainingEntity)
            return 0;
        const int index = ENTINDEX(ENT(pev));
        return index > 0 && index <= 32 ? index : 0;
    }

    const std::string& LanguageOf(void* player)
    {
        const int index = PlayerIndex(player);
        return index && !g_PlayerLanguage[index].empty() ? g_PlayerLanguage[index] : g_Default;
    }

    // value of a file line: "\n" is a line break
    std::string Unescape(const std::string& text)
    {
        std::string result;
        for (size_t i = 0; i < text.size(); i++)
        {
            if (text[i] == '\\' && i + 1 < text.size() && (text[i + 1] == 'n' || text[i + 1] == '\\'))
                result += text[++i] == 'n' ? '\n' : '\\';
            else
                result += text[i];
        }
        return result;
    }
}

std::string InterpolateText(const std::string& input, void* dict)
{
    if (!dict)
        return input;
    CDictHelper helper(dict);
    std::string result;
    for (size_t i = 0; i < input.size();)
    {
        if (input[i] == '{')
        {
            const size_t braces = i + 1 < input.size() && input[i + 1] == '{' ? 2 : 1;
            const size_t start = i + braces;
            const size_t end = input.find_first_of("{}", start);
            if (end != std::string::npos && end > start && input[end] == '}'
                && (braces == 1 || (end + 1 < input.size() && input[end + 1] == '}')))
            {
                const std::string key = input.substr(start, end - start);
                const size_t colon = key.find(':');
                ScopedString name(key.substr(0, colon));
                std::string format;
                if (colon != std::string::npos)
                    format = key.substr(colon + 1, key.find(':', colon + 1) - colon - 1);
                result += helper.getStdString(*name.get(), format);
                i = end + braces;
                continue;
            }
        }
        result += input[i++];
    }
    return result;
}

// "[EN]" starts a language, then "KEY = text" lines. Lines starting with // # ; are comments.
bool SvenEnhancerLang::Load(CString& path, bool isInline)
{
    const std::string file = Str(path);
    if (file.empty() || file.ends_with(".as"))
        return false;
    std::ifstream stream(std::filesystem::path("./svencoop") / std::filesystem::path(file));
    if (!stream)
        return false;

    ModuleStrings& strings = StringsOf(CurrentModule());
    Table& table = isInline ? strings.inlined : strings.global;
    std::string line, lang;
    bool first = true;
    while (std::getline(stream, line))
    {
        if (first && line.starts_with("\xEF\xBB\xBF"))
            line.erase(0, 3);
        first = false;
        line = Trim(line);
        if (line.empty() || line.starts_with("//") || line[0] == '#' || line[0] == ';')
            continue;
        if (line.front() == '[' && line.back() == ']')
        {
            lang = Lower(Trim(line.substr(1, line.size() - 2)));
            continue;
        }
        const size_t equals = line.find('=');
        if (lang.empty() || equals == std::string::npos)
            continue;
        const std::string key = Trim(line.substr(0, equals));
        if (!key.empty())
            table[lang][key] = Unescape(Trim(line.substr(equals + 1)));
    }
    return true;
}

void SvenEnhancerLang::Set(CString& lang, CString& key, CString& text, bool isInline)
{
    if (lang.empty() || key.empty())
        return;
    ModuleStrings& strings = StringsOf(CurrentModule());
    (isInline ? strings.inlined : strings.global)[Lower(Str(lang))][Str(key)] = Str(text);
}

CString* SvenEnhancerLang::Get(void* player, CString& key, void* params)
{
    return TempString(Translate(LanguageOf(player), Str(key), params));
}

CString* SvenEnhancerLang::GetLang(CString& lang, CString& key, void* params)
{
    return TempString(Translate(Lower(Str(lang)), Str(key), params));
}

void SvenEnhancerLang::SetDefaultLanguage(CString& lang)
{
    if (!lang.empty())
        g_Default = Lower(Str(lang));
}

CString* SvenEnhancerLang::GetDefaultLanguage()
{
    return TempString(g_Default);
}

// an empty language goes back to the default
void SvenEnhancerLang::SetPlayerLanguage(void* player, CString& lang)
{
    if (const int index = PlayerIndex(player))
        g_PlayerLanguage[index] = Lower(Str(lang));
}

CString* SvenEnhancerLang::GetPlayerLanguage(void* player)
{
    return TempString(LanguageOf(player));
}

void SvenEnhancerLang::ForgetPlayer(int index)
{
    if (index > 0 && index <= 32)
        g_PlayerLanguage[index].clear();
}

void SvenEnhancerLang::ForgetModule(asIScriptModule* module)
{
    std::erase_if(g_Strings, [module](const ModuleStrings& strings) { return strings.module == module; });
}
