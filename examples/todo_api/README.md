# Loopback todo API

Run these commands from the repository root after `./bootstrap.sh build`.

```sh
b=./build/blade_rel
a=examples/todo_api
$b audit --strict --nonfunc --std $a/todo.blade $a/check.blade
$b test --nonfunc --std $a/todo.blade $a/check.blade
$b test --nonfunc --std $a/todo.blade $a/wire.blade $a/sim.blade
$b audit --status --nonfunc --std $a/todo.blade $a/wire.blade $a/main.blade
$b build --nonfunc --std $a/todo.blade $a/wire.blade $a/main.blade -o build/todo
$b verify build/todo
./build/todo 8080 6
```

The server prints its port and accepts six connections, one request each.
Without arguments it chooses a port and accepts 64 connections. The listener
blocks on IPv4 loopback. Use sample data only: there is no authentication,
CORS allows all origins, and the in-memory store disappears on exit.

In another terminal:

```sh
url=http://127.0.0.1:8080
curl -i -H 'Content-Type: application/json' -d '{"title":"Read"}' "$url/todos"
curl -i "$url/todos/1"
curl -i -X PATCH -H 'Content-Type: application/json' -d '{"done":true}' "$url/todos/1"
curl -i "$url/todos"
curl -i -X DELETE "$url/todos/1"
curl -i "$url/metrics"
```

`GET /health` reports readiness. `GET /metrics` counts commands that reached
the store, including the metrics request. `OPTIONS` returns preflight headers.
`POST` accepts a title. `PATCH` accepts exactly one field, `title` or `done`.
Titles are 1–48 printable ASCII bytes with a non-space character, no quotes
or backslashes, and no JSON escapes. Duplicate titles and a full eight-item
store return 409. Creation returns 201, deletion 204 and reads or edits 200.
Malformed requests return 400, missing resources 404 and oversized titles or
bodies 413. Use HTTP/1.1 with `Content-Length` and `application/json` for
writes. The request limit is 1,024 bytes including at most 128 body bytes.
Chunked uploads and pipelining are not supported.

`todo.blade` handles commands without I/O. Its strict audit checks the core
and its dependencies, including the status range and loop bounds. The full
program uses no heap. Its status audit also lists unproved contracts in the
imported HTTP and JSON libraries. `sim.blade` replays the network driver at
chunk limits 1–64. A lost response does not roll back a completed mutation:
the replay disconnects during PATCH, reads back the result and retries it.
