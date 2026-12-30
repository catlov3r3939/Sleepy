#include <cstdint>
#include <unordered_map>
#include <string>
#include <functional>
#include <sys/socket.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <algorithm>
#include <sstream>
#include <iostream>
#include <chrono>
#include <fstream>

#include "../lib/class.hpp"

namespace Sleepy {

    class Request {
        private:
            std::string path;
            RequestType type;
            std::unordered_map<std::string, std::string> headers;
            std::unordered_map<std::string, std::string> params;
            std::string data;
            sockaddr_in sockAddr;

        public:
            std::string getPath() {
                return path;
            }

            void setPath(const std::string& pathStr) {
                path = pathStr;
            }

            RequestType getType() {
                return type;
            }

            void setType(const RequestType& reqt) {
                type = reqt;
            }

            std::string get(const std::string& headerName) {
                return headers.at(headerName);
            }

            std::unordered_map<std::string, std::string> getHeaderMap() {
                return headers;
            }

            void set(const std::string& headerName, const std::string& headerVal) {
                if (headers.find(headerName) == headers.end()) {
                    headers.insert({headerName, headerVal});
                } else {
                    headers.at(headerName) = headerVal;
                }
            }

            void assignData(const std::string& dataParam) {
                data = dataParam;
            }

            std::string getData() {
                return data;
            }

            void setParams(const std::unordered_map<std::string, std::string> p) {
                params = p;
            }

            std::unordered_map<std::string, std::string> getParamMap() {
                return params;
            }

            std::string getIPAddress() {
                char buffer[30];
                inet_ntop(AF_INET, &sockAddr.sin_addr, buffer, sizeof(buffer));

                return std::string(buffer);
            }

            void setsockaddr_in(const sockaddr_in& sa) {
                sockAddr = sa;
            }
    };

    class Response {
        private:
            int statusCode;
            std::unordered_map<std::string, std::string> headers;
            std::string reasonPhrase;
            std::string payload;
            std::string filepath;

        public:
            Response() {
                statusCode = 200;
                reasonPhrase = "OK";
            }

            void setPayload(const std::string& data) {
                payload = data;
            }

            void setStatus(int sc) {
                statusCode = sc;
            }

            void set(const std::string& headerName, const std::string& headerVal) {
                if (headers.find(headerName) != headers.end()) {
                    headers.at(headerName) = headerVal;
                    return;
                }

                headers.insert({headerName, headerVal});
            }

            void setPhrase(const std::string& phrase) {
                if (phrase.empty()) {
                    return;
                }

                reasonPhrase = phrase;
            }

            void setFilepath(const std::string& filepathStr) {
                filepath = filepathStr;
            }

            std::unordered_map<std::string, std::string> getHeaderMap() {
                return headers;
            }

            int getStatus() {
                return statusCode;
            }

            std::string get(const std::string& headerArg) {
                return headers.at(headerArg);
            }

            std::string getPhrase() {
                return reasonPhrase;
            }

            std::string getData() {
                return payload;
            }

            std::string getFilepath() {
                return filepath;
            }

            void redirectTo(const std::string& path) {
                if (path.empty())
                    return;
                
                this->setStatus(302);
                this->setPhrase("Found");
                this->set("Location", path);

                this->setFilepath("");
                this->setPayload("");
            }

    };

    class Server {
        private:
            uint16_t port;
            std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionGET;
            std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionPOST;
            std::unordered_map<Events, void (*)(void*, void*)> eventFuncs;
            Sleepy::Response (*func404)(void);
            bool willPrint = false;
            bool timeout = true;

            void printSleepy(const std::string& str) {
                if (!willPrint)
                    return;

                auto now = std::chrono::system_clock::now();
                std::time_t end_time = std::chrono::system_clock::to_time_t(now);
                std::string timeAndDate = std::string(std::ctime(&end_time));
                timeAndDate.pop_back();
                std::string toPrint = "[" + timeAndDate + "] " + str;

                std::cout << toPrint << std::endl;
            }

