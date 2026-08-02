#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include <arpa/inet.h>

#include <sys/types.h>
#include <sys/socket.h>

#include <netinet/in.h>
#include <unistd.h>
#include <errno.h>

constexpr const uint16_t serverPort = 23339;
constexpr const int incomingConnections = 3;	// limietd by SOMAXCONN


int main(int argc, char* argv[])
{
	// Create a socket
	const int serverSocket = socket(
		AF_INET,	// IPv4
		SOCK_STREAM,	// TCP
		0);		// protocol number, see /etc/protocols

	// IPv4 Internet domain socket address
	struct sockaddr_in serverAddress{};
	serverAddress.sin_family = AF_INET;
	serverAddress.sin_port = htons(serverPort);
	serverAddress.sin_addr.s_addr = INADDR_ANY;	// accept connections on any IP

	std::cout << "Binding server address to a socket...\n";

	if (const int res = bind(serverSocket, (struct sockaddr*)&serverAddress, sizeof(serverAddress)); res != 0)
	{
		std::cerr << "Server couldn't bind address to a socket: " << std::strerror(errno) << std::endl;
		return -1;
	}

	std::cout << "Makring the socket as ready to accept incoming connections...\n";

	if (const int res = listen(serverSocket, incomingConnections); res != 0)
	{
		std::cerr << "Server couldn't start accepting incoming connections: " << std::strerror(errno) << std::endl;
		return -1;
	}

	// From now the server is ready to accept incoming connections.
	// When a client wants to connect, a three-way handshake is done between them and this server.
	// It's done on the Transport Layer, by a kernel -- no need in accept() in user-space.
	// After the connection is established, it goes into a queue of pending connections.
	// The client can now send packets to this connection and even receive ACKs.
	// Every connection has its own buffers -- a queue of incoming packets. All packets go there

	while (true) try
	{
		std::cout << "Server is ready to accept incoming connections. Press any key to accept.\n";
		std::getchar();
		std::cout << "Waiting for a client to connect..\n";

		// accept() extracts the first connection from the queue of pending connections.
		// A new socket is created with the same socket type protocol and address family.
		// A new file descriptor is allocated for that socket and returned to the client.
		// If there are no pending connections, accept() will block (common case) or fail (if the socket is created with O_NONBLOCK).
		const int clientSocket = accept(
			serverSocket,	// the socket from socket()+bind()+listen()
			nullptr,	// sockaddr, where the address of the connecting socket shall be returned
			nullptr);	// socklen_t, the length of the stored address
		if (clientSocket < 0)
		{
			std::cerr << "Server couldn't accept the incoming connection: " << std::strerror(errno) << std::endl;
			return -1;
		}

		std::cout << "Client connected!\n";

		char buffer[1024] = {0};

		// If there are no incoming messages, recv() will block (common case) or fail (if the socket is created with O_NONBLOCK).
		const auto receivedBytes = recv(
			clientSocket,	// the new client socket
			buffer,		// buffer
			sizeof(buffer),	// buffer size
			0);		// flags

		std::cout << "Message from client: " << buffer << std::endl;
	}
	catch (...)
	{}

	std::cout << "Server is stopping listening...\n";

	if (const int res = close(serverSocket); res != 0)
	{
		std::cerr << "Server couldn't gracefully close the listening port: " << std::strerror(errno) << std::endl;
		return -1;
	}

	std::cout << "Server stopped listening. Bye!\n";
	return 0;
}
