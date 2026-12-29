#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Sleepy {

enum AtATime {
    AAT_ONE,
    AAT_LOW,
    AAT_MED,
    AAT_HIGH,
    AAT_THOU
};

enum Events {
    EVT_GET,
    EVT_POST,
    EVT_INVA,
    EVT_ABRT,
    EVT_SOCKET_CREATE,
    EVT_LISTEN,
    EVT_GET_DEFINE,
    EVT_POST_DEFINE
};

enum RequestType {
    RT_GET,
    RT_POST
};

class Request {
private:
    std::string path;
    std::string type;
    std::unordered_map<std::string, std::string> headers;
    std::string data;

public:
    std::string getPath();
    void setPath(const std::string& pathStr);

    RequestType getType();
    void setType(const RequestType& typeStr);

    std::string get(const std::string& headerName);
    std::unordered_map<std::string, std::string> getHeaderMap();
    void set(const std::string& headerName, const std::string& headerVal);

    void assignData(const std::string& dataParam);
    std::string getData();

    void setParams(const std::unordered_map<std::string, std::string> p);
    std::unordered_map<std::string, std::string> getParamMap();
};

class Response {
private:
    int statusCode;
    std::unordered_map<std::string, std::string> headers;
    std::string reasonPhrase;
    std::string payload;
    std::string filepath;

public:
    Response();

    void setPayload(const std::string& data);
    void setStatus(int sc);
    void set(const std::string& headerName, const std::string& headerVal);
    void setPhrase(const std::string& phrase);
    void setFilepath(const std::string& filepathStr);

    std::unordered_map<std::string, std::string> getHeaderMap();
    int getStatus();
    std::string get(const std::string& headerArg);
    std::string getPhrase();
    std::string getData();
    std::string getFilepath();
};

class Server {
private:
    uint16_t port;
    std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionGET;
    std::unordered_map<std::string, Sleepy::Response (*)(Sleepy::Request)> pathToFunctionPOST;
    std::unordered_map<Events, void (*)(void*, void*)> eventFuncs;
    Sleepy::Response (*func404)(void);
    bool willPrint = false;

    void printSleepy(const std::string& str);
    int createSocket(uint16_t port, int atATime);
    std::vector<std::string> splitString(const std::string& full, const std::string& delim);
    int recvAll(int sock_fd, void* buf, std::size_t size);
    int sendAll(int sock_fd, void* data, std::size_t size);
    std::optional<std::string> handleChunk(int sock_fd);
    std::optional<Sleepy::Request> getHTTPPacket(int socket_fd);
    std::string responseToPacket(Sleepy::Response& res);
    void callEvent(Events ev, void* in, void* out);
    std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>::iterator findFromPath(const std::string& path, RequestType rt);
    std::unordered_map<std::string, std::string> parseParameters(const std::string& path, const std::string predefine);

public:
    void printDebug(bool yesno);
    void when(Events ev, void (*func)(void*, void*));
    void get(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request));
    void post(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request));
    int listen(uint16_t port, AtATime AATenum);
    void when404(Sleepy::Response (*func)());
};

} // namespace Sleepy
