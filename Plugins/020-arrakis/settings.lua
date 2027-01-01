-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- The settings of Arrakis: the engines of arrakis.conf, the one chosen of several, and the addresses of other machines
-- the user has said yes to. Read once the module is required: engines, or nil when nothing is set up, and failure when
-- the settings cannot be taken

local plugin = (...):match('^[^.]+')
local oauth  = require(plugin .. '.oauth')

local M = { }

M.SYSTEM = '/etc/turbojedi/arrakis.conf'

local BUDGET = 2000  -- Characters of entries a request takes at least, whatever arrakis.conf says

-- A small model follows the name of a language, not its code
local LANGUAGES = { en = 'English', ru = 'Russian', uk = 'Ukrainian', de = 'German', fr = 'French', es = 'Spanish',
                    it = 'Italian', pt = 'Portuguese', pl = 'Polish', nl = 'Dutch', cs = 'Czech', sv = 'Swedish',
                    tr = 'Turkish', ja = 'Japanese', zh = 'Chinese', ko = 'Korean', he = 'Hebrew', ar = 'Arabic' }

-- A section of that name, made at its first mention: the engines are offered in that order
local function section(found, name, path)
  if not found.sections[name] then
    found.sections[name] = { }
    found.order[#found.order + 1] = name
  end
  found.where[name] = path
  return found.sections[name]
end

-- The settings of a file over the ones there are: the lines before a [name] for every engine, or of the engine of the
-- file for one of arrakis.d, the ones after it of the engine of that name; false when there is no file
local function read(path, found, own)
  local file = io.open(path)
  if not file then return false end

  local into = found.common

  for line in file:lines() do
    local name = line:match('^%s*%[%s*(.-)%s*%]%s*$')

    if name then
      own  = nil
      into = section(found, name, path)
    else
      local key, value = line:match('^%s*([%w_]+)%s*=%s*(.-)%s*$')
      if key and own then
        -- The engine of the file has a line of its own
        into = section(found, own, path)
        own  = nil
      end
      if key then into[key] = value end
    end
  end

  file:close()
  return true
end

-- The engine of a file of arrakis.d that tells no [name]: 50-local.conf is local, the number only orders the files
local function named(file)
  local stem = file:gsub('%.conf$', '')
  return stem:match('^%d+[-_](.+)$') or stem
end

-- One engine: the settings of every engine with the ones of its section over them, checked; name is nil without sections,
-- where the files it is of
local function engine(common, section, name, files, where)
  local settings = { }

  for key, value in pairs(common) do settings[key] = value end
  for key, value in pairs(section or { }) do settings[key] = value end

  settings.name  = name
  settings.files = files

  settings.format  = settings.format or (settings.url and settings.url:match('/v1/messages$') and 'anthropic') or
                     (settings.url and settings.url:match('/v1/responses$') and 'responses') or
                     (settings.url and settings.url:match('/interactions$') and 'gemini') or 'openai'
  -- Room for the lines that tell what a request is made of and for a few entries, the bookmarks for their oldest and
  -- newest and how many there are over time: a smaller budget is taken as the least
  settings.budget  = math.max(BUDGET, tonumber(settings.budget) or 12000)
  settings.timeout = tonumber(settings.timeout) or 600
  settings.tokens  = tonumber(settings.tokens)

  -- Tools the model calls to read more of the journal by itself: the services of Anthropic, OpenAI and Google take them, a
  -- server of a model on this side only when it is started for them, and a model taught on prompt of its own knows none
  local tools = settings.tools and settings.tools:lower()

  if tools and (tools ~= 'yes') and (tools ~= 'no') then
    error(('%s%s has tools = %s, yes or no'):format(where, name and (', the engine ' .. name .. ' there,') or '', settings.tools))
  end

  settings.tools = (tools == 'yes') or ((tools == nil) and (settings.format ~= 'openai') and (settings.prompt == nil))

  -- The windows a model suggests at the end of an answer, told with the instructions of the package: a model of one's own
  -- not taught on them has the instructions alone, as prompt of one's own has
  local windows = settings.windows and settings.windows:lower()

  if windows and (windows ~= 'yes') and (windows ~= 'no') then
    error(('%s%s has windows = %s, yes or no'):format(where, name and (', the engine ' .. name .. ' there,') or '', settings.windows))
  end

  settings.windows = (windows ~= 'no')

  if settings.prompt then
    -- Instructions of one's own, the ones a model has been taught on
    local file = io.open(settings.prompt)
    if not file then error(('prompt %s of %s cannot be read'):format(settings.prompt, files)) end
    settings.instructions = file:read('a'):gsub('%s+$', '')
    file:close()
  end

  if (not settings.url) or (not settings.url:match('^https?://')) or
     ((settings.format ~= 'openai') and (settings.format ~= 'anthropic') and (settings.format ~= 'responses') and
      (settings.format ~= 'gemini')) or
     ((settings.format ~= 'openai') and (not settings.model)) then
    error(('%s%s needs url of http or https, format of openai, anthropic, responses or gemini, and model for the last three'):format(where,
      name and (', the engine ' .. name .. ' there,') or ''))
  end

  if settings.token and ((not turbojedi.lock) or (not turbojedi.notify)) then
    -- Several runs renew the tokens in turn by lock() and notify() of the core
    error(('%s%s has token, which TurboJedi %s does not take yet: 0.21 does'):format(where,
      name and (', the engine ' .. name .. ' there,') or '', turbojedi.version))
  end

  -- The language of the answers, of the locale when not said: ru of ru_RU.UTF-8, en of C.UTF-8 and POSIX
  local locale = os.getenv('LC_ALL') or os.getenv('LC_MESSAGES') or os.getenv('LANG') or ''
  settings.language = settings.language or locale:match('^(%l%l%l?)_') or locale:match('^(%l%l%l?)$') or 'en'

  -- The host of the address, and whether it is this machine: another one is asked about before the first request
  settings.host    = settings.url:match('^https?://%[([^%]]+)%]') or settings.url:match('^https?://([^/:]+)') or '?'
  settings.trusted = (settings.host == 'localhost') or (settings.host == '::1') or
                     (settings.host:match('^127%.%d+%.%d+%.%d+$') ~= nil)

  return settings
end

-- The home of root, and whether a path is in a directory
local function root()
  for line in io.lines('/etc/passwd') do
    local home = line:match('^[^:]*:[^:]*:0:[^:]*:[^:]*:([^:]+)')
    if home then return home end
  end
  return '/root'
end

local function inside(path, directory)
  return path:sub(1, #directory + 1) == directory .. '/'
end

-- The engines of the files, or nil when there is no file. Each place in turn, the system first: its arrakis.conf, then
-- the files of its arrakis.d in the order of their names, the numbers before them tell it; an installer drops a file of
-- its own there and takes it away again, arrakis.conf of the user is not touched. The lines of arrakis.conf before a
-- [name] are of every engine, and one engine of their own when no arrakis.conf has a [name]
local function load()
  local home      = os.getenv('XDG_CONFIG_HOME') or ((os.getenv('HOME') or '') .. '/.config')
  local user      = home .. '/turbojedi/arrakis.conf'
  local found     = { common = { }, sections = { }, order = { }, where = { } }
  local sudo      = turbojedi.sudo and turbojedi.sudo()
  local places    = { M.SYSTEM, user }
  local files     = { }
  local used      = { }
  local foreign   = { }    -- Of a user under sudo, by the place
  local sectioned = false  -- An arrakis.conf with a [name]: its lines before are of every engine only

  if sudo then
    -- The user who has run sudo, not root, has set up the engine
    local own = sudo.home .. '/.config/turbojedi/arrakis.conf'

    -- sudo -E keeps the home of the user: the place is not of root then
    if not inside(user, root()) then foreign[user] = true end
    if user ~= own then places[#places + 1] = own end

    user         = own
    foreign[own] = true
  end

  for _, place in ipairs(places) do
    local folder = place:gsub('%.conf$', '.d')
    local names, reason = { }, nil

    if turbojedi.list then names, reason = turbojedi.list(folder, '*.conf') end

    files[#files + 1] = { path = place, foreign = foreign[place] }

    if not names then
      -- One that cannot be read leaves out its files, not the engines of the others
      turbojedi.log(reason, { problem = true })
    end

    for _, name in ipairs(names or { }) do
      files[#files + 1] = { path = folder .. '/' .. name, own = named(name), foreign = foreign[place] }
    end
  end

  for _, file in ipairs(files) do
    local values = { common = { }, sections = { }, order = { }, where = { } }

    if read(file.path, values, file.own) then
      used[#used + 1] = file.path
      sectioned = sectioned or ((not file.own) and (#values.order > 0))

      -- A section of the same name in a file after is over the one before, key by key, as the lines of every engine
      local function over(into, from)
        for key, value in pairs(from) do
          if file.foreign and ((key == 'prompt') or (key == 'record')) then
            -- Root reads and writes no path a user names: /etc/turbojedi/arrakis.conf or the one of root tell them
            turbojedi.log(('%s of %s is left out under sudo: a path for root goes to %s'):format(key, file.path, M.SYSTEM), { problem = true })
          else
            into[key] = value
          end
        end
      end

      over(found.common, values.common)

      for _, name in ipairs(values.order) do
        over(section(found, name, file.path), values.sections[name])
      end
    end
  end

  if #used == 0 then
    -- Not set up: nothing is offered, nothing is sent anywhere
    turbojedi.log('no ' .. table.concat(places, ', ') .. ' or files of arrakis.d: nothing to offer, nothing sent anywhere')
    return nil
  end

  local engines = { }
  local paths   = table.concat(used, ', ')

  if (#found.order == 0) or ((not sectioned) and found.common.url) then
    -- The engine of arrakis.conf without sections, the first one; named after its file beside the ones of arrakis.d
    engines[1] = engine(found.common, nil, (#found.order > 0) and 'arrakis' or nil, paths, M.SYSTEM .. ' or ' .. user)
  end

  for _, name in ipairs(found.order) do
    engines[#engines + 1] = engine(found.common, found.sections[name], name, paths, found.where[name])
  end

  return engines
end

-- Off without settings, or with settings that cannot be taken
local loaded, engines = pcall(load)

M.failure = (not loaded) and engines or nil
M.engines = (not M.failure) and engines or nil

-- The tokens of the engines of a sign-in, renewed from now on and followed when another run renews them
for _, settings in ipairs(M.engines or { }) do
  if settings.token then oauth.add(settings) end
end

-- What the plugin remembers of the user is arrakis.conf of the state of TurboJedi, ~/.local/state/turbojedi, under sudo
-- the one of the user of sudo, whose arrakis.conf tells the engines: model = the engine chosen of several, the first one
-- offered the next time, and trusted = an address of another machine the user has said yes to, a line each, until the
-- url changes. A core without a directory of state, older than 0.21, would write it over arrakis.conf of the settings:
-- nothing is kept then
local STATE = 'arrakis.conf'
local state = { trusted = { } }
local where = turbojedi.where and turbojedi.where(STATE, { state = true })
local kept  = where and (where ~= turbojedi.where(STATE))

for line in (kept and turbojedi.settings(STATE, nil, { state = true }) or ''):gmatch('[^\n]+') do
  local key, value = line:match('^%s*([%w_]+)%s*=%s*(.-)%s*$')
  if key == 'model' then state.model = value end
  if key == 'trusted' then state.trusted[#state.trusted + 1] = value end
end

-- The file anew with what it holds now; a file that cannot be written leaves it to this run
local function keep(what)
  if not kept then return end

  local lines = { }
  if state.model then lines[1] = 'model = ' .. state.model end
  for _, url in ipairs(state.trusted) do lines[#lines + 1] = 'trusted = ' .. url end

  local done, reason = turbojedi.settings(STATE, table.concat(lines, '\n') .. '\n', { state = true })
  if not done then turbojedi.log(('%s is not kept: %s'):format(what, tostring(reason)), { problem = true }) end
end

for _, settings in ipairs(M.engines or { }) do
  for _, url in ipairs(state.trusted) do
    if url == settings.url then settings.trusted = true end
  end

  turbojedi.log(('%s: %s%s at %s, model %s, answers in %s%s%s%s%s'):format(settings.files,
    settings.name and (settings.name .. ', ') or '', settings.format, settings.url,
    settings.model or 'of the server', settings.language, settings.prompt and (', instructions of ' .. settings.prompt) or '',
    settings.token and (', the tokens of ' .. settings.token .. ' of the state') or '',
    settings.record and (', answers recorded to ' .. settings.record) or '',
    settings.trusted and '' or ', another machine: asked before the first request'))
end

-- The engine of the requests: of several, the first request of a run asks which one, and Choose the model of the
-- Plugins menu asks again; nil when the choice is cancelled
local current

function M.chosen(again)
  local engines = M.engines

  if #engines == 1 then return engines[1] end
  if current and not again then return current end

  local last    = current and current.name or state.model
  local names   = { }
  local initial = 1

  for index, settings in ipairs(engines) do
    names[index] = ('%s: %s at %s'):format(settings.name, settings.model or 'the model of the server', settings.host)
    if settings.name == last then initial = index end
  end

  local _, index = turbojedi.choose('Arrakis: the model', names, initial)
  if not index then return nil end

  current = engines[index]

  if current.name ~= state.model then
    state.model = current.name
    keep('the choice')
  end

  return current
end

-- Whether the entries may go to the machine of the engine: this one, one said yes to before, or one the user says yes
-- to now, not asked again for this url
function M.trust(settings)
  if settings.trusted then return true end
  if not turbojedi.confirm(('The entries go to %s, another machine. Send them?'):format(settings.host)) then return false end

  -- Every engine of that url, as the next run takes them
  for _, engine in ipairs(M.engines or { }) do
    if engine.url == settings.url then engine.trusted = true end
  end

  settings.trusted = true
  state.trusted[#state.trusted + 1] = settings.url
  keep('the answer')
  return true
end

-- The name of the language of the answers
function M.language(settings)
  return LANGUAGES[settings.language] or settings.language
end

return M
