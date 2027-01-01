# Sessions

Sleepy provides a small, application-controlled session layer on `Sleepy::Server`. It keeps session records in the server process and gives the application callbacks for handling login or other session-creation requests, choosing a session identifier and its data, and interpreting session information on later requests.

The session feature does not prescribe an account model, credential format, cookie name, identifier format, or serialization format. Those decisions belong to the callbacks supplied by the application.

## Session storage

A server stores sessions in this map:

```cpp
std::unordered_map<
    std::string,
    std::unordered_map<std::string, std::string>
> sessions;
```

The outer key is a session identifier (`std::string`). The value is that session's application-defined string-to-string data map. For example, an application could store a user ID and a display name under the identifier it chose. The server owns this map for the lifetime of the `Server` instance; callbacks can access it through the reference passed to `deserialize`.

`Sleepy::Request` also has a public `user` field with this type:

```cpp
std::optional<std::unordered_map<std::string, std::string>> user;
```

The field is the authorization context passed from the deserializer to the route callback. A missing value (`std::nullopt`) means the deserializer did not authorize the request. A present value contains the application-defined user data for the authorized user.

## Enabling sessions

Call `allowSessions()` on the server to turn on the session handling path. Configure the session callbacks and routes before calling `listen()`:

```cpp
Sleepy::Server server(argv, argc);

server.allowSessions();
server.verify("/login", verifyLogin);
server.localStrategy(createSession);
server.deserialize(loadSession);

// Register the application's other routes here.
return server.listen(8080, Sleepy::AAT_MED);
```

`allowSessions()` sets the server's session flag. With the flag off, the server does not call the session callbacks as part of request processing.

## The three callbacks

### `verify(path, callback)`

Register a verification callback for a path:

```cpp
server.verify("/login", [](Sleepy::Request request) {
    return std::unordered_map<std::string, std::string>{
        {"username", "sample-user"}
    };
});
```

The callback receives the parsed request by value and returns an `std::unordered_map<std::string, std::string>`. This map is passed to the local strategy. The callback is selected by exact request path and is used for POST requests. Use it to read the request body or headers and return the fields your strategy needs. The meaning and validation of those fields are application-defined.

Calling `verify` with an empty path does not register a callback. Registering a callback for a path that already has one replaces the existing callback for that path. Unlike `get` and `post`, verification route registration does not invoke the route-definition events.

### `localStrategy(callback)`

The local strategy receives the map returned by `verify` and returns an optional pair:

```cpp
std::optional<std::pair<
    std::string,
    std::unordered_map<std::string, std::string>
>>
```

The first pair element is the session identifier. The second is the session data map stored by the server. A returned pair creates a session entry. Returning `std::nullopt` means the strategy did not provide a session entry for that request. The strategy can use the input map to decide whether and what data to return.

For example:

```cpp
server.localStrategy([](std::unordered_map<std::string, std::string> fields)
    -> std::optional<std::pair<std::string,
                               std::unordered_map<std::string, std::string>>> {
    auto username = fields.find("username");
    if (username == fields.end() || username->second != "sample-user") {
        return std::nullopt;
    }

    std::unordered_map<std::string, std::string> data{
        {"username", username->second}
    };
    return std::make_pair("app-chosen-session-id", std::move(data));
});
```

The application chooses how to produce the identifier and which values to place in the stored data. Identifiers must be unique among sessions already held by that server: if the strategy returns an identifier that is already present, Sleepy aborts the process.

### `deserialize(callback)`

The deserializer receives the request by mutable reference and the session map by mutable reference:

```cpp
server.deserialize([](
    Sleepy::Request& request,
    std::unordered_map<std::string,
        std::unordered_map<std::string, std::string>>& sessions) {
    // Application-defined: inspect request headers, find a session,
    // and use its data while preparing this request.
});
```

This callback is the application's integration point for subsequent requests. It can inspect headers (for example, a cookie header), look up an identifier in `sessions`, and set `request.user` when the session identifies an authorized user. Leave `request.user` as `std::nullopt` when there is no valid authorized session. The route callback can then check `request.user` to decide whether to serve the request:

