#!/usr/bin/env python3
# TurboJedi, Turbo Journald Interface
# https://github.com/cyanide-burnout/TurboJedi
# Artem Prilutskiy, 2026-2027

# Signs in to ChatGPT for the Arrakis plugin of TurboJedi, so that the plan of the user answers, Plus or Pro, instead of
# a key of the API paid by its tokens: Sign in with ChatGPT of OpenAI for open-source apps run by the user. It runs where
# there is a browser, the computer of the user, Linux, macOS or Windows, and puts what it gets on the machine of
# TurboJedi:
#
#   python3 arrakis-chatgpt.py --remote server            TurboJedi of a server, over ssh as you are, or as user@server
#   python3 arrakis-chatgpt.py --local                    TurboJedi of this machine, Linux, the default there
#   py arrakis-chatgpt.py --remote server                 the same of Windows, its ssh of OpenSSH
#   python3 arrakis-chatgpt.py --remote server --models   the models anew, without a sign-in
#   python3 arrakis-chatgpt.py --remote server --remove   the two files taken away
#
# There, ~/.local/state/turbojedi/chatgpt.conf, 0600, gets the tokens, which the plugin renews by itself from then on,
# several runs of TurboJedi in turn; ~/.config/turbojedi/arrakis.d/60-chatgpt.conf an engine of the plugin for every
# model of ChatGPT, [name] of its name, the ones of --model, else the ones chosen of the list of the account. Run
# again, it signs in anew: when the token of renewal has ended, after 30 days without TurboJedi, or has been given up.
# With --models it chooses the models again with the token there, when OpenAI has taken some away or added others,
# and signs in only when that token has ended; --yes asks nothing, it takes the models of before that are still there,
# else the first one. --remove takes the two files away, the app stays in the settings of ChatGPT until it is removed
# there. The machine of TurboJedi needs no browser, only ssh from here; the
# answer of the sign-in comes to 127.0.0.1:1455 of this computer.

import argparse
import base64
import hashlib
import http.server
import json
import re
import secrets
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
import webbrowser

AUTHORIZE = 'https://auth.openai.com/api/accounts/authorize'
TOKEN = 'https://auth.openai.com/api/accounts/oauth/token'
RESOURCE = 'https://api.openai.com/v1'
MODELS = 'https://api.openai.com/v1/models'
RESPONSES = 'https://api.openai.com/v1/responses'
SCOPE = 'openid profile email offline_access resource.invoke chatgpt.tokens.use.direct'
FIRST = 'dynamic_agent_client'  # The client of the first sign-in, the service gives one of TurboJedi's own back
NAME = 'TurboJedi'
PORT = 1455                     # Of the first sign-in, a later one may take another port
WAIT = 300                      # Seconds the answer of the browser is waited for

# Where the files go on the machine of TurboJedi, as the plugin and the core find them
STATE = '"${XDG_STATE_HOME:-$HOME/.local/state}/turbojedi"'
CONFIG = '"${XDG_CONFIG_HOME:-$HOME/.config}/turbojedi/arrakis.d"'
TOKENS = 'chatgpt.conf'
ENGINE = '60-chatgpt.conf'
MARK = 'TURBOJEDI'
LEAST = 60                      # Seconds the token there has to have left for --models


def Fail(text):
  sys.exit('arrakis-chatgpt.py: ' + text)


def Say(text):
  print('arrakis-chatgpt.py: ' + text, file=sys.stderr)


# A script of sh on the machine of TurboJedi, this one or the server: its output, or a failure
def Run(target, script):
  command = ['sh', '-s'] if target is None else ['ssh', target, 'sh -s']

  try:
    done = subprocess.run(command, input=script.encode(), stdout=subprocess.PIPE)
  except OSError as error:
    Fail('%s cannot be run: %s%s' % (command[0], error, ', on Windows it is OpenSSH Client of the optional features' if sys.platform == 'win32' else ''))

  if done.returncode != 0:
    Fail('%s has failed with %d' % (' '.join(command), done.returncode))

  return done.stdout.decode(errors='replace')


# What a sign-in before has left there: its client, the host and the ID token to sign in again with, the token of now
# for --models, and the models of the engines; the name of the machine, which the first sign-in tells ChatGPT
def Recall(target):
  values = { }
  models = [ ]
  into = values

  script = 'uname -n\ncat %s/%s 2> /dev/null || true\necho %s\ncat %s/%s 2> /dev/null || true\n' % (STATE, TOKENS, MARK, CONFIG, ENGINE)
  output = Run(target, script).splitlines()
  machine = output.pop(0).strip() if output else ''

  for line in output:
    if line == MARK:
      into = None
      continue

    key, equal, value = line.partition('=')

    if not equal or line.lstrip().startswith('#'):
      continue
    if into is not None:
      into[key.strip()] = value.strip()
    elif key.strip() == 'model':
      models.append(value.strip())

  return values, models, machine