            int createSocket(uint16_t port, int atATime) {
                int sock = socket(AF_INET, SOCK_STREAM, 0);

                if (sock < 0) {
                    return -1;
                }

                printSleepy("Socket created! Port is " + std::to_string(port) + " and amount at a time is " + std::to_string(atATime) + ".");

                sockaddr_in sockAddr{};

                sockAddr.sin_family = AF_INET;
                sockAddr.sin_port = htons(port);
                sockAddr.sin_addr.s_addr = INADDR_ANY;

                if (bind(sock, (sockaddr *)&sockAddr, sizeof(sockAddr)) == -1) {
                    return -1;
                }

                printSleepy("Socket has been binded.");

                if (::listen(sock, atATime) != 0) {
                    return -1;
                }

                printSleepy("Socket is currently listening.");

                return sock;
            }

            std::vector<std::string> splitString(const std::string& full, const std::string& delim) {
                if (delim.empty() || full.empty()) {
                    return { };
                }

                std::string use = full;
                std::vector<std::string> tokens;
                size_t pos = 0;

                while ((pos = use.find(delim)) != std::string::npos) {
                    std::string token = use.substr(0, pos);
                    tokens.push_back(token);
                    use.erase(0, pos + delim.size());
                }

                if (!use.empty())
                    tokens.push_back(use);

                return tokens;
            }

            int recvAll(int sock_fd, void *buf, size_t size) {
                size_t totalRecv = 0; 
                
                while (totalRecv < size) {
                    ssize_t given = recv(sock_fd, buf + totalRecv, size - totalRecv, 0);
                    
                    if (given <= 0) {
                        return -1;
                    }

                    totalRecv += given;
                }

                return 0;
            }

            int sendAll(int sock_fd, void *data, size_t size) {
                size_t totalSent = 0;

                while (totalSent < size) {
                    ssize_t sent = send(sock_fd, data + totalSent, size - totalSent, 0);

                    if (sent <= 0) {
                        return -1;
                    }

                    totalSent += sent; 
                }

                return 0;
            }

            std::optional<std::string> handleChunk(int sock_fd) {
                std::string sizeStr;

                while (sizeStr.find("\r\n") == std::string::npos) {
                    char buf;
                    ssize_t status = recv(sock_fd, &buf, sizeof(buf), 0);

                    if (status != 1) 
                        return std::nullopt;

                    sizeStr += buf;
                }

                sizeStr.erase(std::remove(sizeStr.begin(), sizeStr.end(), '\r'), sizeStr.end());
                sizeStr.erase(std::remove(sizeStr.begin(), sizeStr.end(), '\n'), sizeStr.end());

                unsigned int size;
                std::stringstream strStream;
                strStream << std::hex << sizeStr;
                strStream >> size;

                char* buffer = new char[size + 1];
                int status = recvAll(sock_fd, buffer, size);
                buffer[size] = '\0';

                std::string data = buffer;
                delete[] buffer;

                if (status == -1) {
                    return std::nullopt;
                }

                std::string until;

                while (until.find("\r\n") == std::string::npos) {
                    char buf;
                    int status = recv(sock_fd, &buf, sizeof(buf), 0);

                    if (status != 1) {
                        return std::nullopt;
                    }

                    until += buf;
                }

                if (size == 0) {
                    return std::nullopt;
                }

                return data;
            }

