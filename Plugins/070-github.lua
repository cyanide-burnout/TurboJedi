-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026

-- The repository of TurboJedi on GitHub: a newer release, the package of another distribution after an upgrade of the
-- system and the announcements of the project, told in the watch GitHub once a day when the user has chosen so. This
-- plugin alone goes to GitHub, TurboJedi itself does not touch the network; without it nothing is asked

local REPOSITORY = turbojedi.repository or ''

if REPOSITORY == '' then
  turbojedi.log('a build without a repository on GitHub, nothing to check')
  return
end

local FILE    = 'github.conf'          -- The choices among the settings, what has been told in the state
local DAY     = 24 * 60 * 60           -- Seconds between the checks
local HOUR    = 60 * 60 * 1000         -- Milliseconds between the looks at whether a day is over, TurboJedi may stay open for days
local FRESH   = 30 * DAY               -- Announcements the first check tells about, older ones are no news
local TIMEOUT = 10                     -- Seconds of a request, a server without a way out is not waited for long
local COMMAND = 'curl -fsSL ' .. REPOSITORY .. '/raw/HEAD/install.sh | sh'
local KEYS    = { 'updates', 'announcements', 'checked', 'shown', 'announced' }

local choice  -- updates and announcements, yes or no, of the settings
local state   -- checked, the time of the last check; shown, the release and the system told about; announced, the number of the last announcement
local watch   -- GitHub in the list of watches, made when there is something to tell
local told    = { }  -- Lines of this run by their text and link, a manual check twice adds one
local pending = 0    -- Requests of a check on the way

-- Files

local function read(name, options)
  local values = { }
  for key, value in (turbojedi.settings(name, nil, options) or ''):gmatch('([%w_]+)=([^\n]*)') do values[key] = value end
  return values
end

