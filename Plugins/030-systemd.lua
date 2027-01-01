-- TurboJedi, Turbo Journald Interface
-- https://github.com/cyanide-burnout/TurboJedi
-- Artem Prilutskiy, 2026-2027

-- The unit and the process of an entry: they are only looked at, nothing is changed. The state of the unit comes from
-- systemd over D-Bus into the title of its status

if not turbojedi.which('systemctl') then
  turbojedi.log('systemctl is not installed, nothing to offer')
  return
end

local function status(unit)
  -- systemctl paints its status only for a terminal unless asked
  turbojedi.execute({ 'env', 'SYSTEMD_COLORS=1', 'systemctl', 'status', '--no-pager', '--full', unit }, { mode = 'window' })
end

local function copy(unit)
  -- systemctl status ends with 3 for a unit that is not running, its text is the status all the same
  local how, code, text, errors = turbojedi.execute({ 'systemctl', 'status', '--no-pager', '--full', unit }, { mode = 'capture' })

  if (how == 'exit') and (text ~= '') then
    turbojedi.copy(text)
  else
    turbojedi.message('systemctl status ' .. unit .. ': ' .. (errors or how .. ' ' .. tostring(code)))
  end
end

local function file(unit)
  turbojedi.execute({ 'systemctl', 'cat', '--no-pager', unit }, { mode = 'window' })
end

-- htop where it is installed, top otherwise: both show the one process alone
local viewer = turbojedi.which('htop') and 'htop' or 'top'

turbojedi.log('units by systemctl, processes in ' .. viewer)

local function top(pid)
  turbojedi.execute({ viewer, '-p', pid }, { mode = 'terminal' })
end

-- Times in the zone the user has chosen for the watches, UTC or local; os.date() before TurboJedi had date()
local date = turbojedi.date or os.date

-- The state of the unit for the title of its status, as systemd tells it over D-Bus within the time of the menu:
-- ' (failed since 03:12)', or nothing when systemd does not know the unit or does not answer in time
local function state(unit)
  if not turbojedi.dbus then return '' end

  local found = turbojedi.dbus { service = 'org.freedesktop.systemd1', path = '/org/freedesktop/systemd1',
    interface = 'org.freedesktop.systemd1.Manager', method = 'GetUnit', signature = 's', arguments = { unit } }
  if not found then return '' end

  local all = turbojedi.dbus { service = 'org.freedesktop.systemd1', path = found[1],
    interface = 'org.freedesktop.DBus.Properties', method = 'GetAll', signature = 's',
    arguments = { 'org.freedesktop.systemd1.Unit' } }
  local properties = all and all[1]
  if not (properties and properties.ActiveState) then return '' end

  local text = properties.ActiveState
  if properties.SubState and (properties.SubState ~= text) then text = text .. ', ' .. properties.SubState end

  local changed = properties.StateChangeTimestamp
  if changed and (changed > 0) then
    -- The time alone today, the date as well before
    local seconds = changed // 1000000
    text = text .. ' since ' .. date((date('%F', seconds) == date('%F')) and '%H:%M' or '%F %H:%M', seconds)
  end

  return ' (' .. text .. ')'
end

-- The items of the entry in Actions
local function actions(entry, menu, context)
  -- Units and processes belong to this machine, a journal of other ones tells about theirs
  if context.source ~= 'local' then
    return
  end

  local unit = entry._SYSTEMD_UNIT

  if type(unit) == 'string' then
    menu:add('Status of ' .. unit .. state(unit), status, unit)
    menu:add('Copy status of ' .. unit, copy, unit)
    menu:add('Unit file of ' .. unit, file, unit)
  end

  local pid  = entry._PID
  local name = entry._COMM

  if (type(pid) == 'string') and (type(name) == 'string') then
    -- Only while the process runs, and is still the same program: a number of a gone one may be taken by another
    local comm = io.open('/proc/' .. pid .. '/comm')

    if comm then
      local current = comm:read('l')
      comm:close()

      if current == name then
        menu:add('Process ' .. pid .. ' (' .. name .. ') in ' .. viewer, top, pid)
      end
    end
  end
end

turbojedi.on('actions', actions)
