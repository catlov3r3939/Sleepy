#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unordered_map>
#include <vector>
#include <chrono>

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

    struct MemoryStruct {
        char *memory;
        size_t size;
    };

    class Request {
    private:
        std::string path;
        RequestType type;
        std::unordered_map<std::string, std::string> headers;
        std::unordered_map<std::string, std::string> params;
        std::string data;
        sockaddr_in sockAddr;

    public:
        std::optional<std::unordered_map<std::string, std::string>> user;

        std::string getPath();
        void setPath(const std::string& pathStr);

        RequestType getType();
        void setType(const RequestType& typeStr);

        std::optional<std::string> get(const std::string& headerName);
        std::unordered_map<std::string, std::string> getHeaderMap();
        void set(const std::string& headerName, const std::string& headerVal);

        void assignData(const std::string& dataParam);
        std::string getData();

        void setParams(const std::unordered_map<std::string, std::string> p);
        std::unordered_map<std::string, std::string> getParamMap();

        std::string getIPAddress();
        void setsockaddr_in(const sockaddr_in& sa);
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
        std::optional<std::string> get(const std::string& headerArg);
        std::string getPhrase();
        std::string getData();
        std::string getFilepath();
        void redirectTo(const std::string& path);
    };

    class Server {
    private:
        uint16_t port;
        std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionGET;
        std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionPOST;
        std::unordered_map<std::string, std::function<std::unordered_map<std::string, std::string>(Sleepy::Request)>> pathToFunctionVERIFY;
        std::unordered_map<std::string, std::unordered_map<std::string, std::string>> sessions;
        std::unordered_map<std::string, std::chrono::steady_clock::time_point> sessionTimestamps;
        std::unordered_map<Events, void (*)(void*, void*)> eventFuncs;
        Sleepy::Response (*func404)(void);
        std::function<std::optional<std::pair<std::string, std::unordered_map<std::string, std::string>>>(std::unordered_map<std::string, std::string>)> funcStrat;

        bool willPrint = false;
        bool timeout = true;
        bool auth = false;
        uint64_t maxAge = 60 * 5;

        std::mutex sessionMutex;
        std::mutex expireMutex;

        void printSleepy(const std::string& str);
        int createSocket(uint16_t port, int atATime);
        void deserialize(Sleepy::Request& req);
        void expireFunction();
        std::vector<std::string> splitString(const std::string& full, const std::string& delim);
        int recvAll(int sock_fd, void* buf, std::size_t size);
        int sendAll(int sock_fd, void* data, std::size_t size);
        std::optional<std::string> handleChunk(int sock_fd);
        std::optional<Sleepy::Request> getHTTPPacket(int socket_fd);
        std::optional<std::string> responseToPacket(Sleepy::Response& res);
        void callEvent(Sleepy::Events ev, void* in, void* out);
        std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>::iterator findFromPath(const std::string& path, RequestType rt);
        std::unordered_map<std::string, std::string> parseParameters(const std::string& path, const std::string predefine);
        void abortSleepy(const std::string& why);

    public:
        Server(char* argv[], int argc);
        void printDebug(bool yesno);
        void allowSessions();
        void expiresAt(const uint64_t& val);
        void when(Events ev, void (*func)(void*, void*));
        void get(const std::string& path, std::function<Sleepy::Response(Sleepy::Request)> func);
        void post(const std::string& path, std::function<Sleepy::Response(Sleepy::Request)> func);
        void verify(const std::string& path, std::function<std::unordered_map<std::string, std::string>(Sleepy::Request)> func);
        void localStrategy(std::function<std::optional<std::pair<std::string, std::unordered_map<std::string, std::string>>>(std::unordered_map<std::string, std::string>)> func);
        void deserialize(std::function<void(Sleepy::Request&, std::unordered_map<std::string, std::unordered_map<std::string, std::string>>&)> func);
        int listen(uint16_t port, AtATime AATenum);
        void when404(Sleepy::Response (*func)());
    };

    std::optional<std::string> fetchSleepy(const std::string& url);

} // namespace Sleepy
