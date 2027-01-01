// TurboJedi, Turbo Journald Interface
// https://github.com/cyanide-burnout/TurboJedi
// Artem Prilutskiy, 2026-2027

// Interface of Lua: on('invoke'), the methods of the plugins for Invoke() of the bus, what they do and their arguments

#include "ScriptPrivate.h"

std::map<std::pair<std::string, std::string>, PluginMethod> descriptions;  // Of on('invoke') by plugin and name
static const JournalFilter machine = { };     // The journal of this machine, of a method called without a window

// A text field of the options of on('invoke'): false and the error for one of another type, true for none or a text
static bool GetMethodText(lua_State* state, int index, const char* name, std::string& value, std::string& error)
{
  bool done;

  lua_pushstring(state, name);
  lua_rawget(state, index);
  done = lua_isnil(state, -1) || GetString(state, -1, value);
  lua_pop(state, 1);

  if (!done)
  {
    error = std::string(name) + " is a text";
  }

  return done;
}

// An argument of the options of on('invoke'), at the top of the stack under its name: its type, what it is, whether
// it has to be given
static bool ReadMethodArgument(lua_State* state, PluginArgument& argument, std::string& error)
{
  int index;
  int type;

  index = lua_gettop(state);

  if (lua_type(state, index) != LUA_TTABLE)
  {
    error = "argument " + argument.name + " is a table of type, description and required";
    return false;
  }

  if ((!GetMethodText(state, index, "type", argument.type, error)) ||
      (!GetMethodText(state, index, "description", argument.description, error)))
  {
    error = "argument " + argument.name + ": " + error;
    return false;
  }

  if ((argument.type != "s") && (argument.type != "u") && (argument.type != "i") && (argument.type != "t") &&
      (argument.type != "x") && (argument.type != "b") && (argument.type != "d") && (argument.type != "as") &&
      (argument.type != "a{sv}") && (argument.type != "aa{sv}"))
  {
    error = "argument " + argument.name + " has type s, u, i, t, x, b, d, as, a{sv} or aa{sv}, not '" + argument.type + "'";
    return false;
  }

  lua_pushliteral(state, "required");
  type              = lua_rawget(state, index);
  argument.required = lua_toboolean(state, -1);
  lua_pop(state, 1);

  if ((type != LUA_TNIL) &&
      (type != LUA_TBOOLEAN))
  {
    error = "required of argument " + argument.name + " is true or false";
    return false;
  }

  return true;
}

// The options of on('invoke') at the index: what the method does, its effect and its arguments. A method without them
// changes the system for all a caller knows
static bool ReadMethodOptions(lua_State* state, int index, PluginMethod& method, std::string& error)
{
  method.effect   = "system";
  method.declared = false;

  if (lua_isnone(state, index) ||
      lua_isnil(state, index))
  {
    return true;
  }

  if (lua_type(state, index) != LUA_TTABLE)
  {
    error = "the options are a table of description, effect and arguments";
    return false;
  }

  if ((!GetMethodText(state, index, "description", method.description, error)) ||
      (!GetMethodText(state, index, "effect", method.effect, error)))
  {
    return false;
  }

  if ((method.effect != "none") &&
      (method.effect != "screen") &&
      (method.effect != "system"))
  {
    error = "effect is 'none', 'screen' or 'system', not '" + method.effect + "'";
    return false;
  }

  lua_pushliteral(state, "arguments");

  if (lua_rawget(state, index) == LUA_TNIL)
  {
    lua_pop(state, 1);
    return true;
  }

  if (lua_type(state, -1) != LUA_TTABLE)
  {
    lua_pop(state, 1);
    error = "arguments is a table of the arguments by their names";
    return false;
  }

  // Its arguments are checked now, an empty table as well: such a method takes no values
  method.declared = true;

  for (lua_pushnil(state); lua_next(state, -2) != 0; lua_pop(state, 1))
  {
    PluginArgument argument;

    if (lua_type(state, -2) != LUA_TSTRING)
    {
      lua_pop(state, 3);
      error = "the arguments are named by texts";
      return false;
    }

    argument.name     = lua_tostring(state, -2);
    argument.required = false;

    if (argument.name.empty() ||
        (argument.name[0] == '_'))
    {
      // The keys of TurboJedi, _window of the window a method runs in
      lua_pop(state, 3);
      error = "argument '" + argument.name + "': a name beginning with _ is of TurboJedi, an empty one of nothing";
      return false;
    }

    if (!ReadMethodArgument(state, argument, error))
    {
      lua_pop(state, 3);
      return false;
    }

    method.arguments.push_back(argument);
  }

  lua_pop(state, 1);

  // In the order of their names, a table of Lua has none of its own
  std::sort(method.arguments.begin(), method.arguments.end(), [] (const PluginArgument& one, const PluginArgument& other)
  {
    return one.name < other.name;
  });

  return true;
}