local function write(values, options)
  local lines = { }
  for _, key in ipairs(KEYS) do
    if values[key] then lines[#lines + 1] = key .. '=' .. values[key] end
  end
  turbojedi.settings(FILE, table.concat(lines, '\n') .. '\n', options)
end

-- Versions and the distribution

-- v1.2.3 and what goes after it, such as -5-gabcdef of a build after the release; unknown, or a commit of a clone
-- without tags, has no numbers
local function parse(version)
  local numbers = { }
  local digits  = version:match('^v([%d%.]+)')
  for number in (digits or ''):gmatch('%d+') do numbers[#numbers + 1] = tonumber(number) end
  return numbers
end

-- Missing numbers are zeros, v0.9 is v0.9.0; a build after a release is that release
local function compare(one, other)
  local first  = parse(one)
  local second = parse(other)
  for index = 1, math.max(#first, #second) do
    local left  = first[index] or 0
    local right = second[index] or 0
    if left ~= right then return (left < right) and -1 or 1 end
  end
  return 0
end

local function contains(list, word)
  for item in (list or ''):gmatch('%S+') do
    if item == word then return true end
  end
  return false
end

local function major(version, stops)
  -- 13.1 is 13, so is 13/sid of a testing Debian
  return (version or ''):match('^[^' .. stops .. ']*')
end

-- The distribution of this system the way install.sh names it for the packages: debian-13, ubuntu-24.04, fc44, el9,
-- amzn2023, tumbleweed, leap16 or arch; nil when /etc/os-release cannot be read. The same as GetTarget() of install.sh,
-- both have to name it alike
local function system()
  local fields = { }
  local file   = io.open('/etc/os-release')

  if not file then return nil end

  for line in file:lines() do
    local key, value = line:match('^([%w_]+)=(.*)$')
    if key then fields[key] = value:match('^"(.*)"$') or value:match("^'(.*)'$") or value end
  end

  file:close()

  local id       = fields.ID or ''
  local like     = fields.ID_LIKE
  local version  = fields.VERSION_ID or ''
  local codename = fields.UBUNTU_CODENAME or ''
  local EL       = { rhel = true, almalinux = true, rocky = true, centos = true, ol = true, eurolinux = true, circle = true, navy = true }

  if (id == 'debian') or (id == 'raspbian') then return 'debian-' .. major(version, '.') end
  if id == 'ubuntu' then return 'ubuntu-' .. version end
  if id == 'fedora' then return 'fc' .. version end
  if EL[id] then return 'el' .. major(version, '.') end
  if id == 'amzn' then return 'amzn' .. version end
  if id == 'opensuse-tumbleweed' then return 'tumbleweed' end
  if (id == 'opensuse-leap') or (id == 'sles') or (id == 'sled') then return 'leap' .. major(version, '.') end
  if id == 'arch' then return 'arch' end

  -- Derivatives tell what they are made of
  if contains(like, 'ubuntu') then
    local CODENAMES = { jammy = '22.04', noble = '24.04', resolute = '26.04' }
    return 'ubuntu-' .. (CODENAMES[codename] or codename)
  end

  if contains(like, 'debian') then
    -- 13.1, or trixie/sid on testing
    local debian = io.open('/etc/debian_version')
    local text   = debian and debian:read('l') or ''
    if debian then debian:close() end
    return 'debian-' .. major(text, './')
  end

  if contains(like, 'opensuse-tumbleweed') then return 'tumbleweed' end
  if contains(like, 'suse') then return 'leap' .. major(version, '.') end
  if contains(like, 'rhel') or contains(like, 'centos') then return 'el' .. major(version, '.') end
  if contains(like, 'fedora') then return 'fc' .. version end
  if contains(like, 'arch') then return 'arch' end

  return id .. '-' .. version
end

-- Feeds of Atom: the releases and the discussions of Announcements, which only the maintainers may start

local ENTITIES = { amp = '&', lt = '<', gt = '>', quot = '"', apos = "'" }

local function unescape(text)
  local function decode(code, base)
    local number = tonumber(code, base)
    return (number and (number < 0x110000)) and utf8.char(number) or ''
  end

  text = text:gsub('&#[xX](%x+);', function(code) return decode(code, 16) end)
  text = text:gsub('&#(%d+);', function(code) return decode(code, 10) end)
  text = text:gsub('&(%a+);', function(name) return ENTITIES[name] end)
  -- A title goes to the screen as it is: no escape sequence of the terminal, one line
  return (text:gsub('[%c]+', ' '):gsub('^%s+', ''):gsub('%s+$', ''))
end

-- The entries with their link, title and the time they have been published
local function entries(body)
  local list = { }
  for entry in body:gmatch('<entry>(.-)</entry>') do
    list[#list + 1] = {
      link      = unescape(entry:match('<link[^>]-href="([^"]*)"') or ''),
      title     = unescape(entry:match('<title[^>]*>(.-)</title>') or ''),
      published = entry:match('<published>(%d+%-%d+%-%d+T%d+:%d+:%d+)') }
  end
  return list
end

-- The latest release, the highest of its tags, so that the order of the feed does not matter
local function latest(body)
  local found
  for _, entry in ipairs(entries(body)) do
    local tag = entry.link:match('/releases/tag/([^/]+)$')
    if tag and ((not found) or (compare(found, tag) < 0)) then found = tag end
  end
  return found
end

-- Seconds since the epoch of a time of the feed, which is UTC; a day off by the zone does not matter for FRESH
local function age(published)
  local year, month, day = (published or ''):match('^(%d+)-(%d+)-(%d+)')
  if not year then return 0 end
  return os.time() - os.time({ year = tonumber(year), month = tonumber(month), day = tonumber(day), hour = 0 })
end

-- The watch

-- Enter on a line: the address, or the command of the install script for a release
local function copy(link, command)
  local items = command and { 'Copy ~U~RL', 'Copy co~m~mand' } or { 'Copy ~U~RL' }
  local _, index = turbojedi.popup(items, 'GitHub')
  if index == 1 then turbojedi.copy(link) end
  if index == 2 then turbojedi.copy(command) end
end

-- A new release or announcement brings the list of watches up with a bell, unless a dialog tells it already
local function tell(text, link, command, raise)
  if told[text .. '\n' .. link] then return end
  told[text .. '\n' .. link] = true

  if not watch then
    watch = turbojedi.watch({ title = 'GitHub', removed = function() watch = nil told = { } end })
  end

  watch:status(text:match('^[^\n]*'))
  watch:add(text .. '\n' .. link, nil, { action = function() copy(link, command) end, raise = raise })
end

-- The release: newer than this build, or of the same release for the distribution the system has become after an upgrade
local function judge(tag)
  local current = system()
  local target  = turbojedi.target or ''
  local lines   = { }

  if compare(turbojedi.version, tag) < 0 then
    lines[#lines + 1] = 'TurboJedi ' .. tag .. ' is out, this build is ' .. turbojedi.version
  end

  if (target ~= '') and current and (current ~= target) then
    lines[#lines + 1] = 'The package is built for ' .. target .. ', the system is ' .. current .. ' now'
  end

  return lines, tag .. ' ' .. (current or '')
end

local function announce(body, quiet)
  local first = state.announced == nil
  local last  = tonumber(state.announced) or 0
  local list  = { }

  for _, entry in ipairs(entries(body)) do
    local number = tonumber(entry.link:match('/discussions/(%d+)$'))
    if number and (number > last) and ((not first) or (age(entry.published) <= FRESH)) then
      list[#list + 1] = { number = number, entry = entry }
    end
  end

  -- The oldest first, every one of them a line: three new ones are three lines, the number of the newest is kept after
  table.sort(list, function(one, other) return one.number < other.number end)

  for _, item in ipairs(list) do
    tell('Announcement: ' .. item.entry.title, item.entry.link, nil, not quiet)
    last = math.max(last, item.number)
  end

  -- The first check keeps the newest of the feed, the older ones are not told about later either
  for _, entry in ipairs(entries(body)) do
    last = math.max(last, tonumber(entry.link:match('/discussions/(%d+)$')) or 0)
  end

  state.announced = tostring(last)
  write(state, { state = true })
  return list
end

local function release(body)
  local tag = latest(body)
  if not tag then return end
  local lines, key = judge(tag)
  if (#lines == 0) or (key == state.shown) then return end
  tell(table.concat(lines, '\n'), REPOSITORY .. '/releases/tag/' .. tag, COMMAND, true)
  state.shown = key
  write(state, { state = true })
end

-- The check of the day, the answers come later; a failure keeps quiet but for a line of the console, no way out is usual
-- for a server

-- A feed of the repository to a function, counted while on the way; a request that has not begun is never answered, it
-- is not counted either, or no check would come until TurboJedi is started again
local function request(path, take)
  local done = false

  local function finish(code, body, more)
    if done then return end
    done    = true
    pending = pending - 1
    if code == 200 then return take(body) end
    turbojedi.log(path .. ': ' .. (code and ('GitHub has answered with HTTP ' .. code) or (tostring(body) .. ', ' .. tostring(more))))
  end

  pending = pending + 1
  local handle, how, why = turbojedi.fetch({ url = REPOSITORY .. path, timeout = TIMEOUT }, finish)
  if not handle then finish(nil, how, why) end
end

local function check(force)
  if pending > 0 then return end

  -- Another run of TurboJedi may have checked meanwhile, its answer counts for this one as well
  choice = read(FILE)
  state  = read(FILE, { state = true })

  if ((choice.updates ~= 'yes') and (choice.announcements ~= 'yes')) or
     ((not force) and (os.time() - (tonumber(state.checked) or 0) < DAY)) then
    return
  end

  -- A failure counts as well, a machine without a way out is not asked again before a day is over
  state.checked = tostring(os.time())
  write(state, { state = true })

  if choice.updates == 'yes' then request('/releases.atom', release) end
  if choice.announcements == 'yes' then request('/discussions/categories/announcements.atom', announce) end
end

-- Choices

-- Both questions from the menu, the one not answered yet on start
local function ask(updates, announcements)
  if updates then
    choice.updates = turbojedi.confirm(
      'Check for updates once a day?\n\n' ..
      'TurboJedi asks GitHub for the latest release and tells about a newer one in the watch GitHub, nothing is installed.\n\n' ..
      'Settings... of github in the Plugins menu changes it later.') and 'yes' or 'no'
  end

  if announcements then
    choice.announcements = turbojedi.confirm(
      'Show the announcements of the project, once a day?\n\n' ..
      'TurboJedi reads the Announcements of its discussions on GitHub, which only its authors write, and tells about a new ' ..
      'one in the watch GitHub: a release, a survey, the plans.\n\n' ..
      'Settings... of github in the Plugins menu changes it later.') and 'yes' or 'no'
  end

  -- A choice just made is checked at once, whenever the last check has been
  write(choice)
  check(true)
end

local function choose()
  if turbojedi.where(FILE) == nil then
    return turbojedi.message('There is no directory of settings to keep the choice in', 'GitHub')
  end

  choice = read(FILE)
  state  = read(FILE, { state = true })
  ask(true, true)
end

-- The first start asks once the windows are up; the choice of the check on start of TurboJedi 0.23.1 and before is kept,
-- only the announcements are asked about then
local function start()
  choice = read(FILE)
  state  = read(FILE, { state = true })

  if choice.updates and choice.announcements then return check() end

  -- Without a directory of settings nothing is kept, nothing is asked and nothing is checked
  if turbojedi.where(FILE) == nil then return end

  local old = read('update.conf')

  if (not choice.updates) and old.startup then
    choice.updates = old.startup
    state.checked  = state.checked or old.checked
    state.shown    = state.shown or old.shown
    write(state, { state = true })
  end

  ask(not choice.updates, not choice.announcements)
end

-- The Plugins menu

local function update()
  local code, body, more = turbojedi.fetch({ url = REPOSITORY .. '/releases.atom', timeout = TIMEOUT })
  local tag = (code == 200) and latest(body)

  if not code then
    return turbojedi.message('Cannot check for updates: ' .. tostring(more or body), 'GitHub')
  end

  if not tag then
    return turbojedi.message('Cannot check for updates: GitHub has answered with HTTP ' .. code, 'GitHub')
  end

  local lines, key = judge(tag)

  if #lines == 0 then
    -- A build after the latest release counts as that release
    return turbojedi.message('TurboJedi ' .. turbojedi.version .. ' is up to date,\nthe latest release is ' .. tag, 'GitHub')
  end

  -- A manual check tells every time, the line of the watch copies the address and the command
  state = read(FILE, { state = true })
  tell(table.concat(lines, '\n'), REPOSITORY .. '/releases/tag/' .. tag, COMMAND)
  state.shown = key
  write(state, { state = true })

  turbojedi.message(table.concat(lines, '\n') ..
    '\n\nThe release and its packages:\n  ' .. REPOSITORY .. '/releases/tag/' .. tag ..
    '\n\nDebian, Ubuntu, Fedora, RHEL, Amazon Linux, openSUSE and Arch update with the install script:\n  ' .. COMMAND ..
    '\n\nEnter on its line in the watch GitHub copies either of them.', 'GitHub')
end

-- The announcements at once, whatever has been chosen: the new ones go to the watch as on a check of the day, the
-- latest one is told when there is nothing new
local function listen()
  local code, body, more = turbojedi.fetch({ url = REPOSITORY .. '/discussions/categories/announcements.atom', timeout = TIMEOUT })

  if not code then
    return turbojedi.message('Cannot check for announcements: ' .. tostring(more or body), 'GitHub')
  end

  if code ~= 200 then
    return turbojedi.message('Cannot check for announcements: GitHub has answered with HTTP ' .. code, 'GitHub')
  end

  state = read(FILE, { state = true })

  local list = announce(body, true)
  local feed = entries(body)
  local text = { }

  if #list > 0 then
    text[1] = (#list == 1) and 'A new announcement, in the watch GitHub:' or (#list .. ' new announcements, in the watch GitHub:')
    for _, item in ipairs(list) do text[#text + 1] = '\n' .. item.entry.title .. '\n  ' .. item.entry.link end
  elseif #feed > 0 then
    text[1] = 'Nothing new, the latest announcement is\n\n' .. feed[1].title .. '\n  ' .. feed[1].link
  else
    text[1] = 'There are no announcements yet'
  end

  turbojedi.message(table.concat(text, '\n'), 'GitHub')
end

turbojedi.on('menu', 'Check for ~u~pdates', update)
turbojedi.on('menu', 'Check for ~a~nnouncements', listen)
turbojedi.on('menu', '~S~ettings...', choose)

turbojedi.timeout(1000, start)
turbojedi.timeout(HOUR, true, check)

turbojedi.log('the releases and the announcements of ' .. REPOSITORY)