def Encode(data):
  return base64.urlsafe_b64encode(data).rstrip(b'=').decode()


# The claims of a JWT, its signature not checked: the nonce of this sign-in and the address of the account
def Claims(token):
  try:
    payload = token.split('.')[1]
    return json.loads(base64.urlsafe_b64decode(payload + '=' * (-len(payload) % 4)))
  except Exception:
    return { }


def Post(url, fields):
  request = urllib.request.Request(url, urllib.parse.urlencode(fields).encode(),
                                   { 'Content-Type': 'application/x-www-form-urlencoded', 'Accept': 'application/json' })
  return Call(request)


def Call(request):
  try:
    with urllib.request.urlopen(request, timeout=60) as answer:
      return json.load(answer)
  except urllib.error.HTTPError as error:
    text = error.read().decode(errors='replace')[:400]
    Fail('%s has answered %d: %s' % (request.full_url, error.code, text))
  except (urllib.error.URLError, OSError, ValueError) as error:
    Fail('%s gives no answer: %s' % (request.full_url, error))


# The answer of the browser on 127.0.0.1: the query of the callback, once
class Callback(http.server.BaseHTTPRequestHandler):
  query = None

  def do_GET(self):
    address = urllib.parse.urlsplit(self.path)

    if address.path != '/auth/callback':
      self.send_error(404)
      return

    Callback.query = dict(urllib.parse.parse_qsl(address.query))
    text = 'Signed in, TurboJedi takes it from here: this page may be closed.'

    if 'error' in Callback.query:
      text = 'Not signed in: %s. Back to the terminal.' % Callback.query['error']

    body = ('<!doctype html><meta charset="utf-8"><title>TurboJedi</title><p>%s</p>' % text).encode()
    self.send_response(200)
    self.send_header('Content-Type', 'text/html; charset=utf-8')
    self.send_header('Content-Length', str(len(body)))
    self.end_headers()
    self.wfile.write(body)

  def log_message(self, format, *arguments):
    pass


# The sign-in in the browser: the code, the client the service tells, the address it has come back to. The first one
# names TurboJedi after its machine, so that the apps of the account tell the machines apart, each with tokens of its own
def SignIn(before, host, machine):
  client = before.get('client_id')
  port = PORT

  try:
    server = http.server.HTTPServer(('127.0.0.1', port), Callback)
  except OSError:
    if not client:
      Fail('127.0.0.1:%d is taken, the first sign-in needs it' % PORT)

    # A client of TurboJedi's own may come back to another port
    server = http.server.HTTPServer(('127.0.0.1', 0), Callback)
    port = server.server_address[1]

  verifier = Encode(secrets.token_bytes(48))
  state = Encode(secrets.token_bytes(24))
  nonce = Encode(secrets.token_bytes(24))
  redirect = 'http://127.0.0.1:%d/auth/callback' % port

  query = {
    'client_id': client or FIRST,
    'ext_agent_host_id': host,
    'response_type': 'code',
    'redirect_uri': redirect,
    'scope': SCOPE,
    'resource': RESOURCE,
    'state': state,
    'nonce': nonce,
    'code_challenge_method': 'S256',
    'code_challenge': Encode(hashlib.sha256(verifier.encode()).digest()),
  }

  if client and before.get('id_token'):
    query['id_token_hint'] = before['id_token']
  elif not client:
    query['agent_name_hint'] = ('%s on %s' % (NAME, machine)) if machine else NAME

  address = AUTHORIZE + '?' + urllib.parse.urlencode(query, quote_via=urllib.parse.quote)
  thread = threading.Thread(target=server.serve_forever, daemon=True)
  thread.start()

  print('Sign in to ChatGPT in the browser; when it does not open, open this:\n\n  %s\n' % address, file=sys.stderr)
  webbrowser.open(address)

  limit = time.monotonic() + WAIT

  while (Callback.query is None) and (time.monotonic() < limit):
    time.sleep(0.2)

  server.shutdown()
  answer = Callback.query

  if answer is None:
    Fail('no answer of the browser in %d s' % WAIT)
  if answer.get('state') != state:
    Fail('the answer of the browser is not of this sign-in')
  if 'error' in answer:
    Fail('not signed in: %s' % answer['error'])
  if 'code' not in answer:
    Fail('the answer of the browser has no code')

  issued = answer.get('client_id') or client

  if not issued:
    Fail('the service has told no client of TurboJedi')
  if client and (issued != client):
    Fail('the service has told another client than the one of the sign-in before')

  return answer['code'], issued, verifier, redirect, nonce


