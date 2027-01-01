-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

local plugin   = (...):match('^[^.]+')
local settings = require(plugin .. '.settings')
local request  = require(plugin .. '.request')
local tools    = require(plugin .. '.tools')
local job      = require(plugin .. '.job')

local clip, line, analyze = request.clip, request.line, job.analyze

-- explain, a method of the plugin: the model asked about entries of the journal, or about notes the user has kept over
-- time, each with its time, what it tells and the entries it rests on, Bookmarks gives its bookmarks so. The notes are
-- told what they have in common unless the caller asks something else. A note is what an investigation has found, its
-- entries what it rests on: when the budget has no room for all, the detail goes first, never the time the notes span.
-- All notes with their first entries, then with their first entry, then their texts alone, then the texts of a sample
-- evenly over their time, the oldest and the newest among them, with how many there are by day, week or month for all
-- of them. The model is told which, not to take a sample for the whole
local SHARE   = 3     -- Entries of a note told at most, its first ones
local SAID    = 300   -- Characters of a message of them
local COMMENT = 1000  -- Characters of the text of a note
local SPARE   = 40    -- Characters of the numbers of the entries after a note, of the line of an entry
local HEAD    = 600   -- Characters of the lines that open the request and tell what it is made of

-- How many notes there are by day, by week when they span more than two months, by month past two years, by year past
-- that; coarser while the line is longer than most
local UNITS = { { '%Y-%m-%d', 'day' }, { '%G-W%V', 'week' }, { '%Y-%m', 'month' }, { '%Y', 'year' } }