// Methods of a plugin that has failed to load: it offers nothing, as if it had none
void ForgetPluginMethods(const std::string& name)
{
  lua_getfield(state, LUA_REGISTRYINDEX, METHODS);
  lua_pushnil(state);
  lua_setfield(state, -2, name.c_str());
  lua_pop(state, 1);

  for (std::map<std::pair<std::string, std::string>, PluginMethod>::iterator item = descriptions.begin(); item != descriptions.end(); )
  {
    item = (item->first.first == name) ? descriptions.erase(item) : std::next(item);
  }
}

// on('invoke', name, func, options): func(values, context) for Invoke() of the bus, the table it returns is the
// answer; the options tell what it does
int OnInvoke(lua_State* state)
{
  std::string error;
  PluginMethod method;

  if ((lua_type(state, 1) != LUA_TSTRING) ||
      (lua_type(state, 2) != LUA_TFUNCTION))
  {
    return Fail(state, "on('invoke') takes a name, a function and its options");
  }

  method.plugin = plugin;
  method.method = lua_tostring(state, 1);

  if (!ReadMethodOptions(state, 3, method, error))
  {
    return Fail(state, "on('invoke') of %s: %s", method.method.c_str(), error.c_str());
  }

  descriptions[{ plugin, method.method }] = method;
  lua_getfield(state, LUA_REGISTRYINDEX, METHODS);

  if (lua_getfield(state, -1, plugin.c_str()) != LUA_TTABLE)
  {
    // The first method of the plugin
    lua_pop(state, 1);
    lua_newtable(state);
    lua_pushvalue(state, -1);
    lua_setfield(state, -3, plugin.c_str());
  }

  lua_pushvalue(state, 2);
  lua_setfield(state, -2, lua_tostring(state, 1));
  lua_pop(state, 2);

  return 0;
}

std::vector<const PluginMethod*> ListPluginMethods()
{
  std::vector<const PluginMethod*> list;

  for (const std::pair<const std::pair<std::string, std::string>, PluginMethod>& item : descriptions)
  {
    list.push_back(&item.second);
  }

  return list;
}

const PluginMethod* FindPluginMethod(const std::string& name, const std::string& method)
{
  std::map<std::pair<std::string, std::string>, PluginMethod>::const_iterator item;

  item = descriptions.find({ name, method });
  return (item != descriptions.end()) ? &item->second : nullptr;
}

