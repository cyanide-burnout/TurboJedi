-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026

-- What a model does with the journal besides reading the entries it has been given: the tools it calls to read more of
-- it before it answers, and the windows it suggests at the end of an answer, which become lines of the watch of the job.
-- Both are of the journal of the job, the one of the window it has been asked from

local plugin  = (...):match('^[^.]+')
local cjson   = require('cjson')
local request = require(plugin .. '.request')

local line = request.line

local M = { }

-- Other plugins give the model tools of their own, they share the globals of Lua: an item of Arrakis.tools, { name,
-- description, parameters, reads, effect, run = func }, offered after the ones of the journal while the engine has
-- tools, and only when its effect is 'none', it only reads: the model reads the journal, which anyone on the machine
-- writes to, so that a text there would call a tool that changes something. effect is a promise of the plugin as of a
-- method of on('invoke'), 'screen' and 'system' as well, 'system' when not told. func(arguments, context) gives the
-- text of the result, an error as 'error: ...', one it raises told so as well: context.budget is the characters it
-- keeps within, context.line(entry) the line of an entry as the request has it, context.number(entry) its number in the
-- job, a new one after the ones the job has, so that the answer names it and it becomes a line of the watch. reads
-- tells what it reads, the bookmarks for one, in the status of the watch and in Status of arrakis. Bookmarks adds
-- bookmark_topics, find_bookmarks and read_bookmark. Made by whichever plugin comes first, read at every request
Arrakis       = Arrakis       or { }
Arrakis.tools = Arrakis.tools or { }

M.ROUNDS = 8  -- Turns of calls a model makes for one answer, then it answers with what it has

local LIMIT  = 100  -- Entries one call reads at most
local VALUES = 200  -- Values of a field told at most

local LEVELS = { 'emerg', 'alert', 'crit', 'err', 'warning', 'notice', 'info', 'debug' }
local LEVEL  = { }
for _, name in ipairs(LEVELS) do LEVEL[name] = true end

local FIELD = '^[A-Z0-9_]+$'

-- The filter of a call or of a window: { unit, identifier, matches, priority, text, since, until }
local FILTER = {
  unit       = { type = 'string', description = '_SYSTEMD_UNIT, as nginx.service' },
  identifier = { type = 'string', description = 'SYSLOG_IDENTIFIER, as sshd' },
  matches    = { type = 'object', additionalProperties = { type = 'string' },
                 description = 'Other fields of the journal to their values, as {"_PID": "1234"} or {"_BOOT_ID": "..."}' },
  priority   = { type = 'string', enum = LEVELS, description = 'This level and the more important ones' },
  text       = { type = 'string', description = 'A text the messages have' },
  since      = { type = 'string', description = 'The first time, as YYYY-MM-DD HH:MM:SS' },
  ['until']  = { type = 'string', description = 'The last time, as YYYY-MM-DD HH:MM:SS' },
}

local function properties(more)
  local all = { }
  for name, value in pairs(FILTER) do all[name] = value end
  for name, value in pairs(more) do all[name] = value end
  return all
end

M.TOOLS = {
  {
    name        = 'read_journal',
    description = 'Read entries of the journal of this server, of a filter. Gives numbered lines as the entries of the ' ..
                  'request are, the numbers go on from theirs, so name them the same way. Without around the newest ' ..
                  'entries of the filter, in the order of time',
    parameters  = { type = 'object', properties = properties({
      around = { type = 'integer', description = 'The number of an entry, as 3 for [3]: the entries of the filter just before and after it' },
      limit  = { type = 'integer', description = 'Entries at most, 40 when not given, 100 at most' },
    }) },
  },
  {
    name        = 'field_values',
    description = 'The values a field has in the journal of this server, as journalctl -F tells them: the units, the ' ..
                  'programs, the boots, the hosts',
    parameters  = { type = 'object', required = { 'field' }, properties = {
      field = { type = 'string', description = 'A field of the journal, as _SYSTEMD_UNIT, SYSLOG_IDENTIFIER or _BOOT_ID' },
    } },
  },
}

