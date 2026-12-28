# Behind Apache or nginx

`qorejs --serve-web` is a web server of its own, which is what a device needs. On a server that has
one already, let that one face the network. It ends TLS, knows the host names, and passes the
requests for your application on:

```
browser ── https ──> Apache / nginx ── http, 127.0.0.1:4242 ──> qorejs --serve-web app.qml
```

The application stays a process that runs, and every browser tab an engine inside it. The web server
does not start it; systemd does.

What all tabs have in common, a database above all, goes into a document of its own:
[`--shared-state`](README.md#shared-state). `examples/wui/tickets/` is such an application.

## Settings

| | |
|---|---|
| `QOREJS_PUBLIC_URL=https://app.example.com` | the address browsers use. Pages of that origin may connect, and get the document with the [first paint](README.md#first-paint). With `https`, cookies are `Secure`. The start message shows this address |
| `QOREJS_TRUSTED_PROXY=127.0.0.1` | the address the web server calls from, or several with commas. Its `X-Forwarded-For` tells who the visitor is. Without this all visitors count as one, and only four of them at a time get a first paint |
| `QOREJS_PROXY_USER_HEADER=X-Remote-User` | the web server does the [login](#login-by-the-web-server) and names the user in this header |
| `QOREJS_MAX_SESSIONS=500` | the most tabs at once. The default, 16, is meant for a small device |

Listen on `127.0.0.1`. A port that others can reach goes around the web server, and qorejs says so
when it starts.

An application needs a host name of its own. A path (`https://example.com/tickets/`) is refused.

`QOREJS_PUBLIC_URL` and `QOREJS_TRUSTED_PROXY` work for `--serve-state` as well.
`QOREJS_PROXY_USER_HEADER` does not, and ends its start.

## Apache

Version 2.4.47 or later, with `a2enmod ssl proxy proxy_http`:

```apache
<VirtualHost *:443>
    ServerName app.example.com
    SSLEngine on
    SSLCertificateFile    /etc/letsencrypt/live/app.example.com/fullchain.pem
    SSLCertificateKeyFile /etc/letsencrypt/live/app.example.com/privkey.pem

    Timeout 300
    ProxyPreserveHost On
    ProxyPass / http://127.0.0.1:4242/ upgrade=websocket
</VirtualHost>
```

**Every open tab holds one worker thread of Apache**, as long as it is open. When all are taken,
Apache serves nothing more, on none of its sites. Set `MaxRequestWorkers` (and `ServerLimit`) above
the number of tabs you expect. nginx does not have this limit.

## nginx

```nginx
map $http_upgrade $connection_upgrade { default upgrade; '' close; }

server {
    listen 443 ssl;
    server_name app.example.com;
    ssl_certificate     /etc/letsencrypt/live/app.example.com/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/app.example.com/privkey.pem;

    location / {
        proxy_pass http://127.0.0.1:4242;
        proxy_http_version 1.1;
        proxy_set_header Host $http_host;
        proxy_set_header Upgrade $http_upgrade;
        proxy_set_header Connection $connection_upgrade;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_read_timeout 300s;
    }
}
```

Both files raise the time a quiet connection is kept. The page gives a sign of life every ten
seconds, but browsers slow that down in a hidden tab. A tab that is cut off reconnects by itself and
finds its state for `QOREJS_WEB_GRACE` seconds.

## Login by the web server

The web server knows OpenID Connect, LDAP, Kerberos or a password file. Let it find out who somebody
is, and tell the application. With `QOREJS_PROXY_USER_HEADER=X-Remote-User` the name in that header is
`Page.principal`, and the application decides what this user may do.

Apache, inside the `VirtualHost`, with `a2enmod headers` and here a password file. With another login
module only the `Auth` lines change:

```apache
    <Location />
        AuthType Basic
        AuthName "Tickets"
        AuthUserFile /etc/apache2/tickets.users
        Require valid-user
        RequestHeader set X-Remote-User "expr=%{REMOTE_USER}"
    </Location>
    Header always set Content-Security-Policy "frame-ancestors 'self'"
```

nginx, inside `location /`. For a login through `auth_request` the name comes from
`auth_request_set` instead of `$remote_user`:

```nginx
        auth_basic "Tickets";
        auth_basic_user_file /etc/nginx/tickets.users;
        proxy_set_header X-Remote-User $remote_user;
        add_header Content-Security-Policy "frame-ancestors 'self'" always;
```

- **The web server must set the header, not add it.** The lines above replace whatever the visitor
  sent. A name that comes twice is refused, and so is a name with a comma, which looks the same.
- **Nobody is anonymous.** Without a name there is no page (403) and no connection. The header counts
  only from the addresses in `QOREJS_TRUSTED_PROXY`, and the start fails without that setting.
- **Every program on the same machine can connect to `127.0.0.1:4242`, send the header, and be
  anyone.** Use this only where you trust all users and services of the machine.
- **`frame-ancestors`** keeps other sites from showing your application in a frame of theirs, where a
  user who is logged in could be made to click something.
- **A name is checked when a page is requested and when a tab connects.** Who loses access keeps the
  tabs that are open until they reconnect. Restart the application to end them at once.
- When the login ends, a tab that has to reconnect says so and asks for a reload, which leads to the
  web server's login. To log out, link to the web server's own address for that: `app.logout()` and
  the token login (`QOREJS_REMOTE_TOKEN`, `_TOKENS`, `_ACL`) are not available beside it.

## systemd

```ini
# /etc/systemd/system/tickets.service
[Unit]
Description=Tickets (qorejs)
After=network.target

[Service]
ExecStart=/usr/bin/env qorejs --serve-web /opt/tickets/app.qml 127.0.0.1:4242 --web-root /opt/tickets/web
Environment=QOREJS_PUBLIC_URL=https://app.example.com
Environment=QOREJS_TRUSTED_PROXY=127.0.0.1
Environment=QOREJS_MAX_SESSIONS=500
Environment=QOREJS_QR=0
DynamicUser=yes
StateDirectory=tickets
Restart=on-failure

[Install]
WantedBy=multi-user.target
```

The service may write to `/var/lib/tickets` only: the place for a SQLite file.

## What a restart costs

All tabs lose their engine, reconnect, and start anew. So keep what must last out of the document:

- **data** in a database or a file;
- **where the user is** (page, selected entry, filter) in the URL, with a [`Router`](README.md#routing);
- the rest, an open dialog or a half-typed text, is lost, as it is when the tab is closed.

`QOREJS_WEB_SECRET=<text>` keeps logins valid across a restart.
