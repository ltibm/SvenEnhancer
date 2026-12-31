MySqlConnection@ connection;
void PluginInit()
{
	g_EngineFuncs.ServerPrint("\r\nSE MySql Plugin\r\n");
	g_EngineFuncs.ServerPrint("\r\nSE version: " + SE.VERSION + "\r\n");


	g_Module.ScriptInfo.SetAuthor( "Test" );
	g_Module.ScriptInfo.SetContactInfo( "test" );
	MySqlConnectionConfig config;
	config.Host = "127.0.0.1";
	//No need to set if mysql server using 3306;
	config.Port = 3306;
	config.Username = "root";
	config.Password = "1234";
	config.Database = "svenDB";

	@connection = SE.MySql_CreateConnection(config);
	if(@connection !is null)
	{
		if(connection.Open())
		{
			DropTable();
			CreateTable();
			InsertTest();
			UpdateTest();
			SelectTest();
			ParameterTest();
			AsyncTest();
		}
		else{
			g_EngineFuncs.ServerPrint(SE.Interpolate("\r\nError {error} \r\n", {{"error", connection.GetError()}}));
		}
	}
	else{
		g_EngineFuncs.ServerPrint("\r\nSE Mysql Not Loaded\r\n");

	}
}
void DropTable()
{
	connection.Query("DROP TABLE IF EXISTS testSvenUser");
}
void CreateTable()
{
	connection.Query("CREATE TABLE IF NOT EXISTS testSvenUser (Id INT AUTO_INCREMENT PRIMARY KEY, Name VARCHAR(100), Level INT);");
}
void InsertTest()
{
	if(connection.Query("INSERT INTO testSvenUser (Name, Level) VALUES ('Sven', 10), ('Enhancer', 20), ('SvenEnhancer', 30), ('SvenCoop', 30);"))
	{
		g_EngineFuncs.ServerPrint(SE.Interpolate("\r\n{rows} Inserted\r\n", {{"rows", connection.AffectedRows()}}));
	}
}
void UpdateTest()
{
	//values are escaped and quoted for you, no quotes around @name
	connection.Query("UPDATE testSvenUser SET Level = @level WHERE Name = @name", {{"level", 40}, {"name", "SvenCoop"}});
}
void SelectTest()
{
	if(connection.Query("SELECT * FROM testSvenUser Order By Level DESC  LIMIT 10"))
	{
		MySqlStoreResult@ results = connection.StoreResult();
		if(@results !is null)
		{
			MySqlRow@ row = results.FetchRow();
			while(@row !is null)
			{
				int level = row.GetInt("Level"); //OR COLUMN Index
				string name = row.GetString("Name");
				int id = row.GetInt("Id");
				g_EngineFuncs.ServerPrint(SE.Interpolate("\r\nId: {id}, Name: {name}, Level :{level}\r\n", {{"id", id}, {"name", name}, {"level", level}}));
				@row = results.FetchRow();
			}
			results.Free();
		}
	}
}
void ParameterTest()
{
	//? takes the keys "1", "2", ... in order, ?2 takes the key "2"
	connection.Query("INSERT INTO testSvenUser (Name, Level) VALUES (?, ?)", {{"1", "O'Brien"}, {"2", 25}});

	//Execute returns the rows directly, null means the query failed
	array<MySqlRow@>@ rows = connection.Execute("SELECT Name, Level FROM testSvenUser WHERE Level >= @min ORDER BY Level", {{"min", 25}});
	if(rows is null)
	{
		g_EngineFuncs.ServerPrint("\r\nError " + connection.GetError() + "\r\n");
		return;
	}
	PrintRows("Level >= 25", rows);
}
void AsyncTest()
{
	//does not stop the game, the callback runs later
	connection.ExecuteAsync("SELECT Name, Level FROM testSvenUser WHERE Name = ?", {{"1", "Sven"}}, @OnUsers);

	//userdata is handed back to the callback
	any@ title = any();
	title.store(string("all users"));
	connection.ExecuteAsync("SELECT Name, Level FROM testSvenUser ORDER BY Id", @OnUsers, title);

	//pass null as callback if the result does not matter
	connection.ExecuteAsync("UPDATE testSvenUser SET Level = Level + 1 WHERE Name = @name", {{"name", "Sven"}}, null);
}
void OnUsers(array<MySqlRow@>@ rows, any@ userdata = null)
{
	//the error is already printed to the server console
	if(rows is null)
		return;
	string title = "async";
	if(userdata !is null)
		userdata.retrieve(title);
	PrintRows(title, rows);
}
void PrintRows(const string &in title, array<MySqlRow@>@ rows)
{
	g_EngineFuncs.ServerPrint("\r\n" + title + ": " + rows.length() + " row(s)\r\n");
	for(uint i = 0; i < rows.length(); i++)
	{
		g_EngineFuncs.ServerPrint(SE.Interpolate("Name: {name}, Level: {level}\r\n", {{"name", rows[i].GetString("Name")}, {"level", rows[i].GetInt("Level")}}));
	}
}
void PluginExit()
{
	if(@connection !is null){
		connection.Close();
	}
}