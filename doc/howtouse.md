# Using Sleepy

Sleepy is a small C++ HTTP/1.1 server built on IPv4 TCP sockets. Its public API is declared in `lib/class.hpp`; the implementation is in `src/class.cpp`.

## Current source status

`src/class.cpp` includes `lib/class.hpp` and then defines `Request`, `Response`, and `Server` again as classes. C++ rejects these duplicate class definitions. As checked into this revision, there is no working build command or include arrangement: including `class.cpp` hits the duplicate definitions, and compiling it separately does too. The example below shows the API and intended usage, but it will work after the class definitions in `class.cpp` are converted to out-of-class method definitions.

## Server setup and routes

The implementation's constructor takes the process argument vector and count. It recognizes `--debug` and `--no-timeout` only when exactly one argument follows the program name. `--debug` enables timestamped messages. The `timeout` field set by `--no-timeout` is not used by the current request loop, which sets a five-second receive timeout on each accepted socket.

```cpp
#include "lib/class.hpp"

Sleepy::Response home(Sleepy::Request) {
    Sleepy::Response response;
    response.set("Content-Type", "text/plain; charset=utf-8");
    response.setPayload("Hello from Sleepy");
    return response;
}

Sleepy::Response notFound() {
    Sleepy::Response response;
    response.setStatus(404);
    response.setPhrase("Not Found");
    response.set("Content-Type", "text/plain; charset=utf-8");
    response.setPayload("Route not found");
    return response;
}

int main(int argc, char* argv[]) {
    Sleepy::Server server(argv, argc);
    server.get("/", home);
    server.when404(notFound);
    return server.listen(8080, Sleepy::AAT_MED);
}
```

Register handlers with `get(path, handler)` or `post(path, handler)`. A handler takes a `Sleepy::Request` by value and returns a `Sleepy::Response` by value. Register a 404 handler before listening; `func404` is not initialized to a default handler.

`AtATime` selects the backlog passed to the listening socket: `AAT_ONE` is 1, `AAT_LOW` is 5, `AAT_MED` is 50, `AAT_HIGH` is 500, and `AAT_THOU` is 1000. It is a pending-connection queue size, not a concurrency setting. The server accepts and handles clients serially.

## Request data

`Request` exposes these methods:

| Method | Result |
| --- | --- |
| `getPath()` | Request target string, such as `/items?id=4` |
| `getType()` | `RT_GET` or `RT_POST` |
| `get(name)` | Stored header value; throws `std::out_of_range` when absent |
| `getHeaderMap()` | Copy of the stored header map |
| `getData()` | Parsed POST body, or an empty string when no body was read |
| `getParamMap()` | Copy of the route parameter map |
| `getIPAddress()` | Peer IPv4 address set by the server |

`setPath`, `setType`, `set`, `assignData`, `setParams`, and `setsockaddr_in` are also public mutators. Header names are stored and looked up with exact spelling; this implementation does not normalize case. The parser recognizes GET and POST and requires an HTTP/1.1 request with a Host header. It reads POST bodies using `Content-Length` or chunked transfer encoding.

Although `findFromPath()` contains code for colon-style route parameters, route dispatch in `listen()` looks up the raw request path directly in the route map. Parameterized paths therefore are not reliably dispatched by the current implementation. Query strings are not parsed separately.

## Responses

`Response` starts with status `200` and phrase `OK`. Use `setStatus`, `setPhrase`, `set`, and `setPayload` to form a response:

```cpp
Sleepy::Response response;
response.setStatus(201);
response.setPhrase("Created");
response.set("Content-Type", "text/plain; charset=utf-8");
response.setPayload("Created successfully");
```

The server adds `Content-Length` based on the payload unless the response already has that header. Header names are emitted as supplied. Before sending, the current source rejects an empty reason phrase, status codes outside `100` through `599`, and response headers containing CR or LF. It calls `abortSleepy()` for those invalid responses, which fires `EVT_ABRT` and then terminates the process with `std::abort()`; it does not return an HTTP error response.

`setFilepath(path)` makes the server send a file instead of the in-memory payload. The path is relative to the process working directory when relative. The implementation reads the file, sets its `Content-Length`, and streams it to the client. A file open or send failure causes `listen()` to return `1`.

`redirectTo(path)` is a convenience method: for a nonempty path it sets status `302`, phrase `Found`, the `Location` header, and clears the file path and payload. An empty path leaves the response unchanged.

## Debugging and limits

Call `server.printDebug(true)` to enable timestamped output, or `false` to disable it. The constructor's `--debug` option does the same.

The server is a learning project, not a hardened public-facing HTTP implementation. The parser has a 16 KiB header-section limit and incomplete validation. Socket cleanup is inconsistent on error paths, unsupported methods have no dedicated response, and the request handling loop dereferences a possibly empty parsed-request optional before checking it. Invalid response data terminates the whole process. Review and fix those paths before exposing a server to untrusted traffic.
