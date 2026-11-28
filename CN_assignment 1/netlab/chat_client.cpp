// chat_client.cpp - Two-thread chat client (receiver thread + keyboard sender thread)
#include <atomic>
#include <iostream>
#include <string>
#include <thread>
#include "net.hpp"

static void recv_loop(socket_t s, std::atomic<bool>& running) {
  char buf[1024];
  while (running.load()) {
    long long n = net::recv_some(s, buf, sizeof buf);
    if (n <= 0) {
      running.store(false);
      std::cout << "\n[Disconnected from server]\n" << std::flush;
      break;
    }
    std::cout.write(buf, static_cast<std::streamsize>(n));
    std::cout.flush();
  }
}

int main(int argc, char** argv) {
  const char* host = (argc > 1) ? argv[1] : "127.0.0.1";
  const char* port = (argc > 2) ? argv[2] : "6000";
  try {
    net::Runtime runtime;
    net::Socket s = net::tcp_connect(host, port);
    std::atomic<bool> running{true};

    std::thread reader(recv_loop, s.get(), std::ref(running));

    std::string line;
    while (running.load() && std::getline(std::cin, line)) {
      if (!running.load()) break;
      std::string wire = line + "\n";
      if (!net::send_all(s.get(), wire.data(), wire.size())) {
        running.store(false);
        break;
      }
      if (line == "/quit") {
        running.store(false);
        break;
      }
    }

    running.store(false);
    net::shutdown_send(s.get());
    s.reset();
    if (reader.joinable()) {
      reader.join();
    }
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }
}