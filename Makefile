CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -pthread

SERVER := server
CLIENT := client

all: $(SERVER) $(CLIENT)

$(SERVER): server.cpp
	$(CXX) $(CXXFLAGS) -o $(SERVER) server.cpp

$(CLIENT): client.cpp
	$(CXX) $(CXXFLAGS) -o $(CLIENT) client.cpp

.PHONY: clean
clean:
	rm -f $(SERVER) $(CLIENT)

