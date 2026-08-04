#include <charconv>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include <errno.h>

#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/timerfd.h>

#include <netinet/in.h>
#include <arpa/inet.h>

int main(int argc, char* argv[])
{
	if (argc < 3)
	{
		std::cerr << "IP address and port are not specified\n";
		return -1;
	}

	std::string ip = argv[1];
	std::string_view portStr = argv[2];

	uint16_t port{};
	std::from_chars(std::cbegin(portStr), std::cend(portStr), port);

	// Creating a non-blocking socket.
	const auto socketDescriptor = socket(
		AF_INET,			// IPv4
		SOCK_STREAM | SOCK_NONBLOCK,	// TCP, non-blocking
		0);
	if (socketDescriptor == -1)
	{
		std::cerr << "Error while creating a socket: " << std::strerror(errno) << '\n';
		return -1;
	}

	struct sockaddr_in serverAddress = {
		.sin_family = AF_INET,
		.sin_port = htons(port)
	};

	switch (inet_pton(AF_INET, ip.data(), &serverAddress.sin_addr))
	{
	case 1:
		std::cout << "IP " << ip << " successfully converted to binary format\n";
		break;
	case 0:
		std::cerr << "IP " << ip << " not belongs to AF_INET family\n";
		return -1;
	case -1:
		std::cerr << "Failed to convert IP " << ip << " to binary format: " << std::strerror(errno) << '\n';
		return -1;
	}

	// Create an epoll -- I/O event notification facility.
	// Epoll monitors multiple file descriptors to see if any I/O is possible on any of them.
	const int epollDescriptor = epoll_create1(0);	// Flags - optional
	if (epollDescriptor < 0)
	{
		std::cerr << "Cannot create epoll instance: " << std::strerror(errno) << '\n';
		return -1;
	}

	// Add socket to epoll
	struct epoll_event eventSocket = {
		.events = EPOLLOUT | EPOLLERR | EPOLLHUP,
		.data = { .fd = socketDescriptor }
	};
	if (-1 == epoll_ctl(
		epollDescriptor,	// epoll file descriptor
		EPOLL_CTL_ADD,		// Command -- add
		socketDescriptor,	// Add a socket to monitor
		&eventSocket))		// Event list that we are interested in
	{
		std::cerr << "Cannot add socket to monitor\n";
		return -1;
	}

	// Add timer for timeout
	const int timerDescriptor = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);
	struct itimerspec timeout = { .it_value = { .tv_sec = 10 } };
	if (-1 == timerfd_settime(timerDescriptor, 0, &timeout, NULL))	// fd, flags, &new_value, &old_value
	{
		std::cerr << "Cannot set timer: " << std::strerror(errno) << '\n';
		return -1;
	}

	struct epoll_event eventTimer = {
		.events = EPOLLIN,
		.data = { .fd = timerDescriptor }
	};
	if (-1 == epoll_ctl(
                epollDescriptor,        // epoll file descriptor
                EPOLL_CTL_ADD,          // Command -- add
                timerDescriptor,        // Add a timer to monitor
                &eventTimer))           // Event list that we are interested in
        {
                std::cerr << "Cannot add timer to monitor\n";
                return -1;
        }

	// Only now can we initiate connect(). If done before, the event may occur between connect() and epoll_ctl() and will be missed.
	if (-1 == connect(socketDescriptor, reinterpret_cast<struct sockaddr*>(&serverAddress), sizeof(serverAddress)))
	{
		const auto error = errno;
		if (error != EINPROGRESS)
		{
			std::cerr << "Error while connecting to server: " << std::strerror(error) << '\n';
			return -1;
		}
	}

	// Wait for events -- socket ready or timeout
	struct epoll_event events[2];
	while (true)
	{
		const auto eventsReady = epoll_wait(epollDescriptor, events, 2, -1);	// epoll, events, len(events), timeout
		if (eventsReady < 0)
		{
			std::cerr << "Error while waiting for events: " << std::strerror(errno) << '\n';
			return -1;
		}

		std::cout << eventsReady << " events catched!\n";

		for (int i = 0; i < eventsReady; ++i)
		{
			if (events[i].data.fd == timerDescriptor)
			{
				std::cout << "Timeout reached!\n";
				return 0;
			}

			if (events[i].data.fd == socketDescriptor)
			{
				std::cout << "Event from socket catched\n";

				int error = 0;
				socklen_t len = sizeof(error);
				getsockopt(socketDescriptor, SOL_SOCKET, SO_ERROR, &error, &len);

				if (error != 0)
				{
					// If there is no connection, we should either exit or recreate and reconnect the socket.
					std::cerr << "Connection failed: " << std::strerror(error) << '\n';
					return -1;
				}

				std::cout << "Connection succeeded\n";
				std::string message{ "Hello from client!" };

				auto bytesSent = send(socketDescriptor, message.data(), message.size(), 0);
				if (bytesSent < 0)
				{
					std::cerr << "Couldn't send message: " << std::strerror(errno) << '\n';
					return -1;
				}
				if (bytesSent == 0)
				{
                                        std::cerr << "Server has closed connection\n";
                                        return -1;
                                }
				std::cout << "Sent " << bytesSent << " bytes from " << message.size() << " bytes\n";
				return 0;
			}
		}
	}
	return 0;
}
