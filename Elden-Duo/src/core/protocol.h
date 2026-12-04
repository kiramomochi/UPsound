// Formato dos pacotes UDP. Tudo em little-endian, sem alinhamento.
// Toda leitura e checada: pacote truncado ou lixo nunca derruba o jogo.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace erl {

constexpr uint32_t kMagic = 0x534C5245;  // "ERLS"
constexpr uint8_t  kProto = 1;
constexpr uint16_t kDefaultPort = 38380;
constexpr int      kMaxPlayers = 6;      // host + 5, igual ao Seamless Co-op atual
constexpr size_t   kMaxPacket = 1200;    // abaixo do MTU tipico, sem fragmentar

enum class Pkt : uint8_t {
    Probe = 1, Announce = 2, JoinReq = 3, JoinAccept = 4, JoinReject = 5,
    Ping = 6, Pong = 7, State = 8, Roster = 9, Leave = 10, Event = 11, EventAck = 12,
};

enum class Reject : uint8_t {
    None = 0, BadPassword = 1, BadGameVersion = 2, BadModVersion = 3,
    Full = 4, BadProto = 5, StaleNonce = 6,
};

inline const char* rejectText(Reject r) {
    switch (r) {
        case Reject::BadPassword:    return "senha incorreta";
        case Reject::BadGameVersion: return "versao do jogo diferente da do host";
        case Reject::BadModVersion:  return "versao do mod diferente da do host";
        case Reject::Full:           return "sessao cheia";
        case Reject::BadProto:       return "protocolo incompativel";
        case Reject::StaleNonce:     return "desafio expirado (tente de novo)";
        default:                     return "motivo desconhecido";
    }
}

// Estado de um jogador, o que o jogo precisa para desenhar o outro lado.
struct PlayerState {
    float    pos[3] = {0, 0, 0};
    float    yaw = 0;
    uint32_t anim = 0;
    uint32_t hp = 0, maxHp = 0;
    uint32_t map = 0;
    uint8_t  flags = 0;   // bit0 = a cavalo, bit1 = morto
};

// Regras da sessao: quem manda e o host (igual ao ersc_settings.ini).
struct Rules {
    bool     allowInvaders = true;
    bool     deathDebuffs = true;
    bool     allowSummons = true;
    uint8_t  overheadDisplay = 0;  // 0 normal, 1 nada, 2 ping, 3 nivel, 4 mortes
    uint16_t enemyHealthPct = 35, enemyDamagePct = 0, enemyPosturePct = 15;
    uint16_t bossHealthPct = 100, bossDamagePct = 0, bossPosturePct = 20;
};

class Writer {
public:
    std::vector<uint8_t> buf;
    void u8(uint8_t v)  { buf.push_back(v); }
    void u16(uint16_t v){ u8(uint8_t(v)); u8(uint8_t(v >> 8)); }
    void u32(uint32_t v){ u16(uint16_t(v)); u16(uint16_t(v >> 16)); }
    void u64(uint64_t v){ u32(uint32_t(v)); u32(uint32_t(v >> 32)); }
    void f32(float v)   { uint32_t b; std::memcpy(&b, &v, 4); u32(b); }
    void str(const std::string& s) {
        size_t n = s.size() > 120 ? 120 : s.size();
        u8(uint8_t(n)); buf.insert(buf.end(), s.begin(), s.begin() + n);
    }
    void bytes(const std::vector<uint8_t>& b) {
        size_t n = b.size() > 400 ? 400 : b.size();
        u16(uint16_t(n)); buf.insert(buf.end(), b.begin(), b.begin() + n);
    }
    void header(Pkt t) { u32(kMagic); u8(kProto); u8(uint8_t(t)); }
    void state(const PlayerState& s) {
        for (float f : s.pos) f32(f);
        f32(s.yaw); u32(s.anim); u32(s.hp); u32(s.maxHp); u32(s.map); u8(s.flags);
    }
    void rules(const Rules& r) {
        u8(r.allowInvaders); u8(r.deathDebuffs); u8(r.allowSummons); u8(r.overheadDisplay);
        u16(r.enemyHealthPct); u16(r.enemyDamagePct); u16(r.enemyPosturePct);
        u16(r.bossHealthPct); u16(r.bossDamagePct); u16(r.bossPosturePct);
    }
};

class Reader {
public:
    Reader(const uint8_t* d, size_t n) : d_(d), n_(n) {}
    bool ok() const { return ok_; }
    size_t left() const { return ok_ ? n_ - p_ : 0; }
    uint8_t u8() { if (!need(1)) return 0; return d_[p_++]; }
    uint16_t u16() { uint16_t a = u8(); return uint16_t(a | (uint16_t(u8()) << 8)); }
    uint32_t u32() { uint32_t a = u16(); return a | (uint32_t(u16()) << 16); }
    uint64_t u64() { uint64_t a = u32(); return a | (uint64_t(u32()) << 32); }
    float f32() { uint32_t b = u32(); float f; std::memcpy(&f, &b, 4); return f; }
    std::string str() {
        uint8_t n = u8(); if (!need(n)) return {};
        std::string s(reinterpret_cast<const char*>(d_ + p_), n); p_ += n; return s;
    }
    std::vector<uint8_t> bytes() {
        uint16_t n = u16(); if (n > 400 || !need(n)) { ok_ = false; return {}; }
        std::vector<uint8_t> v(d_ + p_, d_ + p_ + n); p_ += n; return v;
    }
    PlayerState state() {
        PlayerState s;
        for (float& f : s.pos) f = f32();
        s.yaw = f32(); s.anim = u32(); s.hp = u32(); s.maxHp = u32(); s.map = u32(); s.flags = u8();
        return s;
    }
    Rules rules() {
        Rules r;
        r.allowInvaders = u8() != 0; r.deathDebuffs = u8() != 0; r.allowSummons = u8() != 0;
        r.overheadDisplay = u8();
        r.enemyHealthPct = u16(); r.enemyDamagePct = u16(); r.enemyPosturePct = u16();
        r.bossHealthPct = u16(); r.bossDamagePct = u16(); r.bossPosturePct = u16();
        return r;
    }
private:
    bool need(size_t k) { if (!ok_ || p_ + k > n_) { ok_ = false; return false; } return true; }
    const uint8_t* d_; size_t n_; size_t p_ = 0; bool ok_ = true;
};

// Escala por jogador. ASSUNCAO: o Seamless documenta "% extra por jogador" sem dar a
// formula; aqui: fator = 1 + pct/100 * (jogadores - 1). Confirme jogando e ajuste.
inline float scaleFactor(uint16_t pct, int players) {
    if (players < 1) players = 1;
    return 1.0f + (float(pct) / 100.0f) * float(players - 1);
}

} // namespace erl
