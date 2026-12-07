-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026

-- The tools of the model of Arrakis, which shares the globals of Lua with Bookmarks: the topics, the bookmarks a search
-- finds, a bookmark with the copies of its entries; read, never written. The entries go on with the numbers of the job,
-- as the ones of the journal, so that an answer names them and they become lines of its watch; one the journal has
-- rotated away is not found by its line, its copy stays in the bookmark

local plugin = (...):match('^[^.]+')
local base   = require(plugin .. '.base')
local store  = require(plugin .. '.store')

local query = base.query
local date  = turbojedi.date or os.date

local M = { }

local FOUND   = 20     -- Bookmarks a search gives when not told
local MOST    = 50     -- Bookmarks a search gives at most
local READ    = 40     -- Entries of a bookmark a reading gives when not told
local ENTRIES = 100    -- Entries of a bookmark a reading gives at most
local COMMENT = 1000   -- Characters of a comment in what a search finds
local SAID    = 300    -- Characters of the first message in what a search finds
local LIGHT   = 16384  -- Bytes of a copy decoded whole, a larger one gives its message alone

local TIME = 'as YYYY-MM-DD HH:MM:SS'

local function clip(text, most)
  text = tostring(text or ''):gsub('%s+', ' ')
  local cut = utf8.offset(text, most + 1)
  return (cut and (cut <= #text)) and (text:sub(1, cut - 1) .. '…') or text
end

local function moment(stamp)
  return date('%Y-%m-%d %H:%M:%S', stamp // 1000000)
end

-- A text an argument has, nil for none
local function text(value)
  if (type(value) == 'string') and (value ~= '') then return value end
end

-- A number of an argument within 0 and most, fallback when not given
local function count(value, fallback, most)
  return math.min(most, math.max(0, math.floor(tonumber(value) or fallback)))
end

-- Microseconds of a time as the journal takes it with -S, in the zone of the system: nil when not given, false when it
-- is no time. A day alone is its midnight, or its end when last
local function parse(value, last)
  value = text(value)
  if not value then return nil end

  local year, month, day, rest = value:match('^%s*(%d%d%d%d)-(%d%d)-(%d%d)(.*)$')
  if not year then return false end

  local hour, minute, second = rest:match('^[ T](%d%d):(%d%d):?(%d*)%s*$')
  if (not hour) and (not rest:match('^%s*$')) then return false end

  local whole = (not hour) and last
  local stamp = os.time { year = tonumber(year), month = tonumber(month), day = tonumber(day),
                          hour = whole and 23 or tonumber(hour) or 0, min = whole and 59 or tonumber(minute) or 0,
                          sec = whole and 59 or tonumber(second) or 0 }

  return stamp and (stamp * 1000000 + ((last and 999999) or 0))
end

local function opened()
  local open, failure = base.open()
  if not open then return nil, 'error: the bookmarks cannot be read, ' .. tostring(failure) end
  return open
end

-- Lines kept within a budget, the first of them always; how many have no room
local function within(lines, budget)
  local kept, size = { }, 0

  for index, line in ipairs(lines) do
    if (index > 1) and (size + #line + 1 > budget) then return kept, #lines - index + 1 end
    kept[index] = line
    size = size + #line + 1
  end

  return kept, 0
end

local function topics(arguments, context)
  local open, failure = opened()
  if not open then return failure end

  local none  = query('SELECT COUNT(*) AS count FROM bookmarks WHERE topic IS NULL')[1].count
  local lines = { }

  for _, topic in ipairs(store.topics()) do
    lines[#lines + 1] = (topic.count > 0) and ('%s: %d bookmarks, the last made %s'):format(topic.name, topic.count, moment(topic.last))
                                          or ('%s: no bookmarks'):format(topic.name)
  end

  if none > 0 then lines[#lines + 1] = ('without a topic: %d bookmarks'):format(none) end
  if #lines == 0 then return 'no bookmarks' end

  local kept, rest = within(lines, context.budget)
  if rest > 0 then kept[#kept + 1] = ('(%d more topics left out)'):format(rest) end
  return table.concat(kept, '\n')
end

local function find(arguments, context)
  local since, till = parse(arguments.since), parse(arguments['until'], true)
  if (since == false) or (till == false) then return 'error: since and until are times ' .. TIME end

  local open, failure = opened()
  if not open then return failure end

  local offset = count(arguments.offset, 0, math.maxinteger)
  local rows, total = store.pick({ topic = text(arguments.topic), text = text(arguments.text), since = since, till = till },
                                 math.max(1, count(arguments.limit, FOUND, MOST)), offset)

  if #rows == 0 then return (total > 0) and ('no bookmarks after the first %d, %d in all'):format(offset, total) or 'no bookmarks found' end

  local lines = { }

  for _, row in ipairs(rows) do
    lines[#lines + 1] = ('bookmark %d, made %s%s%s, %d entries%s: %s\n  the first: %s'):format(row.id, moment(row.created),
      row.topic_name and (', topic ' .. row.topic_name) or '', row.host and (', host ' .. row.host) or '', row.count,
      (row.left_out > 0) and (', %d more of its set not kept'):format(row.left_out) or '',
      clip(row.comment or '(no comment)', COMMENT), clip(row.message or '', SAID))
  end

  local kept, rest = within(lines, context.budget)
  local after      = offset + #kept

  if after < total then kept[#kept + 1] = ('(%d more, offset %d gives them)'):format(total - after, after) end
  return ('%d bookmarks found, the newest first:\n'):format(total) .. table.concat(kept, '\n')
end

local function read(arguments, context)
  local id = math.tointeger(tonumber(arguments.id))
  if not id then return 'error: id is the number of a bookmark, as find_bookmarks gives it' end

  local open, failure = opened()
  if not open then return failure end

  local row = query('SELECT b.*, t.name AS topic_name FROM bookmarks b LEFT JOIN topics t ON t.id = b.topic WHERE b.id = ?', id)[1]
  if not row then return ('error: there is no bookmark %d'):format(id) end

  local total  = query('SELECT COUNT(*) AS count FROM entries WHERE bookmark = ?', id)[1].count
  local offset = count(arguments.offset, 0, math.maxinteger)
  local head   = ('Bookmark %d, made %s%s%s, %d entries\n%s'):format(id, moment(row.created),
                   row.topic_name and (', topic ' .. row.topic_name) or '', row.host and (', host ' .. row.host) or '', total,
                   clip(row.comment or '(no comment)', math.max(COMMENT, context.budget // 2)))
  local size   = #head
  local lines  = { head }
  local taken  = 0

  -- The oldest first, as the bookmark has been made: what has led to the rest; the first one always
  for _, item in ipairs(store.entries(id, math.max(1, count(arguments.limit, READ, ENTRIES)), LIGHT, offset)) do
    local line = context.line(item)
    if (taken > 0) and (size + #line + 8 > context.budget) then break end
    size  = size + #line + 8
    taken = taken + 1
    lines[#lines + 1] = ('[%d] %s'):format(context.number(item), line)
  end

  if (taken == 0) and (offset > 0) then lines[#lines + 1] = ('(no entries after the first %d)'):format(offset) end
  if offset + taken < total then lines[#lines + 1] = ('(%d more entries, offset %d gives them)'):format(total - offset - taken, offset + taken) end
  if row.left_out > 0 then lines[#lines + 1] = ('(%d entries of the set it has been made of are not kept)'):format(row.left_out) end
  return table.concat(lines, '\n')
end

local READS = 'the bookmarks'

M.TOOLS = {
  {
    name        = 'bookmark_topics',
    description = 'The topics the user keeps the bookmarks of TurboJedi under, with how many bookmarks each has and when ' ..
                  'the last one has been made',
    parameters  = { type = 'object', properties = { } },
    reads       = READS,
    effect      = 'none',
    run         = topics,
  },
  {
    name        = 'find_bookmarks',
    description = 'Find the bookmarks the user has kept in TurboJedi: an entry or a set of entries of the journal kept with ' ..
                  'a comment of what an earlier investigation has found, and a topic. Look here whether what you see has ' ..
                  'happened before and what has been found then; the entries are copies, there after the journal has ' ..
                  'rotated. Gives the newest first: the id, the time made, the topic, the comment, how many entries and ' ..
                  'the first message',
    parameters  = { type = 'object', properties = {
      text      = { type = 'string', description = 'Words the topic, the comment or the messages of the entries have, as one phrase' },
      topic     = { type = 'string', description = 'Only the bookmarks of this topic, as bookmark_topics tells them' },
      since     = { type = 'string', description = 'Made at this time or later, ' .. TIME },
      ['until'] = { type = 'string', description = 'Made at this time or before, ' .. TIME },
      limit     = { type = 'integer', description = ('Bookmarks at most, %d when not given, %d at most'):format(FOUND, MOST) },
      offset    = { type = 'integer', description = 'Bookmarks skipped first, the newest ones' },
    } },
    reads       = READS,
    effect      = 'none',
    run         = find,
  },
  {
    name        = 'read_bookmark',
    description = 'Read a bookmark: its comment, its topic and the copies of its entries, the oldest first. Gives numbered ' ..
                  'lines as the entries of the request are, the numbers go on from theirs, so name them the same way',
    parameters  = { type = 'object', required = { 'id' }, properties = {
      id     = { type = 'integer', description = 'The id of the bookmark, as find_bookmarks gives it' },
      limit  = { type = 'integer', description = ('Entries at most, %d when not given, %d at most'):format(READ, ENTRIES) },
      offset = { type = 'integer', description = 'Entries skipped first, the oldest ones' },
    } },
    reads       = READS,
    effect      = 'none',
    run         = read,
  },
}

-- Arrakis offers them to its model, made by whichever plugin comes first, see tools.lua of Arrakis
function M.register()
  Arrakis       = Arrakis       or { }
  Arrakis.tools = Arrakis.tools or { }
  for _, tool in ipairs(M.TOOLS) do table.insert(Arrakis.tools, tool) end
end

return M
