-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- The repository of TurboJedi on GitHub: a newer release, the package of another distribution after an upgrade of the
-- system and the open announcements of the project, kept in the watch GitHub and checked once a day when the user has
-- chosen so, the news bring the list of watches up. This
-- plugin alone goes to GitHub, TurboJedi itself does not touch the network; without it nothing is asked

local REPOSITORY = turbojedi.repository or ''

if REPOSITORY == '' then
  turbojedi.log('a build without a repository on GitHub, nothing to check')
  return
end

local cjson = require('cjson.safe')

local FILE    = 'github.conf'          -- The choices among the settings, what has been told in the state
local DAY     = 24 * 60 * 60           -- Seconds between the checks
local HOUR    = 60 * 60 * 1000         -- Milliseconds between the looks at whether a day is over, TurboJedi may stay open for days
local FRESH   = 30 * DAY               -- Announcements the first check tells about, older ones are no news
local TIMEOUT = 10                     -- Seconds of a request, a server without a way out is not waited for long
local COMMAND = 'curl -fsSL ' .. REPOSITORY .. '/raw/HEAD/install.sh | sh'
local KEYS    = { 'updates', 'announcements', 'checked', 'shown', 'latest', 'announced', 'open' }

local API           = REPOSITORY:gsub('^https://github%.com/', 'https://api.github.com/repos/')
local HEADERS       = { Accept = 'application/vnd.github+json', ['X-GitHub-Api-Version'] = '2022-11-28' }

local RELEASES      = { url = REPOSITORY .. '/releases/latest', headers = { Accept = 'application/json' }, timeout = TIMEOUT }
local RESERVE       = { url = API .. '/releases/latest', headers = HEADERS, timeout = TIMEOUT }
local ANNOUNCEMENTS = { url = API .. '/discussions?per_page=100', headers = HEADERS, timeout = TIMEOUT }
local FEED          = { url = REPOSITORY .. '/discussions/categories/announcements.atom', timeout = TIMEOUT }

local choice  -- updates and announcements, yes or no, of the settings
local state   -- checked, the time of the last check; shown, the release and the system raised for; latest, the tag of the
              -- latest release; announced, the number of the last announcement; open, the open ones in JSON
local watch   -- GitHub in the list of watches, made when there is something to tell
local lines   = { }  -- Of the watch by their keys, 'release' and 'announcement N': its text and the number of its line
local pending = 0    -- Requests of a check on the way
local again   = false  -- The choice has changed meanwhile, another check comes after this one
local unsaved = { }  -- choice and state that could not be written: kept here until the exit, the files know nothing of them

local restore  -- The lines of the last check, below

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
  return turbojedi.settings(FILE, table.concat(lines, '\n') .. '\n', options)
end

local function save()
  local done, why = write(state, { state = true })
  unsaved.state   = not done
  if not done then turbojedi.log('what has been told cannot be kept: ' .. tostring(why)) end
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

-- The tag of the latest release, the one install.sh takes: neither a prerelease nor a tag whose packages are not there yet,
-- both of which the feed of Atom has. The page of the latest release tells it in JSON to one that asks so and has no
-- limit; the API, which GitHub documents, is asked when the page does not: 60 requests an hour for all behind an address

local function extract(body)
  local data = cjson.decode(body or '')
  local tag  = (type(data) == 'table') and data.tag_name
  return (type(tag) == 'string') and tag:match('^[%w%.%-_+]+$')
end

-- The discussions of Announcements, which only the maintainers may start, from the API of GitHub: it tells whether one
-- is closed, a feed does not. 60 requests an hour of an address without a token, a check takes one

local function clean(text)
  -- A title goes to the screen as it is: no escape sequence of the terminal, one line
  return (tostring(text or ''):gsub('%c+', ' '):gsub('^%s+', ''):gsub('%s+$', ''))
end