# The models the plan of the account takes: their names to choose from and to give as model
def Models(access):
  answer = Call(urllib.request.Request(MODELS, headers={ 'Authorization': 'Bearer ' + access }))
  return [model for model in answer.get('models', [ ]) if model.get('visibility') == 'list' and model.get('slug')]


# The models of the engines: the ones of --model, else the ones chosen of the list, the ones of before that are still
# there offered first
def Choose(models, wanted, before, quiet):
  slugs = [model['slug'] for model in models]

  for name in before:
    if models and name not in slugs:
      Say('%s of before is no more among the models of the account' % name)

  if wanted:
    for name in wanted:
      if models and name not in slugs:
        Say('%s is not among the models of the account, taken all the same' % name)
    return list(dict.fromkeys(wanted))

  if not models:
    Fail('the account tells no model, --model NAME takes one')

  print('Models of the plan of the account:', file=sys.stderr)

  for index, model in enumerate(models, 1):
    print('  %d. %-24s %s%s' % (index, model['slug'], model.get('display_name', ''),
                                '  (now)' if model['slug'] in before else ''), file=sys.stderr)

  initial = [str(slugs.index(name) + 1) for name in before if name in slugs] or ['1']

  if quiet or not sys.stdin.isatty():
    return [slugs[int(index) - 1] for index in initial]

  chosen = input('Which ones, numbers apart by spaces or commas [%s]? ' % ' '.join(initial)).strip() or ' '.join(initial)
  numbers = [part for part in re.split(r'[\s,]+', chosen) if part]

  for number in numbers:
    if not number.isdigit() or not (1 <= int(number) <= len(models)):
      Fail('no model %s' % number)

  return list(dict.fromkeys(slugs[int(number) - 1] for number in numbers))


# The two files on the machine of TurboJedi: the tokens 0600 under the lock the plugin renews them by, the engines
# beside arrakis.conf of the user, which stays as it is; of --models the engines alone, the tokens are not touched
def Put(target, tokens, engine):
  for text in (tokens or '', engine):
    if MARK in text:
      Fail('a value holds %s' % MARK)

  if tokens is None:
    script = '\n'.join([
      'set -e',
      'C=%s' % CONFIG,
      'umask 022',
      'mkdir -p "$C"',
      'cat > "$C/.%s.new" <<\'%s\'' % (ENGINE, MARK),
      engine.rstrip('\n'),
      MARK,
      'mv -f "$C/.%s.new" "$C/%s"' % (ENGINE, ENGINE),
      'echo "$C/%s"' % ENGINE,
      '',
    ])
    return Run(target, script).split()

  script = '\n'.join([
    'set -e',
    'S=%s' % STATE,
    'C=%s' % CONFIG,
    # The directory of the tokens too of the user alone, made before anything is in it; one there already, made by
    # TurboJedi or by a run before, written by nobody else, so that nobody puts another file there in place of the tokens
    'umask 077',
    'mkdir -p "$S"',
    'chmod go-w "$S"',
    'umask 022',
    'mkdir -p "$C"',
    'umask 077',
    'cat > "$S/.%s.new" <<\'%s\'' % (TOKENS, MARK),
    tokens.rstrip('\n'),
    MARK,
    'umask 022',
    'cat > "$C/.%s.new" <<\'%s\'' % (ENGINE, MARK),
    engine.rstrip('\n'),
    MARK,
    'if [ -f "$S/%s" ] && command -v flock > /dev/null 2>&1' % TOKENS,
    'then',
    '  flock "$S/%s" mv -f "$S/.%s.new" "$S/%s"' % (TOKENS, TOKENS, TOKENS),
    'else',
    '  mv -f "$S/.%s.new" "$S/%s"' % (TOKENS, TOKENS),
    'fi',
    'mv -f "$C/.%s.new" "$C/%s"' % (ENGINE, ENGINE),
    'echo "$S/%s"' % TOKENS,
    'echo "$C/%s"' % ENGINE,
    '',
  ])

  return Run(target, script).split()


# The two files away, the tokens under the lock the plugin renews them by; a run of TurboJedi keeps the engines until
# it is started again, and tells to sign in when its token ends
def Remove(target):
  script = '\n'.join([
    'S=%s' % STATE,
    'C=%s' % CONFIG,
    'uname -n',
    'for F in "$S/%s" "$C/%s"' % (TOKENS, ENGINE),
    'do',
    '  [ -f "$F" ] || continue',
    '  if command -v flock > /dev/null 2>&1',
    '  then',
    '    flock "$F" rm -f "$F" || exit 1',
    '  else',
    '    rm -f "$F" || exit 1',
    '  fi',
    '  echo "$F"',
    'done',
    '',
  ])

  output = Run(target, script).splitlines()
  machine = output.pop(0).strip() if output else ''
  place = target or 'this machine'

  if output:
    Say('taken away on %s: %s' % (place, ', '.join(output)))
  else:
    Say('nothing of it on %s' % place)

  Say('%s stays among the apps of the account until it is removed in the settings of ChatGPT; TurboJedi running there keeps the engines until it is started again'
      % (('%s on %s' % (NAME, machine)) if machine else NAME))


