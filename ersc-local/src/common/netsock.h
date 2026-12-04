// Socket UDP nao bloqueante, igual no Windows (Winsock) e no Linux (testes).
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  using sock_t = SOCKET;
  static const sock_t kBadSock = INVALID_SOCKET;
  #define ERL_CLOSESOCK closesocket
#else
  #include <arpa/inet.h>
  #include <fcntl.h>
  #include <netdb.h>
  #include <netinet/in.h>
  #include <sys/socket.h>
  #include <unistd.h>
  using sock_t = int;
  static const sock_t kBadSock = -1;
  #define ERL_CLOSESOCK ::close
#endif

namespace erl {

struct Addr {
    uint32_t ip = 0;     // ordem do host
    uint16_t port = 0;   // ordem do host
    bool operator==(const Addr& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Addr& o) const { return !(*this == o); }
    std::string str() const {
        char b[40];
        snprintf(b, sizeof b, "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
        return b;
    }
};

inline bool parseIPv4(const std::string& s, uint32_t& ip) {
    in_addr a{};
    if (inet_pton(AF_INET, s.c_str(), &a) == 1) { ip = ntohl(a.s_addr); return true; }
    // nome de maquina (ex.: "pc-do-joao")
    addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(s.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
    ip = ntohl(reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(res);
    return true;
}

inline void netStartup() {
#ifdef _WIN32
    static bool done = false;
    if (!done) { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); done = true; }
#endif
}

// Enderecos IPv4 desta maquina (para mostrar ao host "diga este IP aos amigos").
inline std::vector<std::string> localAddresses() {
    std::vector<std::string> r;
    netStartup();
    char name[256] = {0};
    if (gethostname(name, sizeof name - 1) != 0) return r;
    addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(name, nullptr, &hints, &res) != 0) return r;
    for (addrinfo* p = res; p; p = p->ai_next) {
        char b[32];
        auto* sa = reinterpret_cast<sockaddr_in*>(p->ai_addr);
        if (inet_ntop(AF_INET, &sa->sin_addr, b, sizeof b)) r.push_back(b);
    }
    freeaddrinfo(res);
    return r;
}

class UdpSocket {
public:
    ~UdpSocket() { close(); }
    bool open(uint16_t port, bool broadcast, std::string* err = nullptr) {
        netStartup();
        close();
        s_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s_ == kBadSock) { if (err) *err = "socket() falhou"; return false; }
#ifdef _WIN32
        u_long nb = 1; ioctlsocket(s_, FIONBIO, &nb);
        // Windows devolve erro de ICMP "porta inacessivel" em recvfrom; desligar.
        BOOL no = FALSE; DWORD ret = 0;
        WSAIoctl(s_, _WSAIOW(IOC_VENDOR, 12), &no, sizeof no, nullptr, 0, &ret, nullptr, nullptr);
#else
        fcntl(s_, F_SETFL, fcntl(s_, F_GETFL, 0) | O_NONBLOCK);
#endif
        int one = 1;
        if (broadcast) setsockopt(s_, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&one), sizeof one);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons(port);
        if (::bind(s_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
            if (err) *err = "bind na porta UDP " + std::to_string(port) + " falhou (porta em uso?)";
            close(); return false;
        }
        sockaddr_in b{}; socklen_t bl = sizeof b;
        getsockname(s_, reinterpret_cast<sockaddr*>(&b), &bl);
        localPort_ = ntohs(b.sin_port);
        return true;
    }
    void close() { if (s_ != kBadSock) { ERL_CLOSESOCK(s_); s_ = kBadSock; } }
    bool isOpen() const { return s_ != kBadSock; }
    uint16_t localPort() const { return localPort_; }
    // retorna bytes recebidos, 0 se nada
    int recv(uint8_t* buf, size_t cap, Addr& from) {
        if (s_ == kBadSock) return 0;
        sockaddr_in a{}; socklen_t al = sizeof a;
        int n = (int)::recvfrom(s_, reinterpret_cast<char*>(buf), (int)cap, 0, reinterpret_cast<sockaddr*>(&a), &al);
        if (n <= 0) return 0;
        from.ip = ntohl(a.sin_addr.s_addr); from.port = ntohs(a.sin_port);
        return n;
    }
    bool send(const Addr& to, const uint8_t* d, size_t n) {
        if (s_ == kBadSock) return false;
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(to.ip); a.sin_port = htons(to.port);
        return ::sendto(s_, reinterpret_cast<const char*>(d), (int)n, 0, reinterpret_cast<sockaddr*>(&a), sizeof a) == (int)n;
    }
private:
    sock_t s_ = kBadSock;
    uint16_t localPort_ = 0;
};

} // namespace erl