-- The open ones, the oldest first: number, title, link and the time they have been created
local function gather(body)
  local data = cjson.decode(body or '')
  local list = { }

  if type(data) ~= 'table' then return nil end

  -- cjson gives numbers of JSON as floats, 6.0
  for _, item in ipairs(data) do
    local number = (type(item) == 'table') and (type(item.number) == 'number') and math.tointeger(item.number)
    if number and (type(item.category) == 'table') and (item.category.slug == 'announcements') and
       (item.state == 'open') and (type(item.html_url) == 'string') then
      list[#list + 1] = { number = number, title = clean(item.title), link = item.html_url, created = item.created_at }
    end
  end

  table.sort(list, function(one, other) return one.number < other.number end)
  return list
end

-- The feed of Atom of Announcements instead, when the API has not answered or GitHub has changed it: the documented
-- interface of Discussions is the one of GraphQL, which wants a token. The feed does not tell a closed one, all of
-- them are taken for open

local ENTITIES = { amp = '&', lt = '<', gt = '>', quot = '"', apos = "'" }

local function unescape(text)
  local function decode(code, base)
    local number = tonumber(code, base)
    return (number and (number < 0x110000)) and utf8.char(number) or ''
  end

  text = text:gsub('&#[xX](%x+);', function(code) return decode(code, 16) end)
  text = text:gsub('&#(%d+);', function(code) return decode(code, 10) end)
  text = text:gsub('&(%a+);', function(name) return ENTITIES[name] end)
  return clean(text)
end

local function scan(body)
  local list = { }

  for entry in (body or ''):gmatch('<entry>(.-)</entry>') do
    local link   = unescape(entry:match('<link[^>]-href="([^"]*)"') or '')
    local number = math.tointeger(tonumber(link:match('/discussions/(%d+)$')))
    if number then
      list[#list + 1] = { number = number, title = unescape(entry:match('<title[^>]*>(.-)</title>') or ''), link = link, created = entry:match('<published>([^<]*)') }
    end
  end

  table.sort(list, function(one, other) return one.number < other.number end)
  return list
end

-- Seconds since the epoch of a time of GitHub, which is UTC; a day off by the zone does not matter for FRESH
local function age(created)
  local year, month, day = tostring(created or ''):match('^(%d+)-(%d+)-(%d+)')
  if not year then return 0 end
  return os.time() - os.time({ year = tonumber(year), month = tonumber(month), day = tonumber(day), hour = 0 })
end

-- The watch: a line of the release and one of every open announcement, by their keys

-- Enter on a line: the address, or the command of the install script for a release
local function copy(link, command)
  local items = command and { 'Copy ~U~RL', 'Copy co~m~mand' } or { 'Copy ~U~RL' }
  local _, index = turbojedi.popup(items, 'GitHub')
  if index == 1 then turbojedi.copy(link) end
  if index == 2 then turbojedi.copy(command) end
end

-- how is 'raise' for news, which brings the list of watches up with a bell, 'quiet' for a line known already, added read;
-- nil adds it unread, for news a dialog tells already
local function show(key, text, link, command, how)
  if lines[key] and (lines[key].text == text) then return end
  if lines[key] and watch then watch:delete(lines[key].line) end

  if not watch then
    -- Removed by the user it stays away, gone with the layout before it comes back into the one opened
    watch = turbojedi.watch({ title = 'GitHub', removed = function(_, layout)
      watch = nil
      lines = { }
      if layout then restore() end
    end })
  end

  watch:status(text:match('^[^\n]*'))
  lines[key] = { text = text, line = watch:add(text .. '\n' .. link, nil, { action = function() copy(link, command) end, raise = (how == 'raise'), quiet = (how == 'quiet') }) }
end

local function drop(key)
  if lines[key] and watch then watch:delete(lines[key].line) end
  lines[key] = nil
  if watch and (next(lines) == nil) then
    -- Nothing left to tell
    watch:remove()
    watch = nil
  end
end

-- The release: newer than this build, or of the same release for the distribution the system has become after an upgrade
local function judge(tag)
  local current = system()
  local target  = turbojedi.target or ''
  local text    = { }

  if compare(turbojedi.version, tag) < 0 then
    text[#text + 1] = 'TurboJedi ' .. tag .. ' is out, this build is ' .. turbojedi.version
  end

  if (target ~= '') and current and (current ~= target) then
    text[#text + 1] = 'The package is built for ' .. target .. ', the system is ' .. current .. ' now'
  end

  return table.concat(text, '\n'), tag .. ' ' .. (current or '')
end

-- The line of the release, raised once for a release and a system, shown the one raised last; read later on, or gone once
-- it is installed
local function release(tag, how, shown)
  local text, key = judge(tag)
  if text == '' then return drop('release') end
  if (how == 'raise') and (key == shown) then how = 'quiet' end
  show('release', text, REPOSITORY .. '/releases/tag/' .. tag, COMMAND, how)
  return text, key
end

local function offer(tag)
  -- Unticked in Settings while the request has been on the way
  if (not tag) or (choice.updates ~= 'yes') then return end
  local _, key = release(tag, 'raise', state.shown)
  state.latest = tag
  state.shown  = key or state.shown
  save()
end

-- Every open announcement a line, the new ones raised: three new ones are three lines, the number of the newest is kept
-- after them; one closed meanwhile leaves the watch. The first check raises only the ones of the last FRESH. A list of
-- the feed tells no closed one and only the latest: its new ones are added, nothing leaves, the next answer of the API
-- puts the watch right
local function announce(list, how, feed)
  local first = state.announced == nil
  local last  = tonumber(state.announced) or 0
  local kept  = cjson.decode(state.open or '')
  local open  = { }
  local news  = { }

  for _, item in ipairs(list) do
    local new = (item.number > last) and ((not first) or (age(item.created) <= FRESH))
    if (not feed) or new then
      open['announcement ' .. item.number] = true
      show('announcement ' .. item.number, 'Announcement: ' .. item.title, item.link, nil, new and how or 'quiet')
    end
    if new then news[#news + 1] = item end
    last = math.max(last, item.number)
  end

  if feed then
    -- The open ones known before and the new ones of the feed
    list = (type(kept) == 'table') and kept or { }
    for _, item in ipairs(news) do list[#list + 1] = item end
  else
    for key in pairs(lines) do
      if key:match('^announcement ') and (not open[key]) then drop(key) end
    end
  end

  state.announced = tostring(last)
  state.open      = cjson.encode(list)
  save()
  return news
end

-- What the last check has found, back in the watch on start without going to GitHub, read; what has not been chosen
-- leaves it. known is the state before another run of TurboJedi has checked: what is new to it is raised here as well
function restore(known)
  local list = (choice.announcements == 'yes') and cjson.decode(state.open or '')
  local last = known and tonumber(known.announced)
  local open = { }

  if (choice.updates == 'yes') and state.latest then
    release(state.latest, known and 'raise' or 'quiet', known and known.shown)
  else
    drop('release')
  end

  for _, item in ipairs((type(list) == 'table') and list or { }) do
    local number = (type(item) == 'table') and (type(item.number) == 'number') and math.tointeger(item.number)
    if number then
      local key = 'announcement ' .. number
      local new = known and (number > (last or 0)) and (last or (age(item.created) <= FRESH))
      open[key] = true
      show(key, 'Announcement: ' .. clean(item.title), tostring(item.link), nil, new and 'raise' or 'quiet')
    end
  end

  for key in pairs(lines) do
    if key:match('^announcement ') and (not open[key]) then drop(key) end
  end
end

-- The files read again: another run of TurboJedi may have checked meanwhile, its news are told in this one as well
local function refresh()
  local known = state

  if not unsaved.choice then choice = read(FILE) end
  if not unsaved.state then state = read(FILE, { state = true }) end
  if not known then return end

  for _, key in ipairs({ 'shown', 'latest', 'announced', 'open' }) do
    if known[key] ~= state[key] then return restore(known) end
  end
end

-- The check of the day, the answers come later; a failure keeps quiet but for a line of the console, no way out is usual
-- for a server

local check

-- The day is over a day after the answers, a check the exit has cut off is made again on the next start. A failure
-- counts as well, a machine without a way out is not asked again before a day is over
local function conclude()
  state.checked = tostring(os.time())
  save()

  if again then
    again = false
    check(true)
  end
end

-- A request to a function, counted while on the way; a request that has not begun is never answered, it is not counted
-- either, or no check would come until TurboJedi is started again
local function request(query, take, fail)
  local done = false

  local function finish(code, body, more)
    if done then return end
    done    = true
    pending = pending - 1

    if code == 200 then
      take(body)
    else
      turbojedi.log(query.url .. ': ' .. (code and ('GitHub has answered with HTTP ' .. code) or (tostring(body) .. ', ' .. tostring(more))))
      if fail then fail() end
    end

    if pending == 0 then conclude() end
  end

  pending = pending + 1
  local handle, how, why = turbojedi.fetch(query, finish)
  if not handle then finish(nil, how, why) end
end

function check(force)
  if pending > 0 then
    again = again or force
    return
  end

  refresh()

  if ((choice.updates ~= 'yes') and (choice.announcements ~= 'yes')) or
     ((not force) and ((os.time() - (tonumber(state.checked) or 0)) < DAY)) then
    return
  end

  if choice.updates == 'yes' then
    local function turn() request(RESERVE, function(body) offer(extract(body)) end) end

    request(RELEASES, function(body)
      local tag = extract(body)
      if tag then return offer(tag) end
      turbojedi.log(RELEASES.url .. ': the answer cannot be read')
      turn()
    end, turn)
  end

  if choice.announcements == 'yes' then
    -- Unticked in Settings while a request has been on the way, its answer is not wanted any more
    local function take(list, feed)
      if choice.announcements == 'yes' then announce(list, 'raise', feed) end
    end

    local function fall()
      turbojedi.log('the announcements come from the feed, which does not tell a closed one')
      request(FEED, function(body) take(scan(body), true) end)
    end

    request(ANNOUNCEMENTS, function(body)
      local list = gather(body)
      if list then return take(list) end
      turbojedi.log(ANNOUNCEMENTS.url .. ': the answer cannot be read')
      fall()
    end, fall)
  end
end

-- Choices

-- Both questions from the menu, the one not answered yet on start
-- What to check once a day, one list with a mark for each; Esc on the first start ticks none, from the menu it leaves
-- the choice
local CHOICES = { 'Updates', 'Announcements' }

local function ask(first)
  local initial = { }

  -- Only what has been chosen is ticked, nothing on the first start: both are asked for, never assumed
  if choice.updates == 'yes' then initial[#initial + 1] = 1 end
  if choice.announcements == 'yes' then initial[#initial + 1] = 2 end

  local _, ticked = turbojedi.choose('Check GitHub once a day for', CHOICES, initial, { multiple = true })
  local chosen    = { }

  if (not ticked) and (not first) then return end

  for _, index in ipairs(ticked or { }) do chosen[index] = true end
  choice.updates       = chosen[1] and 'yes' or 'no'
  choice.announcements = chosen[2] and 'yes' or 'no'

  local done, why = write(choice)
  unsaved.choice  = not done

  if not done then
    turbojedi.message('The choice holds until TurboJedi is closed, it cannot be kept: ' .. tostring(why), 'GitHub')
  end

  -- A choice just made is checked at once, whenever the last check has been
  restore()
  check(true)
end

local function choose()
  if turbojedi.where(FILE) == nil then
    return turbojedi.message('There is no directory of settings to keep the choice in', 'GitHub')
  end

  refresh()
  ask(false)
end

-- The first start asks once the windows are up; the choice of the check on start of TurboJedi 0.23.1 and before is
-- where the list starts then
local function start()
  choice = read(FILE)
  state  = read(FILE, { state = true })

  if choice.updates and choice.announcements then
    restore()
    return check()
  end

  -- Without a directory of settings nothing is kept, nothing is asked and nothing is checked
  if turbojedi.where(FILE) == nil then return end

  local old = read('update.conf')

  if (not choice.updates) and old.startup then
    choice.updates = old.startup
    state.checked  = state.checked or old.checked
    state.shown    = state.shown or old.shown
    save()
  end

  ask(true)
end

-- The Plugins menu: asked at once, whatever has been chosen, the answer in a dialog and its lines in the watch

local function update()
  local code, body, more = turbojedi.fetch(RELEASES)
  local tag = (code == 200) and extract(body)

  if code and (not tag) then
    code, body, more = turbojedi.fetch(RESERVE)
    tag = (code == 200) and extract(body)
  end

  if not code then
    return turbojedi.message('Cannot check for updates: ' .. tostring(more or body), 'GitHub')
  end

  if not tag then
    return turbojedi.message('Cannot check for updates: GitHub has answered with HTTP ' .. code, 'GitHub')
  end

  refresh()

  local text, key = release(tag)

  if not text then
    -- A build after the latest release counts as that release
    return turbojedi.message('TurboJedi ' .. turbojedi.version .. ' is up to date,\nthe latest release is ' .. tag, 'GitHub')
  end

  state.latest = tag
  state.shown  = key
  save()

  local link  = REPOSITORY .. '/releases/tag/' .. tag
  local index = turbojedi.message(text ..
    '\n\nThe release and its packages:\n  ' .. link ..
    '\n\nDebian, Ubuntu, Fedora, RHEL, Amazon Linux, openSUSE and Arch update with the install script:\n  ' .. COMMAND,
    'GitHub', { buttons = { 'Copy ~U~RL', 'Copy co~m~mand' } })

  if index == 1 then turbojedi.copy(link) end
  if index == 2 then turbojedi.copy(COMMAND) end
end

local function listen()
  local code, body, more = turbojedi.fetch(ANNOUNCEMENTS)
  local list = (code == 200) and gather(body)
  local note = ''

  if not list then
    -- The feed instead, which does not tell a closed one
    turbojedi.log(ANNOUNCEMENTS.url .. ': ' .. (code and ('GitHub has answered with HTTP ' .. code) or (tostring(body) .. ', ' .. tostring(more))))
    code, body, more = turbojedi.fetch(FEED)
    list = (code == 200) and scan(body)
    note = '\n\nThe API of GitHub has not answered, the feed has: closed announcements may be among them.'
  end

  if not code then
    return turbojedi.message('Cannot check for announcements: ' .. tostring(more or body), 'GitHub')
  end

  if not list then
    return turbojedi.message('Cannot check for announcements: GitHub has answered with HTTP ' .. code, 'GitHub')
  end

  refresh()

  local news = announce(list, nil, note ~= '')
  local text = { }

  if #news > 0 then
    text[1] = (#news == 1) and 'A new announcement, in the watch GitHub:' or (#news .. ' new announcements, in the watch GitHub:')
    for _, item in ipairs(news) do text[#text + 1] = '\n' .. item.title .. '\n  ' .. item.link end
  elseif #list > 0 then
    text[1] = 'Nothing new, the open announcements are in the watch GitHub:'
    for _, item in ipairs(list) do text[#text + 1] = '\n' .. item.title .. '\n  ' .. item.link end
  else
    text[1] = 'There are no open announcements'
  end

  turbojedi.message(table.concat(text, '\n') .. note, 'GitHub')
end

turbojedi.on('menu', 'Check for ~u~pdates', update)
turbojedi.on('menu', 'Check for ~a~nnouncements', listen)
turbojedi.on('menu', '~S~ettings...', choose)

turbojedi.timeout(1000, start)
turbojedi.timeout(HOUR, true, check)

turbojedi.log('the releases and the announcements of ' .. REPOSITORY)
