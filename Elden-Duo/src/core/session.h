// Sessao multiplayer em UDP (LAN/VPN): um host e ate 5 clientes, topologia em estrela.
// Single-thread: chame tick() com frequencia (~60 Hz) e use tudo da mesma thread.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>
#include "../common/netsock.h"
#include "protocol.h"

namespace erl {

struct SessionConfig {
    std::string password;
    std::string playerName = "Tarnished";
    std::string gameVersion;            // todos precisam ter a mesma string
    std::string modVersion = "0.2.0";   // idem
    uint16_t port = kDefaultPort;       // host escuta aqui; cliente sonda aqui
    int maxPlayers = kMaxPlayers;
    Rules rules;                        // so vale no host
};

struct Timing {                         // configuravel para os testes rodarem rapido
    int pingMs = 1000, timeoutMs = 5000, resendMs = 250, rosterMs = 2000;
    int stateMs = 50, nonceMs = 30000, probeMs = 500, joinTimeoutMs = 10000, autoRetryMs = 2000;
};

enum class SState { Idle, Hosting, Probing, Joining, Connected, Rejected, Lost };

struct PeerInfo {
    uint8_t id = 0;
    std::string name;
    PlayerState state;
    bool hasState = false;
    uint32_t rttMs = 0;
    bool isHost = false;
};

class Session {
public:
    explicit Session(SessionConfig cfg, Timing t = Timing());

    bool startHost(std::string* err = nullptr);
    // target: "" = descobrir host por broadcast na LAN; "ip" ou "ip:porta" = direto (VPN/Radmin/Hamachi).
    bool startJoin(const std::string& target, std::string* err = nullptr);
    // Mesmo PC (ex.: Nucleus Co-op abrindo 2+ instancias com a MESMA configuracao): tenta ser host;
    // se a porta ja esta ocupada por outra instancia, entra nela via 127.0.0.1. Se a sessao cair
    // (ex.: o host fechou), tenta de novo sozinha e uma das instancias vira o novo host.
    // Recusa por senha/versao NAO tenta de novo (e erro de configuracao).
    bool startAuto(std::string* err = nullptr);
    void leave();   // sai avisando os outros
    void abort();   // some sem avisar (simula crash; usado nos testes)
    void tick();

    void setLocalState(const PlayerState& s) { local_ = s; hasLocal_ = true; }

    SState state() const { return state_; }
    Reject rejectReason() const { return reject_; }
    std::string stateText() const;
    bool isHost() const { return role_ == Role::Host; }
    bool autoMode() const { return auto_; }
    uint8_t myId() const { return myId_; }
    uint16_t localPort() const { return sock_.localPort(); }
    const Rules& rules() const { return rules_; }
    int playerCount() const;
    std::vector<PeerInfo> peers() const;       // os OUTROS jogadores (inclui o host se voce e cliente)
    const SessionConfig& config() const { return cfg_; }

    // Evento confiavel e em ordem (ex.: "flag X foi setada"). Cliente -> host; no host, para todos.
    bool sendEvent(uint32_t kind, const std::vector<uint8_t>& payload);
    // So host: envia a todos, menos 'exceptId'; 'origin' aparece como 'from' no destino.
    bool relayEvent(uint8_t exceptId, uint8_t origin, uint32_t kind, const std::vector<uint8_t>& payload);

    void setLossPercent(int p) { loss_ = p; }  // teste: descarta p% dos pacotes enviados

    std::function<void(const std::string&)> onLog;
    std::function<void(const PeerInfo&)> onPeerJoined;
    std::function<void(uint8_t id, const std::string& reason)> onPeerLeft;
    std::function<void(uint8_t id, const PlayerState&)> onState;
    std::function<void(uint8_t from, uint32_t kind, const std::vector<uint8_t>&)> onEvent;

private:
    enum class Role { None, Host, Client };
    struct Out { uint32_t seq; uint32_t kind; uint8_t from; std::vector<uint8_t> payload; };
    struct Reliable {
        uint32_t nextOut = 1, expectIn = 1; std::deque<Out> q; int64_t lastSend = 0;
    };
    struct Peer {
        uint8_t id = 0; Addr addr; std::string name;
        PlayerState st; bool hasState = false; uint32_t stateSeq = 0;
        int64_t lastRecv = 0, lastPingSent = 0, pingSentAt = 0; uint32_t pingSeq = 0, rtt = 0;
        Reliable rel;
    };
    struct RosterEntry { std::string name; uint32_t rtt = 0; PlayerState st; bool hasState = false; uint32_t stateSeq = 0; };

    void log(const std::string& s) { if (onLog) onLog(s); }
    void sendRaw(const Addr& to, const Writer& w);
    void handle(const Addr& from, const uint8_t* d, size_t n, int64_t now);
    std::string makeProof(uint64_t nonce, const std::string& gv, const std::string& mv) const;
    void closeAll();

    // host
    void hostHandle(const Addr& from, Pkt t, Reader& r, int64_t now);
    void hostJoin(const Addr& from, Reader& r, int64_t now);
    void hostTick(int64_t now);
    void sendAccept(const Peer& p);
    void sendReject(const Addr& to, Reject r);
    void writeRoster(Writer& w) const;
    void dropPeer(uint8_t id, const std::string& why);
    Peer* peerByAddr(const Addr& a);
    // cliente
    void clientHandle(const Addr& from, Pkt t, Reader& r, int64_t now);
    void clientTick(int64_t now);
    void readRoster(Reader& r);
    void setLost(const std::string& why);
    // confiavel
    void enqueue(Reliable& rel, const Addr& to, uint32_t kind, uint8_t from, const std::vector<uint8_t>& pl, int64_t now);
    void resend(Reliable& rel, const Addr& to, int64_t now, bool force);
    void handleEvent(Reliable& rel, const Addr& peer, uint8_t fromId, Reader& r);
    void handleAck(Reliable& rel, Reader& r);
    static void writeEvent(Writer& w, const Out& o);

    SessionConfig cfg_; Timing tm_;
    Role role_ = Role::None; SState state_ = SState::Idle; Reject reject_ = Reject::None;
    std::string lostWhy_;
    UdpSocket sock_;
    Rules rules_;
    uint8_t myId_ = 0; uint32_t sessionId_ = 0;
    PlayerState local_; bool hasLocal_ = false; uint32_t stateSeq_ = 0;
    int64_t lastStateSend_ = 0, lastRoster_ = 0, lastNonce_ = 0, lastProbe_ = 0, phaseStart_ = 0;
    int loss_ = 0;
    bool auto_ = false; int64_t autoRetryAt_ = 0;
    std::mt19937_64 rng_;
    // host
    std::map<uint8_t, Peer> peers_; uint64_t nonceCur_ = 0, noncePrev_ = 0; bool rosterDirty_ = false;
    // cliente
    Peer host_; bool haveHost_ = false; uint64_t joinNonce_ = 0; Addr target_; bool broadcast_ = false;
    std::string hostGV_, hostMV_;
    std::map<uint8_t, RosterEntry> roster_;
};

} // namespace erl
