// Multithreaded TCP server using POSIX sockets and std::thread/std::mutex
// Tested on Linux/macOS style systems.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <csignal>
#include <cstring>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace {

constexpr int DEFAULT_PORT = 5000;
constexpr int BACKLOG = 10;
constexpr std::size_t BUFFER_SIZE = 1024;

// Shared state across all client handler threads
std::map<int, std::string> clients;  // clientSocket -> clientName
std::mutex clientsMutex;

bool running = true;

void broadcastMessage(const std::string &from, const std::string &msg,
                      int excludeSocket = -1) {
    std::lock_guard<std::mutex> lock(clientsMutex);

    std::string full = from.empty() ? msg : (from + ": " + msg);

    for (const auto &entry : clients) {
        int sock = entry.first;
        if (sock == excludeSocket) continue;

        ssize_t sent = ::send(sock, full.c_str(), full.size(), 0);
        if (sent < 0) {
            std::cerr << "[Server] Failed to send to client socket " << sock
                      << ": " << std::strerror(errno) << std::endl;
        }
    }
}

void handleClient(int clientSocket) {
    auto threadId = std::this_thread::get_id();
    std::cout << "[Thread " << threadId << "] Handling new client on socket "
              << clientSocket << std::endl;

    char buffer[BUFFER_SIZE];
    std::memset(buffer, 0, sizeof(buffer));

    // First message from client is its name
    ssize_t received = ::recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
    if (received <= 0) {
        std::cerr << "[Thread " << threadId
                  << "] Failed to read client name or client disconnected early"
                  << std::endl;
        ::close(clientSocket);
        return;
    }

    std::string clientName(buffer, buffer + received);

    {
        std::lock_guard<std::mutex> lock(clientsMutex);
        clients[clientSocket] = clientName;
    }

    std::cout << "[Thread " << threadId << "] Client \"" << clientName
              << "\" connected on socket " << clientSocket << std::endl;

    broadcastMessage("Server", clientName + " has joined the chat", clientSocket);

    while (running) {
        std::memset(buffer, 0, sizeof(buffer));
        received = ::recv(clientSocket, buffer, sizeof(buffer) - 1, 0);

        if (received <= 0) {
            if (received == 0) {
                std::cout << "[Thread " << threadId << "] Client \"" << clientName
                          << "\" disconnected (socket " << clientSocket << ")"
                          << std::endl;
            } else {
                std::cerr << "[Thread " << threadId
                          << "] recv() error for client \"" << clientName
                          << "\": " << std::strerror(errno) << std::endl;
            }
            break;
        }

        std::string message(buffer, buffer + received);

        // Trim newlines for nicer logging
        while (!message.empty() &&
               (message.back() == '\n' || message.back() == '\r')) {
            message.pop_back();
        }

        std::cout << "[Thread " << threadId << "] " << clientName << ": "
                  << message << std::endl;

        // Optional: allow client to signal exit
        if (message == "quit" || message == "exit") {
            std::cout << "[Thread " << threadId << "] Client \"" << clientName
                      << "\" requested to quit." << std::endl;
            break;
        }

        // Broadcast message to all connected clients (including sender)
        broadcastMessage(clientName, message);
    }

    // Remove from shared map
    {
        std::lock_guard<std::mutex> lock(clientsMutex);
        clients.erase(clientSocket);
    }
    broadcastMessage("Server", clientName + " has left the chat", clientSocket);

    ::close(clientSocket);
    std::cout << "[Thread " << threadId << "] Closed connection for \""
              << clientName << "\" (socket " << clientSocket << ")" << std::endl;
}

void signalHandler(int signum) {
    std::cout << "\n[Server] Caught signal " << signum
              << ", shutting down gracefully..." << std::endl;
    running = false;
}

}  // namespace

int main(int argc, char *argv[]) {
    int port = DEFAULT_PORT;
    if (argc >= 2) {
        port = std::stoi(argv[1]);
    }

    std::signal(SIGINT, signalHandler);

    int serverSocket = ::socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        std::cerr << "[Server] Failed to create socket: " << std::strerror(errno)
                  << std::endl;
        return 1;
    }

    int opt = 1;
    if (setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) <
        0) {
        std::cerr << "[Server] Failed to set SO_REUSEADDR: "
                  << std::strerror(errno) << std::endl;
        // not fatal
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port);

    if (bind(serverSocket, reinterpret_cast<sockaddr *>(&serverAddr),
             sizeof(serverAddr)) < 0) {
        std::cerr << "[Server] bind() failed: " << std::strerror(errno)
                  << std::endl;
        ::close(serverSocket);
        return 1;
    }

    if (listen(serverSocket, BACKLOG) < 0) {
        std::cerr << "[Server] listen() failed: " << std::strerror(errno)
                  << std::endl;
        ::close(serverSocket);
        return 1;
    }

    std::cout << "[Server] Listening on port " << port << " ..." << std::endl;

    while (running) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        int clientSocket =
            ::accept(serverSocket, reinterpret_cast<sockaddr *>(&clientAddr),
                     &clientLen);
        if (clientSocket < 0) {
            if (errno == EINTR && !running) {
                // Interrupted by signal while shutting down
                break;
            }
            std::cerr << "[Server] accept() failed: " << std::strerror(errno)
                      << std::endl;
            continue;
        }

        char clientIp[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIp, sizeof(clientIp));
        std::cout << "[Server] Accepted connection from " << clientIp << ":"
                  << ntohs(clientAddr.sin_port) << " on socket " << clientSocket
                  << std::endl;

        // Spawn a thread to handle this client
        std::thread t(handleClient, clientSocket);
        t.detach();  // Let it run independently
    }

    ::close(serverSocket);
    std::cout << "[Server] Shutdown complete." << std::endl;
    return 0;
}