int InvokePluginMethod(const std::string& name, const std::string& method, sd_bus_message* call, sd_bus_message* reply, JournalView* view, int64_t deadline, std::string& error)
{
  int base;
  int result;
  bool done;
  int64_t late;

  if (!IsPluginIdle())
  {
    // The bus waits for it, this is not reached
    error = "Lua is busy";
    return PLUGIN_METHOD_FAILED;
  }

  base = lua_gettop(state);

  lua_pushcfunction(state, Trace);
  lua_getfield(state, LUA_REGISTRYINDEX, METHODS);

  if ((lua_getfield(state, -1, name.c_str()) != LUA_TTABLE) ||
      (lua_getfield(state, -1, method.c_str()) != LUA_TFUNCTION))
  {
    lua_settop(state, base);
    return PLUGIN_METHOD_NONE;
  }

  // Trace, the function, the values of the caller as a table, the context of the window
  lua_replace(state, base + 2);
  lua_settop(state, base + 2);

  if ((result = PushDBusValue(state, call)) <= 0)
  {
    error = std::string("the values cannot be read: ") + strerror((result < 0) ? -result : EBADMSG);
    lua_settop(state, base);
    return PLUGIN_METHOD_FAILED;
  }

  for (lua_pushnil(state); lua_next(state, base + 3) != 0; )
  {
    // The keys of TurboJedi are not of the method, the bus has taken them
    lua_pop(state, 1);

    if ((lua_type(state, -1) == LUA_TSTRING) &&
        (lua_tostring(state, -1)[0] == '_'))
    {
      lua_pushvalue(state, -1);
      lua_pushnil(state);
      lua_rawset(state, base + 3);
    }
  }

  if (view != nullptr) PushWindowContext(state, view);
  else                 PushContext(state, machine);

  // As an action of the window: its journal is the one queries, marks and watches take
  phase   = PHASE_ACTION;
  plugin  = name;
  origin  = view;
  basis   = (view != nullptr) ? &view->getFilter() : &machine;
  invoked = deadline;
  done    = (lua_pcall(state, 2, 1, base + 1) == LUA_OK);
  phase   = PHASE_IDLE;
  origin  = nullptr;
  basis   = nullptr;
  invoked = 0;

  if ((late = GetQueryMilliseconds() - deadline) > 0)
  {
    // Past the 30 seconds of the call: a caller that keeps to them has given up, the answer may go nowhere
    LogConsole(name, "method " + method + " has answered " + std::to_string((late + 999) / 1000) + " s past the 30 s of its call", true);
  }

  if (!done)
  {
    error = GetError(state);
    lua_settop(state, base);
    return PLUGIN_METHOD_FAILED;
  }

  if (lua_isnil(state, -1))
  {
    // No answer is an empty one
    lua_pop(state, 1);
    lua_newtable(state);
  }

  if (!AppendValue(state, lua_gettop(state), "a{sv}", reply, error))
  {
    error = "the answer is not a{sv}: " + error;
    lua_settop(state, base);
    return PLUGIN_METHOD_FAILED;
  }

  lua_settop(state, base);
  return PLUGIN_METHOD_DONE;
}

// methods(): the methods of the plugins loaded as on('invoke') has told them, a list of { plugin, method, description,
// effect, arguments } in the order of plugin and name, arguments by their names as the options give them, nil for a
// method that has not told them; a plugin chooses by them what to call
int GetMethods(lua_State* state)
{
  int number;

  number = 0;
  lua_createtable(state, descriptions.size(), 0);

  for (const std::pair<const std::pair<std::string, std::string>, PluginMethod>& item : descriptions)
  {
    const PluginMethod& method = item.second;

    lua_createtable(state, 0, 5);
    lua_pushlstring(state, method.plugin.data(), method.plugin.size());
    lua_setfield(state, -2, "plugin");
    lua_pushlstring(state, method.method.data(), method.method.size());
    lua_setfield(state, -2, "method");
    lua_pushlstring(state, method.effect.data(), method.effect.size());
    lua_setfield(state, -2, "effect");

    if (!method.description.empty())
    {
      lua_pushlstring(state, method.description.data(), method.description.size());
      lua_setfield(state, -2, "description");
    }

    if (method.declared)
    {
      lua_createtable(state, 0, method.arguments.size());

      for (const PluginArgument& argument : method.arguments)
      {
        lua_createtable(state, 0, 3);
        lua_pushlstring(state, argument.type.data(), argument.type.size());
        lua_setfield(state, -2, "type");
        lua_pushboolean(state, argument.required);
        lua_setfield(state, -2, "required");

        if (!argument.description.empty())
        {
          lua_pushlstring(state, argument.description.data(), argument.description.size());
          lua_setfield(state, -2, "description");
        }

        lua_setfield(state, -2, argument.name.c_str());
      }

      lua_setfield(state, -2, "arguments");
    }

    lua_rawseti(state, -2, ++ number);
  }

  return 1;
}

