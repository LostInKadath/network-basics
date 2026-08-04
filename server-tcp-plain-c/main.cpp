#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <set>
#include <utility>

#include <arpa/inet.h>

#include <sys/types.h>
#include <sys/socket.h>

#include <netinet/in.h>
#include <unistd.h>
#include <errno.h>


struct Descriptor
{
	static const int InvalidValue = -1;

	Descriptor(int value)
		: m_value(value)
	{}

	Descriptor(const Descriptor&) = delete;

	Descriptor(Descriptor&& other)
		: m_value{ std::exchange(other.m_value, InvalidValue) }
	{}

	Descriptor& operator=(const Descriptor&) = delete;

	Descriptor& operator=(Descriptor&& other)
	{
		m_value = std::exchange(other.m_value, InvalidValue);
		return *this;
	}

	~Descriptor()
	{
		if (m_value < 0)
			return;
		if (const auto res = close(m_value); res != 0)
			std::cerr << "Error while closing descriptor " << m_value << ": " << std::strerror(errno) << '\n';
		else
			std::cout << "Descriptor " << m_value << " closed.\n";
	}

	int operator*() const { return m_value; }

	bool operator<(const Descriptor& other) const { return m_value < other.m_value; }

private:
	int m_value{ InvalidValue };
};


constexpr const uint16_t serverPort = 23339;
constexpr const int incomingConnections = 3;	// May be adjusted by the kernel

int main(int argc, char* argv[])
{
	// Create a socket
	const auto serverSocket = Descriptor{ socket(
		AF_INET,	// IPv4
		SOCK_STREAM,	// TCP
		0)};		// protocol number, see /etc/protocols

	if (*serverSocket == -1)
	{
		std::cerr << "Couldn't initialize socket: " << std::strerror(errno) << '\n';
		return -1;
	}

	// IPv4 Internet domain socket address
	struct sockaddr_in serverAddress{};
	serverAddress.sin_family = AF_INET;
	serverAddress.sin_port = htons(serverPort);
	serverAddress.sin_addr.s_addr = INADDR_ANY;	// accept connections on any IP

	std::cout << "Binding server address to a socket " << *serverSocket << "...\n";

	// Typically one needs to set SO_REUSEADDR, because Linux doesn't release the socket instantly.
	if (const int res = bind(*serverSocket, reinterpret_cast<sockaddr*>(&serverAddress), sizeof(serverAddress)); res != 0)
	{
		std::cerr << "Server couldn't bind address to a socket: " << std::strerror(errno) << std::endl;
		return -1;
	}

	std::cout << "Marking the socket " << *serverSocket << " as ready to accept incoming connections...\n";

	if (const int res = listen(*serverSocket, incomingConnections); res != 0)
	{
		std::cerr << "Server couldn't start accepting incoming connections: " << std::strerror(errno) << std::endl;
		return -1;
	}

	std::set<Descriptor> clientConnections;

	// From now the server is ready to accept incoming connections.
	// When a client wants to connect, a three-way handshake is done between them and this server.
	// It's done on the Transport Layer, by a kernel -- no need in accept() in user-space.
	// After the connection is established, it goes into a queue of pending connections.
	// The client can send application data and even receive ACKs immediately after the handshake completes.
	// Every connection has its own buffers -- a queue of incoming packets. The kernel queues received bytes until the application calls accept() and later recv().
	while (true) try
	{
		// Hang there for educational purposes -- to show that three-way handshake is done before the user-side accept().
		std::cout << "Server is ready to accept incoming connections. Press any key to accept.\n";
		if (std::getchar() == 'q')
			break;
		std::cout << "Waiting for a client to connect..\n";

		// accept() extracts the first connection from the queue of pending connections.
		// A new socket is created with the same socket type protocol and address family.
		// A new file descriptor is allocated for that socket and returned to the client.
		// If there are no pending connections, accept() will block (common case) or fail (if the socket is created with O_NONBLOCK).
		const auto clientSocket = accept(
			*serverSocket,	// the socket from socket()+bind()+listen()
			nullptr,	// sockaddr, where the address of the connecting socket shall be returned
			nullptr);	// socklen_t, the length of the stored address
		if (clientSocket < 0)
		{
			std::cerr << "Server couldn't accept the incoming connection: " << std::strerror(errno) << std::endl;
			throw std::runtime_error("Failed to accept incoming connection!");
		}

		std::cout << "Client connected! Socket descriptor = " << clientSocket << "\n";

		const auto&[_, inserted] = clientConnections.emplace(clientSocket);
		if (!inserted)
		{
			std::cerr << "Client socket collision has occurred!\n";
			throw std::runtime_error("Socket collision!");
		}

		char buffer[1024] = {0};

		// If there are no incoming messages, recv() will block (common case) or fail (if the socket is created with O_NONBLOCK).
		const auto receivedBytes = recv(
			clientSocket,	// the new client socket
			buffer,		// buffer
			sizeof(buffer),	// buffer size
			0);		// flags

		if (receivedBytes < 0)
			std::cerr << "Error while reading message from the client " << clientSocket << ": " << std::strerror(errno) << '\n';
		else if (receivedBytes == 0)
			std::cout << "Client " << clientSocket << " has disconnected.\n";
		else
		{
			std::cout << "Message from client " << clientSocket << ":\n";
			std::cout.write(buffer, receivedBytes);
			std::cout << std::endl;
		}
	}
	catch (const std::exception& e)
	{
		std::cerr << "Exception thrown: " << e.what() << '\n';
	}

	std::cout << "Closing all clients connections...\n";
	clientConnections.clear();

	std::cout << "Server is stopping listening...\n";
	return 0;
}
