# Sleepy events

Register callbacks with `Server::when(event, callback)`. A callback has the type `void (*)(void*, void*)`. The event determines the type and meaning of each non-null pointer.

```cpp
void inspectGet(void* input, void* output) {
    auto* request = static_cast<Sleepy::Request*>(input);
    auto* allow = static_cast<bool*>(output);

    if (request->getPath() == "/private") {
        *allow = false;
    }
}

server.when(Sleepy::EVT_GET, inspectGet);
```

## Event reference

| Event | Input pointer | Output pointer | When it runs |
| --- | --- | --- | --- |
| `EVT_GET` | `Sleepy::Request*` | `bool*` | After a GET request is parsed and before route dispatch. The output starts as `true`; set it to `false` to skip dispatch and close the client connection. |
| `EVT_POST` | `Sleepy::Request*` | `bool*` | After a POST request is parsed and before route dispatch. The output starts as `true`; set it to `false` to skip dispatch and close the client connection. |
| `EVT_INVA` | `std::optional<Sleepy::Request>*` | `nullptr` | When request parsing does not produce a request. |
| `EVT_ABRT` | `const std::string*` | `nullptr` | When response validation fails, before the server prints the reason and terminates. |
| `EVT_SOCKET_CREATE` | `sockaddr_in*` | `bool*` | After accepting a client connection and before parsing its request. The output starts as `true`; set it to `false` to close the connection. |
| `EVT_LISTEN` | `nullptr` | `nullptr` | At the beginning of `Server::listen()`, before port validation and socket creation. |
| `EVT_GET_DEFINE` | `const std::string*` | `bool*` | During `Server::get()`, before the route is added or replaced. Set the output to `false` to block registration. |
| `EVT_POST_DEFINE` | `const std::string*` | `bool*` | During `Server::post()`, before the route is added or replaced. Set the output to `false` to block registration. |

## Request and connection hooks

Request hooks receive the parsed request and an `allow` flag. The request can be inspected with the methods described in [howtouse.md](howtouse.md). A false flag stops processing before the route handler runs.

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

The connection hook receives a pointer to the peer's `sockaddr_in`, before the HTTP request is read. Include `<netinet/in.h>` to access its fields. Use `inet_ntop()` to format the IPv4 address and `ntohs()` to convert the port to host byte order.

## Route registration hooks

Route-definition callbacks receive a pointer to the path string and a pointer to the registration flag. They do not receive the handler function:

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

Sleepy stores one callback per event; a later registration replaces the earlier callback. Unregistered events do nothing. Callbacks run synchronously on the server thread.

Both pointers are null for `EVT_LISTEN`. The output pointer is null for `EVT_INVA` and `EVT_ABRT`. For `EVT_ABRT`, the input points to the reason string. Event arguments refer to values owned by the server and are valid only while the callback is running. Cast each pointer according to the event table and do not retain it after the callback returns.
