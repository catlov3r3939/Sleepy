# Sleepy events

Register a callback with `Server::when(event, callback)`. A callback has the type `void (*)(void*, void*)`; the meaning of each pointer depends on the event. The pointers refer to values owned by the server and must not be retained after the callback returns.

```cpp
void allowRequests(void* input, void* output) {
    auto* request = static_cast<Sleepy::Request*>(input);
    auto* allow = static_cast<bool*>(output);

    if (request->getPath() == "/blocked") {
        *allow = false;
    }
}

server.when(Sleepy::EVT_GET, allowRequests);
```

## Event reference

| Event | Input pointer | Output pointer | Invocation and effect |
| --- | --- | --- | --- |
| `EVT_GET` | `Sleepy::Request*` | `bool*` | Called after parsing a GET request and before route lookup. Output starts `true`; setting it to `false` skips routing and closes the client socket. |
| `EVT_POST` | `Sleepy::Request*` | `bool*` | Same gate for a parsed POST request. |
| `EVT_INVA` | `std::optional<Sleepy::Request>*` | `nullptr` | Intended to run when parsing fails. The optional should be empty. The current `listen()` code dereferences the optional before checking it, so this path has undefined behavior and must be fixed before relying on this event. |
| `EVT_ABRT` | `const std::string*` | `nullptr` | Called by the server's fatal response-validation path immediately before it prints the reason and calls `std::abort()`. This is not a recoverable notification. |
| `EVT_SOCKET_CREATE` | `sockaddr_in*` | `bool*` | Called after `accept()` and before request parsing. Output starts `true`; setting it to `false` closes that client and continues accepting. Despite the event name, it concerns an accepted client connection. |
| `EVT_LISTEN` | `nullptr` | `nullptr` | Called at the beginning of `Server::listen()`, before checking the port or creating the listening socket. Notification only. |
| `EVT_GET_DEFINE` | `const std::string*` | `bool*` | Called by `Server::get()` before route insertion or replacement. Output starts `true`; setting it to `false` blocks registration. |
| `EVT_POST_DEFINE` | `const std::string*` | `bool*` | Same registration gate for `Server::post()`. |

## Working with event values

Request hooks receive a pointer to the parsed request and a pointer to an `allow` flag. For example, this rejects a request before its route handler runs:

```cpp
void requireApiKey(void* input, void* output) {
    auto* request = static_cast<Sleepy::Request*>(input);
    auto* allow = static_cast<bool*>(output);

    if (request->get("X-Api-Key") != "demo-key") {
        *allow = false;
    }
}

server.when(Sleepy::EVT_POST, requireApiKey);
```

Header lookup uses the exact stored spelling and throws if the header is missing. A production check should account for absent headers and the parser's current header behavior.

The connection hook receives a pointer to the peer's `sockaddr_in`. It runs before HTTP parsing, so it can make a connection-level allow or deny decision. Include `<netinet/in.h>` to access the structure. Use `inet_ntop()` for the IPv4 address and `ntohs()` to convert `sin_port` to host byte order.

The route-definition hooks receive a pointer to the path string and a pointer to the registration flag. They do not receive the handler. For example:

```cpp
void onlyRegisterApiRoutes(void* input, void* output) {
    auto* path = static_cast<const std::string*>(input);
    auto* allow = static_cast<bool*>(output);

    if (path->rfind("/api/", 0) != 0) {
        *allow = false;
    }
}

server.when(Sleepy::EVT_GET_DEFINE, onlyRegisterApiRoutes);
```

## Callback behavior

Only one callback is stored for each event. Registering a second callback for the same event replaces the first. An event without a registered callback has no effect. Callbacks run synchronously on the server thread, so keep them short.

Both pointers are null for `EVT_LISTEN`; the output pointer is null for `EVT_INVA` and `EVT_ABRT`. For `EVT_ABRT`, the input points to the reason string passed to the fatal handler. Always follow the event table when casting pointers. A false gate closes or blocks the operation; it does not construct an HTTP error response. The `EVT_INVA` implementation bug described above means that event currently cannot be safely used. Do not throw exceptions or attempt recovery from `EVT_ABRT`; the process is about to terminate.
