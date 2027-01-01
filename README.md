# SvenEnhancer
SvenEnhancer (Sven Enhancer) is a Metamod plugin for Sven Co-op (SvenCoop) servers that adds JSON, TOML, MySQL, SQLite, REST, WebSocket and voice management features to AngelScript. It is tested on Windows 11 and Ubuntu (with WSL).

supported console/server commands

**svenenhancer** - for informations

**svenenhancer flushadmins** - for reloading admins from admins.txt


# Voice Management
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/Voice.md)

# OnGameEvents And TOML Support
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/OnGameEventsAndTOML.md)

# SQLite And KeyValueStore
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/Sq3Kvs.md)

# Events Support
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/Events.md)

# Entity Support
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/Entity.md)

# REST(WebRequest) Support
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/Rest.md)

# Translations (multi language)
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/Translations.md)

# WebSocket Support
Two-way, asynchronous client for `ws://` and `wss://`. Callbacks run on the game thread.
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/WebSocket.md) and the [sample plugin](SamplePlugin/test_websocket.as).

```angelscript
WebSocketClient@ g_Socket;

void PluginInit()
{
	g_Module.ScriptInfo.SetAuthor("Test");
	g_Module.ScriptInfo.SetContactInfo("test");

	@g_Socket = WebSocketClient("wss://echo.websocket.org/");

	g_Socket.OnOpen(function(ws) {
		ws.Send("plain text");
		//sends {"event":"score","data":{...}}
		ws.Emit("score", dictionary = {{"name", "gordon"}, {"score", 10}});
	});

	//every message, as text
	g_Socket.OnMessage(function(ws, message) {
		g_EngineFuncs.ServerPrint("message: " + message + "\n");
	});

	//only messages whose "event" is "score", as JValue
	g_Socket.OnMessage("score", function(ws, data) {
		g_EngineFuncs.ServerPrint("score: " + data.Path("/score").GetInt() + "\n");
	});

	g_Socket.OnError(function(ws, error) {
		g_EngineFuncs.ServerPrint("error: " + error + "\n");
	});

	g_Socket.OnClose(function(ws, code, reason) {
		g_EngineFuncs.ServerPrint("closed: " + code + " " + reason + "\n");
	});

	//reconnect unless the script itself calls Close()
	g_Socket.AutoReconnect = true;
	g_Socket.AutoReconnectTimeout = 5000; //ms
	g_Socket.AutoReconnectCount = 0;      //0 = unlimited

	g_Socket.Connect();
}
```

