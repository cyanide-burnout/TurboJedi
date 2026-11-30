-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026

-- The settings of Arrakis: the engines of arrakis.conf, the one chosen of several, and the addresses of other machines
-- the user has said yes to. Read once the module is required: engines, or nil when nothing is set up, and failure when
-- the settings cannot be taken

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

  settings.format  = settings.format or (settings.url and settings.url:match('/v1/messages$') and 'anthropic') or 'openai'
  -- Room for the lines that tell what a request is made of and for a few entries, the bookmarks for their oldest and
  -- newest and how many there are over time: a smaller budget is taken as the least
  settings.budget  = math.max(BUDGET, tonumber(settings.budget) or 12000)
  settings.timeout = tonumber(settings.timeout) or 600
  settings.tokens  = tonumber(settings.tokens)

  if settings.prompt then
    -- Instructions of one's own, the ones a model has been taught on
    local file = io.open(settings.prompt)
    if not file then error(('prompt %s of %s cannot be read'):format(settings.prompt, files)) end
    settings.instructions = file:read('a'):gsub('%s+$', '')
    file:close()
  end

  if (not settings.url) or (not settings.url:match('^https?://')) or
     ((settings.format ~= 'openai') and (settings.format ~= 'anthropic')) or
     ((settings.format == 'anthropic') and (not settings.model)) then
    error(('%s%s needs url of http or https, format of openai or anthropic, and model for anthropic'):format(where,
      name and (', the engine ' .. name .. ' there,') or ''))
  end

  -- The language of the answers, of the locale when not said: ru of ru_RU.UTF-8, en of C.UTF-8 and POSIX; the one
  -- chosen in the Plugins menu goes over both, and the first item there gives this one back
  local locale = os.getenv('LC_ALL') or os.getenv('LC_MESSAGES') or os.getenv('LANG') or ''
  settings.told       = settings.language and 'of the files' or 'of the locale'
  settings.language   = settings.language or locale:match('^(%l%l%l?)_') or locale:match('^(%l%l%l?)$') or 'en'
  settings.configured = { language = settings.language, told = settings.told }

  -- The host of the address, and whether it is this machine: another one is asked about before the first request
  settings.host    = settings.url:match('^https?://%[([^%]]+)%]') or settings.url:match('^https?://([^/:]+)') or '?'
  settings.trusted = (settings.host == 'localhost') or (settings.host == '::1') or
                     (settings.host:match('^127%.%d+%.%d+%.%d+$') ~= nil)

  return settings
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
  local sectioned = false  -- An arrakis.conf with a [name]: its lines before are of every engine only

  if sudo then
    -- The user who has run sudo, not root, has set up the engine
    user = sudo.home .. '/.config/turbojedi/arrakis.conf'
    places[#places + 1] = user
  end

  for index, place in ipairs(places) do
    local folder = place:gsub('%.conf$', '.d')
    local names, reason = { }, nil

    if turbojedi.list then names, reason = turbojedi.list(folder, '*.conf') end

    files[#files + 1] = { path = place, foreign = sudo and (index == 3) }

    if not names then
      -- One that cannot be read leaves out its files, not the engines of the others
      turbojedi.log(reason, { problem = true })
    end

    for _, name in ipairs(names or { }) do
      files[#files + 1] = { path = folder .. '/' .. name, own = named(name), foreign = sudo and (index == 3) }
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

-- An address another than this machine a user has said yes to is kept in arrakis-trusted.txt among the settings of
-- TurboJedi, a url a line, until it changes; under sudo the file of the user of sudo, whose arrakis.conf tells the url.
-- The engine chosen of several is kept in arrakis-chosen.txt, the first one offered the next time, the language chosen
-- in arrakis-language.txt, over the files and the locale for every engine
local TRUSTED  = 'arrakis-trusted.txt'
local CHOSEN   = 'arrakis-chosen.txt'
local LANGUAGE = 'arrakis-language.txt'

-- The languages the models of Arrakis are taught and measured in, languages of their manifest.json; the others are
-- offered as well, a large model of a service speaks them
local MEASURED = { 'ru', 'en' }

-- The language of every engine: the one chosen, or nil for the one of the files or of the locale
local function speak(code)
  for _, settings in ipairs(M.engines or { }) do
    settings.language = code or settings.configured.language
    settings.told     = code and 'chosen in the Plugins menu' or settings.configured.told
  end
end

speak((turbojedi.settings(LANGUAGE) or ''):match('^%s*(%l%l%l?)%s*$'))

for _, settings in ipairs(M.engines or { }) do
  if not settings.trusted then
    for line in (turbojedi.settings(TRUSTED) or ''):gmatch('[^\n]+') do
      if line:match('^%s*(.-)%s*$') == settings.url then settings.trusted = true end
    end
  end

  turbojedi.log(('%s: %s%s at %s, model %s, answers in %s%s%s%s'):format(settings.files,
    settings.name and (settings.name .. ', ') or '', settings.format, settings.url,
    settings.model or 'of the server', settings.language, settings.prompt and (', instructions of ' .. settings.prompt) or '',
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

  local last    = current and current.name or (turbojedi.settings(CHOSEN) or ''):match('^%s*(.-)%s*$')
  local names   = { }
  local initial = 1

  for index, settings in ipairs(engines) do
    names[index] = ('%s: %s at %s'):format(settings.name, settings.model or 'the model of the server', settings.host)
    if settings.name == last then initial = index end
  end

  local _, index = turbojedi.choose('Arrakis: the model', names, initial)
  if not index then return nil end

  current = engines[index]

  if current.name ~= last then
    local kept, reason = turbojedi.settings(CHOSEN, current.name .. '\n')
    if not kept then turbojedi.log(('the choice is not kept: %s'):format(tostring(reason)), { problem = true }) end
  end

  return current
end

-- Whether the entries may go to the machine of the engine: this one, one said yes to before, or one the user says yes
-- to now, not asked again for this url
function M.trust(settings)
  if settings.trusted then return true end
  if not turbojedi.confirm(('The entries go to %s, another machine. Send them?'):format(settings.host)) then return false end

  settings.trusted = true

  -- A file that cannot be written leaves it to this run
  local kept, reason = turbojedi.settings(TRUSTED, (turbojedi.settings(TRUSTED) or '') .. settings.url .. '\n')
  if not kept then turbojedi.log(('the answer is not kept: %s'):format(tostring(reason)), { problem = true }) end
  return true
end

-- The name of the language of the answers
function M.language(settings)
  return LANGUAGES[settings.language] or settings.language
end

-- Choose the language of the Plugins menu: the one of the files or of the locale first, the measured ones, the others
-- by their names, and a code of one's own; kept for the user, a file that cannot be written leaves it to this run
function M.choose()
  local engine   = current or M.engines[1]
  local codes    = { }
  local measured = { }
  local items    = { ('As the settings tell: %s, %s'):format(LANGUAGES[engine.configured.language] or engine.configured.language, engine.configured.told) }
  local initial  = 1

  for _, code in ipairs(MEASURED) do
    codes[#codes + 1] = code
    measured[code]    = true
  end

  local others = { }
  for code in pairs(LANGUAGES) do
    if not measured[code] then others[#others + 1] = code end
  end
  table.sort(others, function(one, other) return LANGUAGES[one] < LANGUAGES[other] end)
  for _, code in ipairs(others) do codes[#codes + 1] = code end

  for index, code in ipairs(codes) do
    items[index + 1] = ('%s, %s'):format(LANGUAGES[code], measured[code] and 'the models of Arrakis are measured in it' or 'not measured')
    if (engine.told ~= engine.configured.told) and (engine.language == code) then initial = index + 1 end
  end

  items[#items + 1] = 'Another one, its code of ISO 639'

  local _, index = turbojedi.choose('Arrakis: the language of the answers', items, initial)
  if not index then return end

  local code = codes[index - 1]

  if index == #items then
    local typed = turbojedi.input('The code of the language, ISO 639, as de or uk:', '')
    if not typed then return end
    code = typed:lower():match('^%s*(%l%l%l?)%s*$')
    if not code then return turbojedi.message(('%s is no code of a language: two or three letters, as de'):format(typed), 'Arrakis') end
  end

  speak(code)

  local kept, reason = turbojedi.settings(LANGUAGE, code and (code .. '\n') or '')
  if not kept then turbojedi.log(('the language is not kept: %s'):format(tostring(reason)), { problem = true }) end
end

return M
