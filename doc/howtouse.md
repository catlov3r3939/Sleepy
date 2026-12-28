# Using Sleepy

This document describes the declarations in [`lib/class.hpp`](../lib/class.hpp) and the implementation currently present in [`src/class.cpp`](../src/class.cpp). The source has newer features that are not declared in the header, so those features are documented separately below as implementation-only until the two files are brought back into sync.

## Important: current library status

The header and source are not connected as a usable library yet. `lib/class.hpp` declares the classes, but `src/class.cpp` currently defines separate class bodies instead of including the header and defining those methods out of class. Before a program can include `class.hpp` and link against `class.cpp`, the source needs to be refactored to include the header and provide matching method definitions. The source also has newer methods and a different `listen()` signature that are not part of the header.

There are also two API gaps to be aware of:

- `Response` has `getData()`, but no public method to set the response body. Its `payload` member is private, so normal application code cannot set it.
- `Server::listen` currently runs an endless accept loop. There is no stop method. The header declares an integer `atATime` argument, while the source accepts an `AtATime` enum defined privately in the source; the source maps its enum values to backlog sizes.
- The source-only `Response::setPayload()` and `Response::setFilepath()` methods, and `Server::printDebug()`, are absent from the header. They cannot be called through the documented header API until the declarations and implementation are reconciled.

The examples below show the intended usage shape. The complete server example needs a public response-body setter (such as `setData`) and the header/source integration described above before it can build and serve a page through the public API.

## Include and namespace

The public declarations live in the `Sleepy` namespace. After the source/header integration is complete, a program can include the header with the library's include directory on the compiler include path:

```cpp
#include "class.hpp"

Sleepy::Request request;
Sleepy::Response response;
Sleepy::Server server;
```

## `Sleepy::Request`

A `Request` represents an incoming HTTP request. The server fills one while parsing a request and passes it to the matching route handler.

### `getPath()`

```cpp
std::string getPath();
```

Returns the request path, such as `"/"` or `"/users"`.

### `setPath(pathStr)`

```cpp
void setPath(const std::string& pathStr);
```

Stores a path in the request. This is mainly useful to the server while building a parsed request; application route handlers normally read the path rather than changing it.

### `getType()` and `setType(typeStr)`

```cpp
std::string getType();
void setType(const std::string& typeStr);
```

`getType()` returns the request method string, expected to be values such as `"GET"` or `"POST"`. `setType()` stores the method. Route dispatch uses this value to choose the GET or POST route table.

### `get(headerName)`

```cpp
std::string get(const std::string& headerName);
```

Returns the value for a stored header, for example `request.get("Host")`. It uses `unordered_map::at`, so it throws `std::out_of_range` if that exact key is absent. HTTP header names are case-insensitive by protocol, but this implementation stores and looks them up with case-sensitive string keys; use the same spelling that was stored.

### `getHeaderMap()`

```cpp
std::unordered_map<std::string, std::string> getHeaderMap();
```

Returns a copy of the request's header map. Changing the returned map does not update the request.

### `set(headerName, headerVal)`

```cpp
void set(const std::string& headerName, const std::string& headerVal);
```

Adds a header or replaces the value if that header key already exists. For example:

```cpp
request.set("Content-Type", "text/plain");
```

### `assignData(dataParam)` and `getData()`

```cpp
void assignData(const std::string& dataParam);
std::string getData();
```

`assignData()` stores the request body, and `getData()` returns a copy of it. These are useful for POST handlers after the server has read the body. A body may contain binary bytes, so callers should not assume it is always printable text.

## `Sleepy::Response`

A `Response` represents the HTTP response returned by a route handler. A newly constructed response starts with status `200` and reason phrase `"OK"`.

### `Response()`

```cpp
Response();
```

Creates a default successful response (`200 OK`).

### `setStatus(sc)` and `getStatus()`

```cpp
void setStatus(int sc);
int getStatus();
```

`setStatus()` changes the numeric HTTP status code, such as `404` or `500`. `getStatus()` returns it. The current implementation does not validate the code.

### `setPhrase(phrase)` and `getPhrase()`

```cpp
void setPhrase(const std::string& phrase);
std::string getPhrase();
```

`setPhrase()` changes the reason phrase, such as `"Not Found"`. An empty phrase is ignored. `getPhrase()` returns the current phrase.

### `set(headerName, headerVal)` and `get(headerName)`

```cpp
void set(const std::string& headerName, const std::string& headerVal);
std::string get(const std::string& headerName);
```

`set()` adds a response header or replaces the existing value. For example:

```cpp
response.set("Content-Type", "text/html; charset=utf-8");
```

`get()` returns a stored header and throws `std::out_of_range` when the exact key is missing. Header lookup is currently case-sensitive.

### `getHeaderMap()`

```cpp
std::unordered_map<std::string, std::string> getHeaderMap();
```

Returns a copy of all response headers. The iteration order is unspecified because the container is an `unordered_map`.

### `getData()`

```cpp
std::string getData();
```

Returns the response body. There is currently no public function that sets this body, so normal application code cannot create a response containing HTML or other content yet. Add a public setter such as `setData(const std::string&)` before using this class to serve a page.

## `Sleepy::Server`

