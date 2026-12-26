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

namespace Sleepy {
    class Request {
        private:
            std::string path;
            std::string type;
            std::unordered_map<std::string, std::string> headers;
            std::string data;

        public:
            std::string getPath() {
                return path;
            }

            void setPath(const std::string& pathStr) {
                path = pathStr;
            }

            std::string getType() {
                return type;
            }

            void setType(const std::string& typeStr) {
                type = typeStr;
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
    };

    class Response {
        private:
            int statusCode;
            std::unordered_map<std::string, std::string> headers;
            std::string reasonPhrase;
            std::string payload;

        public:
            Response() {
                statusCode = 200;
                reasonPhrase = "OK";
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

    };

    class Server {
        private:
            uint16_t port;
            std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>> pathToFunctionGET;
            std::unordered_map<std::string, Sleepy::Response (*)(Sleepy::Request)> pathToFunctionPOST;
            Sleepy::Response (*func404)(void);

            int createSocket(uint16_t port, int atATime) {
                int sock = socket(AF_INET, SOCK_STREAM, 0);

                if (sock < 0) {
                    return -1;
                }

                sockaddr_in sockAddr{};

                sockAddr.sin_family = AF_INET;
                sockAddr.sin_port = htons(port);
                sockAddr.sin_addr.s_addr = INADDR_ANY;

                if (bind(sock, (sockaddr *)&sockAddr, sizeof(sockAddr)) == -1) {
                    return -1;
                }

                if (::listen(sock, 5) != 0) {
                    return -1;
                }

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

                while (data.find("\r\n\r\n") == std::string::npos) {
                    char buffer;
                    ssize_t status = recv(socket_fd, &buffer, 1, 0);

                    if (status != 1) {
                        return std::nullopt;
                    }

                    data += buffer;
                }


                if (splitString(data, " ")[0] == "POST") {
                    req.setType("POST");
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
                    req.setType("GET");
                }

                std::vector<std::string> headers = splitString(data, "\r\n");

                for (const std::string& header : headers) {
                    char argName[256];
                    char arg[256];

                    sscanf(header.c_str(), "%255s: %255s", argName, arg);

                    req.set(std::string(argName), std::string(arg));
                }

                req.setPath(splitString(data, " ")[1]);

                return req;
            } 

            std::string responseToPacket(Sleepy::Response& res) {
                std::string totalPayload;
                totalPayload += "HTTP/1.1 " + std::to_string(res.getStatus()) + " " + res.getPhrase() + "\r\n";

                for (auto& it : res.getHeaderMap()) {
                    totalPayload += it.first + ": " + it.second + "\r\n";
                }

                totalPayload += "\r\n";
                totalPayload += res.getData();

                return totalPayload;
            }

        public:
            void get(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request)) {
                if (pathToFunctionGET.find(path) != pathToFunctionGET.end()) {
                    pathToFunctionGET.at(path) = funct;
                    return;
                }

                pathToFunctionGET.insert({path, funct});
            }

            void post(const std::string& path, Sleepy::Response (*funct)(Sleepy::Request)) {
                if (pathToFunctionPOST.find(path) != pathToFunctionPOST.end()) {
                    pathToFunctionPOST.at(path) = funct;
                    return;
                }

                pathToFunctionPOST.insert({path, funct});
            }

            int listen(uint16_t port, int atATime) {
                if (port == 0) {
                    return -1;
                }

                int sock = createSocket(port, atATime);

                if (sock == -1) {
                    return -1;
                }

                while (true) {
                    int client_fd = accept(sock, NULL, NULL);
                    std::optional<Sleepy::Request> req = getHTTPPacket(client_fd);
                    Sleepy::Response res;

                    if (!req) {
                        continue;
                    }

                    if (req->getType() == "GET") {
                        auto obj = pathToFunctionGET.find(req->getPath());

                        if (obj == pathToFunctionGET.end()) {
                            res = func404();
                        } else {
                            res = obj->second(*req);
                        }
                    } else if (req->getType() == "POST") {
                        auto obj = pathToFunctionPOST.find(req->getPath());

                        if (obj == pathToFunctionPOST.end()) {
                            res = func404();
                        } else {
                            res = obj->second(*req);
                        }
                    }

                    std::string fullPayload = responseToPacket(res);
                    int status = sendAll(client_fd, fullPayload.data(), fullPayload.size());

                    if (status == -1) {
                        continue;
                    }

                    close(client_fd);
                }
            }

            void when404(Sleepy::Response (*func)()) {
                func404 = func;
            }
    };
}