-- The options of query() and open() of a filter, or nil and what is wrong with it
local function filter(arguments)
  local options = { }
  local matches = { }
  local any     = false

  local function text(name)
    local value = arguments[name]
    if (type(value) == 'string') and (value ~= '') then return value end
  end

  if text('unit')       then matches._SYSTEMD_UNIT     = text('unit');       any = true end
  if text('identifier') then matches.SYSLOG_IDENTIFIER = text('identifier'); any = true end

  if type(arguments.matches) == 'table' then
    for field, value in pairs(arguments.matches) do
      if (type(field) ~= 'string') or (not field:match(FIELD)) then
        return nil, ('%s is no field of the journal, the names are in capitals as _PID'):format(tostring(field))
      end
      if type(value) == 'number' then value = tostring(value) end
      if type(value) == 'string' then
        matches[field] = value
        any = true
      elseif value ~= cjson.null then
        return nil, ('the value of %s is no text'):format(field)
      end
    end
  end

  if any then options.matches = matches end

  if (arguments.priority ~= nil) and (arguments.priority ~= cjson.null) then
    if not LEVEL[arguments.priority] then return nil, 'priority is one of ' .. table.concat(LEVELS, ', ') end
    options.priority = arguments.priority
  end

  options.text    = text('text')
  options.since   = text('since')
  options['until'] = text('until')
  return options
end

