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
#include <curl/curl.h>
#include <mutex>
#include <thread>

#include "../lib/sleepy.hpp"

std::string Sleepy::Request::getPath() {
    return path;
}

void Sleepy::Request::setPath(const std::string& pathStr) {
    path = pathStr;
}

Sleepy::RequestType Sleepy::Request::getType() {
    return type;
}

void Sleepy::Request::setType(const RequestType& reqt) {
    type = reqt;
}

std::optional<std::string> Sleepy::Request::get(const std::string& headerName) {
    if (headers.find(headerName) != headers.end()) {
        return headers.at(headerName);
    } else {
        return std::nullopt;
    }
}

std::unordered_map<std::string, std::string> Sleepy::Request::getHeaderMap() {
    return headers;
}

void Sleepy::Request::set(const std::string& headerName, const std::string& headerVal) {
    if (headers.find(headerName) == headers.end()) {
        headers.insert({headerName, headerVal});
    } else {
        headers.at(headerName) = headerVal;
    }
}

void Sleepy::Request::assignData(const std::string& dataParam) {
    data = dataParam;
}

std::string Sleepy::Request::getData() {
    return data;
}

void Sleepy::Request::setParams(const std::unordered_map<std::string, std::string> p) {
    params = p;
}

std::unordered_map<std::string, std::string> Sleepy::Request::getParamMap() {
    return params;
}

std::string Sleepy::Request::getIPAddress() {
    char buffer[30];
    inet_ntop(AF_INET, &sockAddr.sin_addr, buffer, sizeof(buffer));

    return std::string(buffer);
}

void Sleepy::Request::setsockaddr_in(const sockaddr_in& sa) {
    sockAddr = sa;
}


Sleepy::Response::Response() {
    statusCode = 200;
    reasonPhrase = "OK";
}

void Sleepy::Response::setPayload(const std::string& data) {
    payload = data;
}

void Sleepy::Response::setStatus(int sc) {
    statusCode = sc;
}

void Sleepy::Response::set(const std::string& headerName, const std::string& headerVal) {
    if (headers.find(headerName) != headers.end()) {
        headers.at(headerName) = headerVal;
        return;
    }

    headers.insert({headerName, headerVal});
}

void Sleepy::Response::setPhrase(const std::string& phrase) {
    if (phrase.empty()) {
        return;
    }

    reasonPhrase = phrase;
}

void Sleepy::Response::setFilepath(const std::string& filepathStr) {
    filepath = filepathStr;
}

std::unordered_map<std::string, std::string> Sleepy::Response::getHeaderMap() {
    return headers;
}

int Sleepy::Response::getStatus() {
    return statusCode;
}

std::optional<std::string> Sleepy::Response::get(const std::string& headerArg) {
    if (headers.find(headerArg) != headers.end()) {
        return headers.at(headerArg);
    } else {
        return std::nullopt;
    }
}

std::string Sleepy::Response::getPhrase() {
    return reasonPhrase;
}

std::string Sleepy::Response::getData() {
    return payload;
}

std::string Sleepy::Response::getFilepath() {
    return filepath;
}

void Sleepy::Response::redirectTo(const std::string& path) {
    if (path.empty())
        return;
    
    this->setStatus(302);
    this->setPhrase("Found");
    this->set("Location", path);

    this->setFilepath("");
    this->setPayload("");
}

void Sleepy::Server::printSleepy(const std::string& str) {
    if (!willPrint)
        return;

    auto now = std::chrono::system_clock::now();
    std::time_t end_time = std::chrono::system_clock::to_time_t(now);
    std::string timeAndDate = std::string(std::ctime(&end_time));
    timeAndDate.pop_back();
    std::string toPrint = "[" + timeAndDate + "] " + str;

    std::cout << toPrint << std::endl;
}

