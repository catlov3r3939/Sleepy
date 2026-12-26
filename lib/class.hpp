#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Sleepy {

class Request {
private:
    std::string path;
    std::string type;
    std::unordered_map<std::string, std::string> headers;
    std::string data;

public:
    std::string getPath();
    void setPath(const std::string& pathStr);

    std::string getType();
    void setType(const std::string& typeStr);

    std::string get(const std::string& headerName);
    std::unordered_map<std::string, std::string> getHeaderMap();
    void set(const std::string& headerName, const std::string& headerVal);

    void assignData(const std::string& dataParam);
    std::string getData();
};

class Response {
private:
    int statusCode;
    std::unordered_map<std::string, std::string> headers;
    std::string reasonPhrase;
    std::string payload;

public:
    Response();

    void setStatus(int sc);
    void set(const std::string& headerName, const std::string& headerVal);
    void setPhrase(const std::string& phrase);

    std::unordered_map<std::string, std::string> getHeaderMap();
    int getStatus();
    std::string get(const std::string& headerArg);
    std::string getPhrase();
    std::string getData();
};

class Server {
private:
    uint16_t port;
    std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionGET;
    std::unordered_map<std::string, Sleepy::Response (*)(Sleepy::Request)> pathToFunctionPOST;
    Sleepy::Response (*func404)(void);

    int createSocket(uint16_t port, int atATime);
    std::vector<std::string> splitString(const std::string& full, const std::string& delim);
    int recvAll(int sock_fd, void* buf, std::size_t size);
    int sendAll(int sock_fd, void* data, std::size_t size);
    std::optional<std::string> handleChunk(int sock_fd);
    std::optional<Sleepy::Request> getHTTPPacket(int socket_fd);
    std::string responseToPacket(Sleepy::Response& res);

public:
    void get(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request));
    void post(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request));
    int listen(uint16_t port, int atATime);
    void when404(Sleepy::Response (*func)());
};

} // namespace Sleepy
