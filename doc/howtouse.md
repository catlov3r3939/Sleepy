# Using Sleepy

Sleepy is a small C++ HTTP/1.1 server that listens on IPv4 TCP sockets. Include `lib/class.hpp` in your application and compile `src/class.cpp` with it.

## Build and run

Save an application such as this as `main.cpp` in the project root:

```cpp
#include "lib/class.hpp"

Sleepy::Response home(Sleepy::Request) {
    Sleepy::Response response;
    response.set("Content-Type", "text/html; charset=utf-8");
    response.setPayload("<!doctype html><html><body><h1>Hello from Sleepy</h1></body></html>");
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

Compile and run it from the project root:

```sh
g++ -std=gnu++17 -Wall -Wextra main.cpp src/class.cpp -o sleepy
./sleepy
```

Then open `http://localhost:8080/`. The server continues listening until the process is stopped. Pass `--debug` as the only command-line argument after the executable name to enable timestamped output.

## Routes

Route handlers take a `Sleepy::Request` by value and return a `Sleepy::Response` by value:

```cpp
Sleepy::Response submit(Sleepy::Request request) {
    Sleepy::Response response;
    response.set("Content-Type", "text/plain; charset=utf-8");
    response.setPayload("Received: " + request.getData());
    return response;
}

server.get("/", home);
server.post("/submit", submit);
```

Register GET routes with `get(path, handler)` and POST routes with `post(path, handler)`. Register a fallback response with `when404(handler)` before starting the server.

## Reading requests

| Method | Result |
| --- | --- |
| `getPath()` | Request target from the request line |
| `getType()` | `RT_GET` or `RT_POST` |
| `get(name)` | A stored header value |
| `getHeaderMap()` | A copy of all stored headers |
| `getData()` | Parsed POST body |
| `getParamMap()` | A copy of the parsed route parameter map |
| `getIPAddress()` | Remote IPv4 address |

Header lookup uses the spelling stored by the parser and throws `std::out_of_range` if the requested name is absent. The parser accepts HTTP/1.1 GET and POST requests, expects a Host header, and reads POST bodies with either `Content-Length` or chunked transfer encoding.

`setPath`, `setType`, `set`, `assignData`, `setParams`, and `setsockaddr_in` are also public `Request` methods. Route registration uses path strings, and request handlers can inspect the request target with `getPath()`.

## Building responses

A new `Response` starts with status `200` and phrase `OK`. Set a status, phrase, headers, and body as needed:

```cpp
Sleepy::Response response;
response.setStatus(201);
response.setPhrase("Created");
response.set("Content-Type", "text/plain; charset=utf-8");
response.setPayload("Created successfully");
```

Sleepy adds `Content-Length` based on the payload size unless the response already has that header. Response status codes must be between 100 and 599, the reason phrase must be nonempty, and response headers must not contain carriage returns or line feeds. If a response does not meet these requirements, Sleepy calls the `EVT_ABRT` event and terminates the process.

Use `setFilepath(path)` to send a file as the response body. Relative paths are resolved from the process's working directory. Sleepy sets the file's `Content-Length` and streams its contents to the client.

Use `redirectTo(path)` for a 302 redirect. For a nonempty path it sets status `302`, phrase `Found`, the `Location` header, and clears the response body and file path. An empty path leaves the response unchanged.

## Server options

`Server` is constructed with `argv` and `argc`. `printDebug(true)` enables timestamped messages; `printDebug(false)` disables them. The `--debug` command-line option enables the same output.

The second argument to `listen(port, backlog)` is an `AtATime` value that sets the socket's pending connection backlog:

| Value | Backlog |
| --- | ---: |
| `AAT_ONE` | 1 |
| `AAT_LOW` | 5 |
| `AAT_MED` | 50 |
| `AAT_HIGH` | 500 |
| `AAT_THOU` | 1000 |

The backlog is not a concurrency setting. Sleepy handles accepted clients serially.