// A value of Lua at the index that fits a type of an argument as a value of the bus would, pushed as the method gets
// it: a number without a fraction for an integer when it fits, any number for d, a list of texts for as, any table for
// a{sv}, a list of tables for aa{sv}. False and nothing pushed for one that does not fit
static bool PushArgument(lua_State* state, int index, const std::string& type)
{
  int kind;
  int exact;
  lua_Integer count;
  lua_Integer number;

  kind = lua_type(state, index);

  if (((type == "s")     && (kind == LUA_TSTRING))  ||
      ((type == "b")     && (kind == LUA_TBOOLEAN)) ||
      ((type == "d")     && (kind == LUA_TNUMBER))  ||
      ((type == "a{sv}") && (kind == LUA_TTABLE)))
  {
    lua_pushvalue(state, index);
    return true;
  }

  if ((type == "as") ||
      (type == "aa{sv}"))
  {
    if (kind != LUA_TTABLE)
    {
      return false;
    }

    // Texts, or tables, at the keys from 1 to its length, nothing else
    count = lua_rawlen(state, index);

    for (lua_pushnil(state); lua_next(state, index) != 0; lua_pop(state, 1))
    {
      if ((!lua_isinteger(state, -2)) ||
          (lua_tointeger(state, -2) < 1) ||
          (lua_tointeger(state, -2) > count) ||
          (lua_type(state, -1) != ((type == "as") ? LUA_TSTRING : LUA_TTABLE)))
      {
        lua_pop(state, 2);
        return false;
      }
    }

    lua_pushvalue(state, index);
    return true;
  }

  if (kind != LUA_TNUMBER)
  {
    // A text of digits is no integer here, the bus would not take it either
    return false;
  }

  number = lua_tointegerx(state, index, &exact);

  if ((!exact) ||
      ((type == "i") && ((number < INT32_MIN) || (number > INT32_MAX))) ||
      ((type == "u") && ((number < 0) || (number > UINT32_MAX))) ||
      ((type == "t") && (number < 0)))
  {
    return false;
  }

  lua_pushinteger(state, number);
  return true;
}