            std::optional<Sleepy::Request> getHTTPPacket(int socket_fd) {
                std::string data;
                Sleepy::Request req;

                ssize_t gotten = 0;

                while (data.find("\r\n\r\n") == std::string::npos) {
                    char buffer;
                    ssize_t status = recv(socket_fd, &buffer, 1, 0);

                    if (status != 1) {
                        return std::nullopt;
                    }

                    gotten += status;
                    data += buffer;

                    if (gotten >= 1024*16) {
                        return std::nullopt;
                    }
                }

                // verify packet

                if (splitString(splitString(data, "\r\n")[0], " ").size() != 3) {
                    return std::nullopt;
                }

                if (splitString(data, " ").size() < 3 || splitString(splitString(data, "\r\n")[0], " ")[2] != "HTTP/1.1") {
                    return std::nullopt;
                }

                if (data.find("Content-Length") != std::string::npos && data.find("Transfer-Encoding") != std::string::npos) {
                    return std::nullopt;
                }

                if (data.find("Host: ") == std::string::npos && data.find("host: ") == std::string::npos) {
                    return std::nullopt;
                }

                if (splitString(data, " ")[0] == "POST") {
                    req.setType(RT_POST);
                    std::string totalData;

                    if (data.find("Transfer-Encoding: chunked") != std::string::npos) {
                        while (std::optional<std::string> chunk = handleChunk(socket_fd)) {
                            totalData += *chunk;
                        }
                    } else if (data.find("Content-Length: ") != std::string::npos) {
                        size_t pos = data.find("Content-Length");
                        std::string line = data.substr(pos, data.find("\r\n"));
                        size_t packetSize;
                        int correct = sscanf(line.c_str(), "Content-Length: %zu", &packetSize);

                        if (packetSize == 0 || correct != 1) {
                            return std::nullopt;
                        }

                        char* buffer = new char[packetSize + 1];
                        int status = recvAll(socket_fd, buffer, packetSize);

                        if (status != 0) {
                            return std::nullopt;
                        }

                        buffer[packetSize] = '\0';
                        totalData = buffer;

                        delete[] buffer;
                    } 

                    req.assignData(totalData);
                } else if (splitString(data, " ")[0] == "GET") {
                    req.setType(RT_GET);
                }

                std::vector<std::string> headers = splitString(data, "\r\n");

                for (const std::string& header : headers) {
                    char argName[256];
                    char arg[256];

                    int gotten = sscanf(header.c_str(), "%255s: %255s", argName, arg);

                    if (gotten != 2) {
                        continue;
                    }

                    req.set(std::string(argName), std::string(arg));
                }

                req.setPath(splitString(data, " ")[1]);

                auto it = findFromPath(splitString(data, " ")[1], req.getType());
                req.setParams(parseParameters(splitString(data, " ")[1], it->first));

                return req;
            } 

            std::optional<std::string> responseToPacket(Sleepy::Response& res) {

                if (res.getPhrase().empty()) {
                    return std::nullopt;
                }

                if (res.getStatus() < 100 || res.getStatus() > 599) {
                    return std::nullopt;
                }

                for (auto& it : res.getHeaderMap()) {
                    if (it.first.find("\r\n") != std::string::npos || it.second.find("\r\n") != std::string::npos)
                        return std::nullopt;
                }

                std::string totalPayload;
                totalPayload += "HTTP/1.1 " + std::to_string(res.getStatus()) + " " + res.getPhrase() + "\r\n";

                for (auto& it : res.getHeaderMap()) {
                    totalPayload += it.first + ": " + it.second + "\r\n";
                }

                if (res.getHeaderMap().find("Content-Length") == res.getHeaderMap().end()) {
                    totalPayload += "Content-Length: " + std::to_string((int)res.getData().size()) + "\r\n";
                }

                totalPayload += "\r\n";
                totalPayload += res.getData();

                return totalPayload;
            }

            void callEvent(Events ev, void* in, void* out) {
                if (eventFuncs.find(ev) == eventFuncs.end()) {
                    return;
                }

                void (*func)(void*, void*) = eventFuncs.at(ev);

                func(in, out);
            }

