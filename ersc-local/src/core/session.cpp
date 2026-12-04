#include "session.h"
#include <algorithm>
#include <chrono>
#include "../common/sha256.h"

namespace erl {

static int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Nome de jogador vindo da rede: so ASCII imprimivel, ate 24 caracteres (evita lixo no log).
static std::string cleanName(const std::string& s) {
    std::string r;
    for (unsigned char c : s) { if (r.size() >= 24) break; r += (c >= 32 && c < 127) ? char(c) : '?'; }
    return r.empty() ? "?" : r;
}

Session::Session(SessionConfig cfg, Timing t) : cfg_(std::move(cfg)), tm_(t) {
    std::random_device rd;
    rng_.seed((uint64_t(rd()) << 32) ^ rd() ^ uint64_t(nowMs()));
    cfg_.playerName = cleanName(cfg_.playerName);
    cfg_.maxPlayers = std::max(2, std::min(cfg_.maxPlayers, kMaxPlayers));
    rules_ = cfg_.rules;
}

std::string Session::makeProof(uint64_t nonce, const std::string& gv, const std::string& mv) const {
    return Sha256::hex("ERLS1|" + cfg_.password + "|" + std::to_string(nonce) + "|" + gv + "|" + mv);
}

void Session::sendRaw(const Addr& to, const Writer& w) {
    if (w.buf.size() > kMaxPacket) return;
    if (loss_ > 0 && int(rng_() % 100) < loss_) return;
    sock_.send(to, w.buf.data(), w.buf.size());
}

std::string Session::stateText() const {
    switch (state_) {
        case SState::Idle: return "inativa";
        case SState::Hosting: return "hospedando (" + std::to_string(playerCount()) + "/" + std::to_string(cfg_.maxPlayers) + ")";
        case SState::Probing: return "procurando host...";
        case SState::Joining: return "entrando...";
        case SState::Connected: return "conectado (" + std::to_string(playerCount()) + " jogadores)";
        case SState::Rejected: return std::string("recusado: ") + rejectText(reject_);
        case SState::Lost: return "desconectado: " + lostWhy_;
    }
    return "?";
}

int Session::playerCount() const {
    if (role_ == Role::Host) return 1 + int(peers_.size());
    if (state_ == SState::Connected) return 1 + int(roster_.size());
    return 1;
}

std::vector<PeerInfo> Session::peers() const {
    std::vector<PeerInfo> v;
    if (role_ == Role::Host) {
        for (auto& kv : peers_) {
            PeerInfo p; p.id = kv.first; p.name = kv.second.name; p.state = kv.second.st;
            p.hasState = kv.second.hasState; p.rttMs = kv.second.rtt; v.push_back(p);
        }
    } else if (state_ == SState::Connected) {
        for (auto& kv : roster_) {
            PeerInfo p; p.id = kv.first; p.name = kv.second.name; p.state = kv.second.st;
            p.hasState = kv.second.hasState; p.rttMs = kv.second.rtt; p.isHost = kv.first == 0; v.push_back(p);
        }
    }
    return v;
}

void Session::closeAll() {
    sock_.close(); peers_.clear(); roster_.clear(); haveHost_ = false; host_ = Peer();
    role_ = Role::None; myId_ = 0;
}

// ---------------------------------------------------------------- inicio / fim

bool Session::startHost(std::string* err) {
    auto_ = false;
    closeAll(); reject_ = Reject::None;
    if (!sock_.open(cfg_.port, true, err)) return false;
    role_ = Role::Host; state_ = SState::Hosting; myId_ = 0; rules_ = cfg_.rules;
    sessionId_ = uint32_t(rng_());
    nonceCur_ = rng_(); noncePrev_ = rng_();
    int64_t now = nowMs(); lastNonce_ = lastRoster_ = lastStateSend_ = now;
    log("sessao aberta na porta UDP " + std::to_string(cfg_.port) + " (versao do jogo: " + cfg_.gameVersion + ")");
    return true;
}

bool Session::startJoin(const std::string& target, std::string* err) {
    auto_ = false;
    closeAll(); reject_ = Reject::None;
    if (!sock_.open(0, true, err)) return false;
    role_ = Role::Client; state_ = SState::Probing;
    broadcast_ = target.empty();
    if (broadcast_) {
        target_ = Addr{0xFFFFFFFFu, cfg_.port};
    } else {
        std::string h = target; uint16_t port = cfg_.port;
        size_t c = h.rfind(':');
        if (c != std::string::npos) {
            try { port = uint16_t(std::stoi(h.substr(c + 1))); } catch (...) {}
            h = h.substr(0, c);
        }
        uint32_t ip;
        if (!parseIPv4(h, ip)) { if (err) *err = "endereco invalido: " + target; closeAll(); state_ = SState::Idle; return false; }
        target_ = Addr{ip, port};
    }
    int64_t now = nowMs(); phaseStart_ = now; lastProbe_ = 0;
    log(broadcast_ ? "procurando host na LAN (broadcast, porta " + std::to_string(cfg_.port) + ")"
                   : "procurando host em " + target_.str());
    return true;
}

bool Session::startAuto(std::string* err) {
    std::string e;
    bool ok = startHost(&e);
    if (!ok) {
        log("porta UDP " + std::to_string(cfg_.port) + " ocupada: entrando na sessao desta maquina (127.0.0.1)");
        ok = startJoin("127.0.0.1", err);
    }
    auto_ = true;   // depois dos start*, que zeram a flag
    return ok;
}

void Session::leave() {
    auto_ = false;
    if (role_ == Role::Host) {
        Writer w; w.header(Pkt::Leave); w.u8(0);
        for (auto& kv : peers_) sendRaw(kv.second.addr, w);
    } else if (role_ == Role::Client && haveHost_ && state_ == SState::Connected) {
        Writer w; w.header(Pkt::Leave); w.u8(myId_);
        sendRaw(host_.addr, w);
    }
    if (role_ != Role::None) log("saiu da sessao");
    closeAll(); state_ = SState::Idle;
}

void Session::abort() { auto_ = false; closeAll(); state_ = SState::Idle; }

void Session::setLost(const std::string& why) {
    for (auto& kv : roster_) if (onPeerLeft) onPeerLeft(kv.first, why);
    lostWhy_ = why; log("desconectado: " + why);
    sock_.close(); roster_.clear(); state_ = SState::Lost;
    if (auto_) autoRetryAt_ = nowMs() + tm_.autoRetryMs;
}

// ---------------------------------------------------------------- recepcao

void Session::tick() {
    int64_t now = nowMs();
    if (auto_ && state_ == SState::Lost && now >= autoRetryAt_) {
        log("sessao caiu: tentando de novo (virar host ou entrar em quem for)");
        std::string err;
        if (!startAuto(&err)) { auto_ = true; autoRetryAt_ = now + tm_.autoRetryMs; state_ = SState::Lost; lostWhy_ = err; }
    }
    if (!sock_.isOpen()) return;
    uint8_t buf[2048]; Addr from;
    for (int i = 0; i < 1024; i++) {
        int n = sock_.recv(buf, sizeof buf, from);
        if (n <= 0) break;
        handle(from, buf, size_t(n), now);
        if (!sock_.isOpen()) return;   // um handler pode ter fechado a sessao
    }
    if (role_ == Role::Host) hostTick(now);
    else if (role_ == Role::Client) clientTick(now);
}

void Session::handle(const Addr& from, const uint8_t* d, size_t n, int64_t now) {
    Reader r(d, n);
    uint32_t magic = r.u32(); uint8_t proto = r.u8(); uint8_t type = r.u8();
    if (!r.ok() || magic != kMagic) return;
    if (type < 1 || type > uint8_t(Pkt::EventAck)) return;
    if (proto != kProto) { if (role_ == Role::Host && type == uint8_t(Pkt::JoinReq)) sendReject(from, Reject::BadProto); return; }
    if (role_ == Role::Host) hostHandle(from, Pkt(type), r, now);
    else if (role_ == Role::Client) clientHandle(from, Pkt(type), r, now);
}

// ---------------------------------------------------------------- confiavel

void Session::writeEvent(Writer& w, const Out& o) {
    w.header(Pkt::Event); w.u8(o.from); w.u32(o.seq); w.u32(o.kind); w.bytes(o.payload);
}

void Session::enqueue(Reliable& rel, const Addr& to, uint32_t kind, uint8_t from, const std::vector<uint8_t>& pl, int64_t now) {
    Out o{rel.nextOut++, kind, from, pl};
    rel.q.push_back(o);
    Writer w; writeEvent(w, o); sendRaw(to, w);
    if (rel.q.size() == 1) rel.lastSend = now;
}

void Session::resend(Reliable& rel, const Addr& to, int64_t now, bool force) {
    if (rel.q.empty()) return;
    if (!force && now - rel.lastSend < tm_.resendMs) return;
    rel.lastSend = now;
    int k = 0;
    for (auto& o : rel.q) { Writer w; writeEvent(w, o); sendRaw(to, w); if (++k >= 16) break; }
}

void Session::handleEvent(Reliable& rel, const Addr& peer, uint8_t fromId, Reader& r) {
    uint8_t origin = r.u8(); uint32_t seq = r.u32(); uint32_t kind = r.u32(); auto pl = r.bytes();
    if (!r.ok()) return;
    (void)fromId;
    if (seq == rel.expectIn) {
        rel.expectIn++;
        if (onEvent) onEvent(origin, kind, pl);
    }
    // ACK acumulativo: confirma tudo ate expectIn-1 (duplicado/antigo tambem e reconfirmado)
    Writer w; w.header(Pkt::EventAck); w.u32(rel.expectIn - 1); sendRaw(peer, w);
}

void Session::handleAck(Reliable& rel, Reader& r) {
    uint32_t ack = r.u32(); if (!r.ok()) return;
    while (!rel.q.empty() && rel.q.front().seq <= ack) rel.q.pop_front();
}

bool Session::sendEvent(uint32_t kind, const std::vector<uint8_t>& payload) {
    if (role_ == Role::Host) return relayEvent(255, 0, kind, payload);
    if (role_ != Role::Client || state_ != SState::Connected) return false;
    if (host_.rel.q.size() >= 64) return false;
    enqueue(host_.rel, host_.addr, kind, myId_, payload, nowMs());
    return true;
}

bool Session::relayEvent(uint8_t exceptId, uint8_t origin, uint32_t kind, const std::vector<uint8_t>& payload) {
    if (role_ != Role::Host) return false;
    bool all = true; int64_t now = nowMs();
    for (auto& kv : peers_) {
        if (kv.first == exceptId) continue;
        if (kv.second.rel.q.size() >= 64) { all = false; continue; }
        enqueue(kv.second.rel, kv.second.addr, kind, origin, payload, now);
    }
    return all;
}

// ---------------------------------------------------------------- HOST

Session::Peer* Session::peerByAddr(const Addr& a) {
    for (auto& kv : peers_) if (kv.second.addr == a) return &kv.second;
    return nullptr;
}

void Session::writeRoster(Writer& w) const {
    w.u8(uint8_t(1 + peers_.size()));
    w.u8(0); w.str(cfg_.playerName); w.u16(0);
    for (auto& kv : peers_) { w.u8(kv.first); w.str(kv.second.name); w.u16(uint16_t(std::min<uint32_t>(kv.second.rtt, 65535))); }
}

void Session::sendReject(const Addr& to, Reject r) {
    Writer w; w.header(Pkt::JoinReject); w.u8(uint8_t(r)); sendRaw(to, w);
}

void Session::sendAccept(const Peer& p) {
    Writer w; w.header(Pkt::JoinAccept); w.u8(p.id); w.u32(sessionId_); w.rules(rules_); writeRoster(w);
    sendRaw(p.addr, w);
}

void Session::dropPeer(uint8_t id, const std::string& why) {
    auto it = peers_.find(id); if (it == peers_.end()) return;
    std::string name = it->second.name;
    peers_.erase(it); rosterDirty_ = true;
    log("jogador " + std::to_string(id) + " (" + name + ") saiu: " + why);
    if (onPeerLeft) onPeerLeft(id, why);
}

void Session::hostJoin(const Addr& from, Reader& r, int64_t now) {
    uint64_t nonce = r.u64();
    std::string name = cleanName(r.str()), gv = r.str(), mv = r.str(), proof = r.str();
    if (!r.ok()) return;
    if (Peer* ex = peerByAddr(from)) { sendAccept(*ex); return; }   // JoinReq repetido: reenvia o aceite
    if (nonce != nonceCur_ && nonce != noncePrev_) { sendReject(from, Reject::StaleNonce); return; }
    if (proof != makeProof(nonce, gv, mv)) { log("recusado " + from.str() + ": senha incorreta"); sendReject(from, Reject::BadPassword); return; }
    if (gv != cfg_.gameVersion) { log("recusado " + from.str() + ": jogo " + gv + " != " + cfg_.gameVersion); sendReject(from, Reject::BadGameVersion); return; }
    if (mv != cfg_.modVersion)  { log("recusado " + from.str() + ": mod " + mv + " != " + cfg_.modVersion); sendReject(from, Reject::BadModVersion); return; }
    if (int(peers_.size()) + 1 >= cfg_.maxPlayers) { log("recusado " + from.str() + ": sessao cheia"); sendReject(from, Reject::Full); return; }
    uint8_t id = 1; while (peers_.count(id)) id++;
    Peer p; p.id = id; p.addr = from; p.name = name; p.lastRecv = now; p.lastPingSent = now;
    auto it = peers_.emplace(id, p).first;
    sendAccept(it->second); rosterDirty_ = true;
    log("jogador " + std::to_string(id) + " (" + name + ") entrou de " + from.str());
    if (onPeerJoined) { PeerInfo pi; pi.id = id; pi.name = name; onPeerJoined(pi); }
}

void Session::hostHandle(const Addr& from, Pkt t, Reader& r, int64_t now) {
    if (t == Pkt::Probe) {
        Writer w; w.header(Pkt::Announce); w.u64(nonceCur_); w.str(cfg_.gameVersion); w.str(cfg_.modVersion);
        w.u8(uint8_t(playerCount())); w.u8(uint8_t(cfg_.maxPlayers)); w.str(cfg_.playerName);
        sendRaw(from, w); return;
    }
    if (t == Pkt::JoinReq) { hostJoin(from, r, now); return; }
    Peer* p = peerByAddr(from);
    if (!p) return;                       // so quem entrou fala com o host
    p->lastRecv = now;
    switch (t) {
        case Pkt::Pong: {
            uint32_t seq = r.u32();
            if (r.ok() && seq == p->pingSeq && p->pingSentAt) p->rtt = uint32_t(now - p->pingSentAt);
            break;
        }
        case Pkt::State: {
            r.u8(); uint32_t seq = r.u32(); PlayerState s = r.state();
            if (!r.ok() || (p->hasState && int32_t(seq - p->stateSeq) <= 0)) break;   // descarta velho/duplicado
            p->st = s; p->hasState = true; p->stateSeq = seq;
            if (onState) onState(p->id, s);
            Writer w; w.header(Pkt::State); w.u8(p->id); w.u32(seq); w.state(s);
            for (auto& kv : peers_) if (kv.first != p->id) sendRaw(kv.second.addr, w);
            break;
        }
        case Pkt::Leave: dropPeer(p->id, "saiu"); break;
        case Pkt::Event: handleEvent(p->rel, p->addr, p->id, r); break;
        case Pkt::EventAck: handleAck(p->rel, r); break;
        default: break;
    }
}

void Session::hostTick(int64_t now) {
    if (now - lastNonce_ >= tm_.nonceMs) { noncePrev_ = nonceCur_; nonceCur_ = rng_(); lastNonce_ = now; }
    std::vector<uint8_t> dead;
    for (auto& kv : peers_) {
        Peer& p = kv.second;
        if (now - p.lastRecv >= tm_.timeoutMs) { dead.push_back(p.id); continue; }
        if (now - p.lastPingSent >= tm_.pingMs) {
            p.lastPingSent = now; p.pingSeq++; p.pingSentAt = now;
            Writer w; w.header(Pkt::Ping); w.u32(p.pingSeq); sendRaw(p.addr, w);
        }
        resend(p.rel, p.addr, now, false);
    }
    for (uint8_t id : dead) dropPeer(id, "tempo esgotado");
    if (rosterDirty_ || now - lastRoster_ >= tm_.rosterMs) {
        Writer w; w.header(Pkt::Roster); writeRoster(w);
        for (auto& kv : peers_) sendRaw(kv.second.addr, w);
        rosterDirty_ = false; lastRoster_ = now;
    }
    if (hasLocal_ && now - lastStateSend_ >= tm_.stateMs && !peers_.empty()) {
        lastStateSend_ = now; stateSeq_++;
        Writer w; w.header(Pkt::State); w.u8(0); w.u32(stateSeq_); w.state(local_);
        for (auto& kv : peers_) sendRaw(kv.second.addr, w);
    }
}

// ---------------------------------------------------------------- CLIENTE

void Session::readRoster(Reader& r) {
    uint8_t n = r.u8();
    if (!r.ok() || n > kMaxPlayers) return;
    std::map<uint8_t, RosterEntry> fresh;
    for (int i = 0; i < n; i++) {
        uint8_t id = r.u8(); std::string name = cleanName(r.str()); uint16_t rtt = r.u16();
        if (!r.ok()) return;
        if (id == myId_) continue;
        RosterEntry e; auto old = roster_.find(id);
        if (old != roster_.end()) e = old->second;
        e.name = name; e.rtt = rtt; fresh[id] = e;
    }
    for (auto& kv : roster_)
        if (!fresh.count(kv.first) && onPeerLeft) onPeerLeft(kv.first, "saiu");
    for (auto& kv : fresh)
        if (!roster_.count(kv.first) && onPeerJoined) { PeerInfo pi; pi.id = kv.first; pi.name = kv.second.name; pi.isHost = kv.first == 0; onPeerJoined(pi); }
    roster_ = fresh;
}

void Session::clientHandle(const Addr& from, Pkt t, Reader& r, int64_t now) {
    if (t == Pkt::Announce && state_ == SState::Probing) {
        uint64_t nonce = r.u64(); std::string gv = r.str(), mv = r.str();
        r.u8(); r.u8(); std::string hn = cleanName(r.str());
        if (!r.ok()) return;
        host_ = Peer(); host_.addr = from; host_.name = hn; host_.lastRecv = now; haveHost_ = true;
        joinNonce_ = nonce; hostGV_ = gv; hostMV_ = mv;
        log("host encontrado: " + from.str() + " \"" + hn + "\" (jogo " + gv + ", mod " + mv + ")");
        if (gv != cfg_.gameVersion) { reject_ = Reject::BadGameVersion; state_ = SState::Rejected; sock_.close(); return; }
        if (mv != cfg_.modVersion)  { reject_ = Reject::BadModVersion;  state_ = SState::Rejected; sock_.close(); return; }
        state_ = SState::Joining; phaseStart_ = now; lastProbe_ = 0;
        return;
    }
    if (!haveHost_ || from != host_.addr) return;
    host_.lastRecv = now;
    switch (t) {
        case Pkt::JoinAccept:
            if (state_ != SState::Joining) break;
            myId_ = r.u8(); sessionId_ = r.u32(); rules_ = r.rules();
            if (!r.ok()) break;
            state_ = SState::Connected; roster_.clear(); readRoster(r);
            log("conectado como jogador " + std::to_string(myId_) + " (" + std::to_string(playerCount()) + " na sessao)");
            break;
        case Pkt::JoinReject: {
            if (state_ != SState::Joining) break;
            Reject rj = Reject(r.u8()); if (!r.ok()) break;
            if (rj == Reject::StaleNonce) { state_ = SState::Probing; lastProbe_ = 0; haveHost_ = false; break; }
            reject_ = rj; state_ = SState::Rejected; sock_.close();
            log(std::string("recusado: ") + rejectText(rj));
            break;
        }
        case Pkt::Ping: {
            uint32_t seq = r.u32(); if (!r.ok()) break;
            Writer w; w.header(Pkt::Pong); w.u32(seq); sendRaw(host_.addr, w); break;
        }
        case Pkt::Roster: if (state_ == SState::Connected) readRoster(r); break;
        case Pkt::State: {
            if (state_ != SState::Connected) break;
            uint8_t id = r.u8(); uint32_t seq = r.u32(); PlayerState s = r.state();
            auto it = roster_.find(id);
            if (!r.ok() || it == roster_.end()) break;
            if (it->second.hasState && int32_t(seq - it->second.stateSeq) <= 0) break;
            it->second.st = s; it->second.hasState = true; it->second.stateSeq = seq;
            if (onState) onState(id, s);
            break;
        }
        case Pkt::Leave: if (state_ == SState::Connected) setLost("o host encerrou a sessao"); break;
        case Pkt::Event: if (state_ == SState::Connected) handleEvent(host_.rel, host_.addr, 0, r); break;
        case Pkt::EventAck: handleAck(host_.rel, r); break;
        default: break;
    }
}

void Session::clientTick(int64_t now) {
    switch (state_) {
        case SState::Probing:
            if (now - phaseStart_ >= tm_.joinTimeoutMs) { setLost("nenhum host respondeu (confira IP, senha de rede, firewall UDP " + std::to_string(cfg_.port) + ")"); break; }
            if (now - lastProbe_ >= tm_.probeMs) {
                lastProbe_ = now; Writer w; w.header(Pkt::Probe); sendRaw(target_, w);
            }
            break;
        case SState::Joining:
            if (now - phaseStart_ >= tm_.joinTimeoutMs) { setLost("o host nao respondeu ao pedido de entrada"); break; }
            if (now - lastProbe_ >= tm_.probeMs) {
                lastProbe_ = now;
                Writer w; w.header(Pkt::JoinReq); w.u64(joinNonce_); w.str(cfg_.playerName);
                w.str(cfg_.gameVersion); w.str(cfg_.modVersion);
                w.str(makeProof(joinNonce_, cfg_.gameVersion, cfg_.modVersion));
                sendRaw(host_.addr, w);
            }
            break;
        case SState::Connected:
            if (now - host_.lastRecv >= tm_.timeoutMs) { setLost("tempo esgotado (host sumiu)"); break; }
            resend(host_.rel, host_.addr, now, false);
            if (hasLocal_ && now - lastStateSend_ >= tm_.stateMs) {
                lastStateSend_ = now; stateSeq_++;
                Writer w; w.header(Pkt::State); w.u8(myId_); w.u32(stateSeq_); w.state(local_);
                sendRaw(host_.addr, w);
            }
            break;
        default: break;
    }
}

} // namespace erl
