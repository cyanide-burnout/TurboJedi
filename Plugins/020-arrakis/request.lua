-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- A request to the service, of the format of OpenAI, of its Responses, of Anthropic or of Gemini, and the text of its
-- answer. Tools that teach a model of one's own make the requests the way this module does: the instructions are
-- prompts/instructions.txt, the entries the lines of listing()

local plugin   = (...):match('^[^.]+')
local settings = require(plugin .. '.settings')

-- Of its own, the decoded lists of an answer marked: the turn of a model goes back to it with its tool calls, and an empty
-- list of it stays a list
local cjson = require('cjson').new()
cjson.decode_array_with_array_mt(true)

local M = { }

M.TOKENS = 2048    -- Of an answer, Anthropic wants it said: a few sentences of Cyrillic take a thousand

local LEVELS = { [0] = 'EMERG', 'ALERT', 'CRIT', 'ERR', 'WARNING', 'NOTICE', 'INFO', 'DEBUG' }

-- The instructions of the package; prompt of the settings takes their place, and the windows a model may suggest go
-- along only with the ones of the package, unless windows = no tells the model has not been taught on them
local INSTRUCTIONS = assert(turbojedi.resource('prompts/instructions.txt')):gsub('%s+$', '')
local WINDOWS      = assert(turbojedi.resource('prompts/windows.txt')):gsub('%s+$', '')

-- A field the journal has several times is a list, the first value tells enough here
function M.first(value)
  if type(value) == 'table' then return value[1] end
  return value
end

local first = M.first

