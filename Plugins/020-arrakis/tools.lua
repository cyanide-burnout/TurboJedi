-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- What a model does with the journal besides reading the entries it has been given: the tools it calls to read more of
-- it before it answers, and the windows it suggests at the end of an answer, which become lines of the watch of the job.
-- Both are of the journal of the job, the one of the window it has been asked from

local plugin  = (...):match('^[^.]+')
local cjson   = require('cjson')
local request = require(plugin .. '.request')

local line = request.line

local M = { }

-- The methods of other plugins that only read are tools of the model as well, see methods below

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

-- The methods of on('invoke') of other plugins that tell what they do and only read, effect none, as tools of the model:
-- plugin_method by name, their arguments as JSON Schema, the ones of the journal keeping their names. The model reads
-- the journal, which anyone on the machine writes to, so that a text there would call a method that changes something;
-- the effect is the promise of the plugin, as for the server of MCP

local TYPES = {
  s          = { type = 'string' },
  b          = { type = 'boolean' },
  d          = { type = 'number' },
  i          = { type = 'integer' },
  x          = { type = 'integer' },
  u          = { type = 'integer', minimum = 0 },
  t          = { type = 'integer', minimum = 0 },
  as         = { type = 'array', items = { type = 'string' } },
  ['a{sv}']  = { type = 'object' },
  ['aa{sv}'] = { type = 'array', items = { type = 'object' } },
}

local MICROSECONDS = 1000000
local DAY          = 86400 * MICROSECONDS

-- An integer of an answer taken for a time: microseconds of 2001 to 5138, as the times of the journal and of the
-- methods are
local EARLIEST = 1000000000000000
local LATEST   = 100000000000000000

local json = cjson.new()
json.encode_escape_forward_slash(false)