-- The number of an entry in the job, a new one after the ones it has: the answer names it the same way, a line of the
-- watch goes to it
local function number(job, item)
  if not job.numbers then
    job.numbers = { }
    for index, known in ipairs(job.items) do
      if known.__CURSOR then job.numbers[known.__CURSOR] = index end
    end
  end

  local index = item.__CURSOR and job.numbers[item.__CURSOR]

  if not index then
    job.items[#job.items + 1] = item
    index = #job.items
    if item.__CURSOR then job.numbers[item.__CURSOR] = index end
  end

  return index
end

local function reversed(list)
  local result = { }
  for index = #list, 1, -1 do result[#result + 1] = list[index] end
  return result
end

-- A query of the journal of the job, nil and why when it fails
local function query(options)
  local done, list, stopped = pcall(turbojedi.query, options)
  if not done then return nil, tostring(list) end
  return list, stopped
end

-- The reading cancelled by the user cancels the job: nil instead of a text
local function cancelled(stopped)
  return stopped == 'cancel'
end

-- The lines of read_journal of a filter, numbered on in the job; nil when the user has cancelled the reading
function M.read(job, arguments)
  local options, failure = filter(arguments)
  if not options then return 'error: ' .. failure end

  local limit   = math.min(LIMIT, math.max(1, math.floor(tonumber(arguments.limit) or 40)))
  local around  = tonumber(arguments.around)
  local found   = { }
  local stopped

  if around then
    local item = job.items[math.floor(around)]
    if not item then return ('error: there is no entry [%s]'):format(tostring(arguments.around)) end

    -- It and the ones of the filter around it, limit in all: the ones before it going older, the ones after it going
    -- newer, a side of none not read
    local older, newer, why, other = { }, { }, nil, nil
    local before = (limit - 1) // 2
    local after  = limit - 1 - before

    if before > 0 then
      options.limit  = before
      options.before = item
      older, why = query(options)
      if not older then return 'error: ' .. why end
      if cancelled(why) then return nil end
    end

    if after > 0 then
      options.limit  = after
      options.before = nil
      options.after  = item
      newer, other = query(options)
      if not newer then return 'error: ' .. other end
      if cancelled(other) then return nil end
    end

    found   = reversed(older)
    found[#found + 1] = item
    for _, entry in ipairs(newer) do found[#found + 1] = entry end
    stopped = why or other
  else
    options.limit = limit
    local list, why = query(options)
    if not list then return 'error: ' .. why end
    if cancelled(why) then return nil end
    found, stopped = reversed(list), why
  end

  if #found == 0 then
    return (stopped and (stopped ~= 'limit')) and 'no entries before the search has stopped, narrow the filter' or 'no entries'
  end

  -- The newest within the budget, as the entries of the request: the newest one always, as a request has at least one
  local budget = job.settings.budget
  local first  = #found
  local size   = #line(found[first]) + 8

  while first > 1 do
    local length = #line(found[first - 1]) + 8
    if size + length > budget then break end
    size  = size + length
    first = first - 1
  end

  local lines = { }

  if first > 1 then lines[1] = ('(%d older entries left out)'):format(first - 1) end

  for index = first, #found do
    lines[#lines + 1] = ('[%d] %s'):format(number(job, found[index]), line(found[index]))
  end

  if stopped and (stopped ~= 'limit') then
    lines[#lines + 1] = '(the search has stopped at its limit, a narrower filter finds more)'
  end

  return table.concat(lines, '\n')
end

local function values(job, arguments)
  local field = arguments.field

  if (type(field) ~= 'string') or (not field:match(FIELD)) then
    return 'error: field is the name of a field of the journal, as _SYSTEMD_UNIT'
  end

  local done, list, reason = pcall(turbojedi.unique, field)
  if not done then return 'error: ' .. tostring(list) end
  if not list then return 'error: ' .. tostring(reason) end
  if #list == 0 then return 'no values' end

  local kept  = { }
  local size  = 0

  for index = 1, math.min(#list, VALUES) do
    if size + #list[index] + 1 > job.settings.budget then break end
    kept[#kept + 1] = list[index]
    size = size + #list[index] + 1
  end

  local more = (#kept < #list) and ('\n(%d more left out)'):format(#list - #kept) or ''
  return table.concat(kept, '\n') .. more
end

-- What a tool of another plugin reads
local function what(tool)
  return (type(tool.reads) == 'string') and tool.reads or ('the ' .. tool.name)
end

-- The tools of other plugins that only read, the ones of the journal taking their names
local function others()
  local list, taken = { }, { }

  for _, tool in ipairs(M.TOOLS) do taken[tool.name] = true end

  for _, tool in ipairs(Arrakis.tools) do
    if (type(tool) == 'table') and (type(tool.name) == 'string') and (not taken[tool.name]) and
       (type(tool.description) == 'string') and (type(tool.parameters) == 'table') and (type(tool.run) == 'function') and
       (tool.effect == 'none') then
      taken[tool.name] = true
      list[#list + 1]  = tool
    end
  end

  return list
end

-- The tools the model is offered: the ones of the journal, then the ones of other plugins
function M.offered()
  local list = { }
  for _, tool in ipairs(M.TOOLS) do list[#list + 1] = tool end
  for _, tool in ipairs(others()) do list[#list + 1] = tool end
  return list
end

-- What a call reads, for the status of the watch
function M.reads(call)
  for _, tool in ipairs(others()) do
    if tool.name == call.name then return what(tool) end
  end
  return 'the journal'
end

-- What the model reads, for Status of arrakis: the journal and what the tools of other plugins read
function M.read_by()
  local list, seen = { 'the journal' }, { ['the journal'] = true }

  for _, tool in ipairs(others()) do
    local reads = what(tool)
    if not seen[reads] then seen[reads], list[#list + 1] = true, reads end
  end

  return (#list == 1) and list[1] or (table.concat(list, ', ', 1, #list - 1) .. ' and ' .. list[#list])
end

-- The text of the result of a call of a tool, an error of it told the model as one; nil when the user has cancelled
function M.run(job, call)
  if call.name == 'read_journal' then return M.read(job, call.arguments) end
  if call.name == 'field_values' then return values(job, call.arguments) end

  for _, tool in ipairs(others()) do
    if tool.name == call.name then
      local context = { budget = job.settings.budget, line = line, number = function(item) return number(job, item) end }
      local done, text = pcall(tool.run, (type(call.arguments) == 'table') and call.arguments or { }, context)
      if not done then return 'error: ' .. tostring(text) end
      return (type(text) == 'string') and text or 'error: the tool has given nothing'
    end
  end

  return 'error: there is no tool ' .. tostring(call.name)
end

-- The windows an answer suggests, lines WINDOW {json} at its end, and the text without them: a line that is no window
-- stays in the text
function M.windows(text)
  local kept  = { }
  local found = { }

  for part in (text .. '\n'):gmatch('([^\n]*)\n') do
    local json = part:match('^%s*WINDOW%s*(%b{})%s*$')
    local decoded, value

    if json then decoded, value = pcall(cjson.decode, json) end

    if decoded and (type(value) == 'table') then
      local options = filter(value)
      if options then
        local title = (type(value.title) == 'string') and (value.title ~= '') and value.title or json
        found[#found + 1] = { title = request.clip(title, 80), options = options, arguments = value }
      end
    else
      kept[#kept + 1] = part
    end
  end

  local cleaned = table.concat(kept, '\n'):gsub('%s+$', '')
  return cleaned, found
end

-- A window suggested, of the journal of the job; a filter the journal does not take is told
function M.open(window)
  local done, failure = pcall(turbojedi.open, window.options)
  if not done then turbojedi.message(('The window cannot be opened: %s'):format(tostring(failure)), 'Arrakis') end
end

return M