-- One line of an entry for the model: time in the zone of the user, host, unit, process, level, message
function M.line(item)
  local stamp    = item.__REALTIME_TIMESTAMP
  local name     = first(item.SYSLOG_IDENTIFIER) or first(item._COMM) or '?'
  local pid      = first(item._PID)
  local unit     = first(item._SYSTEMD_UNIT)
  local priority = tonumber(first(item.PRIORITY) or '')

  return ('%s %s%s %s%s %s: %s'):format(
    stamp and turbojedi.date('%Y-%m-%d %H:%M:%S', stamp // 1000000) .. ('.%03d'):format((stamp // 1000) % 1000) or '?',
    first(item._HOSTNAME) or '?', unit and (' ' .. unit) or '', name, pid and ('[' .. pid .. ']') or '',
    LEVELS[priority] or 'INFO', ((first(item.MESSAGE) or ''):gsub('%s+$', '')))
end

-- Numbered lines up to the budget, the newest kept when there are too many: what has failed last tells most
local function listing(engine, items)
  local lines = { }
  local size  = 0
  local start = #items

  while start > 0 do
    local text = ('[%d] %s'):format(start, M.line(items[start]))
    if (size + #text > engine.budget) and (#lines > 0) then break end
    table.insert(lines, 1, text)
    size  = size + #text + 1
    start = start - 1
  end

  if start > 0 then
    table.insert(lines, 1, ('(%d older entries left out)'):format(start))
  end

  return table.concat(lines, '\n')
end

-- Bytes of an entry that are not UTF-8 become ?: the service would refuse the whole request for them
local function clean(text)
  local parts = { }
  local start = 1

  while true do
    local length, bad = utf8.len(text, start)
    if length then break end
    parts[#parts + 1] = text:sub(start, bad - 1)
    parts[#parts + 1] = '?'
    start = bad + 1
  end

  parts[#parts + 1] = text:sub(start)
  return table.concat(parts)
end

-- The conversation as steps of Gemini: a message of the user, an answer with the steps it has come of, the steps of a
-- turn with calls and the results of the calls as they are
local function makeSteps(messages)
  local steps = { }

  for _, message in ipairs(messages) do
    if message.steps then
      for _, step in ipairs(message.steps) do steps[#steps + 1] = step end
    elseif message.role then
      steps[#steps + 1] = { type = (message.role == 'assistant') and 'model_output' or 'user_input',
                            content = { { type = 'text', text = message.content } } }
    else
      steps[#steps + 1] = message
    end
  end

  return steps
end

-- The request of the format of the service: the instructions and the messages so far, the last one of the user or the
-- results of tools. tools are the ones the model may call, { name, description, parameters } of JSON Schema; last
-- tells it to answer without them once it has had its share
function M.send(engine, system, messages, tools, last)
  local headers = { ['Content-Type'] = 'application/json' }
  local body
  local offered = { }

  if engine.format == 'anthropic' then
    headers['anthropic-version'] = '2023-06-01'
    if engine.key then headers['x-api-key'] = engine.key end
    body = { model = engine.model, max_tokens = engine.tokens or M.TOKENS, stream = false, system = system,
             messages = messages }
    for index, tool in ipairs(tools or { }) do
      offered[index] = { name = tool.name, description = tool.description, input_schema = tool.parameters }
    end
    if tools then body.tools, body.tool_choice = offered, { type = last and 'none' or 'auto' } end
  elseif engine.format == 'responses' then
    -- The token of a sign-in, oauth.ready() has renewed it, or a key; the plan of ChatGPT takes nothing but a stream
    if engine.access or engine.key then headers.Authorization = 'Bearer ' .. (engine.access or engine.key) end
    body = { model = engine.model, instructions = system, input = messages, store = false, stream = true,
             max_output_tokens = engine.tokens }
    for index, tool in ipairs(tools or { }) do
      offered[index] = { type = 'function', name = tool.name, description = tool.description, parameters = tool.parameters,
                         strict = false }
    end
    if tools then
      -- Nothing is kept by the service: the thinking before a call goes back with it, encrypted
      body.tools, body.tool_choice, body.include = offered, last and 'none' or 'auto', { 'reasoning.encrypted_content' }
    end
  elseif engine.format == 'gemini' then
    if engine.key then headers['x-goog-api-key'] = engine.key end
    -- The service would keep the entries for weeks unless told not to
    body = { model = engine.model, system_instruction = system, input = makeSteps(messages), store = false, stream = false }
    for index, tool in ipairs(tools or { }) do
      offered[index] = { type = 'function', name = tool.name, description = tool.description, parameters = tool.parameters }
    end
    if tools then body.tools = offered end
    if tools or engine.tokens then
      body.generation_config = { max_output_tokens = engine.tokens, tool_choice = tools and (last and 'none' or 'auto') or nil }
    end
  else
    if engine.key then headers.Authorization = 'Bearer ' .. engine.key end
    -- The whole answer at once: some servers stream when not told, fm serve of macOS for one
    body = { model = engine.model, max_tokens = engine.tokens, stream = false,
             messages = { { role = 'system', content = system }, table.unpack(messages) } }
    for index, tool in ipairs(tools or { }) do
      offered[index] = { type = 'function', ['function'] = { name = tool.name, description = tool.description,
                                                              parameters = tool.parameters } }
    end
    if tools then body.tools, body.tool_choice = offered, last and 'none' or 'auto' end
  end

  return { url = engine.url, method = 'POST', headers = headers, body = clean(cjson.encode(body)), timeout = engine.timeout }
end

-- The messages that give the results of the calls back, one text for each call: Anthropic takes them in one message of
-- the user, OpenAI in one message of a tool each, Responses as items of the input, Gemini as steps of it
function M.results(engine, calls, texts)
  local messages = { }

  if engine.format == 'anthropic' then
    local parts = { }
    for index, call in ipairs(calls) do
      parts[index] = { type = 'tool_result', tool_use_id = call.id, content = texts[index] }
    end
    messages[1] = { role = 'user', content = parts }
  elseif engine.format == 'responses' then
    for index, call in ipairs(calls) do
      messages[index] = { type = 'function_call_output', call_id = call.id, output = texts[index] }
    end
  elseif engine.format == 'gemini' then
    for index, call in ipairs(calls) do
      messages[index] = { type = 'function_result', name = call.name, call_id = call.id,
                          result = { { type = 'text', text = texts[index] } } }
    end
  else
    for index, call in ipairs(calls) do
      messages[index] = { role = 'tool', tool_call_id = call.id, content = texts[index] }
    end
  end

  return messages
end

-- A text cut to most characters of UTF-8, never in the middle of one, … told where it is cut
function M.clip(text, most)
  local cut = utf8.offset(text, most + 1)
  return (cut and (cut <= #text)) and (text:sub(1, cut - 1) .. '…') or text
end

-- The instructions and the first message of a job, of the entries it has been made of; focus is the number of the entry
-- chosen when the ones before it are only what has led to it. Another plugin may tell more: notes before the entries,
-- within the budget as well, and the question after them
function M.request(engine, items, focus, extra)
  local tongue = settings.language(engine)
  local system = engine.instructions or (engine.windows and (INSTRUCTIONS .. '\n\n' .. WINDOWS)) or INSTRUCTIONS
  system = system:gsub('{language}', function() return tongue end)
  local user   = listing(engine, items)
  local notes  = extra and extra.notes

  if notes and (notes ~= '') then
    if #notes > engine.budget then notes = M.clip(notes, engine.budget) .. '\n(the rest left out)' end
    user = notes .. '\n\n' .. user
  end

  if focus then
    user = user .. ('\n\nExplain entry [%d]. The entries before it are of the same unit or program, only what has led to it.'):format(focus)
  end

  if extra and extra.question then
    user = user .. '\n\n' .. extra.question
  end

  user = user .. '\n\nAnswer in ' .. tongue .. '.'
  return system, user
end

-- An answer with its request as a line of JSON of the file of record, for teaching a model of one's own: the entries are
-- in it, so the core makes the file 0600 and writes only to one of the process alone, never through a link
function M.keep(job, text)
  local engine = job.settings
  local line = cjson.encode({ time = os.time(), url = engine.url, model = engine.model, format = engine.format,
                              language = engine.language, system = job.system, user = job.user, answer = text }) .. '\n'
  local done, reason = turbojedi.append(engine.record, line)

  if not done then
    turbojedi.log(('record %s cannot be written: %s'):format(engine.record, tostring(reason)), { problem = true })
  end
end

-- The text of an answer of Responses, a stream of events: the pieces of the text, then completed, or incomplete at the
-- limit of tokens; nil and why there is none
local function streamed(code, body)
  if (code < 200) or (code > 299) then
    local decoded, data = pcall(cjson.decode, body)
    local failure = decoded and (type(data) == 'table') and
      ((type(data.error) == 'table') and (data.error.message or data.error.code) or data.error or data.detail)
    return nil, ('%d: %s'):format(code, (type(failure) == 'string') and failure or body:sub(1, 200))
  end

  local parts = { }
  local items = { }
  local ended
  local reason
  local failure

  for line in body:gmatch('[^\r\n]+') do
    local decoded, event = pcall(cjson.decode, line:match('^data:%s*(.+)$') or '')

    if decoded and (type(event) == 'table') then
      local response = (type(event.response) == 'table') and event.response or { }

      if (event.type == 'response.output_text.delta') and (type(event.delta) == 'string') then
        parts[#parts + 1] = event.delta
      elseif (event.type == 'response.output_item.done') and (type(event.item) == 'table') then
        -- The items of the turn, the thinking and the calls of tools among them
        items[#items + 1] = event.item
      elseif event.type == 'response.completed' then
        ended = 'completed'
      elseif event.type == 'response.incomplete' then
        ended  = 'incomplete'
        reason = (type(response.incomplete_details) == 'table') and response.incomplete_details.reason or nil
      elseif (event.type == 'response.failed') or (event.type == 'error') then
        local problem = (event.type == 'error') and event or response.error
        failure = (type(problem) == 'table') and (problem.message or problem.code) or 'failed'
      end
    end
  end

  if failure then
    -- The limit of the plan reached comes this way too, subscription_sharing_usage_limit_exceeded
    return nil, ('%d, failed: %s'):format(code, tostring(failure))
  end

  if not ended then
    return nil, ('%d, the stream has ended before the answer: %s'):format(code, body:sub(1, 200))
  end

  return table.concat(parts), reason or ended, reason == 'max_output_tokens', items
end

-- The calls of tools of a turn: { id, name, arguments } with the arguments decoded, the ones that do not decode as {}
local function call(id, name, arguments)
  if type(arguments) == 'string' then
    local decoded, value = pcall(cjson.decode, arguments)
    arguments = (decoded and (type(value) == 'table')) and value or { }
  end
  return { id = id, name = name, arguments = (type(arguments) == 'table') and arguments or { } }
end

-- The steps of an answer of Gemini, the thinking among them: the service wants them back as they have come
local function getSteps(data)
  local steps = { }

  for _, step in ipairs((type(data.steps) == 'table') and data.steps or { }) do
    if (type(step) == 'table') and (step.type ~= 'user_input') then steps[#steps + 1] = step end
  end

  return steps
end

-- An answer as a message of the conversation, for the questions after it
function M.remember(engine, body, text)
  local message = { role = 'assistant', content = text }

  if engine.format == 'gemini' then
    message.steps = { }
    for _, step in ipairs(getSteps(cjson.decode(body))) do
      -- A call that nobody has run has no result to go with it
      if step.type ~= 'function_call' then message.steps[#message.steps + 1] = step end
    end
  end

  return message
end

-- The calls of tools of an answer and the turn of the model as messages of the conversation, which go back with their
-- results; nil when the model answers without them
function M.calls(engine, code, body)
  if (code < 200) or (code > 299) then return nil end

  if engine.format == 'responses' then
    local _, _, _, items = streamed(code, body)
    local calls = { }
    for _, item in ipairs(items or { }) do
      if item.type == 'function_call' then calls[#calls + 1] = call(item.call_id, item.name, item.arguments) end
    end
    -- The turn without its message of text, the answer is not done yet
    local turn = { }
    for _, item in ipairs(items or { }) do
      if (item.type == 'reasoning') or (item.type == 'function_call') then turn[#turn + 1] = item end
    end
    return (#calls > 0) and calls or nil, turn
  end

  local decoded, data = pcall(cjson.decode, body)
  if (not decoded) or (type(data) ~= 'table') then return nil end

  if engine.format == 'anthropic' then
    local calls = { }
    for _, part in ipairs(type(data.content) == 'table' and data.content or { }) do
      if (type(part) == 'table') and (part.type == 'tool_use') then calls[#calls + 1] = call(part.id, part.name, part.input) end
    end
    return (#calls > 0) and calls or nil, { { role = 'assistant', content = data.content } }
  end

  if engine.format == 'gemini' then
    local calls = { }
    local steps = getSteps(data)
    for _, step in ipairs(steps) do
      if step.type == 'function_call' then calls[#calls + 1] = call(step.id, step.name, step.arguments) end
    end
    return (#calls > 0) and calls or nil, steps
  end

  local choice  = (type(data.choices) == 'table') and data.choices[1]
  local message = (type(choice) == 'table') and choice.message
  local calls   = { }

  for _, item in ipairs((type(message) == 'table') and (type(message.tool_calls) == 'table') and message.tool_calls or { }) do
    if (type(item) == 'table') and (type(item['function']) == 'table') then
      calls[#calls + 1] = call(item.id, item['function'].name, item['function'].arguments)
    end
  end

  if #calls == 0 then return nil end
  return calls, { { role = 'assistant', content = (type(message.content) == 'string') and message.content or cjson.null,
                    tool_calls = message.tool_calls } }
end

-- The text of an answer, or nil and why there is none
function M.answer(engine, code, body)
  local text
  local cut
  local reason

  if engine.format == 'responses' then
    text, reason, cut = streamed(code, body)
    if not text then return nil, reason end
    return M.finish(text, cut, reason)
  end

  local decoded, data = pcall(cjson.decode, body)

  if not decoded or (type(data) ~= 'table') then
    return nil, ('%d, not JSON: %s'):format(code, body:sub(1, 200))
  end

  if (code < 200) or (code > 299) then
    local failure = type(data.error) == 'table' and data.error.message or data.error or data.message
    return nil, ('%d: %s'):format(code, type(failure) == 'string' and failure or body:sub(1, 200))
  end

  -- The limit of tokens reached: the text stops where it has been, of a model that thinks first maybe before any
  if engine.format == 'anthropic' then
    local parts = { }
    for _, part in ipairs(type(data.content) == 'table' and data.content or { }) do
      if (type(part) == 'table') and (part.type == 'text') then parts[#parts + 1] = part.text end
    end
    text = table.concat(parts, '\n')
    reason = data.stop_reason
    cut    = reason == 'max_tokens'
  elseif engine.format == 'gemini' then
    local parts = { }
    for _, step in ipairs(getSteps(data)) do
      if (step.type == 'model_output') and (type(step.content) == 'table') then
        local pieces = { }
        for _, part in ipairs(step.content) do
          if (type(part) == 'table') and (part.type == 'text') then pieces[#pieces + 1] = part.text end
        end
        parts[#parts + 1] = table.concat(pieces)
      end
    end
    text = table.concat(parts, '\n')
    reason = data.status
    cut    = reason == 'incomplete'
  else
    local choice = type(data.choices) == 'table' and data.choices[1]
    text = type(choice) == 'table' and type(choice.message) == 'table' and choice.message.content
    reason = type(choice) == 'table' and choice.finish_reason or nil
    cut    = reason == 'length'
    if cut and (text == cjson.null) then text = '' end
  end

  if type(text) ~= 'string' then
    return nil, 'no text in the answer: ' .. body:sub(1, 200)
  end

  return M.finish(text, cut, reason)
end

-- The text as it is shown: the thinking left out, nil and why for an empty one
function M.finish(text, cut, reason)
  -- A reasoning model thinks aloud first, the answer is after it; cut while thinking, there is none
  text = text:gsub('<think>.-</think>', ''):gsub('<think>.*$', ''):gsub('^%s+', ''):gsub('%s+$', '')

  if cut and (text == '') then
    return nil, 'nothing but thinking before the limit of tokens: raise tokens of arrakis.conf'
  elseif text == '' then
    -- Why the model has stopped tells more than the empty text: a refusal, a filter of the service
    return nil, ('an empty text, stopped by %s'):format((reason ~= cjson.null) and tostring(reason) or 'nil')
  end

  return text, nil, cut
end

return M
