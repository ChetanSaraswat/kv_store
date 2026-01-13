// Simple TCP client that connects to the server, sends its name, then
// periodically sends messages and prints anything it receives.
// Designed to run non-interactively for demo purposes.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

namespace {

constexpr int DEFAULT_PORT = 5000;
constexpr const char* DEFAULT_HOST = "127.0.0.1";
constexpr std::size_t BUFFER_SIZE = 1024;

void receiverLoop(int sock) {
    char buffer[BUFFER_SIZE];
    while (true) {
        std::memset(buffer, 0, sizeof(buffer));
        ssize_t received = ::recv(sock, buffer, sizeof(buffer) - 1, 0);
        if (received <= 0) {
            if (received == 0) {
                std::cout << "[Client] Server closed connection." << std::endl;
            } else {
                std::cerr << "[Client] recv() error: " << std::strerror(errno)
                          << std::endl;
            }
            break;
        }
        std::string msg(buffer, buffer + received);
        std::cout << "[Client] Received: " << msg << std::endl;
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    std::string name = "Client";
    if (argc >= 2) {
        name = argv[1];
    }

    std::string host = DEFAULT_HOST;
    int port = DEFAULT_PORT;
    if (argc >= 3) {
        host = argv[2];
    }
    if (argc >= 4) {
        port = std::stoi(argv[3]);
    }

    int sock = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        std::cerr << "[Client] Failed to create socket: " << std::strerror(errno)
                  << std::endl;
        return 1;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &serverAddr.sin_addr) <= 0) {
        std::cerr << "[Client] Invalid address: " << host << std::endl;
        ::close(sock);
        return 1;
    }

    if (connect(sock, reinterpret_cast<sockaddr*>(&serverAddr),
                sizeof(serverAddr)) < 0) {
        std::cerr << "[Client] connect() failed: " << std::strerror(errno)
                  << std::endl;
        ::close(sock);
        return 1;
    }

    std::cout << "[Client] Connected to " << host << ":" << port << " as \""
              << name << "\"" << std::endl;

    // Send our name first
    if (::send(sock, name.c_str(), name.size(), 0) < 0) {
        std::cerr << "[Client] Failed to send name: " << std::strerror(errno)
                  << std::endl;
        ::close(sock);
        return 1;
    }

    // Start a receiver thread to print anything that arrives
    std::thread receiver(receiverLoop, sock);

    // Periodically send a few demo messages, then quit.
    for (int i = 1; i <= 5; ++i) {
        std::string msg = "message " + std::to_string(i) + " from " + name + "\n";
        ssize_t sent = ::send(sock, msg.c_str(), msg.size(), 0);
        if (sent < 0) {
            std::cerr << "[Client] Failed to send message: "
                      << std::strerror(errno) << std::endl;
            break;
        }
        std::cout << "[Client] Sent: " << msg;
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    // Tell server we're done
    std::string quitMsg = "quit\n";
    ::send(sock, quitMsg.c_str(), quitMsg.size(), 0);

    ::shutdown(sock, SHUT_RDWR);
    ::close(sock);

    if (receiver.joinable()) {
        receiver.join();
    }

    std::cout << "[Client] Exiting." << std::endl;
    return 0;
}

