// Ponte com o jogo. A rede nao sabe nada de Elden Ring: ela so troca PlayerState.
// Quem sabe ler o jogador local e desenhar os remotos e uma IGameBridge.
#pragma once
#include <cmath>
#include <functional>
#include <string>
#include "protocol.h"

namespace erl {

class IGameBridge {
public:
    virtual ~IGameBridge() = default;
    virtual const char* name() const = 0;
    // true quando consegue ler o jogador local e escrever os remotos.
    virtual bool ready() const = 0;
    virtual bool readLocal(PlayerState& out) = 0;
    virtual void applyRemote(uint8_t id, const std::string& name, const PlayerState& st) = 0;
    virtual void removeRemote(uint8_t id) = 0;
};

// Sem assinaturas validadas: nao toca em nada do jogo. A rede funciona, o mundo nao muda.
class NullBridge : public IGameBridge {
public:
    const char* name() const override { return "null (sem acesso ao jogo)"; }
    bool ready() const override { return false; }
    bool readLocal(PlayerState&) override { return false; }
    void applyRemote(uint8_t, const std::string&, const PlayerState&) override {}
    void removeRemote(uint8_t) override {}
};

// Jogador "falso" que anda em circulo, para provar a rede de ponta a ponta sem o jogo.
class SimBridge : public IGameBridge {
public:
    using LogFn = std::function<void(const std::string&)>;
    explicit SimBridge(LogFn log = nullptr, float phase = 0) : log_(std::move(log)), phase_(phase) {}
    const char* name() const override { return "simulada (circulo)"; }
    bool ready() const override { return true; }
    bool readLocal(PlayerState& o) override {
        t_ += 0.05f;
        o.pos[0] = 10.0f * std::cos(t_ + phase_); o.pos[1] = 0; o.pos[2] = 10.0f * std::sin(t_ + phase_);
        o.yaw = t_; o.anim = 1; o.hp = 500; o.maxHp = 500; o.map = 0x3C000000; o.flags = 0;
        return true;
    }
    void applyRemote(uint8_t id, const std::string& name, const PlayerState& st) override {
        applied++;
        last = st;
        if (log_ && (applied % 100) == 1) {
            char b[160];
            snprintf(b, sizeof b, "[ponte] jogador %u (%s) em (%.1f, %.1f, %.1f) hp=%u", id, name.c_str(),
                     st.pos[0], st.pos[1], st.pos[2], st.hp);
            log_(b);
        }
    }
    void removeRemote(uint8_t id) override { if (log_) log_("[ponte] jogador " + std::to_string(id) + " removido"); }
    int applied = 0;
    PlayerState last;
private:
    LogFn log_; float t_ = 0; float phase_;
};

} // namespace erl