```cpp
server.get("/account", [](Sleepy::Request request) {
    Sleepy::Response response;
    if (!request.user) {
        response.setStatus(401);
        response.setPhrase("Unauthorized");
        response.setPayload("Sign in required");
        return response;
    }

    response.setPayload("Account for " + request.user->at("username"));
    return response;
});
```

Since the `Request` is mutable, the deserializer sets this field before ordinary route handling. Sleepy does not define a built-in cookie parser; implement the identifier lookup and authorization rules using the format your application uses.

The callback can update the session map as well as read it. The map is owned by the server and passed by reference, so updates made during the callback affect the server's in-memory session records.

## Request flow

With sessions enabled, each accepted and successfully parsed request follows this session stage before normal route dispatch:

1. Sleepy checks whether the request is a POST and whether its path has a callback registered with `verify`.
2. For a match, Sleepy calls the verification callback with the request.
3. Sleepy passes the returned map to the registered local strategy.
4. If the strategy returns a pair, Sleepy stores its identifier and data map in the server's session map.
5. Requests that do not take that verification path are passed to the deserializer along with the mutable session map.
6. After the session stage, ordinary GET or POST route lookup and handling proceed.

The verification callback path is handled as a session-creation path rather than continuing through ordinary route lookup. For requests that do not match a registered verification path as a POST, the deserializer runs before the ordinary route handler.

## Complete setup example

This example shows the callback types and their relationship. Credential parsing and storage formats are deliberately application-specific; the example uses simple placeholder values to make the flow readable.

```cpp
#include "lib/sleepy.hpp"
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

using SessionData = std::unordered_map<std::string, std::string>;
using LoginFields = std::unordered_map<std::string, std::string>;

int main(int argc, char* argv[]) {
    Sleepy::Server server(argv, argc);

    server.allowSessions();

    server.verify("/login", [](Sleepy::Request request) -> LoginFields {
        // Parse the application's login fields from request.getData().
        // Return the fields that the local strategy should inspect.
        return {{"username", request.getData()}};
    });

    server.localStrategy([](LoginFields fields)
        -> std::optional<std::pair<std::string, SessionData>> {
        auto username = fields.find("username");
        if (username == fields.end() || username->second.empty()) {
            return std::nullopt;
        }

        SessionData data{{"username", username->second}};
        std::string sessionId = "app-generated-unique-id";
        return std::make_pair(sessionId, std::move(data));
    });

    server.deserialize([](Sleepy::Request& request,
                          std::unordered_map<std::string, SessionData>& sessions) {
        // Read the application's session identifier from the request.
        // Set user only when the corresponding session is authorized.
        auto headers = request.getHeaderMap();
        auto cookie = headers.find("Cookie");
        if (cookie == headers.end()) {
            request.user = std::nullopt;
            return;
        }

        // Parse the application's cookie format to obtain sessionId.
        const std::string sessionId = "app-generated-unique-id";
        auto session = sessions.find(sessionId);
        if (session == sessions.end()) {
            request.user = std::nullopt;
            return;
        }

        request.user = session->second;
    });

    return server.listen(8080, Sleepy::AAT_MED);
}
```

Replace the placeholder parsing, identifier generation, and session lookup with the application's actual rules. Session values are in-process memory; the API shown here does not define persistence across server restarts.

## API reference

| Method | Callback input | Callback result or effect |
| --- | --- | --- |
| `allowSessions()` | None | Enables session processing in the server. |
| `verify(path, callback)` | `Sleepy::Request` by value | Returns a string map for the local strategy; selected for POST requests on the registered path. |
| `localStrategy(callback)` | String map returned from `verify` | Returns `std::optional<std::pair<std::string, SessionData>>`; a pair is inserted into the server's session map. |
| `deserialize(callback)` | `Sleepy::Request&`, mutable reference to the full session map | Looks up and authorizes the request's session; set `request.user` to user data when authorized, or leave/set it to `std::nullopt` otherwise. |

The `SessionData` alias in the table means `std::unordered_map<std::string, std::string>`.
