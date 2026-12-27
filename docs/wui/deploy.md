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
[`--shared-state`](README.md#shared-state).

## Settings

| | |
|---|---|
| `QOREJS_PUBLIC_URL=https://app.example.com` | the address browsers use. Pages of that origin may connect, and get the document with the [first paint](README.md#first-paint). With `https`, cookies are `Secure`. The start message shows this address |
| `QOREJS_TRUSTED_PROXY=127.0.0.1` | the address the web server calls from, or several with commas. Its `X-Forwarded-For` tells who the visitor is. Without this all visitors count as one, and only four of them at a time get a first paint |
| `QOREJS_MAX_SESSIONS=500` | the most tabs at once. The default, 16, is meant for a small device |

Listen on `127.0.0.1`. A port that others can reach goes around the web server, and qorejs says so
when it starts.

An application needs a host name of its own. A path (`https://example.com/tickets/`) is refused.

`QOREJS_PUBLIC_URL` and `QOREJS_TRUSTED_PROXY` work for `--serve-state` as well.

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