            std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>::iterator findFromPath(const std::string& path, RequestType rt) {
                std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>& toUse = (rt == RT_GET) ? pathToFunctionGET : pathToFunctionPOST;

                if (path.find(":") == std::string::npos) {
                    return toUse.find(path);
                } else {
                    std::vector<std::string> names = splitString(path, "/");
                    
                    for (auto& it : toUse) {
                        std::vector<std::string> pathSplit = splitString(it.first, "/");

                        if (it.first.find(":") == std::string::npos || pathSplit.size() != names.size()) 
                            continue;

                        std::vector<size_t> poses;
                        int matches = 0;

                        for (int i{0}; i<pathSplit.size(); i++) {
                            if (pathSplit[i] != names[i] && pathSplit[i].find(":") == std::string::npos) {
                                break;
                            }

                            if (pathSplit[i] == names[i]) {
                                ++matches;
                            }

                            if (pathSplit[i] != names[i] && pathSplit[i].find(":") != std::string::npos) {
                                poses.push_back(i);
                            }
                        }

                        if (matches != pathSplit.size() - poses.size() || matches + poses.size() != pathSplit.size()) {
                            continue;
                        }

                        return toUse.find(it.first);
                    }

                    return toUse.end();
                }
            }

            std::unordered_map<std::string, std::string> parseParameters(const std::string& path, const std::string predefine) {
                if (predefine.find(":") == std::string::npos || path.empty() || predefine.empty())
                    return { };

                std::unordered_map<std::string, std::string> toReturn;

                std::vector<std::string> pathVec = splitString(path, "/");
                std::vector<std::string> predefineVec = splitString(predefine, "/");

                if (pathVec.size() != predefineVec.size())
                    return { };

                for (int i{0}; i < pathVec.size(); i++) {
                    if (predefineVec[i].find(":") != std::string::npos) {
                        std::string cleaned = predefineVec[i];
                        cleaned.erase(std::remove(cleaned.begin(), cleaned.end(), ':'), cleaned.end());
                        toReturn.insert({ cleaned, pathVec[i] });
                    }
                }

                return toReturn;
            }

            void abortSleepy(const std::string& why) {
                callEvent(EVT_ABRT, (void*)&why, nullptr);
                std::cerr << why << std::endl;

                std::abort();
            }

        public:
            Server(char* argv[], int argc) {
                std::vector<std::string> args(argv + 1, argv + argc);

                if (args.size() == 1) {
                    if (args[0] == "--no-timeout") {
                        this->timeout = false;
                    } else if (args[0] == "--debug") {
                        this->willPrint = true;
                    }
                }
            }

            void printDebug(bool yesno) {
                willPrint = yesno;
            }

            void when(Events ev, void (*func)(void*, void*)) {
                if (eventFuncs.find(ev) == eventFuncs.end()) {
                    eventFuncs.insert({ev, func});
                } else {
                    eventFuncs.at(ev) = func;
                }
            }

            void get(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request)) {
                bool yesno = true;

                callEvent(EVT_GET_DEFINE, (void*)&path, (void*)&yesno);

                if (!yesno) {
                    return;
                }

                if (pathToFunctionGET.find(path) != pathToFunctionGET.end()) {
                    pathToFunctionGET.at(path) = funct;
                    return;
                }

                pathToFunctionGET.insert({path, funct});
            }

