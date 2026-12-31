# SvenEnhancer MySql Support
MySQL features use the MariaDB client library that ships with the game: `svencoop/libmariadb.dll` on Windows, `svencoop/dlls/libmariadb.so` on Linux. Nothing has to be installed in `se_libs`.
On Linux that library also needs the 32-bit OpenSSL 1.0 files (`libssl.so.1.0.0`, `libcrypto.so.1.0.0`).

Because the 32-bit version does not support the legacy authentication method, accounts using caching_sha2_password cannot be logged into. To be able to log in, you must use the mysql_native_password authentication method.
For example for mysql_native_password
```SQL
CREATE USER 'sven'@'localhost'
IDENTIFIED WITH mysql_native_password BY '1234';
FLUSH PRIVILEGES;
```

For Update

```SQL
ALTER USER 'sven'@'localhost'
IDENTIFIED WITH mysql_native_password BY '1234';
FLUSH PRIVILEGES;
```

After this process, the server will be in a state where it can be connected to.


# Parameters and background queries
```angelscript
bool Query(const string &in query, dictionary@ params);
array<MySqlRow@>@ Execute(const string &in query, dictionary@ params = null); // null on error, see GetError()
void MySqlResultCallback(array<MySqlRow@>@ rows, any@ userdata = null);      // rows is null on error
bool ExecuteAsync(const string &in query, MySqlResultCallback@ callback, any@ userdata = null);
bool ExecuteAsync(const string &in query, dictionary@ params, MySqlResultCallback@ callback, any@ userdata = null);
```

Parameters come from a dictionary. `@name` takes the value of the key `name`; `?` takes the keys `"1"`, `"2"`, ... in order, and `?2` takes the key `"2"`.
Strings are escaped and quoted for you, so do not put quotes around a placeholder. Numbers, bool, enum, string, DateTime (sent as `'YYYY-MM-DD HH:MM:SS'`, UTC) and null handles are supported.
An `@name` that has no value is left in the query, because MySQL uses it for user variables. A `?` without a value makes the query fail.

```angelscript
connection.Query("INSERT INTO users (name, level) VALUES (@name, @level)", {{"name", "O'Brien"}, {"level", 10}});

array<MySqlRow@>@ rows = connection.Execute("SELECT * FROM users WHERE level > ? AND name <> ?", {{"1", 5}, {"2", "x"}});

connection.ExecuteAsync("SELECT * FROM users WHERE name = @name", {{"name", "Sven"}}, @OnUsers);

void OnUsers(array<MySqlRow@>@ rows, any@ userdata = null)
{
    if (rows is null)
        return; // the error is printed to the server console
    for (uint i = 0; i < rows.length(); i++)
        g_EngineFuncs.ServerPrint(rows[i].GetString("name") + "\n");
}
```

`ExecuteAsync` returns at once and does not stop the game. It uses a second connection to the server, so session settings, transactions and `LAST_INSERT_ID()` are not shared with `Query`. The queries of one `MySqlConnection` run in the order they were queued. Callbacks arrive during a map frame.

# MySql For Angelscript
[Sample Plugin](https://github.com/ltibm/SvenEnhancer/blob/master/SamplePlugin/test_mysql.as)