int Sleepy::Server::createSocket(uint16_t port, int atATime) {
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

std::vector<std::string> Sleepy::Server::splitString(const std::string& full, const std::string& delim) {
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

void Sleepy::Server::expireFunction() {
    while (true) {
        {
            std::lock_guard<std::mutex> lock(expireMutex);
            std::lock_guard<std::mutex> l(sessionMutex);

            for (auto it : sessions) {
                std::string id = it.first;

                if (sessionTimestamps.find(id) == sessionTimestamps.end()) {
                    abortSleepy("This is a fatal error! This is a serious bug in Sleepy, please report this!");
                }

                if (std::chrono::steady_clock::now() - sessionTimestamps.at(id) >= std::chrono::seconds(maxAge)) {
                    sessions.erase(id);
                    sessionTimestamps.erase(id);
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::seconds(30));
    }
}

int Sleepy::Server::recvAll(int sock_fd, void *buf, size_t size) {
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

int Sleepy::Server::sendAll(int sock_fd, void *data, size_t size) {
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

std::optional<std::string> Sleepy::Server::handleChunk(int sock_fd) {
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

std::optional<Sleepy::Request> Sleepy::Server::getHTTPPacket(int socket_fd) {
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

    if (it == ((req.getType() == RT_GET) ? pathToFunctionGET.end() : pathToFunctionPOST.end())) {
        return req;
    }

    req.setParams(parseParameters(splitString(data, " ")[1], it->first));

    return req;
} 

std::optional<std::string> Sleepy::Server::responseToPacket(Sleepy::Response& res) {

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

void Sleepy::Server::callEvent(Events ev, void* in, void* out) {
    if (eventFuncs.find(ev) == eventFuncs.end()) {
        return;
    }

    void (*func)(void*, void*) = eventFuncs.at(ev);

    func(in, out);
}

std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>::iterator Sleepy::Server::findFromPath(const std::string& path, RequestType rt) {
    std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>& toUse = (rt == RT_GET) ? pathToFunctionGET : pathToFunctionPOST;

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

    return toUse.find(path);
}

std::unordered_map<std::string, std::string> Sleepy::Server::parseParameters(const std::string& path, const std::string predefine) {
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

void Sleepy::Server::abortSleepy(const std::string& why) {
    callEvent(EVT_ABRT, (void*)&why, nullptr);
    std::cerr << why << std::endl;

    std::abort();
}

Sleepy::Server::Server(char* argv[], int argc) {
    std::vector<std::string> args(argv + 1, argv + argc);

    if (args.size() == 1) {
        if (args[0] == "--no-timeout") {
            this->timeout = false;
        } else if (args[0] == "--debug") {
            this->willPrint = true;
        }
    }
}

void Sleepy::Server::printDebug(bool yesno) {
    willPrint = yesno;
}

void Sleepy::Server::allowSessions() {
    auth = true;
}

void Sleepy::Server::when(Events ev, void (*func)(void*, void*)) {
    if (eventFuncs.find(ev) == eventFuncs.end()) {
        eventFuncs.insert({ev, func});
    } else {
        eventFuncs.at(ev) = func;
    }
}

void Sleepy::Server::get(const std::string& path, std::function<Sleepy::Response(Sleepy::Request)> func) {
    bool yesno = true;

    callEvent(EVT_GET_DEFINE, (void*)&path, (void*)&yesno);

    if (!yesno) {
        return;
    }

    if (pathToFunctionGET.find(path) != pathToFunctionGET.end()) {
        pathToFunctionGET.at(path) = func;
        return;
    }

    pathToFunctionGET.insert({path, func});
}

void Sleepy::Server::post(const std::string& path, std::function<Sleepy::Response(Sleepy::Request)> func) {
    bool yesno = true;

    callEvent(EVT_POST_DEFINE, (void*)&path, (void*)&yesno);

    if (!yesno) {
        return;
    }

    if (pathToFunctionPOST.find(path) != pathToFunctionPOST.end()) {
        pathToFunctionPOST.at(path) = func;
        return;
    }

    pathToFunctionPOST.insert({path, func});
}

void Sleepy::Server::verify(const std::string& path, std::function<std::unordered_map<std::string, std::string>(Sleepy::Request)> func) {
    if (path.empty())
        return;

    if (pathToFunctionVERIFY.find(path) == pathToFunctionVERIFY.end()) {
        pathToFunctionVERIFY.insert({path, func});
        return;
    } else {
        pathToFunctionVERIFY.at(path) = func;
    }
}

void Sleepy::Server::localStrategy(std::function<std::optional<std::pair<std::string, std::unordered_map<std::string, std::string>>>(std::unordered_map<std::string, std::string>)> func) {
    funcStrat = func;
}

void Sleepy::Server::deserialize(Sleepy::Request& req) {
    if (!req.get("Cookie")) {
        req.user = std::nullopt;
        return;
    }

    std::string headerStr = *req.get("Cookie");
    std::vector<std::string> headerSplit = splitString(headerStr, " ");

    int pos = headerSplit.size();

    for (int i{0}; i < headerSplit.size(); i++) {
        if (headerSplit[i].substr(0, strlen("SessionId=")) == "SessionId=") {
            pos = i;
            break;
        }
    }

    if (pos == headerSplit.size()) {
        req.user = std::nullopt;
        return;
    }

    std::string SessionId;

    if (headerSplit[pos].ends_with(";")) {
        SessionId = headerSplit[pos].substr(headerSplit[pos].find("=") + 1, headerSplit[pos].find(";") - (headerSplit[pos].find("=") + 1));
    } else {
        SessionId = headerSplit[pos].substr(headerSplit[pos].find("=") + 1);
    }

    std::lock_guard<std::mutex> lock(sessionMutex);

    if (sessions.find(SessionId) != sessions.end()) {
        req.user = sessions.at(SessionId);
        return;
    } else {
        req.user = std::nullopt;
        return;
    }
}

int Sleepy::Server::listen(uint16_t port, AtATime AATenum) {
    callEvent(EVT_LISTEN, nullptr, nullptr);

    if (port == 0) {
        return 1;
    }

    int sock = createSocket(port, (AATenum == AAT_ONE) ? 1 : (AATenum == AAT_LOW) ? 5 : (AATenum == AAT_MED) ? 50 : (AATenum == AAT_HIGH) ? 500 : ((AATenum == AAT_THOU) ? 1000 : 5));

    if (sock == -1) {
        return 1;
    }

    if (auth) {
        std::thread t(expireFunction);
        t.detach();
    }

    while (true) {
        sockaddr_in client_addr;
        socklen_t socklen = sizeof(client_addr);
        int client_fd = accept(sock, (sockaddr*)&client_addr, &socklen);

        timeval tv{};
        tv.tv_sec = 5;
        tv.tv_usec = 0;

        if (timeout) {
            setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
        }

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

        if (!req) {
            callEvent(EVT_INVA, (void*)&req, nullptr);
            continue;
        }

        req->setsockaddr_in(client_addr);

        if (auth) {
            if (pathToFunctionVERIFY.find(req->getPath()) != pathToFunctionVERIFY.end() && req->getType() == RT_POST) {
                std::unordered_map<std::string, std::string> forStrat = pathToFunctionVERIFY.at(req->getPath())(*req);
                auto toInsert = funcStrat(forStrat);

                if (toInsert) {
                    std::lock_guard<std::mutex> lock(sessionMutex);
                    std::lock_guard<std::mutex> l(expireMutex);

                    if (sessionTimestamps.find(toInsert->first) != sessionTimestamps.end() && std::chrono::steady_clock::now() - sessionTimestamps.at(toInsert->first) >= std::chrono::seconds(maxAge)) {
                        sessionTimestamps.erase(toInsert->first);
                        sessions.erase(toInsert->first);
                    }

                    if (sessions.find(toInsert->first) != sessions.end())
                        abortSleepy("Aborting! Strategy gave already existing session ID!");

                    sessions.insert({toInsert->first, toInsert->second});
                    sessionTimestamps.insert({toInsert->first, std::chrono::steady_clock::now()});
                }

                Sleepy::Response toSend;
                toSend.setPhrase("OK");
                toSend.setStatus(200);
                toSend.set("Set-Cookie", "SessionId=" + toInsert->first + "; HttpOnly; Path=/; Max-Age=" + std::to_string(maxAge));

                std::optional<std::string> payload = responseToPacket(toSend);

                if (!payload) {
                    abortSleepy("Something is seriously wrong with responseToPacket! This is not your fault. Report this!!!");
                }

                int status = sendAll(client_fd, payload->data(), payload->size());

                if (status != 0) {
                    abortSleepy("Aborting! Failed to send response to client. NOT YOUR FAULT! (maybe)");
                }

                close(client_fd);
                continue;
            }

            deserialize(*req);
        }

        Sleepy::Request reqVal = *req;
        std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>& toUse = ((reqVal.getType() == RT_GET) ? pathToFunctionGET : pathToFunctionPOST);
        std::unordered_map<std::string, std::function<Sleepy::Response(Sleepy::Request)>>::iterator theOne = findFromPath(reqVal.getPath(), reqVal.getType());

        if (theOne == toUse.end()) {
            res = func404();
        } else {
            res = theOne->second(reqVal);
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

void Sleepy::Server::when404(Sleepy::Response (*func)()) {
    func404 = func;
}

std::optional<std::string> Sleepy::fetchSleepy(const std::string& url) {
    CURL *curl_handle = curl_easy_init();

    MemoryStruct memstr;
    memstr.memory = (char *)malloc(1);
    memstr.size = 0;

    size_t (*callback)(void*, size_t, size_t, void*) = [](void *contents, size_t size, size_t nmemb, void *userp) -> size_t {
        size_t realSize = size * nmemb;
        MemoryStruct *mem = (MemoryStruct *)userp;

        char *ptr = (char *)realloc(mem->memory, mem->size + realSize + 1);

        if (ptr == NULL) {
            return 0;
        }

        mem->memory = ptr;
        memcpy(mem->memory + mem->size, contents, realSize);
        mem->size += realSize;
        mem->memory[mem->size] = '\0';

        return realSize;
    };

    if (curl_handle) {
        curl_easy_setopt(curl_handle, CURLOPT_URL, url.data());
        curl_easy_setopt(curl_handle, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl_handle, CURLOPT_WRITEFUNCTION, callback);
        curl_easy_setopt(curl_handle, CURLOPT_WRITEDATA, (void *)&memstr);
        curl_easy_setopt(curl_handle, CURLOPT_USERAGENT, "libcurl-agent/1.0");

        CURLcode res = curl_easy_perform(curl_handle);

        if (res != CURLE_OK) {
            free(memstr.memory);
            curl_easy_cleanup(curl_handle);
            return std::nullopt;
        }

        curl_easy_cleanup(curl_handle);
    } else {
        free(memstr.memory);
        return std::nullopt;
    }

    std::string toReturn = memstr.memory;
    free(memstr.memory);

    return toReturn;
}