local function methods()
  local list, taken = { }, { }

  for _, tool in ipairs(M.TOOLS) do taken[tool.name] = true end

  for _, method in ipairs(turbojedi.methods()) do
    local name = (method.plugin .. '_' .. method.method):gsub('[^%w_-]', '_'):sub(1, 64)

    if (method.effect == 'none') and method.description and (not taken[name]) then
      local properties, required, times = { }, { }, false

      for argument, told in pairs(method.arguments or { }) do
        local property = { }
        for key, value in pairs(TYPES[told.type] or { }) do property[key] = value end
        property.description = told.description
        properties[argument] = property
        if told.required then required[#required + 1] = argument end
        times = times or (told.type == 't') or (told.type == 'x')
      end

      table.sort(required)

      local parameters = { type = 'object', properties = properties }
      if #required > 0 then parameters.required = required end
      if not method.arguments then parameters.additionalProperties = true end

      local now         = os.time()
      local description = method.description

      if times then
        description = ('%s. Times are microseconds since the epoch: now is %d, %s, a day is %d'):format(
          description:gsub('%.?%s*$', ''), now * MICROSECONDS, turbojedi.date('%Y-%m-%d %H:%M:%S', now), DAY)
      end

      taken[name] = true
      list[#list + 1] = { name = name, description = description, parameters = parameters,
                          plugin = method.plugin, method = method.method }
    end
  end

  return list
end

-- A field of a copy of an entry as a text: a cut one with what is left of it, one not of UTF-8 told so, one the entry
-- has several times as a list
local function told(value)
  if type(value) ~= 'table' then return (value ~= nil) and tostring(value) or nil end
  if value.text then return value.text .. (value.cut and ' …' or '') end
  if value.base64 then return '(binary)' end
  local list = { }
  for index, item in ipairs(value) do list[index] = told(item) end
  return list
end

-- An entry of an answer, a record of cursor and fields, the fields of the journal as JSON or as a table, or an entry
-- whole with its __CURSOR, as query() and the bus give it: the entry as the request has its ones, nil for another record
local function entry(record)
  if type(record.__CURSOR) == 'string' then
    local item = { }
    for name, value in pairs(record) do item[name] = told(value) end
    item.__REALTIME_TIMESTAMP = math.tointeger(tonumber(item.__REALTIME_TIMESTAMP or ''))
    return item
  end

  if (type(record.cursor) ~= 'string') or ((type(record.fields) ~= 'string') and (type(record.fields) ~= 'table')) then return nil end

  local fields = record.fields

  if type(fields) == 'string' then
    local decoded, value = pcall(json.decode, fields)
    fields = (decoded and (type(value) == 'table')) and value or { }
  end

  local item = { }
  for name, value in pairs(fields) do item[name] = told(value) end

  item.MESSAGE              = item.MESSAGE or ((type(record.message) == 'string') and record.message) or nil
  item.__CURSOR             = record.cursor
  item.__REALTIME_TIMESTAMP = math.tointeger(record.time) or math.tointeger(tonumber(item.__REALTIME_TIMESTAMP or ''))
  return item
end

M.entry = entry

-- An answer as the model gets it: the types of the bus taken off, an entry a line of the job, a time also as text.
-- entries are kept as { item } until they are numbered, so that the ones left out for the budget get no number
local ENTRY = { }

local function shaped(value)
  if math.type(value) == 'integer' then
    if (value >= EARLIEST) and (value < LATEST) then
      return ('%s (%d)'):format(turbojedi.date('%Y-%m-%d %H:%M:%S', value // MICROSECONDS), value)
    end
    return value
  end

  if type(value) ~= 'table' then return value end

  -- { type = 'aa{sv}', value = ... } of the bus, an array of it a list of JSON even when empty
  if (type(value.type) == 'string') and (value.value ~= nil) and (next(value, next(value, next(value))) == nil) then
    local inner = shaped(value.value)
    if (type(inner) == 'table') and value.type:match('^a[^{]') then setmetatable(inner, cjson.array_mt) end
    return inner
  end

  local item = entry(value)
  if item then return setmetatable({ item }, ENTRY) end

  local result = { }
  for key, inner in pairs(value) do result[key] = shaped(inner) end
  if #value > 0 then setmetatable(result, cjson.array_mt) end
  return result
end

-- The shaped answer encodable, its entries as their lines numbered by number, most characters at most
local function rendered(value, number, most)
  if type(value) ~= 'table' then return value end
  if getmetatable(value) == ENTRY then return ('[%s] %s'):format(number(value[1]), request.clip(line(value[1]), most)) end

  local result = { }
  for key, inner in pairs(value) do result[key] = rendered(inner, number, most) end
  return setmetatable(result, getmetatable(value))
end

-- The longest list of the answer, the one an item goes from when it is too long for the budget
local function longest(value, found)
  if (type(value) ~= 'table') or (getmetatable(value) == ENTRY) then return found end
  if (#value > 0) and ((not found) or (#value > #found)) then found = value end
  for _, inner in pairs(value) do found = longest(inner, found) end
  return found
end

-- Every text of the answer most characters at most, by whole characters
local function clipped(value, most)
  for key, inner in pairs(value) do
    if type(inner) == 'string' then
      value[key] = request.clip(inner, most)
    elseif (type(inner) == 'table') and (getmetatable(inner) ~= ENTRY) then
      clipped(inner, most)
    end
  end
end

-- The longest text of the answer: the table it is in, its key and its bytes
local function widest(value, holder, key, size)
  for name, inner in pairs(value) do
    if (type(inner) == 'string') and (#inner > (size or 0)) then
      holder, key, size = value, name, #inner
    elseif (type(inner) == 'table') and (getmetatable(inner) ~= ENTRY) then
      holder, key, size = widest(inner, holder, key, size)
    end
  end
  return holder, key, size
end

local SHORTEST = 40  -- Characters a text is cut to at least

-- The text of an answer within the budget, JSON whole: no text longer than a quarter of it, then items of the longest
-- lists left out from their ends, then the longest texts shorter, each by whole characters
local function answered(job, answer)
  local budget = job.settings.budget
  local most   = budget // 4
  local value  = shaped(answer)
  local left   = 0
  local sample = function() return '0000' end

  if type(value) == 'table' then clipped(value, most) end

  local text = json.encode(rendered(value, sample, most))

  while #text > budget do
    local list = longest(value)
    if not list then break end

    -- Its share of what is too much at once, then one by one
    local drop = math.max(1, (#list * (#text - budget)) // #text)
    for _ = 1, drop do table.remove(list) end

    left = left + drop
    text = json.encode(rendered(value, sample, most))
  end

  while (#text > budget) and (type(value) == 'table') do
    local holder, key = widest(value)
    local length      = holder and (utf8.len(holder[key]) or #holder[key])
    if (not holder) or (length <= SHORTEST) then break end

    -- A character is a byte at least, the excess and the ellipsis go with as many
    local shorter = request.clip(holder[key], math.max(SHORTEST, length - (#text - budget) - 4))
    if shorter == holder[key] then break end
    holder[key] = shorter
    text = json.encode(rendered(value, sample, most))
  end

  text = json.encode(rendered(value, function(item) return number(job, item) end, most))

  if left > 0 then
    text = text .. ('\n(%d items of the lists left out for the size of the request, a narrower call gives them)'):format(left)
  end

  return text
end

-- A method called as a tool: what the model has given without nulls, its answer or its error told the model
local function invoked(job, tool, arguments)
  local values = { }

  for key, value in pairs((type(arguments) == 'table') and arguments or { }) do
    if value ~= cjson.null then values[key] = value end
  end

  local answer, failure = turbojedi.invoke(tool.plugin, tool.method, values)
  if not answer then return 'error: ' .. tostring(failure):match('^[^\n]*') end

  local done, text = pcall(answered, job, answer)
  return done and text or ('error: the answer cannot be told, ' .. tostring(text))
end

-- The tools the model is offered: the ones of the journal, then the methods of other plugins
function M.offered()
  local list = { }
  for _, tool in ipairs(M.TOOLS) do list[#list + 1] = tool end
  for _, tool in ipairs(methods()) do list[#list + 1] = tool end
  return list
end

-- What a call reads, for the status of the watch: the plugin of a method
function M.reads(call)
  for _, tool in ipairs(methods()) do
    if tool.name == call.name then return 'the ' .. tool.plugin end
  end
  return 'the journal'
end

-- What the model reads, for Status of arrakis: the journal and the plugins of the methods it is offered
function M.read_by()
  local list, seen = { 'the journal' }, { }

  for _, tool in ipairs(methods()) do
    if not seen[tool.plugin] then seen[tool.plugin], list[#list + 1] = true, 'the ' .. tool.plugin end
  end

  return (#list == 1) and list[1] or (table.concat(list, ', ', 1, #list - 1) .. ' and ' .. list[#list])
end

-- The text of the result of a call of a tool, an error of it told the model as one; nil when the user has cancelled
function M.run(job, call)
  if call.name == 'read_journal' then return M.read(job, call.arguments) end
  if call.name == 'field_values' then return values(job, call.arguments) end

  for _, tool in ipairs(methods()) do
    if tool.name == call.name then return invoked(job, tool, call.arguments) end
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
