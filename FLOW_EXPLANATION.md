# 🔄 Complete Flow Explanation: Multithreaded TCP Client-Server System

## 📋 Table of Contents
1. [System Architecture Overview](#system-architecture-overview)
2. [Server Startup Flow](#server-startup-flow)
3. [Client Connection Flow](#client-connection-flow)
4. [Message Handling Flow](#message-handling-flow)
5. [Thread Lifecycle](#thread-lifecycle)
6. [Mutex Protection Flow](#mutex-protection-flow)
7. [Shutdown Flow](#shutdown-flow)
8. [Complete Example Timeline](#complete-example-timeline)

---

## 🏗️ System Architecture Overview

```
┌─────────────────────────────────────────────────────────────┐
│                    SERVER PROCESS                            │
│                                                               │
│  Main Thread (accept loop)                                   │
│    │                                                          │
│    ├─► socket() → bind() → listen()                          │
│    │                                                          │
│    └─► while(running) {                                      │
│          accept() → spawn std::thread                        │
│        }                                                      │
│                                                               │
│  ┌──────────────────────────────────────────────────────┐  │
│  │  Shared State (Protected by std::mutex)             │  │
│  │  ┌──────────────────────────────────────────────┐    │  │
│  │  │ std::map<int, std::string> clients           │    │  │
│  │  │ { socket_fd → "client_name" }                │    │  │
│  │  └──────────────────────────────────────────────┘    │  │
│  └──────────────────────────────────────────────────────┘  │
│                                                               │
│  Client Handler Threads (one per client)                     │
│    ├─► Thread 1: handleClient(socket_1)                      │
│    ├─► Thread 2: handleClient(socket_2)                      │
│    └─► Thread N: handleClient(socket_N)                      │
│                                                               │
└─────────────────────────────────────────────────────────────┘
         ▲                    ▲                    ▲
         │                    │                    │
         │ TCP                │ TCP                │ TCP
         │                    │                    │
    ┌────┴────┐          ┌────┴────┐          ┌────┴────┐
    │ Client 1│          │ Client 2│          │ Client N│
    │ "Alice" │          │  "Bob"  │          │  "..."  │
    └─────────┘          └─────────┘          └─────────┘
```

---

## 🚀 Server Startup Flow

### Step-by-Step:

1. **Program Entry** (`main()`)
   ```
   main() starts
   ├─► Parse command line: port (default: 5000)
   ├─► Register signal handler: signal(SIGINT, signalHandler)
   └─► Continue to socket setup
   ```

2. **Socket Creation**
   ```
   socket(AF_INET, SOCK_STREAM, 0)
   ├─► Creates TCP socket file descriptor
   ├─► Returns serverSocket (e.g., fd = 3)
   └─► If fails → exit with error
   ```

3. **Socket Configuration**
   ```
   setsockopt(serverSocket, SO_REUSEADDR, ...)
   ├─► Allows reusing port immediately after server restart
   └─► Prevents "Address already in use" errors
   ```

4. **Bind to Address**
   ```
   bind(serverSocket, {INADDR_ANY, port})
   ├─► Binds socket to 0.0.0.0:5000 (all interfaces)
   ├─► Server now "owns" port 5000
   └─► If fails → close socket and exit
   ```

5. **Start Listening**
   ```
   listen(serverSocket, BACKLOG=10)
   ├─► Puts socket in passive listening mode
   ├─► Queue up to 10 pending connections
   └─► Server is now ready to accept clients
   ```

6. **Accept Loop Begins**
   ```
   while(running) {
       accept(serverSocket, ...)  // BLOCKS here waiting for client
   }
   ```

**At this point:**
- Server is listening on port 5000
- Main thread is blocked in `accept()` waiting for connections
- No client handler threads exist yet
- `clients` map is empty

---

## 🔌 Client Connection Flow

### When Client Connects:

#### **Client Side (client.cpp):**

1. **Client Startup**
   ```
   main() starts
   ├─► Parse: name (e.g., "Alice"), host, port
   └─► Create socket: socket(AF_INET, SOCK_STREAM, 0)
   ```

2. **Connect to Server**
   ```
   connect(sock, {127.0.0.1, 5000})
   ├─► Initiates TCP 3-way handshake
   ├─► Blocks until connection established
   └─► On success: socket is connected
   ```

3. **Send Client Name**
   ```
   send(sock, "Alice", ...)
   ├─► First message sent immediately after connect
   └─► Server expects this as client identification
   ```

4. **Start Receiver Thread**
   ```
   std::thread receiver(receiverLoop, sock)
   ├─► Spawns background thread
   ├─► Thread continuously calls recv() to read server messages
   └─► Main thread continues to send messages
   ```

5. **Send Demo Messages**
   ```
   Loop 5 times:
   ├─► send(sock, "message 1 from Alice\n")
   ├─► sleep(1 second)
   ├─► send(sock, "message 2 from Alice\n")
   └─► ... (5 messages total)
   ```

6. **Send Quit & Close**
   ```
   send(sock, "quit\n")
   ├─► shutdown(sock, SHUT_RDWR)
   ├─► close(sock)
   └─► receiver thread detects disconnect and exits
   ```

#### **Server Side (server.cpp):**

1. **Accept Unblocks**
   ```
   accept(serverSocket, ...) returns
   ├─► Returns new clientSocket (e.g., fd = 4)
   ├─► Logs: "Accepted connection from 127.0.0.1:xxxxx"
   └─► Main thread continues immediately
   ```

2. **Spawn Handler Thread**
   ```
   std::thread t(handleClient, clientSocket)
   ├─► Creates new thread
   ├─► Thread starts executing handleClient(4)
   └─► t.detach() → thread runs independently
   ```

3. **Main Thread Returns to Accept**
   ```
   Main thread immediately loops back to accept()
   ├─► Can accept next client while Thread 1 handles first client
   └─► This enables concurrent client handling
   ```

---

## 📨 Message Handling Flow

### When Client Sends a Message:

#### **Step 1: Client Sends**
```
Client Thread (main):
  send(sock, "message 1 from Alice\n")
  └─► Data written to TCP send buffer
      └─► Network stack sends to server
```

#### **Step 2: Server Receives**
```
Server Thread (handleClient):
  recv(clientSocket, buffer, ...)  // BLOCKS until data arrives
  ├─► Receives: "message 1 from Alice\n"
  ├─► Parses message (trims newlines)
  └─► Logs: "[Thread 0x7f8b...] Alice: message 1 from Alice"
```

#### **Step 3: Broadcast to All Clients**
```
broadcastMessage("Alice", "message 1 from Alice")
  ├─► LOCK mutex (clientsMutex.lock())
  │   └─► Only ONE thread can access clients map at a time
  │
  ├─► Iterate through clients map:
  │   ├─► For each (socket, name) pair:
  │   │   ├─► Skip if socket == excludeSocket (sender)
  │   │   └─► send(socket, "Alice: message 1 from Alice")
  │   │       └─► Each client receives the broadcast
  │   │
  └─► UNLOCK mutex (automatic when lock_guard destructs)
```

#### **Step 4: Clients Receive Broadcast**
```
Client Receiver Thread (receiverLoop):
  recv(sock, buffer, ...)  // BLOCKS waiting for data
  ├─► Receives: "Alice: message 1 from Alice"
  └─► Prints: "[Client] Received: Alice: message 1 from Alice"
```

### **Visual Flow Diagram:**

```
Client 1 (Alice)              Server Thread 1              Server Thread 2              Client 2 (Bob)
     │                              │                              │                            │
     │─── "message 1" ────────────►│                              │                            │
     │                              │                              │                            │
     │                              │─── recv() receives ──────────┐                            │
     │                              │                              │                            │
     │                              │─── LOCK mutex ───────────────┼───────────────────────────┐
     │                              │                              │                            │
     │                              │─── broadcastMessage() ───────┼───────────────────────────┤
     │                              │                              │                            │
     │                              │─── send() to Client 2 ───────┼───────────────────────────►│
     │                              │                              │                            │
     │                              │─── UNLOCK mutex ─────────────┼───────────────────────────┘
     │                              │                              │                            │
     │                              │                              │                            │
     │◄── "Alice: message 1" ───────│                              │◄── "Alice: message 1" ──────│
     │                              │                              │                            │
```

---

## 🧵 Thread Lifecycle

### **Main Server Thread:**
```
Start
  │
  ├─► socket() → bind() → listen()
  │
  └─► while(running) {
        │
        ├─► accept() [BLOCKS here]
        │   │
        │   └─► Client connects → accept() returns
        │       │
        │       ├─► std::thread t(handleClient, socket)
        │       │   └─► t.detach() → thread runs independently
        │       │
        │       └─► Loop back to accept() [immediately]
        │
        └─► (repeat)
      }
  │
  └─► SIGINT received → running = false
      │
      └─► close(serverSocket) → exit
```

### **Client Handler Thread (handleClient):**
```
Thread Created (handleClient starts)
  │
  ├─► Log: "Handling new client on socket X"
  │
  ├─► recv() [BLOCKS] waiting for client name
  │   └─► Receives: "Alice"
  │
  ├─► LOCK mutex
  │   └─► clients[socket] = "Alice"
  └─► UNLOCK mutex
  │
  ├─► Log: "Client 'Alice' connected"
  │
  ├─► broadcastMessage("Server", "Alice has joined")
  │
  └─► while(running) {
        │
        ├─► recv() [BLOCKS] waiting for message
        │   │
        │   ├─► Receives message
        │   │   └─► Log: "[Thread ID] Alice: message"
        │   │
        │   ├─► If message == "quit" → break
        │   │
        │   └─► broadcastMessage("Alice", message)
        │       └─► LOCK mutex → send to all clients → UNLOCK
        │
        └─► (repeat until quit/disconnect)
      }
  │
  ├─► LOCK mutex
  │   └─► clients.erase(socket)
  └─► UNLOCK mutex
  │
  ├─► broadcastMessage("Server", "Alice has left")
  │
  ├─► close(socket)
  │
  └─► Thread exits
```

### **Client Receiver Thread (receiverLoop):**
```
Thread Created (receiverLoop starts)
  │
  └─► while(true) {
        │
        ├─► recv() [BLOCKS] waiting for server message
        │   │
        │   ├─► Receives broadcast message
        │   │   └─► Print: "[Client] Received: ..."
        │   │
        │   └─► If recv() <= 0 (disconnect)
        │       └─► break → exit thread
        │
        └─► (repeat)
      }
  │
  └─► Thread exits
```

---

## 🔒 Mutex Protection Flow

### **Why Mutex is Needed:**

The `clients` map is **shared** across all handler threads:
- Thread 1 might be adding a client
- Thread 2 might be broadcasting (iterating the map)
- Thread 3 might be removing a client

**Without mutex:** Race conditions → crashes, data corruption

**With mutex:** Only one thread accesses the map at a time

### **Mutex Usage Points:**

1. **Adding Client** (line 68-70 in server.cpp)
   ```
   {
       std::lock_guard<std::mutex> lock(clientsMutex);
       clients[clientSocket] = clientName;  // SAFE: mutex locked
   }  // mutex automatically unlocked here
   ```

2. **Broadcasting** (line 31-44 in server.cpp)
   ```
   void broadcastMessage(...) {
       std::lock_guard<std::mutex> lock(clientsMutex);  // LOCK
       
       for (const auto &entry : clients) {  // SAFE: iterating protected map
           send(entry.first, ...);
       }
   }  // UNLOCK (automatic)
   ```

3. **Removing Client** (line 118-120 in server.cpp)
   ```
   {
       std::lock_guard<std::mutex> lock(clientsMutex);
       clients.erase(clientSocket);  // SAFE: mutex locked
   }  // mutex automatically unlocked
   ```

### **Mutex Flow Example:**

```
Time    Thread 1                    Thread 2                    Mutex State
─────────────────────────────────────────────────────────────────────────────
T1      LOCK mutex                   (waiting)                  LOCKED by T1
T2      clients[socket1] = "Alice"   (waiting)                  LOCKED by T1
T3      UNLOCK mutex                  (waiting)                  UNLOCKED
T4      (doing other work)            LOCK mutex                 LOCKED by T2
T5      (doing other work)            iterate clients map        LOCKED by T2
T6      (doing other work)            send() to all clients      LOCKED by T2
T7      (doing other work)            UNLOCK mutex               UNLOCKED
T8      LOCK mutex                    (doing other work)         LOCKED by T1
T9      clients.erase(socket1)        (doing other work)         LOCKED by T1
T10     UNLOCK mutex                  (doing other work)         UNLOCKED
```

---

## 🛑 Shutdown Flow

### **Graceful Shutdown (SIGINT / Ctrl+C):**

1. **Signal Received**
   ```
   User presses Ctrl+C
   └─► SIGINT signal sent to server process
       └─► signalHandler() called
           └─► running = false
   ```

2. **Main Loop Exits**
   ```
   while(running) {  // running is now false
       accept()  // May be interrupted
   }
   └─► Loop exits
   ```

3. **Handler Threads Continue**
   ```
   Each handleClient thread:
   ├─► Still in recv() loop
   ├─► Checks: while(running) → false
   └─► Exits loop when current recv() completes or client disconnects
   ```

4. **Cleanup**
   ```
   close(serverSocket)
   └─► No new connections accepted
   └─► Existing connections continue until clients disconnect
   ```

### **Client Disconnect Flow:**

1. **Client Sends "quit"**
   ```
   Client: send("quit\n")
   └─► Server recv() receives "quit"
       └─► handleClient() breaks from loop
   ```

2. **Client Closes Socket**
   ```
   Client: shutdown(sock, SHUT_RDWR)
   └─► Server recv() returns 0 (EOF)
       └─► handleClient() detects disconnect
   ```

3. **Server Cleanup**
   ```
   handleClient():
   ├─► LOCK mutex
   │   └─► clients.erase(socket)
   └─► UNLOCK mutex
   │
   ├─► broadcastMessage("Server", "Alice has left")
   │
   └─► close(socket)
       └─► Thread exits
   ```

---

## ⏱️ Complete Example Timeline

### **Scenario: Two Clients Connect Simultaneously**

```
Time    Main Thread          Thread 1 (Alice)        Thread 2 (Bob)          Mutex
─────────────────────────────────────────────────────────────────────────────────────
T0      listen() on 5000
T1      accept() [BLOCKS]
─────────────────────────────────────────────────────────────────────────────────────
T2      (Alice connects)
T3      accept() returns     handleClient(4) starts
        socket=4
T4      detach Thread 1
T5      accept() [BLOCKS]    recv() [BLOCKS]         (doesn't exist yet)
                            waiting for name
─────────────────────────────────────────────────────────────────────────────────────
T6      (Bob connects)
T7      accept() returns     recv() receives          handleClient(5) starts
        socket=5             "Alice"                  recv() [BLOCKS]
T8      detach Thread 2      LOCK mutex               waiting for name
T9      accept() [BLOCKS]    clients[4]="Alice"
T10                            UNLOCK mutex
T11                            Log: "Alice connected"
T12                            broadcastMessage()     recv() receives "Bob"
T13                            LOCK mutex              LOCK mutex [WAITS]
T14                            send to all clients     [WAITING...]
T15                            UNLOCK mutex            clients[5]="Bob"
T16                                                  UNLOCK mutex
T17                                                  Log: "Bob connected"
─────────────────────────────────────────────────────────────────────────────────────
T18                            recv() [BLOCKS]        recv() [BLOCKS]
                            waiting for msg          waiting for msg
─────────────────────────────────────────────────────────────────────────────────────
T19    (Alice sends msg 1)
T20                            recv() returns         (still blocking)
                            "message 1"
T21                            Log: "Alice: msg 1"
T22                            broadcastMessage()
T23                            LOCK mutex              (still blocking)
T24                            send to socket 4        (still blocking)
T25                            send to socket 5 ──────► recv() returns
                                                       "Alice: msg 1"
T26                            UNLOCK mutex            Print: "Received..."
T27                            recv() [BLOCKS]         recv() [BLOCKS]
─────────────────────────────────────────────────────────────────────────────────────
T28    (Bob sends msg 1)
T29                            (still blocking)        recv() returns
                                                       "message 1"
T30                                                  Log: "Bob: msg 1"
T31                                                  broadcastMessage()
T32                                                  LOCK mutex
T33                                                  send to socket 4 ──► recv() returns
                                                                        "Bob: msg 1"
T34                                                  send to socket 5
T35                                                  UNLOCK mutex
T36                                                  recv() [BLOCKS]
─────────────────────────────────────────────────────────────────────────────────────
T37    (Alice sends "quit")
T38                            recv() returns "quit"
T39                            break from loop
T40                            LOCK mutex
T41                            clients.erase(4)
T42                            UNLOCK mutex
T43                            broadcastMessage()
T44                            LOCK mutex              (still blocking)
T45                            send to socket 5 ──────► recv() returns
                                                       "Alice has left"
T46                            UNLOCK mutex            Print: "Received..."
T47                            close(4)                recv() [BLOCKS]
T48                            Thread 1 exits
─────────────────────────────────────────────────────────────────────────────────────
T49    (Bob sends "quit")
T50                            (doesn't exist)         recv() returns "quit"
T51                                                  break from loop
T52                                                  LOCK mutex
T53                                                  clients.erase(5)
T54                                                  UNLOCK mutex
T55                                                  broadcastMessage()
T56                                                  LOCK mutex
T57                                                  (no other clients)
T58                                                  UNLOCK mutex
T59                                                  close(5)
T60                                                  Thread 2 exits
─────────────────────────────────────────────────────────────────────────────────────
T61    accept() [BLOCKS]
        (waiting for next client)
```

---

## 🎯 Key Takeaways

1. **One Thread Per Client**: Each client gets its own `std::thread` running `handleClient()`
2. **Non-Blocking Accept Loop**: Main thread immediately returns to `accept()` after spawning handler thread
3. **Shared State Protection**: `std::mutex` ensures only one thread modifies `clients` map at a time
4. **Broadcast Mechanism**: Messages are sent to all connected clients via the shared map
5. **Thread Independence**: Handler threads run independently and can process messages concurrently
6. **Graceful Cleanup**: Threads clean up their own sockets and remove themselves from shared map

---

## 🔍 Debugging Tips

- **Thread IDs**: Each log shows `[Thread 0x...]` - this is the unique thread ID
- **Socket FDs**: Each client has a unique socket file descriptor (4, 5, 6, ...)
- **Mutex Contention**: If you see delays, threads might be waiting for mutex
- **Blocking Calls**: `accept()`, `recv()`, `send()` can block - this is normal
- **Concurrent Execution**: Multiple threads can be in `recv()` simultaneously (different sockets)

---

This system demonstrates **true multithreading**: multiple clients are handled concurrently, with proper synchronization via mutexes, and each thread operates independently on its own socket connection.
