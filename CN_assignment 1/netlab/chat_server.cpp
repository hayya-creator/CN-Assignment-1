// chat_server.cpp - Multi-user chat server using select() (up to 60 clients)
#include <algorithm>
#include <cctype>
#include <iostream>
#include <string>
#include <vector>
#include "net.hpp"

constexpr size_t MAX_CLIENTS = 60;
constexpr size_t MAX_LINE = 1024;

struct Client {
  net::Socket sock;
  std::string name;
  std::string inbuf;
};

static bool valid_nick(const std::string& nick) {
  if (nick.empty() || nick.size() > 16) return false;
  for (unsigned char c : nick) {
    if (!std::isalnum(c) && c != '_') return false;
  }
  return true;
}

static void send_line(socket_t s, const std::string& line) {
  std::string out = line + "\n";
  net::send_all(s, out.data(), out.size());
}

static void broadcast_all(std::vector<Client>& clients, const std::string& msg) {
  for (Client& c : clients) {
    if (c.sock.valid()) {
      send_line(c.sock.get(), msg);
    }
  }
}

static void broadcast_others(std::vector<Client>& clients, size_t sender_idx,
                             const std::string& msg) {
  for (size_t i = 0; i < clients.size(); ++i) {
    if (i != sender_idx && clients[i].sock.valid()) {
      send_line(clients[i].sock.get(), msg);
    }
  }
}

static bool name_in_use(const std::vector<Client>& clients,
                        const std::string& nick, size_t self_idx) {
  for (size_t i = 0; i < clients.size(); ++i) {
    if (i != self_idx && clients[i].name == nick) return true;
  }
  return false;
}

static std::string trim_cr(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) {
    s.pop_back();
  }
  return s;
}

// Returns false if the client requested /quit and should be disconnected.
static bool handle_line(std::vector<Client>& clients, size_t idx,
                        const std::string& raw_line) {
  std::string line = trim_cr(raw_line);
  socket_t s = clients[idx].sock.get();

  if (line == "/quit") {
    return false;
  }

  if (line == "/who") {
    std::string list = "Users:";
    for (const Client& c : clients) {
      list += " " + c.name;
    }
    send_line(s, list);
    return true;
  }

  if (line.rfind("/nick", 0) == 0 && (line.size() == 5 || line[5] == ' ')) {
    std::string nick = (line.size() > 6) ? line.substr(6) : "";
    while (!nick.empty() && nick.front() == ' ') nick.erase(nick.begin());

    if (!valid_nick(nick)) {
      send_line(s, "Error: invalid nickname (use 1-16 letters, digits, or _)");
      return true;
    }
    if (name_in_use(clients, nick, idx)) {
      send_line(s, "Error: that name is in use");
      return true;
    }

    std::string old_name = clients[idx].name;
    clients[idx].name = nick;
    broadcast_all(clients, old_name + " is now " + nick);
    return true;
  }

  if (!line.empty() && line[0] == '/') {
    send_line(s, "Error: unknown command");
    return true;
  }

  broadcast_others(clients, idx, clients[idx].name + ": " + line);
  return true;
}

int main(int argc, char** argv) {
  const char* port = (argc > 1) ? argv[1] : "6000";
  try {
    net::Runtime runtime;
    net::Socket listener = net::tcp_listen(port);
    std::cout << "Chat server listening on port " << port << "\n";

    std::vector<Client> clients;
    int next_user_num = 1;

    for (;;) {
      fd_set readfds;
      FD_ZERO(&readfds);
      FD_SET(listener.get(), &readfds);

      socket_t max_fd = listener.get();
      for (const Client& c : clients) {
        socket_t cs = c.sock.get();
        FD_SET(cs, &readfds);
        if (cs > max_fd) max_fd = cs;
      }

      int ready = select(static_cast<int>(max_fd) + 1, &readfds,
                         nullptr, nullptr, nullptr);
      if (ready < 0) {
        int err = net::last_error();
        if (err == 4) continue; // EINTR-like interruption
        net::fail_with("select", err);
      }

      // New incoming connection
      if (FD_ISSET(listener.get(), &readfds)) {
        sockaddr_storage peer{};
        sock_len_t peer_len = sizeof peer;
        net::Socket conn(accept(listener.get(),
                                reinterpret_cast<sockaddr*>(&peer), &peer_len));
        if (conn.valid()) {
          if (clients.size() >= MAX_CLIENTS) {
            send_line(conn.get(), "Error: server full (max 60 clients)");
          } else {
            std::string uname = "user" + std::to_string(next_user_num++);
            std::string who = net::peer_name(reinterpret_cast<sockaddr*>(&peer), peer_len);
            std::cout << "[+] " << uname << " (" << who << ") connected\n";
            send_line(conn.get(), "Welcome! You are " + uname);
            clients.push_back(Client{std::move(conn), uname, ""});
            broadcast_all(clients, uname + " joined");
          }
        }
      }

      // Existing client sockets
      for (size_t i = 0; i < clients.size(); ) {
        socket_t cs = clients[i].sock.get();
        bool drop = false;

        if (FD_ISSET(cs, &readfds)) {
          char buf[1024];
          long long n = net::recv_some(cs, buf, sizeof buf);
          if (n <= 0) {
            drop = true;
          } else {
            clients[i].inbuf.append(buf, static_cast<size_t>(n));

            while (!drop) {
              size_t nl = clients[i].inbuf.find('\n');
              if (nl == std::string::npos) {
                if (clients[i].inbuf.size() > MAX_LINE) {
                  send_line(cs, "Error: line too long");
                  drop = true;
                }
                break;
              }

              std::string one_line = clients[i].inbuf.substr(0, nl + 1);
              clients[i].inbuf.erase(0, nl + 1);

              if (one_line.size() > MAX_LINE) {
                send_line(cs, "Error: line too long");
                drop = true;
                break;
              }

              if (!handle_line(clients, i, one_line)) {
                drop = true;
                break;
              }
            }
          }
        }

        if (drop) {
          std::string left_name = clients[i].name;
          std::cout << "[-] " << left_name << " disconnected\n";
          clients.erase(clients.begin() + static_cast<long long>(i));
          broadcast_all(clients, left_name + " left");
        } else {
          ++i;
        }
      }
    }
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }
}