// The values of invoke() at the index checked as CheckValues() checks the ones of the bus, a table of them for the
// method pushed: the integers as integers. False, nothing pushed and why for a key of TurboJedi, a value the method
// does not take or an argument it needs and has not got; a method that has not told its arguments takes any values
static bool PushValues(lua_State* state, int index, const PluginMethod& method, std::string& error)
{
  int base;
  int top;
  const char* key;
  std::set<std::string> given;
  std::vector<PluginArgument>::const_iterator argument;

  base = lua_gettop(state);
  lua_newtable(state);

  if ((!lua_isnil(state, index)) &&
      (lua_type(state, index) != LUA_TTABLE))
  {
    lua_settop(state, base);
    error = "the values are a table";
    return false;
  }

  // Nil is no values
  if (lua_isnil(state, index)) lua_newtable(state);
  else                         lua_pushvalue(state, index);

  lua_replace(state, index);

  for (lua_pushnil(state); lua_next(state, index) != 0; lua_pop(state, 1))
  {
    top = lua_gettop(state);

    if (lua_type(state, top - 1) != LUA_TSTRING)
    {
      lua_settop(state, base);
      error = "the values are named by texts";
      return false;
    }

    key = lua_tostring(state, top - 1);

    if (key[0] == '_')
    {
      lua_settop(state, base);
      error = std::string("the keys beginning with _ are of TurboJedi, ") + key + " goes to no method";
      return false;
    }

    lua_pushvalue(state, top - 1);

    if (!method.declared)
    {
      lua_pushvalue(state, top);
      lua_rawset(state, base + 1);
      continue;
    }

    argument = std::find_if(method.arguments.begin(), method.arguments.end(), [key] (const PluginArgument& item)
    {
      return item.name == key;
    });

    if (argument == method.arguments.end())
    {
      error = "method " + method.method + " of plugin " + method.plugin + " takes no argument " + key;
      lua_settop(state, base);
      return false;
    }

    if (!PushArgument(state, top, argument->type))
    {
      error = "argument " + argument->name + " is " + argument->type + ", the value given is not";
      lua_settop(state, base);
      return false;
    }

    lua_rawset(state, base + 1);
    given.insert(argument->name);
  }

  for (const PluginArgument& item : method.arguments)
  {
    if (item.required && (given.count(item.name) == 0))
    {
      lua_settop(state, base);
      error = "method " + method.method + " of plugin " + method.plugin + " needs argument " + item.name;
      return false;
    }
  }

  return true;
}

// invoke(plugin, method, values): a method of on('invoke') called from Lua as Invoke() of the bus calls it, its values
// checked the same way, run in the window of the action that calls it and as of its own plugin, watches and timers it
// sets are of that plugin. Its answer, the table it returns, an empty one for nothing; nil and why for a method there
// is not, values it does not take or an error it has raised. Whether to call it by its effect is for the caller
int InvokeMethod(lua_State* state)
{
  int base;
  bool done;
  std::string name;
  std::string method;
  std::string error;
  std::string caller;
  const PluginMethod* description;

  if ((phase & (PHASE_ACTION | PHASE_LINE)) == 0)
  {
    return luaL_error(state, "a method is invoked by an action or the action of a line of a watch, it runs in its window");
  }

  lua_settop(state, 3);

  if ((lua_type(state, 1) != LUA_TSTRING) ||
      (lua_type(state, 2) != LUA_TSTRING))
  {
    return Fail(state, "invoke() takes the name of a plugin, the name of its method and the values");
  }

  name   = lua_tostring(state, 1);
  method = lua_tostring(state, 2);
  base   = lua_gettop(state);

  lua_pushcfunction(state, Trace);
  lua_getfield(state, LUA_REGISTRYINDEX, METHODS);

  if (((description = FindPluginMethod(name, method)) == nullptr) ||
      (lua_getfield(state, -1, name.c_str()) != LUA_TTABLE) ||
      (lua_getfield(state, -1, method.c_str()) != LUA_TFUNCTION))
  {
    lua_settop(state, base);
    lua_pushnil(state);
    lua_pushstring(state, ("plugin " + name + " has no method " + method).c_str());
    return 2;
  }

  // Trace, the function, the values checked, the context of the window
  lua_replace(state, base + 2);
  lua_settop(state, base + 2);

  if (!PushValues(state, 3, *description, error))
  {
    lua_settop(state, base);
    lua_pushnil(state);
    lua_pushstring(state, error.c_str());
    return 2;
  }

  if (origin != nullptr) PushWindowContext(state, origin);
  else                   PushContext(state, (basis != nullptr) ? *basis : machine);

  caller = plugin;
  plugin = name;
  done   = (lua_pcall(state, 2, 1, base + 1) == LUA_OK);
  plugin = caller;

  if (!done)
  {
    error = GetError(state);
    lua_settop(state, base);
    lua_pushnil(state);
    lua_pushstring(state, error.c_str());
    return 2;
  }

  if (lua_isnil(state, -1))
  {
    // No answer is an empty one
    lua_pop(state, 1);
    lua_newtable(state);
  }

  return 1;
}