            void post(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request)) {
                bool yesno = true;

                callEvent(EVT_POST_DEFINE, (void*)&path, (void*)&yesno);

                if (!yesno) {
                    return;
                }

                if (pathToFunctionPOST.find(path) != pathToFunctionPOST.end()) {
                    pathToFunctionPOST.at(path) = funct;
                    return;
                }

                pathToFunctionPOST.insert({path, funct});
            }

            int listen(uint16_t port, AtATime AATenum) {
                callEvent(EVT_LISTEN, nullptr, nullptr);

                if (port == 0) {
                    return 1;
                }

                int sock = createSocket(port, (AATenum == AAT_ONE) ? 1 : (AATenum == AAT_LOW) ? 5 : (AATenum == AAT_MED) ? 50 : (AATenum == AAT_HIGH) ? 500 : ((AATenum == AAT_THOU) ? 1000 : 5));

                if (sock == -1) {
                    return 1;
                }

                while (true) {
                    sockaddr_in client_addr;
                    socklen_t socklen = sizeof(client_addr);
                    int client_fd = accept(sock, (sockaddr*)&client_addr, &socklen);

                    timeval tv{};
                    tv.tv_sec = 5;
                    tv.tv_usec = 0;

                    setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));

                    bool allow = true;

                    callEvent(EVT_SOCKET_CREATE, (void*)&client_addr, (void*)&allow);

                    if (!allow) {
                        close(client_fd);
                        continue;
                    }

                    char buffer[30];
                    inet_ntop(AF_INET, &client_addr.sin_addr, buffer, sizeof(buffer));

                    printSleepy("Accepted Client! IP ADDR: " + std::string(buffer));

                    std::optional<Sleepy::Request> req = getHTTPPacket(client_fd);
                    Sleepy::Response res;

                    req->setsockaddr_in(client_addr);

                    if (!req) {
                        callEvent(EVT_INVA, (void*)&req, nullptr);
                        continue;
                    }

                    Sleepy::Request reqVal = *req;

                    if (req->getType() == RT_GET) {
                        printSleepy("Looks like a GET request!");

                        callEvent(EVT_GET, (void*)&reqVal, (void*)&allow);

                        if (!allow) {
                            close(client_fd);
                            continue;
                        }

                        auto obj = pathToFunctionGET.find(req->getPath());

                        if (obj == pathToFunctionGET.end()) {
                            res = func404();
                        } else {
                            res = obj->second(*req);
                        }
                    } else if (req->getType() == RT_POST) {
                        printSleepy("Looks like a POST request!");

                        callEvent(EVT_POST, (void*)&reqVal, (void*)&allow);

                        if (!allow) {
                            close(client_fd);
                            continue;
                        }

                        auto obj = pathToFunctionPOST.find(req->getPath());

                        if (obj == pathToFunctionPOST.end()) {
                            res = func404();
                        } else {
                            res = obj->second(*req);
                        }
                    }

                    if (!res.getFilepath().empty()) {
                        std::ifstream fileIn(res.getFilepath(), std::ios::in);

                        if (!fileIn.is_open()) {
                            printSleepy("FATAL! Could not open file for response. Check if path is correct or if permissions are fine.");
                            return 1;
                        }

                        size_t fileSize;

                        fileIn.seekg(0, fileIn.end);
                        fileSize = fileIn.tellg();
                        fileIn.seekg(0, fileIn.beg);

                        res.set("Content-Length", std::to_string(fileSize));
                        res.setPayload("");

                        std::optional<std::string> header = responseToPacket(res);

                        if (!header) {
                            abortSleepy("Aborting! The given header for the response sending a file has returned INVALID response. Path: " + req->getPath());
                        }

                        int headerstatus = sendAll(client_fd, header->data(), header->size());

                        if (headerstatus == -1) 
                            return 1;

                        char* buffer = new char[1024 * 16];

                        while (!fileIn.eof()) {
                            fileIn.read(buffer, 1024 * 16);

                            int status = sendAll(client_fd, buffer, fileIn.gcount());

                            if (status != 0) {
                                delete[] buffer;
                                return 1;
                            }
                        }

                        delete[] buffer;
                        fileIn.close();
                        close(client_fd);

                        continue;
                    }

                    std::optional<std::string> fullPayload = responseToPacket(res);

                    if (!fullPayload) {
                        abortSleepy("Aborting! Handler for a path returned invalid response! Please make sure you returned it correctly. Path: " + req->getPath());
                    }

                    int status = sendAll(client_fd, fullPayload->data(), fullPayload->size());

                    if (status == -1) {
                        close(client_fd);
                        continue;
                    }

                    printSleepy("Sent out response!");

                    close(client_fd);
                }
            }

            void when404(Sleepy::Response (*func)()) {
                func404 = func;
            }
    };
}