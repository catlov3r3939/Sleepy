# Sleepy

Sleepy is a lean, hand-built HTTP/1.1 server in C++ with its inner workings out in the open. It brings TCP sockets, request parsing, routing, response headers, and file delivery into one compact project you can read, understand, and keep building on.

The fun is in seeing the whole trip: register a path, receive a real browser request, build a response, and send it back from code you control. Sleepy keeps the moving parts close enough to inspect while still giving you the core shape of a web server.

## What Sleepy can do

- Listen for HTTP/1.1 requests over IPv4 TCP.
- Route `GET` and `POST` requests by exact path.
- Give route handlers a `Request` with the method, path, headers, and parsed body.
- Build responses with a status, reason phrase, custom headers, and a body.
- Send a file from a route using `Response::setFilepath()`.
- Print timestamped server messages with `Server::printDebug()`.
- Send a `404 Not Found` response from an application-provided fallback handler.

Sleepy is intentionally small enough to explore. The current server processes one client at a time and closes each successfully handled client connection after its response. It does not implement HTTP/2 or HTTP/3.

## Build and include the current implementation

In this revision, the implemented classes live in `src/class.cpp`, while `lib/class.hpp` has not yet been brought into sync with them. To use the implementation as it currently exists, include `src/class.cpp` in one application translation unit. Do not also compile `src/class.cpp` as a separate source file in that setup.

For example, save the following as `main.cpp` in the project root:

```cpp
#include "src/class.cpp"

Sleepy::Response home(Sleepy::Request) {
    Sleepy::Response response;
    response.set("Content-Type", "text/html; charset=utf-8");
    response.setPayload(
        "<!doctype html>"
        "<html lang=\"en\">"
        "<head><meta charset=\"utf-8\"><title>Sleepy</title></head>"
        "<body><h1>Hello from Sleepy</h1></body>"
        "</html>"
    );
    return response;
}

Sleepy::Response notFound() {
    Sleepy::Response response;
    response.setStatus(404);
    response.setPhrase("Not Found");
    response.set("Content-Type", "text/plain; charset=utf-8");
    response.setPayload("That route was not found.");
    return response;
}

int main() {
    Sleepy::Server server;
    server.printDebug(true);
    server.get("/", home);
    server.when404(notFound);
    return server.listen(8080, Sleepy::AAT_ONE);
}
```

Compile it with:

```sh
g++ -std=gnu++17 -Wall -Wextra main.cpp -o sleepy
```

Then start it from the project root:

```sh
./sleepy
```

Visit `http://localhost:8080/` in a browser. The server keeps listening until it is stopped; the debug messages show socket setup, accepted clients, detected request methods, and successful sends.

## Routes

Handlers are ordinary functions that take a `Sleepy::Request` by value and return a `Sleepy::Response` by value:

```cpp
Sleepy::Response page(Sleepy::Request request);
```

Register GET and POST routes with `get()` and `post()`:

```cpp
server.get("/", home);
server.post("/submit", submitForm);
```

Paths are matched as exact strings. Registering a route at `/` does not register `/about`, and a request for an unregistered route uses the function passed to `when404()`.

Set the 404 handler before calling `listen()`. The server currently has no built-in fallback if one was not registered.

## Reading a request

The handler receives the request after Sleepy has parsed it:

```cpp
Sleepy::Response submitForm(Sleepy::Request request) {
    const std::string method = request.getType();
    const std::string path = request.getPath();
    const std::string body = request.getData();

    Sleepy::Response response;
    response.set("Content-Type", "text/plain; charset=utf-8");
    response.setPayload("Received a " + method + " request at " + path);
    return response;
}
```

`Request` provides:

- `getType()` for the method, currently recognized as `GET` or `POST`.
- `getPath()` for the request target path.
- `get(headerName)` for a stored header value.
- `getHeaderMap()` for a copy of the stored headers.
- `getData()` for the parsed POST body.

Header lookup uses the exact stored spelling and throws `std::out_of_range` if the key is missing. For example, `request.get("Host")` and `request.get("host")` are different lookups in this implementation.

## Building a response

A new `Response` starts as `200 OK`. Set a different status or reason phrase when needed, add headers with `set()`, and set an in-memory response body with `setPayload()`:

```cpp
Sleepy::Response response;
response.setStatus(201);
response.setPhrase("Created");
response.set("Content-Type", "text/plain; charset=utf-8");
response.setPayload("Created successfully.");
```

Sleepy adds a `Content-Length` header based on the payload size if the response does not already contain one. If you provide your own `Content-Length`, it is sent as supplied, so make sure it matches the body.

## Sending a file

Return a response with a file path to send that file as the response body:

```cpp
Sleepy::Response home(Sleepy::Request) {
    Sleepy::Response response;
    response.set("Content-Type", "text/html; charset=utf-8");
    response.setFilepath("public/index.html");
    return response;
}
```

The path is resolved relative to the process's current working directory. In this example, start `./sleepy` from the project root and keep the page at `public/index.html`. Sleepy calculates the file's `Content-Length` and streams its contents after sending the headers.

## Debug output

Debugging is off by default. Enable it before starting the server:

```cpp
server.printDebug(true);
```

Pass `false` to turn it off. Messages are written to standard output with timestamps.

## Listen backlog

The current source defines these `AtATime` choices:

| Value | Intended backlog |
| --- | ---: |
| `Sleepy::AAT_ONE` | 1 |
| `Sleepy::AAT_LOW` | 5 |
| `Sleepy::AAT_MED` | 50 |
| `Sleepy::AAT_HIGH` | 500 |
| `Sleepy::AAT_THOU` | 1000 |

Use one as the second argument to `listen()`. A backlog is the OS queue for connections waiting to be accepted; it does not mean Sleepy serves that many clients concurrently. In the current implementation, the socket's `listen()` call still uses a fixed backlog of `5`, so the enum choices do not yet change that value.

## Current scope and rough edges

Sleepy is a learning project and its HTTP implementation is still evolving. The parser expects HTTP/1.1 text requests, limits the header section to about 16 KiB, and supports GET and POST routing. POST bodies can be read using `Content-Length` or chunked transfer encoding, but body-size limits and complete validation are still needed. Header handling is also not fully case-insensitive, and unsupported methods do not yet receive a dedicated error response.

The server handles connections serially, has no graceful shutdown API, and some malformed-request or socket-error paths still need cleanup. Keep it to local development and learning while those areas are being improved; use a mature server for untrusted public traffic.

The declarations in `lib/class.hpp` do not currently describe all of the source implementation. In particular, the source-only features `Response::setPayload()`, `Response::setFilepath()`, `Server::printDebug()`, and the `AtATime` enum are not available through that header as written. The source/header integration is a natural next step as Sleepy grows.