def main():
  parser = argparse.ArgumentParser(description='Signs in to ChatGPT for the Arrakis plugin of TurboJedi, with the plan of the account.')
  where = parser.add_mutually_exclusive_group()
  where.add_argument('--local', action='store_true', help='for TurboJedi of this machine, Linux, the default there')
  where.add_argument('--remote', metavar='[USER@]HOST', help='for TurboJedi of a server, over ssh; the user of ssh, you without one')
  parser.add_argument('--model', metavar='NAME', action='append', help='a model of ChatGPT, again for several, else the ones chosen of the list of the account')
  parser.add_argument('--models', action='store_true', help='the models anew with the token there, without a sign-in while it lasts')
  parser.add_argument('--yes', '-y', action='store_true', help='asks nothing: the models of before that are still there, else the first one')
  parser.add_argument('--remove', action='store_true', help='takes the tokens and the engines away, the app stays in the settings of ChatGPT')
  arguments = parser.parse_args()

  target = arguments.remote

  if target and target.startswith('-'):
    Fail('--remote takes a host of ssh')

  if (target is None) and not sys.platform.startswith('linux'):
    # TurboJedi runs on Linux alone: from macOS or Windows it is a server
    Fail('TurboJedi runs on Linux, from here --remote [USER@]HOST puts it there')

  if arguments.remove:
    if arguments.model or arguments.models:
      Fail('--remove takes no models')
    Remove(target)
    return

  before, chosen, machine = Recall(target)
  # The host of TurboJedi keeps its own name through every sign-in
  host = before.get('host_id') or ('urn:uuid:' + str(uuid.uuid4()))
  left = (int(before['expires']) - time.time()) if before.get('expires', '').isdigit() else 0
  tokens = None

  if arguments.models and before.get('access_token') and (left >= LEAST):
    # The token there lasts: the models of the account with it, the tokens stay as they are
    access = before['access_token']
    account = Claims(before.get('id_token', '')).get('email', 'the account')
  else:
    if arguments.models:
      Say('no token there that lasts, TurboJedi renews it while it runs: signing in anew')

    code, client, verifier, redirect, nonce = SignIn(before, host, machine)
    tokens = Post(TOKEN, {
      'grant_type': 'authorization_code',
      'client_id': client,
      'code': code,
      'code_verifier': verifier,
      'redirect_uri': redirect,
      'resource': RESOURCE,
    })

    if not tokens.get('access_token') or not tokens.get('refresh_token'):
      Fail('the service has given no tokens: %s' % json.dumps(tokens)[:400])

    claims = Claims(tokens.get('id_token', ''))

    if tokens.get('id_token') and claims.get('nonce') != nonce:
      Fail('the ID token is not of this sign-in')

    access = tokens['access_token']
    account = claims.get('email', 'the account')

  models = Choose(Models(access), arguments.model, chosen, arguments.yes)
  lines = None

  if tokens:
    lines = [
      '# Written by arrakis-chatgpt.py of TurboJedi for %s: the tokens of ChatGPT, renewed by the Arrakis plugin; arrakis-chatgpt.py signs in anew' % account,
      'token_url     = ' + TOKEN,
      'resource      = ' + RESOURCE,
      'client_id     = ' + client,
      'host_id       = ' + host,
      'access_token  = ' + tokens['access_token'],
      'refresh_token = ' + tokens['refresh_token'],
      'expires       = %d' % (time.time() + int(tokens.get('expires_in', 3600))),
    ]

    if tokens.get('id_token'):
      lines.append('id_token      = ' + tokens['id_token'])

  # An engine of the plugin for every model, named after it
  engine = ['# Written by arrakis-chatgpt.py of TurboJedi: ChatGPT of the plan of %s, an engine of the Arrakis plugin for every model; arrakis-chatgpt.py --models chooses them anew' % account]

  for model in models:
    engine += [
      '',
      '[%s]' % model,
      'url    = ' + RESPONSES,
      'format = responses',
      'model  = ' + model,
      'token  = ' + TOKENS,
    ]

  paths = Put(target, ('\n'.join(lines) + '\n') if lines else None, '\n'.join(engine) + '\n')
  place = target or 'this machine'

  Say('%s as %s, the models %s' % ('signed in' if tokens else 'the token of before', account, ', '.join(models)))
  Say('on %s: %s' % (place, ', '.join(paths)))
  Say('TurboJedi takes them at its next start: Choose the model of the Plugins menu, of several, Status asks the one chosen')

if __name__ == '__main__':
  try:
    main()
  except KeyboardInterrupt:
    sys.exit(1)
