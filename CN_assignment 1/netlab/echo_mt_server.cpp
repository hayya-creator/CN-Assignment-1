// echo_mt_server.cpp - Tutorial 7: multi-threaded TCP echo server
#include <iostream>
#include <string>
#include <thread>
#include "net.hpp"

static void handle_client(net::Socket client, std::string who) {
  std::cout << "[+] Client " << who << " connected\n";
  char buf[1024];
  for (;;) {
    long long n = net::recv_some(client.get(), buf, sizeof buf);
    if (n <= 0) break;
    if (!net::send_all(client.get(), buf, static_cast<size_t>(n))) break;
  }
  std::cout << "[-] Client " << who << " disconnected\n";
}

int main(int argc, char** argv) {
  const char* port = (argc > 1) ? argv[1] : "5002";
  try {
    net::Runtime runtime;
    net::Socket listener = net::tcp_listen(port);
    std::cout << "Multi-threaded echo server on port " << port << "\n";

    for (;;) {
      sockaddr_storage peer{};
      sock_len_t peer_len = sizeof peer;
      net::Socket client(accept(listener.get(),
                                reinterpret_cast<sockaddr*>(&peer), &peer_len));
      if (!client.valid()) continue;

      std::string who = net::peer_name(reinterpret_cast<sockaddr*>(&peer), peer_len);
      std::thread(handle_client, std::move(client), std::move(who)).detach();
    }
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }
}