-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- A job: a request in a watch of its own, its answer there and on the screen, the entries the answer names as lines that
-- go to them, the windows it suggests in its dialog, and the questions about the answer with the whole
-- conversation of the job. Before it answers the model may read more of the journal with the tools it is given

local plugin   = (...):match('^[^.]+')
local settings = require(plugin .. '.settings')
local request  = require(plugin .. '.request')
local oauth    = require(plugin .. '.oauth')
local tools    = require(plugin .. '.tools')

local line, send, answer = request.line, request.send, request.answer

local M = { }

local number = 0

-- Of the screen only: the conversation keeps the text as the model has given it
local CUT = '...\n\n(Cut at the limit of tokens: tokens of arrakis.conf gives more.)'

local function shown(job, index)
  return job.shown[index] .. (job.cut[index] and CUT or '')
end

local converse, look

-- A failure in the watch and on the screen, of a quiet job in the watch alone; the window has told it, so the line
-- comes read. A question that has no answer is not a part of the conversation, nor are the calls of tools made for it.
-- nil and the text
local function failed(job, text, mark)
  while #job.messages > mark do table.remove(job.messages) end
  job.watch:status(job.last and 'done, the last question failed' or 'failed')
  job.watch:add(text, nil, { quiet = true })
  if not job.quiet then turbojedi.message(text, 'Arrakis') end
  return nil, text
end

