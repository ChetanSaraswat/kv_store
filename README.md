# Multithreaded TCP Client-Server Demo in C++

This demo shows how **POSIX TCP sockets** and **C++ threads** work together to handle multiple clients concurrently, sharing state safely using a **mutex**.

## Overview

- `server.cpp`: Accepts multiple TCP clients, spawns **one `std::thread` per client**, keeps a shared map of connected clients, and broadcasts messages to all.
- `client.cpp`: Connects to the server, sends its name, periodically sends demo messages, and prints everything it receives.
- `Makefile`: Builds both server and client.

The code uses standard POSIX calls:

- `socket`, `bind`, `listen`, `accept`
- `connect`, `recv`, `send`

and C++ threading primitives:

- `std::thread`
- `std::mutex`

## How the Server Works

### Threads and Sockets

1. The server creates a listening socket with:
   - `socket(AF_INET, SOCK_STREAM, 0)`
   - `bind(...)` to a port (default: `5000`)
   - `listen(...)` to start accepting connections.
2. For each new client:
   - `accept(...)` returns a **new socket descriptor**.
   - The server spawns a **new `std::thread`** running `handleClient(int clientSocket)`.
   - Each client thread blocks on `recv(...)` for that specific client’s messages.

Because each client connection has its **own socket descriptor**, threads can block independently and process data concurrently.

### Shared State and Mutex

The server keeps a shared data structure:

- `std::map<int, std::string> clients;`  
  mapping `clientSocket -> clientName`.

Access to this map is protected by:

- `std::mutex clientsMutex;`

Whenever a thread:

- Adds a client (`clients[clientSocket] = clientName`),
- Removes a client (`clients.erase(clientSocket)`),
- Iterates over all clients to broadcast a message,

it first acquires `clientsMutex` using `std::lock_guard<std::mutex>`.  
This ensures **only one thread** can modify or iterate the map at a time, preventing data races and undefined behavior.

### Broadcasting Messages

When a client sends a message:

1. Its handler thread logs:
   - Which **thread** (`std::this_thread::get_id()`)
   - Which **client name**
   - The **message** content.
2. It calls `broadcastMessage(from, msg)`:
   - Acquires `clientsMutex`.
   - Iterates over all `clients`.
   - Sends the formatted string `"from: msg"` via `send(...)` to each client socket.

So you can see **multiple threads** writing to multiple sockets concurrently, but **coordinated** via the mutex when accessing the shared client list.

## How the Client Works

The client:

1. Connects to the server using:
   - `socket(...)`
   - `connect(...)` to `127.0.0.1:5000` by default.
2. Sends its **name** immediately after connecting.
3. Starts a **receiver thread**:
   - A `std::thread` that loops on `recv(...)` and prints any incoming broadcast from the server.
4. In the main thread, sends **5 demo messages**, one per second.
5. Sends `"quit"` to let the server know it’s done, then closes the socket.

This makes the client **non-interactive**, so it’s easy to run multiple instances automatically.

## Build Instructions

From the project root:

```bash
make
```

This produces:

- `./server`
- `./client`

## Run Instructions

### 1. Start the Server

In one terminal:

```bash
./server
```

You should see:

```text
[Server] Listening on port 5000 ...
```

You can also specify a port:

```bash
./server 6000
```

### 2. Start Multiple Clients

In other terminals, run clients with different names:

```bash
./client Alice
./client Bob
```

Or, specifying host and port explicitly:

```bash
./client Alice 127.0.0.1 5000
./client Bob 127.0.0.1 5000
```

Each client will:

- Send its name to the server.
- Send several messages (`"message 1 from Alice"`, etc.).
- Receive and print broadcasts from all clients.

Example output on the server side (your thread IDs will differ):

```text
[Server] Listening on port 5000 ...
[Server] Accepted connection from 127.0.0.1:50512 on socket 4
[Thread 140023] Client "Alice" connected on socket 4
[Server] Accepted connection from 127.0.0.1:50514 on socket 5
[Thread 140024] Client "Bob" connected on socket 5
[Thread 140023] Alice: message 1 from Alice
[Thread 140024] Bob: message 1 from Bob
...
```

Example client-side output:

```text
[Client] Connected to 127.0.0.1:5000 as "Alice"
[Client] Sent: message 1 from Alice
[Client] Received: Alice: message 1 from Alice
[Client] Received: Bob: message 1 from Bob
...
```

### 3. Stopping the Server

- Press `Ctrl+C` in the server terminal.
- The server installs a **signal handler** for `SIGINT` and will shut down gracefully.

## Key Concepts Demonstrated

- **One-thread-per-client** using `std::thread`.
- **Blocking I/O per socket** with `recv`/`send`.
- **Shared state (`std::map` of clients)** across threads.
- **Mutex-protected access** with `std::mutex` and `std::lock_guard`.
- **Broadcasting to all clients** from multiple concurrent threads.

This is intentionally written in a **production-style** manner (error checking, clear logging, clean shutdown) while keeping the code easy to read and extend.

