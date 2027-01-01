//Translations: SE_LANG, "Key".Tr(player, params) and SE.LangParam with %L
void PluginInit()
{
	g_Module.ScriptInfo.SetAuthor("SvenEnhancer");
	g_Module.ScriptInfo.SetContactInfo("https://github.com/ltibm/SvenEnhancer");

	SE_LANG.SetDefaultLanguage("tr");
	//seen by every plugin
	SE_LANG.Set("tr", "UserMoneyWarn", "Kullanıcı {{user}} Money {{money}}");
	SE_LANG.Set("en", "UserMoneyWarn", "User {{user}} Money {{money}}");
	//true: only this plugin
	SE_LANG.Set("tr", "Secret", "Yalnızca bu eklenti", true);
	//or from a file with [EN] / [TR] sections:
	//SE_LANG.Load("scripts/plugins/Lang/shop.txt", true);

	dictionary params = {{"user", "{user}"}, {"money", 500}};
	//with a player the player's language is used, null is the default language
	g_EngineFuncs.ServerPrint("[lang] " + "UserMoneyWarn".Tr(null, params) + "\n");
	g_EngineFuncs.ServerPrint("[lang] " + SE_LANG.GetLang("en", "UserMoneyWarn", params) + "\n");
	g_EngineFuncs.ServerPrint("[lang] " + SE_LANG.Get(null, "Secret") + " | " + "Missing".Tr() + "\n");
	SE.Printf("[lang] test: %L | %d\n", SE.LangParam("UserMoneyWarn", null, params), 7);
	g_EngineFuncs.ServerPrint("[lang] " + SE.Interpolate("{a} {{b}} {n:.2f}", {{"a", "{a}"}, {"b", "{a}"}, {"n", 1.5}}) + "\n");
}
