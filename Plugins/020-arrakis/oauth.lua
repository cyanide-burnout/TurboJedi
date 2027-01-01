-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- Tokens of OAuth 2 of an engine whose token = names a file of the state of TurboJedi, ~/.local/state/turbojedi/name,
-- under sudo the one of the user of sudo: the one who signs in writes it, arrakis-chatgpt.py of TurboJedi for ChatGPT, and the
-- plugin renews it. The file is key = value: token_url, client_id, access_token, refresh_token, expires in seconds of the
-- epoch, resource when the service wants it with the renewal; the other lines stay as they are. Several runs of TurboJedi
-- share it: the one that takes lock() renews it and writes it, the others take it anew when notify() tells it has changed

local cjson = require('cjson')

local M = { }

local EARLY = 300  -- Seconds before the end of a token it is renewed
local LEAST = 60   -- Seconds a token has to have left for a request
local RETRY = 30   -- Seconds after which a renewal is tried again, when another run holds the file or the service fails

local files = { }  -- By the name of the file: its lines, its values, the timer of the renewal, the notice of the changes

local function now()
  return os.time()
end

-- The file as it is now: false and why when it cannot be read
local function read(file)
  local text = turbojedi.settings(file.name, nil, { state = true })

  if not text then
    file.values  = { }
    file.lines   = { }
    file.failure = ('%s of the state is not there: sign in again by arrakis-chatgpt.py of TurboJedi'):format(file.name)
    return false
  end

  file.values  = { }
  file.lines   = { }
  file.failure = nil

  for line in text:gmatch('[^\n]+') do
    local key, value = line:match('^%s*([%w_]+)%s*=%s*(.-)%s*$')
    file.lines[#file.lines + 1] = { line = line, key = key }
    if key then file.values[key] = value end
  end

  if (not file.values.access_token) or (not file.values.token_url) or (not file.values.client_id) then
    file.failure = ('%s of the state has no access_token, token_url or client_id: sign in again'):format(file.name)
    return false
  end

  return true
end

-- The file anew with the values of now, its other lines kept, 0600: the tokens are of the user alone
local function write(file)
  local lines = { }
  local done  = { }

  for _, item in ipairs(file.lines) do
    if item.key and file.values[item.key] then
      lines[#lines + 1] = ('%s = %s'):format(item.key, file.values[item.key])
      done[item.key] = true
    elseif not item.key then
      lines[#lines + 1] = item.line
    end
  end

  for _, key in ipairs({ 'access_token', 'refresh_token', 'id_token', 'expires' }) do
    if file.values[key] and not done[key] then lines[#lines + 1] = ('%s = %s'):format(key, file.values[key]) end
  end

  return turbojedi.settings(file.name, table.concat(lines, '\n') .. '\n', { state = true, private = true })
end

local function left(file)
  return (tonumber(file.values.expires) or 0) - now()
end

-- Seconds before the end the token is renewed, half of its life for a short one
local function early(file)
  return math.min(EARLY, (file.life or (2 * EARLY)) // 2)
end

local renew

-- The renewal at its time, before the token ends, or again soon after a failure
local function schedule(file, seconds)
  if file.timer then file.timer:cancel() end
  if not file.values.refresh_token then return end

  seconds = seconds or math.max(file.life and RETRY or 0, left(file) - early(file))
  file.timer = turbojedi.timeout(seconds * 1000, function() renew(file) end)
end

local function form(values)
  local parts = { }

  for _, key in ipairs({ 'grant_type', 'client_id', 'refresh_token', 'resource' }) do
    if values[key] then
      parts[#parts + 1] = key .. '=' .. values[key]:gsub('[^%w%-%._~]', function(character)
        return ('%%%02X'):format(character:byte())
      end)
    end
  end

  return table.concat(parts, '&')
end

-- The answer of the service of the tokens, the lock let go after it: true, or nil and why
local function take(file, lock, code, body)
  local decoded, data = pcall(cjson.decode, body or '')
  local failure

  if not code then
    failure = ('no answer from %s: %s'):format(file.values.token_url, tostring(body))
  elseif (code ~= 200) or (not decoded) or (type(data) ~= 'table') or (type(data.access_token) ~= 'string') then
    -- The error is a word, or a table of its code and message
    local answer = decoded and (type(data) == 'table') and data or { }
    local word   = answer.error
    local told   = answer.error_description

    if type(word) == 'table' then
      told = told or word.message
      word = (type(word.code) == 'string') and word.code or word.type
    end

    word    = (type(word) == 'string') and word or ''
    told    = (type(told) == 'string') and told or ((word ~= '') and word or tostring(body):sub(1, 200))
    failure = ('%s has not renewed the token, %d: %s'):format(file.values.token_url, code, told)

    if word:match('invalid') or word:match('expired') or word:match('reused') then
      -- The token of renewal is no more: only a new sign-in helps
      failure = failure .. '; sign in again by arrakis-chatgpt.py of TurboJedi'
      file.dead = true
    end
  else
    file.values.access_token  = data.access_token
    file.values.refresh_token = (type(data.refresh_token) == 'string') and data.refresh_token or file.values.refresh_token
    file.values.id_token      = (type(data.id_token) == 'string') and data.id_token or file.values.id_token
    file.life                 = math.max(0, math.floor(tonumber(data.expires_in) or 3600))
    file.values.expires       = tostring(now() + file.life)

    local done, reason = write(file)
    file.unsaved = not done

    if not done then
      -- This run has it alone, the one of the file is no more: written again soon
      turbojedi.log(('the renewed token is not kept: %s'):format(tostring(reason)), { problem = true })
    end
  end

  lock:unlock()

  if failure then
    file.failure = failure
    turbojedi.log(failure, { problem = true })
    if not file.dead then schedule(file, RETRY) end
    return nil, failure
  end

  file.failure = nil
  schedule(file, file.unsaved and RETRY or nil)
  return true
end

-- A renewal by this run when it gets the file, waited for in a dialog when wait is said, else its answer comes later.
-- Another run that holds it renews it: the change comes by notify()
renew = function(file, wait)
  local lock, reason = turbojedi.lock(file.name, { state = true })

  if not lock then
    -- Taken away, by arrakis-chatgpt.py --remove for one: nothing to renew till a sign-in puts it back, notify() tells it
    if (reason ~= 'busy') and (not file.unsaved) and (not read(file)) then
      if file.timer then file.timer:cancel() end
      return nil, file.failure
    end

    if reason ~= 'busy' then
      file.failure = reason
      turbojedi.log(('the token of %s is not renewed: %s'):format(file.name, tostring(reason)), { problem = true })
    end
    schedule(file, RETRY)
    return nil, (reason == 'busy') and 'another run of TurboJedi renews the token, try again in a moment' or reason
  end

  -- A renewed token that could not be written goes to the file first
  if file.unsaved then file.unsaved = not write(file) end

  -- Renewed by another run meanwhile, or signed in anew
  if (file.unsaved or read(file)) and (left(file) > early(file)) then
    lock:unlock()
    schedule(file, file.unsaved and RETRY or nil)
    return true
  end

  if (not file.values.refresh_token) or file.failure then
    lock:unlock()
    return nil, file.failure or ('%s has no refresh_token: sign in again'):format(file.name)
  end

  file.dead = nil

  local query = { url = file.values.token_url, method = 'POST', timeout = 60, body = form({
                  grant_type = 'refresh_token', client_id = file.values.client_id,
                  refresh_token = file.values.refresh_token, resource = file.values.resource }),
                  headers = { ['Content-Type'] = 'application/x-www-form-urlencoded', Accept = 'application/json' } }

  -- Without an answer, fetch() gives nil, how and why: the why is told
  if wait then
    local code, body, more = turbojedi.fetch(query)
    return take(file, lock, code, code and body or more or body)
  end

  -- A request that has not started calls no callback: the lock goes and the renewal is tried again all the same
  local handle, how, why = turbojedi.fetch(query, function(code, body, more) take(file, lock, code, code and body or more or body) end)
  if not handle then return take(file, lock, nil, why or how) end
  return nil, 'renewed in the background'
end

-- The file of an engine: read, its renewal set, its changes followed; one for all the engines that name it
function M.add(engine)
  local file = files[engine.token]

  if not file then
    file = { name = engine.token }
    files[engine.token] = file

    read(file)
    schedule(file)

    local notice, reason = turbojedi.notify(file.name, { state = true }, function()
      -- Renewed by another run or by this one, or signed in anew: its timer follows the new end
      if read(file) then
        file.dead    = nil
        file.unsaved = nil
        schedule(file)
      end
    end)

    if not notice then
      turbojedi.log(('the changes of %s are not followed: %s'):format(file.name, tostring(reason)), { problem = true })
    end

    file.notice = notice
  end

  return file
end

-- The token of an engine for a request now, renewed first when it ends soon: true, or nil and why
function M.ready(engine)
  if not engine.token then return true end

  local file = M.add(engine)

  if (not file.values.access_token) or (left(file) < LEAST) then
    local done, reason = renew(file, true)
    if not done then return nil, reason end
  end

  engine.access = file.values.access_token
  return true
end

-- What the status tells of the token of an engine
function M.status(engine)
  local file = M.add(engine)
  if file.failure then return file.failure end
  return ('%s of the state, renewed by itself, this one till %s'):format(file.name,
    turbojedi.date('%H:%M', tonumber(file.values.expires) or 0))
end

return M
