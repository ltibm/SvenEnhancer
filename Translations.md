# Translations (SvenEnhancer 1.27 and later)

Texts are stored by language and key, and take the same parameters as `SE.Interpolate`
(`{name}`, `{{name}}`, `{price:.2f}`).

```angelscript
void PluginInit()
{
	SE_LANG.SetDefaultLanguage("tr"); //"en" when never set, shared by all plugins

	SE_LANG.Set("tr", "UserMoneyWarn", "Kullanıcı {{user}} Money {{money}}");
	SE_LANG.Set("en", "UserMoneyWarn", "User {{user}} Money {{money}}");

	SE_LANG.Load("scripts/plugins/Lang/shop.txt");        //global: every plugin can use it
	SE_LANG.Load("scripts/plugins/Lang/private.txt", true); //inline: only this plugin
}

void Warn(CBasePlayer@ pPlayer)
{
	dictionary params = {{"user", string(pPlayer.pev.netname)}, {"money", 500}};

	string a = "UserMoneyWarn".Tr(pPlayer, params);
	string b = SE_LANG.Get(pPlayer, "UserMoneyWarn", params);
	string c = SE_LANG.GetLang("en", "UserMoneyWarn", params);
	SE.Printf("test: %L\n", SE.LangParam("UserMoneyWarn", pPlayer, params));
}
```

`SE.Printf` writes to the server console. For chat use `g_PlayerFuncs.SayText(pPlayer, a + "\n")`, or
build the line with `SE.Sprintf`, which takes `%L` too.

## Files

```
// comment (# and ; work too)
[EN]
UserMoneyWarn = User {{user}} Money {{money}}
[TR]
UserMoneyWarn = Kullanıcı {{user}} Money {{money}}
```

The path starts at the `svencoop` folder and the file must be UTF-8. `\n` in a value is a line break.
Old style `{0}`, `{1}` parameters work with `{{"0", value}}`.

## Player language

The server is not told the language of a player, so a plugin sets it, for example from a chat command:

```angelscript
SE_LANG.SetPlayerLanguage(pPlayer, "en");  //"" goes back to the default
string lang = SE_LANG.GetPlayerLanguage(pPlayer);
```

It is shared by all plugins and forgotten when the player disconnects. Save it yourself to keep it.

## Lookup

1. The player's language, then the default language.
2. In each: this plugin's inline texts, its global texts, then global texts of other plugins.
3. Nothing found: the key itself is returned.

Texts of a plugin, global ones too, are removed when it is unloaded. A `null` player means the default
language. A parameter that is not given becomes empty.

Sample: [test_lang.as](SamplePlugin/test_lang.as)