-- The answer to the conversation so far, each request waited for in a dialog with the seconds and Cancel. Before it the
-- model may call the tools, ROUNDS turns of calls at most: their results go back in the conversation and it asks again,
-- the last time with the tools refused, so that it answers with what it has. nil and cancel when cancelled
local function ask(job)
  local engine  = job.settings
  local offered = engine.tools and tools.offered() or nil
  local round   = 0

  while true do
    job.watch:status(('working at %s'):format(engine.host))
    local code, body, more = turbojedi.fetch(send(engine, job.system, job.messages, offered, round == tools.ROUNDS))
    if (not code) or (not offered) or (round == tools.ROUNDS) then return code, body, more end

    local calls, turn = request.calls(engine, code, body)
    if not calls then return code, body, more end

    round = round + 1
    for _, message in ipairs(turn) do job.messages[#job.messages + 1] = message end

    local texts = { }
    for index, call in ipairs(calls) do
      job.watch:status(('reading %s for %s'):format(tools.reads(call), engine.host))
      texts[index] = tools.run(job, call)
      if not texts[index] then return nil, 'cancel' end
    end

    for _, message in ipairs(request.results(engine, calls, texts)) do job.messages[#job.messages + 1] = message end
  end
end

-- The answer has come: its text in the watch and on the screen, of a quiet job in the watch alone, the entries it names
-- as lines that go to them, the windows it suggests kept for its dialog. The window shows it, so the lines come read
-- and the watch does not call for attention. asked is the line of the question that gets the index of its answer.
-- The text, the windows it suggests left out; nil and why for a failure
local function done(code, body, more, job, mark, asked)
  local engine = job.settings
  local host   = engine.host

  if not code then
    return failed(job, ('No answer from %s: %s, %s'):format(host, tostring(body), tostring(more)), mark)
  end

  local text, failure, cut = answer(engine, code, body)

  if not text then
    return failed(job, ('%s has answered %s'):format(host, failure), mark)
  end

  -- The record is of single requests, the way a model of one's own is taught: the first one and its answer
  if (not job.last) and engine.record then request.keep(job, text) end

  job.messages[#job.messages + 1] = request.remember(engine, body, text)

  local index   = #job.messages
  local cleaned, windows = tools.windows(text)

  -- The entries the answer names first, then the answer: the newest line is on top, the answer over what it is about
  for found in cleaned:gmatch('%[(%d+)%]') do
    local entry = tonumber(found)
    if job.items[entry] and not job.named[entry] then
      job.named[entry] = true
      job.watch:add(('[%d] %s'):format(entry, line(job.items[entry])), job.items[entry], { quiet = true })
    end
  end

  -- Enter or a double click on the answer in the watch brings it back with a line for a question and its windows
  job.shown[index]   = cleaned
  job.windows[index] = windows
  job.cut[index]   = cut
  job.last         = index
  if asked then asked.index = index end

  job.watch:status('done')
  job.watch:add(shown(job, index), nil, { quiet = true, action = function() converse(job, index) end })

  if not job.quiet then converse(job) end
  return cleaned
end

-- A question in the conversation of the job, label its line in the watch: it goes with the whole conversation, the
-- entries, the calls of tools, the answers and the questions before it, and its answer comes as the others have
local function put(job, content, label)
  local engine = job.settings
  local mark   = #job.messages

  -- The user asks, the answer comes on the screen whoever has made the job
  job.quiet = nil

  job.messages[mark + 1] = { role = 'user', content = content .. '\n\nAnswer in ' .. settings.language(engine) .. '.' }

  -- The question in the watch brings its answer back, once it has come
  local asked = { }
  local added = job.watch:add('? ' .. label, nil, { quiet = true, action = function() converse(job, asked.index) end })

  -- The token of a sign-in renewed when it ends soon
  local ready, reason = oauth.ready(engine)

  if not ready then
    failed(job, ('No request to %s: %s'):format(engine.host, tostring(reason)), mark)
    return
  end

  local code, body, more = ask(job)

  if (not code) and (body == 'cancel') then
    -- The question goes, from the conversation and from the watch; the answers before it stay to ask about
    while #job.messages > mark do table.remove(job.messages) end
    job.watch:delete(added)
    job.watch:status('done, the last question cancelled')
    return
  end

  done(code, body, more, job, mark, asked)
end

-- An answer of a job, the last one without the index of its message, with a line for a question under it and the
-- windows it suggests between them, to open or to ask about
converse = function(job, index)
  local windows = job.windows[index or job.last] or { }
  local titles  = { }

  for number, window in ipairs(windows) do titles[number] = '» ' .. window.title end

  local question, chosen = turbojedi.message(shown(job, index or job.last), job.title,
    { input = '~Q~uestion about the answer', items = (#titles > 0) and titles or nil, list = '~W~indows to open or ask about' })

  if question then
    put(job, question, question)
  elseif chosen then
    look(job, windows[chosen])
  end
end

-- A window the answer has suggested: opened for the user, or the model asked to look into it, the entries of its
-- filter read as read_journal reads them and sent with the question, so that a model without tools gets them too
look = function(job, window)
  local _, chosen = turbojedi.popup({ '~O~pen the window', '~A~sk Arrakis about it' }, window.title)

  if chosen == 1 then
    tools.open(window)
  elseif chosen == 2 then
    job.watch:status(('reading the journal for %s'):format(job.settings.host))
    local entries = tools.read(job, window.arguments)
    if not entries then return job.watch:status('done') end
    put(job, ('Look into the window you have suggested, %s. Its entries:\n%s\n\nWhat do they tell, and what is to look at next?'):format(window.title, entries),
      'Look into ' .. window.title)
  end
end

-- A request of a job waits for its answer in a window with the seconds so far and Cancel, the windows go on meanwhile.
-- quiet of extra leaves the answer and a failure to the watch, no window opens for them: for a caller on the bus, which
-- gets the answer and would wait for the user otherwise. The text of the answer and the number of the watch; nil and
-- why when there is none
function M.analyze(items, what, focus, extra)
  local quiet  = extra and extra.quiet
  local engine = settings.chosen()
  if not engine then return nil, 'no model has been chosen' end
  if not settings.trust(engine) then return nil, ('the user has not let the entries go to %s'):format(engine.host) end

  local ready, reason = oauth.ready(engine)

  if not ready then
    local text = ('No request to %s: %s'):format(engine.host, tostring(reason))
    if not quiet then turbojedi.message(text, 'Arrakis') end
    return nil, text
  end

  number = number + 1

  -- A watch of the job, its status and the answer in its lines; it reads no journal. Of several models the title names
  -- the one of the job, its questions go there whatever is chosen later
  local title = ('Arrakis %d%s: %s'):format(number, engine.name and (' (' .. engine.name .. ')') or '', what or (#items .. ' entries'))
  local watch = turbojedi.watch({ title = title })

  local system, user = request.request(engine, items, focus, extra)
  local job = { number = number, title = title, items = items, watch = watch, system = system, user = user,
                settings = engine, messages = { { role = 'user', content = user } }, named = { }, shown = { }, cut = { },
                windows = { }, quiet = quiet }

  local code, body, more = ask(job)

  if (not code) and (body == 'cancel') then
    watch:status('cancelled')
    return nil, 'the user has cancelled the request', watch.id
  end

  local text, failure = done(code, body, more, job, 0)
  return text, failure, watch.id
end

return M