# MySql Support
[SEE](https://github.com/ltibm/SvenEnhancer/blob/master/MySql.md)

# Changelog
## v1.27
- Added translations: `SE_LANG`, `"Key".Tr(player, params)`, `SE.LangParam` and `%L` for `SE.Printf` / `SE.Sprintf`. See [Translations](Translations.md).
- Fixed `SE.Interpolate` / `Fmt` scanning inserted values again: a value such as `{user}` could hang the server.
- Added `SE.GetRawSayText()` (**1.27 and later**): inside a say hook, the chat text as the engine received it, before the game can cut trailing non ASCII letters.
- DiscordBridge: Turkish letters at the end of a message are kept, map and player count in the bot status, English and Turkish, tabbed permissions in the panel.
## v1.26
- MySQL now uses the MariaDB client library that ships with the game, no extra library is needed in `se_libs`.
- Added query parameters (`@name`, `?`) and background queries (`ExecuteAsync`) to MySQL.
- Added the DiscordBridge plugin.
- Fixed `SE.Voice_AdminOnly` muting admins instead of the other players.
- Fixed memory leaks and crash risks in callbacks, message hooks, module unloading, JSON and SQLite.

# Requirements
https://github.com/metamod-svencoop/metamod-svencoop

**For Linux**: asext.so

**For Windows**: asext.dll

# Installing
Shutdown server
If metamod-fallGuys is not installed, download and install it, then copy it into the **addons** folder.
Download latest version of **SvenEnhancer** and extrat to **svencoop** folder,
open plugins.ini from **svencoop/addons/metamod** and put if not exists;

**v1.26 and later**:
```
lin32 addons/metamod/dlls/linux/SvenEnhancer.so

win32 addons/metamod/dlls/win32/SvenEnhancer.dll

lin64 addons/metamod/dlls/linux64/SvenEnhancer.so (untested)

win64 addons/metamod/dlls/win64/SvenEnhancer.dll (untested)
```

**v1.20 and later** (new format):
```
lin32 addons/metamod/dlls/linux/SvenEnhancer.so

win32 addons/metamod/dlls/win32/SvenEnhancer.dll
```

**Older versions:**
```
win32 addons/metamod/dlls/SvenEnhancer.dll

linux addons/metamod/dlls/SvenEnhancer.so
```
save and start server again.


# Features
SvenEnhancer provides some AngelScript enhancements for SvenCoop. The current features are listed below:

- JSON support for the game has been added using the nlohmann::json library.
- And most importantly, serialize and deserialize support has been added in a way similar to the .NET JSON library, you can convert your classes directly to JSON or populate your class from JSON data.
- Added Interpolate functions for interpolating strings
- A globals variable has been added, which can be used by all plugins
- For more details, you can check the SamplePlugin folder

# File functions
```angelscript
//Check file is exists;
bool exists = SE_FILE.Exists("scripts/plugins/mycfg.ini");

//Check path is directory
bool isDir = SE_FILE.IsDirectory("scripts/plugins");

//Get files from directory
//array<string>& GetFiles(string&in path, bool includeDirectory = false, string&in filter = \"\", bool recursive = false);
//Fiter must be regex pattern
array<string> files = SE_FILE.GetFiles("scripts");
SE.Printf("Total files: %d\n", files.length());
```

# String Formats Like printf and sprintf
```angelscript
	//All print and sprint commands max parameters limit is 10
	//Printing to console
	SE.Printf("%-15s, %d, %f, %s %d\n", "Test", 16374, 161.0f, "Same", 3144);

	//Executing server command
	SE.Commandf("%s %d\n", "sv_cheats", 255);

	//String formattting
	string formatted = SE.Sprintf("%s %d\n", "sv_cheats", 255);
```

# Globals
 ```angelscript
    //Global property
    //SvenEnhancer@ SE

    //you can check version
    //string& get_VERSION() const
    string version = SE.VERSION;

    //string& Interpolate(string& in input, dictionary@ params)
    //excepted: Number: 1903.01, Text: string
    string interpolate = SE.Interpolate("Number: {Param1:.2f}, Text: {Param2}", {{"Param1", 1903.01}, {"Param2", "string"}}):

    //JValue@ JsonParse(string& in input)
    JValue@ simpleJson = SE.JsonParse("{\"Name\": "\"Ibm\"}");

    //json content
    string jsonResult = simpleJson.ToString();

    //parse from dictionary, class and array supported
    //JValue@ JsonParseFromObject(?&in obj)
  	dictionary@ t = {
  		{"name", "Jhon"},
  		{"age", 30},
  	};
    JValue@ serialized = SE.JsonParseFromObject(t);
    string serializedJson = serialized.ToString();
    
    //parse from file
    //JValue@ JsonParseFromFile(string& in path)
    JValue@ serialized = SE.JsonParseFromFile("path_to_.json");


    //const int JOPT_READ
    //const int JOPT_WRITE
    //const int JOPT_READWRITE
    //For serializing and deserializing options.
  ```

# Examples
```angelscript
  //For interpolation
  string interpolate = SE.Interpolate("Number: {Param1:.2f}, Text: {Param2}", {{"Param1", 1903.01}, {"Param2", "string"}}):


  //For serializing class
  class MyTestClass
  {
    	int age;
  	  string name;
	    array<string> testStringList;
  }

    MyTestClass@ myTestClass = MyTestClass(); //Or MyTestClass myTestClass;
    myTestClass.age = 99;
    myTestClass.name = "Jhon Does";
  	myTestClass.testStringList.insertLast("t1");
  	myTestClass.testStringList.insertLast("t2");
  	myTestClass.testStringList.insertLast("t3");

    JValue@ serializedmyTestClass = SE.JsonParseFromObject(member);
    //Serialized json result
    string myTestJsonResult = serializedmyTestClass.ToString();
    //For deserializing class
    MyTestClass myTestClass2; //Or MyTestClass@ myTestClass2 = MyTestClass();
    //You must use handler for true result, otherwise result may empty or default
    //All json variables passed to myTestClass2
    serializedmyTestClass.Deserialize(@myTestClass2);

    //Some json options
    string jsonBody = "{\"age\":30,\"name\":\"Jan\"}";
  	JValue@ json = SE.JsonParse(jsonBody);
    //Use json path
    JValue@ age = json.Path("/age");
    //or GetBool(), GetDouble()
    int age = age.GetInt();

    //Check json key
    bool existsKey = json.ContainsKey("skills");

  //for clear all member
    json.Clear();


    //Json Config support for serializing and deserializing classes

    //This plugin use JSerializeConfig class
    //JSerializeConfig@ Ignore(string& in name, int flags = JOPT_READWRITE) const
    //JSerializeConfig@ PropName(string& in name, string& in _alias, int flags = JOPT_READWRITE) const
    //JSerializeConfig@ Clear() const

    //Before performing serialize/deserialize operations, if defined in your class, the following method will always be called:
    //void __JSConfig(JSerializeConfig@ config)

    //for Example

    class MyClass2
    {
        int _m_points;
        string Rank;
        sting name;
        int Points 
        { 
          get const 
          { 
            return _m_points; 
          } 
          set 
          { 
            _m_points = value; 
          }
        }
      	void __JSConfig(JSerializeConfig@ config)
      	{
          //DEFAULTS JOPT_READWRITE
      		config
      		.Ignore("_m_points") //_mpoints property is ignored 
          .Ignore("Rank", JOPT_READ) //Rank property can serialize but cant deserialize
          .PropName("name", "Name");
      	}
    }

```


# Json Serializing / Deserializing Supports
- int
- double
- bool
- DateTime (with unixtimestamp)
- dictionary
- array
- string