local function spread(notes, most)
  local span = (notes[#notes].time - notes[1].time) // 1000000
  local unit = (span <= 62 * 86400) and 1 or (span <= 2 * 366 * 86400) and 2 or 3
  local line

  repeat
    local format, counts, order = UNITS[unit][1], { }, { }

    for _, note in ipairs(notes) do
      local key = turbojedi.date(format, note.time // 1000000)
      if not counts[key] then order[#order + 1] = key end
      counts[key] = (counts[key] or 0) + 1
    end

    for index, key in ipairs(order) do order[index] = key .. ' ' .. counts[key] end
    line = ('How many notes there are by %s, all %d of them: %s.'):format(UNITS[unit][2], #notes, table.concat(order, ', '))
    unit = unit + 1
  until (#line <= most) or (unit > #UNITS)

  return (#line <= most) and line or clip(line, most)
end

-- The indices of a sample of count of the notes, the oldest first: the oldest and the newest, then the ones nearest to
-- points evenly over their time, so that a burst does not take the sample; the points a burst leaves on one note are
-- made up evenly by their order
local function sample(notes, count)
  local total, picked, seen = #notes, { }, { }
  local first, last, cursor = notes[1].time, notes[#notes].time, 1

  local function take(index)
    if not seen[index] then seen[index], picked[#picked + 1] = true, index end
  end

  take(1)
  take(total)

  for step = 1, count - 2 do
    local target = first + (last - first) * step // (count - 1)
    while (cursor < total) and (notes[cursor + 1].time <= target) do cursor = cursor + 1 end
    local index = cursor
    if (cursor < total) and (notes[cursor + 1].time - target < target - notes[cursor].time) then index = cursor + 1 end
    take(index)
  end

  for step = 1, count - 2 do
    if #picked >= count then break end
    take(1 + ((step * (total - 1) + (count - 1) // 2) // (count - 1)))
  end

  table.sort(picked)
  return picked
end

-- The entries of a list of records, the ones that are no entries left out, the oldest first as a request has them
-- whatever order the caller has given; in its order when one of them has no time
local function entries(list)
  local found, order, timed = { }, { }, true

  for _, record in ipairs((type(list) == 'table') and list or { }) do
    local item = (type(record) == 'table') and tools.entry(record)
    if item then
      found[#found + 1], order[item] = item, #found + 1
      timed = timed and (item.__REALTIME_TIMESTAMP ~= nil)
    end
  end

  if timed then
    table.sort(found, function(one, other)
      if one.__REALTIME_TIMESTAMP ~= other.__REALTIME_TIMESTAMP then return one.__REALTIME_TIMESTAMP < other.__REALTIME_TIMESTAMP end
      return order[one] < order[other]
    end)
  end

  return found
end

-- The notes as the caller has given them, the oldest first, the ones of no time left out
local function noted(list)
  local found = { }

  for index, note in ipairs(list) do
    local time = math.tointeger(note.time)
    if time then
      found[#found + 1] = { time = time, text = (type(note.text) == 'string') and note.text or '', entries = entries(note.entries),
                            count = math.tointeger(note.count), index = index }
    end
  end

  table.sort(found, function(one, other) return (one.time < other.time) or ((one.time == other.time) and (one.index < other.index)) end)
  return found
end

-- The request of notes within the budget of the engine: the lines that tell them and the entries numbered after them
local function packed(engine, notes)
  -- The lines that open the request and tell what it is made of take their room first
  local budget, total = engine.budget - HEAD, #notes
  local lines, texts = { }, 0

  local function note(item, most)
    return ('- %s: %s'):format(turbojedi.date('%Y-%m-%d %H:%M:%S', item.time // 1000000), clip(item.text ~= '' and item.text or '(nothing told)', most))
  end

  for index, item in ipairs(notes) do
    lines[index] = note(item, COMMENT)
    texts = texts + #lines[index] + SPARE
    for _, entry in ipairs(item.entries) do entry.MESSAGE = clip(tostring(request.first(entry.MESSAGE) or ''), SAID) end
  end

  -- The entries when the texts of all leave room for them: the first ones, then the first one alone
  local share, cost = 0, texts

  if texts <= budget then
    for _, most in ipairs { SHARE, 1 } do
      cost = texts
      for _, item in ipairs(notes) do
        for number = 1, math.min(most, #item.entries) do cost = cost + #line(item.entries[number]) + SPARE end
      end
      if cost <= budget then share = most break end
    end
  end

  -- The texts of a sample when even they leave no room: evenly over the notes, the oldest and the newest in it
  local taken, stats = { }, nil

  if texts > budget then
    -- The room of the statistics and of the oldest and the newest comes first, the texts of these two shortened when
    -- they have no room whole: the time the notes span is never lost
    stats = spread(notes, budget // 3)
    local room  = budget - #stats - 1
    local most  = COMMENT

    while (#lines[1] + #lines[total] + 2 * SPARE > room) and (most > 20) do
      most = most * 3 // 4
      lines[1], lines[total] = note(notes[1], most), note(notes[total], most)
    end

    local count = total

    while count > 2 do
      local size = 0
      taken = sample(notes, count)
      for _, index in ipairs(taken) do size = size + #lines[index] + SPARE end
      if size <= room then break end
      count = math.max(2, math.min(count - 1, count * room // size))
    end

    taken = sample(notes, math.max(2, count))
  else
    for index = 1, total do taken[index] = index end
  end

  local told = (texts > budget) and
                 ('A sample of %d of the %d notes, evenly over their time, the oldest and the newest among them, their texts alone: '
                  .. 'the budget of the request has no room for more. Do not take it for the whole history: how many there are '
                  .. 'over time is told below for all of them.'):format(#taken, total)
            or (share == SHARE) and ('All %d notes, each with its first entries, up to %d.'):format(total, SHARE)
            or (share == 1) and ('All %d notes, each with its first entry alone: the budget of the request has no room for more of them.'):format(total)
            or ('All %d notes, their texts alone, none of their entries: the budget of the request has no room for them.'):format(total)

  local items, said = { }, { 'These are notes kept over time, each with its time and what it tells. ' .. told }

  for _, index in ipairs(taken) do
    local item, from = notes[index], #items + 1
    for number = 1, math.min(share, #item.entries) do items[#items + 1] = item.entries[number] end
    local rest = (item.count or #item.entries) - (#items - from + 1)
    said[#said + 1] = (share > 0) and ('%s; entries %s%s'):format(lines[index],
                        (#items >= from) and (('[%d]'):format(from) .. ((#items > from) and ('-[%d]'):format(#items) or '')) or 'none',
                        (rest > 0) and (', %d more not told'):format(rest) or '')
                      or ('%s (%d entries)'):format(lines[index], item.count or #item.entries)
  end

  if stats then said[#said + 1] = stats end
  return items, table.concat(said, '\n')
end

-- What the model is asked of notes when the caller does not tell, prompts/notes.txt
local NOTES = assert(turbojedi.resource('prompts/notes.txt')):gsub('%s+$', '')

local function explain(values)
  local notes, items = noted(values.notes or { }), entries(values.entries)
  if (#notes == 0) and (#items == 0) then return { error = 'Nothing to explain: entries or notes of a time are needed' } end

  local engine = settings.chosen()
  if not engine then return { error = 'No model has been chosen' } end

  local extra = { question = values.question, quiet = turbojedi.left() ~= nil }
  local what  = values.what

  if #notes > 0 then
    local found, told = packed(engine, notes)
    for _, item in ipairs(items) do found[#found + 1] = item end
    items, extra.notes = found, told
    extra.question = extra.question or NOTES
    what = what or ('%d notes'):format(#notes)
  end

  local answer, failure, watch = analyze(items, what, nil, extra)
  if not answer then return { error = failure, watch = watch } end
  return { answer = answer, watch = watch }
end

turbojedi.on('invoke', 'explain', explain, {
  description = 'Ask the model of Arrakis about entries of the journal, or about notes kept over time, each with its time, '
             .. 'what it tells and the entries it rests on: the user sees the request wait, the answer opens on the screen '
             .. 'and stays in a watch of its own, where the user asks about it further. Gives back the answer and the '
             .. 'number of the watch; called over the bus no window opens for the answer, it is in the watch and given back',
  effect      = 'screen',
  arguments   = {
    entries  = { type = 'aa{sv}', description = 'entries of the journal as query and get_entry give them, or as records of cursor and fields' },
    notes    = { type = 'aa{sv}', description = 'notes, each { time = microseconds, text = what it tells, entries = its entries as above, '
                                                .. 'count = how many entries it has in all }' },
    question = { type = 's', description = 'what to ask of them, by default what the entries tell, or what the notes have in common' },
    what     = { type = 's', description = 'what they are, for the title of the watch' },
  },
})
