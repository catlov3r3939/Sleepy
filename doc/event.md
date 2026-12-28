# Sleepy Events

Sleepy lets an application observe and influence a few points in the server lifecycle. Register a callback with `Server::when()` and use the matching `Events` value to choose when it runs.

```cpp
void onGet(void* input, void* output) {
    auto* request = static_cast<Sleepy::Request*>(input);
    auto* allow = static_cast<bool*>(output);

    if (request->getPath() == "/private") {
        *allow = false;
    }
}

server.when(Sleepy::EVT_GET, onGet);
```

Callbacks have the type `void (*)(void*, void*)`. The two pointers are event-specific: cast each non-null pointer to the type listed below before using it. Some events pass `nullptr`. The pointers refer to local values owned by the server and are only valid while the callback is running. Do not store them for later use. Changes to output values are observed by Sleepy after the callback returns.

## Event reference

| Event | Input pointer | Output pointer | When it runs and what it does |
| --- | --- | --- | --- |
| `EVT_GET` | `Sleepy::Request*` | `bool*` | After a valid GET request is parsed, before route lookup. The output starts as `true`. Set it to `false` to skip the route and close the client connection. |
| `EVT_POST` | `Sleepy::Request*` | `bool*` | After a valid POST request is parsed, before route lookup. The output starts as `true`. Set it to `false` to skip the route and close the client connection. |
| `EVT_INVA` | `std::optional<Sleepy::Request>*` | `nullptr` | When request parsing fails. The input points to an empty optional. There is no output or recovery mechanism in the current implementation. |
| `EVT_ABRT` | — | — | Declared, but not currently called anywhere in the server. `EVT_ABRT` is not fully integrated yet; it will be integrated in a later version. |
| `EVT_SOCKET_CREATE` | `sockaddr_in*` | `bool*` | After `accept()` returns a client socket, before request parsing. The input contains the peer address. The output starts as `true`; setting it to `false` closes that client socket and resumes accepting connections. Despite its name, this event is about an accepted client connection, not creation of the listening socket. |
| `EVT_LISTEN` | `nullptr` | `nullptr` | At the start of `Server::listen()`, before the port is checked and before the listening socket is created. This is a notification only. |
| `EVT_GET_DEFINE` | `const std::string*` | `bool*` | During `Server::get(path, handler)`, before the route is inserted or replaced. The output starts as `true`; setting it to `false` prevents this registration. |
| `EVT_POST_DEFINE` | `const std::string*` | `bool*` | During `Server::post(path, handler)`, before the route is inserted or replaced. The output starts as `true`; setting it to `false` prevents this registration. |

## Reading and changing event data

The request events expose the parsed request. You can inspect its method, path, headers, and body with the normal `Request` methods. Their `bool` output is a gate: leave it `true` to let routing continue, or set it to `false` to reject the request before its handler runs.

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

The `EVT_SOCKET_CREATE` event provides the remote IPv4 endpoint as a `sockaddr_in`. Include `<netinet/in.h>` or the platform header that defines this type when accessing its fields. For example, `sin_addr` holds the address and `sin_port` holds the network-byte-order port. Convert them with `inet_ntop()` and `ntohs()` as appropriate. This hook runs before the HTTP request is read, so it is suitable for a connection-level allow or deny decision.

The route-definition events provide the path by pointer to a `const std::string`. They do not provide the handler function pointer. Use the `bool` output to approve or block registration:

```cpp
void onlyRegisterUnderApi(void* input, void* output) {
    auto* path = static_cast<const std::string*>(input);
    auto* allow = static_cast<bool*>(output);

    if (path->rfind("/api/", 0) != 0) {
        *allow = false;
    }
}

server.when(Sleepy::EVT_GET_DEFINE, onlyRegisterUnderApi);
```

`EVT_LISTEN` and `EVT_INVA` have no writable output. For `EVT_INVA`, the optional is empty when the callback runs, so check it before attempting to dereference it. In the current implementation, the invalid-request path does not close the client socket after firing this event; treat it as a notification rather than a cleanup hook.

## Registering callbacks

`Server::when()` stores one callback per event. Registering another callback for the same event replaces the previous callback. An unregistered event does nothing.

```cpp
void beforeListen(void*, void*) {
    // Runs immediately before listen() validates its port.
}

server.when(Sleepy::EVT_LISTEN, beforeListen);
```

The event callbacks run synchronously on the server's current thread. Keep them short and avoid blocking work, especially for events that run once per connection or request.

## Safety notes

- Match the pointer casts to the event table. Casting a `void*` to the wrong type is undefined behavior.
- Check pointers that may be null before dereferencing them. Both arguments are null for `EVT_LISTEN`; the output argument is null for `EVT_INVA`.
- Do not retain event pointers after the callback returns.
- Request and registration callbacks only affect flow through their documented `bool` output. They do not directly create an HTTP error response; a denied request is simply closed before a route response is sent.
- `EVT_ABRT` is reserved for a later version and will not invoke a callback in this revision.