A `Server` stores route handlers and accepts incoming connections when `listen()` is called.

### `get(path, funct)`

```cpp
void get(
    const std::string& path,
    Sleepy::Response (*funct)(Sleepy::Request)
);
```

Registers a handler for a GET request at `path`. The handler must be a function (or static function) that accepts a `Request` by value and returns a `Response` by value. Registering the same path again replaces its earlier handler.

Example handler signature:

```cpp
Sleepy::Response home(Sleepy::Request request);
```

The current `std::function` route map does not change the public parameter type: `get()` itself accepts a plain function pointer, so a capturing lambda cannot be passed directly.

### `post(path, funct)`

```cpp
void post(
    const std::string& path,
    Sleepy::Response (*funct)(Sleepy::Request)
);
```

Registers a POST handler. Its signature is the same as a GET handler. The handler can inspect the request method, path, headers, and body through the `Request` methods. Registering the same path again replaces the old handler.

### `when404(func)`

```cpp
void when404(Sleepy::Response (*func)());
```

Registers a no-argument function that returns the response to use when a request's method/path has no registered route. Set this before starting the server. The `Server` does not initialize a default 404 callback, so an unmatched route without a callback can call a null function pointer.

Example signature:

```cpp
Sleepy::Response notFound();
```

### `listen(port, atATime)`

```cpp
int listen(uint16_t port, int atATime);
```

Creates a TCP listening socket and then repeatedly accepts clients and processes one request at a time. In the header declaration, `atATime` is an integer; in the source definition, it is the private `AtATime` enum described below, so these signatures do not currently match. The source returns `1` for port `0` or socket setup failure. Once the server loop starts, the function normally does not return.

The source maps its enum argument to the system socket backlog and binds to `INADDR_ANY`, so it listens on all local network interfaces. The backlog does not enable concurrent request handling. The implementation closes a client socket after a successful response, but does not close it on every error path.

### Newer implementation features not declared in the header

The following features exist only in the class definitions in `src/class.cpp`. They are not currently callable by code that includes `lib/class.hpp`.

#### `printDebug(yesno)`

```cpp
void printDebug(bool yesno);
```

Enables or disables timestamped messages written to standard output. Debug output is off by default (`willPrint` starts as `false`). Messages include socket setup, accepted connections, request method, and response sending. The accepted-client message currently does not include the client's IP address.

#### `Response::setPayload(data)`

```cpp
void setPayload(const std::string& data);
```

Stores the response body that `getData()` returns and that `responseToPacket()` sends. This is the source implementation's body setter; the header does not declare it. The file response path clears the payload and streams the file separately.

#### `Response::setFilepath(path)`

```cpp
void setFilepath(const std::string& path);
```

Sets a file path for the server to send as the response body. When a handler returns a response with a non-empty path, `listen()` opens that file, sets `Content-Length` from its reported size, sends the response headers, then sends file contents. If opening the file fails, the server returns `1` from `listen()`.

File serving is still rough: the file is opened in text mode, and the loop sends a full 16 KiB buffer even when the final read produced fewer bytes. That can append extra bytes to the response. Treat this as an experimental implementation feature until the read/send loop is corrected.

#### Backlog enum accepted by the source `listen()`

The source defines `Sleepy::AtATime` values `AAT_ONE`, `AAT_LOW`, `AAT_MED`, `AAT_HIGH`, and `AAT_THOU`, mapped to backlog values `1`, `5`, `50`, `500`, and `1000`. This enum is not declared in the header, whose `listen()` instead takes an `int`. The source returns `1` for port `0` or socket setup failure; after startup it normally remains in its accept loop.

The backlog is a limit for pending connections in the operating system's listening socket. It does not make this server handle requests concurrently: accepted clients are processed one at a time.

## Intended setup example

This shows how route registration and callback signatures fit together. It will need the response body setter and source/header integration noted above before it can serve HTML through the public API.

```cpp
#include "class.hpp"

Sleepy::Response home(Sleepy::Request request) {
    Sleepy::Response response;
    response.set("Content-Type", "text/html; charset=utf-8");
    // response.setData("<h1>Hello from Sleepy</h1>"); // setter is not implemented yet
    return response;
}

Sleepy::Response notFound() {
    Sleepy::Response response;
    response.setStatus(404);
    response.setPhrase("Not Found");
    response.set("Content-Type", "text/plain; charset=utf-8");
    // response.setData("Not Found"); // setter is not implemented yet
    return response;
}

int main() {
    Sleepy::Server server;
    server.get("/", home);
    server.when404(notFound);
    return server.listen(4000, 5);
}
```

## Current request handling limits

The current parser is a learning-stage implementation. It reads headers one byte at a time, uses case-sensitive checks for `Transfer-Encoding` and `Content-Length`, and has fragile header parsing. Chunked request decoding and binary request bodies also need more work. A successful compile does not mean all HTTP requests are handled correctly.

The source currently recognizes GET and POST request methods, reads POST bodies using `Content-Length` or chunked transfer encoding, and dispatches by exact path string. Unsupported methods do not receive a dedicated error response. Malformed requests are skipped without a response, and some early error paths can leave client sockets open. The server also has no graceful shutdown mechanism.
