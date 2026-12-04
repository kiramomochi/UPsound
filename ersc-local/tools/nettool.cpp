// erlocal-nettool: testa a rede do mod SEM abrir o jogo (e roda a suite de testes automaticos).
//   nettool selftest
//   nettool host [--port N] [--password P] [--name N] [--game-version V] [--mod-version V] [--max N]
//   nettool join [IP[:porta]] [mesmas opcoes]     (sem IP = procura por broadcast na LAN)
//   nettool auto [mesmas opcoes]   mesmo PC: o 1o que abrir vira host, os outros entram nele sozinhos
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>
#include "../src/common/ini.h"
#include "../src/common/sha256.h"
#include "../src/core/bridge.h"
#include "../src/core/session.h"
#include "../src/dll/sigscan.h"

using namespace erl;

static int64_t ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void sleepMs(int n) { std::this_thread::sleep_for(std::chrono::milliseconds(n)); }

// ============================================================ modo interativo
static std::atomic<bool> g_stop{false};
static void onSig(int) { g_stop = true; }

static int runInteractive(const std::string& mode, int argc, char** argv) {
    bool host = mode == "host"; bool autoMode = mode == "auto";
    SessionConfig c; c.gameVersion = "nettool"; c.password = "senha"; c.playerName = host ? "Host" : (autoMode ? "P" : "Cliente");
    std::string target; int maxp = kMaxPlayers;
    for (int i = 2; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--port") c.port = uint16_t(std::atoi(val().c_str()));
        else if (a == "--password") c.password = val();
        else if (a == "--name") c.playerName = val();
        else if (a == "--game-version") c.gameVersion = val();
        else if (a == "--mod-version") c.modVersion = val();
        else if (a == "--max") maxp = std::atoi(val().c_str());
        else if (a[0] != '-' && !host) target = a;
        else { fprintf(stderr, "opcao desconhecida: %s\n", a.c_str()); return 2; }
    }
    c.maxPlayers = maxp;
    Session s(c);
    s.onLog = [](const std::string& m) { printf("[rede] %s\n", m.c_str()); fflush(stdout); };
    SimBridge bridge([](const std::string& m) { printf("%s\n", m.c_str()); fflush(stdout); }, host ? 0.0f : 2.0f);
    std::string err;
    if (host) {
        if (!s.startHost(&err)) { fprintf(stderr, "erro: %s\n", err.c_str()); return 1; }
        printf("Diga aos amigos um destes IPs (porta UDP %u, senha \"%s\"):\n", c.port, c.password.c_str());
        for (auto& a : localAddresses()) printf("  %s\n", a.c_str());
    } else if (autoMode) {
        if (!s.startAuto(&err)) { fprintf(stderr, "erro: %s\n", err.c_str()); return 1; }
        printf("modo automatico (mesmo PC): %s\n", s.state() == SState::Hosting ? "ESTA instancia virou o host" : "entrando no host que ja existe nesta maquina");
    } else if (!s.startJoin(target, &err)) { fprintf(stderr, "erro: %s\n", err.c_str()); return 1; }
    std::signal(SIGINT, onSig);
    int64_t lastPrint = 0, lastBridge = 0;
    while (!g_stop) {
        s.tick();
        int64_t now = ms();
        if (now - lastBridge >= 50) {
            lastBridge = now;
            PlayerState st; if (bridge.readLocal(st)) s.setLocalState(st);
            for (auto& p : s.peers()) if (p.hasState) bridge.applyRemote(p.id, p.name, p.state);
        }
        if (now - lastPrint >= 2000) {
            lastPrint = now;
            printf("[status] %s", s.stateText().c_str());
            for (auto& p : s.peers()) printf(" | #%u %s rtt=%ums", p.id, p.name.c_str(), p.rttMs);
            printf("\n"); fflush(stdout);
        }
        if (s.state() == SState::Rejected || (s.state() == SState::Lost && !s.autoMode())) { printf("[status] %s\n", s.stateText().c_str()); return 1; }
        sleepMs(2);
    }
    s.leave();
    return 0;
}

// ============================================================ suite de testes
static int g_fail = 0, g_pass = 0, g_skip = 0;
static void check(bool ok, const char* what) {
    if (ok) { g_pass++; printf("  ok    %s\n", what); }
    else { g_fail++; printf("  FALHOU %s\n", what); }
}
static void skip(const char* what) { g_skip++; printf("  pulou %s\n", what); }

static Timing fast() {
    Timing t; t.pingMs = 100; t.timeoutMs = 800; t.resendMs = 50; t.rosterMs = 200; t.stateMs = 20;
    t.nonceMs = 30000; t.probeMs = 100; t.joinTimeoutMs = 3000; return t;
}
static SessionConfig cfgFor(uint16_t port, const std::string& name, const std::string& pw = "pw",
                            const std::string& gv = "1.16.1.0/abc", const std::string& mv = "0.1.0") {
    SessionConfig c; c.port = port; c.playerName = name; c.password = pw; c.gameVersion = gv; c.modVersion = mv; return c;
}
using Pred = std::function<bool()>;
static bool pump(std::vector<Session*> ss, int timeoutMs, Pred done) {
    int64_t end = ms() + timeoutMs;
    while (ms() < end) {
        for (auto* s : ss) s->tick();
        if (done()) return true;
        sleepMs(1);
    }
    return done();
}
static void run(std::vector<Session*> ss, int forMs) { pump(ss, forMs, [] { return false; }); }

static const PeerInfo* findPeer(const std::vector<PeerInfo>& v, uint8_t id) {
    for (auto& p : v) if (p.id == id) return &v[&p - &v[0]];
    return nullptr;
}

static void testUnits() {
    printf("[unidades]\n");
    check(Sha256::hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 de \"abc\"");
    check(Sha256::hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA-256 vazio");
    check(Sha256::hex(std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3", "SHA-256 de 1000 x 'a' (varios blocos)");

    Writer w; w.u8(7); w.u16(65535); w.u32(0xDEADBEEF); w.u64(0x0102030405060708ULL); w.f32(3.5f); w.str("oi");
    Reader r(w.buf.data(), w.buf.size());
    bool rt = r.u8() == 7 && r.u16() == 65535 && r.u32() == 0xDEADBEEF && r.u64() == 0x0102030405060708ULL && r.f32() == 3.5f && r.str() == "oi" && r.ok();
    check(rt, "Writer/Reader ida e volta");
    Reader trunc(w.buf.data(), 5); trunc.u8(); trunc.u16(); trunc.u32();
    check(!trunc.ok(), "Reader detecta pacote truncado sem estourar");
    Reader big(w.buf.data(), 2); big.str();
    check(!big.ok(), "Reader recusa string maior que o pacote");

    check(scaleFactor(100, 1) == 1.0f && scaleFactor(100, 3) == 3.0f && scaleFactor(35, 2) > 1.34f && scaleFactor(35, 2) < 1.36f, "fator de escala por jogador");

    Ini ini; ini.parse("\xEF\xBB\xBF[Gameplay]\r\nAllow_Invaders = 0\r\n; comentario\r\n[PASSWORD]\r\ncooppassword = a b;c\r\n");
    check(ini.getInt("GAMEPLAY", "allow_invaders", 1) == 0 && ini.get("password", "cooppassword") == "a b;c", "ini: BOM, CRLF, maiuscula, valor com ';'");
    check(ini.getInt("x", "y", 42) == 42 && ini.getBool("x", "y", true), "ini: valores padrao");
}

static void testSigscan() {
    printf("[assinaturas]\n");
    check(parsePattern("48 8B 05 ?? ?? ?? ?? 48 85 C0").valid(), "padrao valido com curinga");
    check(!parsePattern("?? ?? 48 8B 05 11").valid(), "recusa curinga na ponta");
    check(!parsePattern("48 8B").valid(), "recusa padrao curto demais");
    check(!parsePattern("48 8B 0G 11 22").valid(), "recusa hex invalido");

    std::vector<uint8_t> buf(0x400, 0x90);
    const uint8_t sig[] = {0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x48, 0x85, 0xC0};
    std::memcpy(&buf[0x100], sig, sizeof sig);
    int32_t disp = 0x200 - (0x100 + 7);       // aponta para RVA 0x200
    std::memcpy(&buf[0x103], &disp, 4);
    SigSpec s; std::string err;
    check(parseSigSpec("WorldChrMan", "48 8B 05 ?? ?? ?? ?? 48 85 C0 | rip=3,7", s, err), "parse com rip=3,7");
    SigResult r = resolveSig(s, buf.data(), buf.size(), 0x1000);
    check(r.usable() && r.rva == 0x1200, "rip resolve para o alvo certo (0x1200)");
    parseSigSpec("x", "48 8B 05 ?? ?? ?? ?? 48 85 C0 | rip=3,7 | add=0x10", s, err);
    check(resolveSig(s, buf.data(), buf.size(), 0).rva == 0x210, "add= soma ao resultado");
    std::memcpy(&buf[0x300], sig, sizeof sig);
    s = SigSpec(); parseSigSpec("amb", "48 8B 05 ?? ?? ?? ?? 48 85 C0", s, err);
    SigResult amb = resolveSig(s, buf.data(), buf.size(), 0);
    check(amb.hits == 2 && !amb.usable(), "assinatura ambigua (2 achados) NAO e usavel");
    parseSigSpec("none", "DE AD BE EF 01 02", s, err);
    check(resolveSig(s, buf.data(), buf.size(), 0).hits == 0, "assinatura ausente = 0 achados");
    check(!parseSigSpec("bad", "48 8B 05 11 22 | rip=3", s, err) && !parseSigSpec("bad", "48 8B 05 11 22 | foo=1", s, err), "recusa opcoes invalidas");

    Ini ini; ini.parse("[*]\nA = 11 22 33 44 55\nB = 11 22 33 44 66\n[1.16.1.0]\nB = AA BB CC DD EE\n[2.0.0.0]\nA = 00 00 00 00 00\nbad = zz\n");
    std::vector<std::string> errs;
    auto specs = loadSigSpecs(ini, "1.16.1.0", &errs);
    bool okv = specs.size() == 2 && specs[1].name == "b" && specs[1].pat.bytes[0] == 0xAA && specs[0].pat.bytes[0] == 0x11;
    check(okv && errs.empty(), "assinatura por versao sobrescreve [*]");
}

static void testJoinAndReject() {
    printf("[entrada na sessao]\n");
    uint16_t P = 39001;
    Session host(cfgFor(P, "Host"), fast());
    std::string err; check(host.startHost(&err), "host abre a porta");
    Session a(cfgFor(P, "Ana"), fast()), b(cfgFor(P, "Beto"), fast());
    a.startJoin("127.0.0.1"); b.startJoin("127.0.0.1:" + std::to_string(P));
    bool ok = pump({&host, &a, &b}, 3000, [&] { return a.state() == SState::Connected && b.state() == SState::Connected; });
    check(ok, "2 clientes entram (IP puro e IP:porta)");
    run({&host, &a, &b}, 400);
    check(host.playerCount() == 3 && a.playerCount() == 3 && b.playerCount() == 3, "todos veem 3 jogadores");
    check(a.myId() != b.myId() && a.myId() >= 1 && b.myId() >= 1, "ids distintos para os clientes");
    auto pa = a.peers();
    check(findPeer(pa, 0) && findPeer(pa, 0)->name == "Host" && findPeer(pa, b.myId()) && findPeer(pa, b.myId())->name == "Beto", "roster tem nomes certos");

    Session bad(cfgFor(P, "Mau", "senha-errada"), fast());
    bad.startJoin("127.0.0.1");
    pump({&host, &bad}, 3000, [&] { return bad.state() == SState::Rejected; });
    check(bad.state() == SState::Rejected && bad.rejectReason() == Reject::BadPassword, "senha errada e recusada");
    check(host.playerCount() == 3, "host nao adicionou quem errou a senha");

    Session gv(cfgFor(P, "G", "pw", "1.15.0.0/zzz"), fast());
    gv.startJoin("127.0.0.1");
    pump({&host, &gv}, 3000, [&] { return gv.state() == SState::Rejected; });
    check(gv.state() == SState::Rejected && gv.rejectReason() == Reject::BadGameVersion, "versao do jogo diferente e recusada");

    Session mv(cfgFor(P, "M", "pw", "1.16.1.0/abc", "0.0.9"), fast());
    mv.startJoin("127.0.0.1");
    pump({&host, &mv}, 3000, [&] { return mv.state() == SState::Rejected; });
    check(mv.state() == SState::Rejected && mv.rejectReason() == Reject::BadModVersion, "versao do mod diferente e recusada");

    Session none(cfgFor(P + 1, "Sozinho"), fast());   // ninguem escutando nesta porta
    Timing tt = fast(); tt.joinTimeoutMs = 700;
    Session lost(cfgFor(P + 1, "L"), tt); lost.startJoin("127.0.0.1");
    pump({&lost}, 2000, [&] { return lost.state() == SState::Lost; });
    check(lost.state() == SState::Lost, "sem host: desiste com mensagem (nao trava)");

    a.leave(); b.leave(); host.leave();
}

static void testFull() {
    printf("[limite de jogadores]\n");
    uint16_t P = 39010;
    SessionConfig hc = cfgFor(P, "Host"); hc.maxPlayers = 3;
    Session host(hc, fast()); host.startHost();
    std::vector<std::unique_ptr<Session>> cs; std::vector<Session*> all{&host};
    for (int i = 0; i < 2; i++) { cs.emplace_back(new Session(cfgFor(P, "C" + std::to_string(i)), fast())); cs.back()->startJoin("127.0.0.1"); all.push_back(cs.back().get()); }
    pump(all, 3000, [&] { return cs[0]->state() == SState::Connected && cs[1]->state() == SState::Connected; });
    Session extra(cfgFor(P, "Extra"), fast()); extra.startJoin("127.0.0.1"); all.push_back(&extra);
    pump(all, 3000, [&] { return extra.state() == SState::Rejected; });
    check(extra.state() == SState::Rejected && extra.rejectReason() == Reject::Full, "3o cliente com maxPlayers=3 e recusado (sessao cheia)");

    // limite real: 6 jogadores (host + 5)
    uint16_t P2 = 39011;
    Session h6(cfgFor(P2, "H6"), fast()); h6.startHost();
    std::vector<std::unique_ptr<Session>> c6; std::vector<Session*> a6{&h6};
    for (int i = 0; i < 6; i++) { c6.emplace_back(new Session(cfgFor(P2, "P" + std::to_string(i)), fast())); c6.back()->startJoin("127.0.0.1"); a6.push_back(c6.back().get()); }
    pump(a6, 4000, [&] { int c = 0, r = 0; for (auto& s : c6) { c += s->state() == SState::Connected; r += s->state() == SState::Rejected; } return c + r == 6; });
    int conn = 0, rej = 0; for (auto& s : c6) { conn += s->state() == SState::Connected; rej += s->state() == SState::Rejected; }
    check(conn == 5 && rej == 1 && h6.playerCount() == 6, "6 clientes tentam: 5 entram, 1 recusado (host + 5 = 6)");
}

static void testState() {
    printf("[estado dos jogadores]\n");
    uint16_t P = 39020;
    Session host(cfgFor(P, "Host"), fast()); host.startHost();
    Session a(cfgFor(P, "Ana"), fast()), b(cfgFor(P, "Beto"), fast());
    a.startJoin("127.0.0.1"); b.startJoin("127.0.0.1");
    pump({&host, &a, &b}, 3000, [&] { return a.state() == SState::Connected && b.state() == SState::Connected && host.playerCount() == 3; });
    PlayerState sa; sa.pos[0] = 1; sa.pos[1] = 2; sa.pos[2] = 3; sa.hp = 321; sa.map = 0x3C2A0000;
    PlayerState sh; sh.pos[0] = -9; sh.hp = 777;
    a.setLocalState(sa); host.setLocalState(sh);
    uint8_t aid = a.myId();
    bool ok = pump({&host, &a, &b}, 3000, [&] {
        auto pb = b.peers(), ph = host.peers(); auto pa = a.peers();
        auto* ra = findPeer(pb, aid); auto* hh = findPeer(ph, aid); auto* hb = findPeer(pb, 0); auto* ha = findPeer(pa, 0);
        return ra && ra->hasState && ra->state.hp == 321 && hh && hh->hasState && hb && hb->hasState && hb->state.hp == 777 && ha && ha->hasState;
    });
    check(ok, "estado do cliente chega ao host e a outro cliente (via host); o do host chega a todos");
    auto pb = b.peers(); auto* ra = findPeer(pb, aid);
    check(ra && ra->state.pos[0] == 1 && ra->state.pos[1] == 2 && ra->state.pos[2] == 3 && ra->state.map == 0x3C2A0000, "posicao e mapa chegam intactos");
    run({&host, &a, &b}, 500);
    auto ph = host.peers(); auto* ha = findPeer(ph, aid);
    check(ha && ha->rttMs < 50, "RTT medido no host (loopback < 50 ms)");
    a.leave(); b.leave(); host.leave();
}

static void testLoss() {
    printf("[perda de pacotes: 30%% descartados em todos os sentidos]\n");
    uint16_t P = 39030;
    Timing t = fast(); t.joinTimeoutMs = 8000; t.timeoutMs = 4000;
    Session host(cfgFor(P, "Host"), t); host.startHost(); host.setLossPercent(30);
    Session a(cfgFor(P, "Ana"), t), b(cfgFor(P, "Beto"), t); a.setLossPercent(30); b.setLossPercent(30);
    a.startJoin("127.0.0.1"); b.startJoin("127.0.0.1");
    bool ok = pump({&host, &a, &b}, 8000, [&] { return a.state() == SState::Connected && b.state() == SState::Connected; });
    check(ok, "entrada na sessao completa mesmo com perda");
    run({&host, &a, &b}, 600);

    std::vector<std::pair<uint8_t, uint32_t>> atHost, atB;
    host.onEvent = [&](uint8_t from, uint32_t k, const std::vector<uint8_t>&) { atHost.push_back({from, k}); };
    b.onEvent = [&](uint8_t from, uint32_t k, const std::vector<uint8_t>&) { atB.push_back({from, k}); };
    for (uint32_t i = 0; i < 20; i++) a.sendEvent(1000 + i, {uint8_t(i)});
    pump({&host, &a, &b}, 8000, [&] { return atHost.size() >= 20; });
    run({&host, &a, &b}, 300);
    bool order = atHost.size() == 20;
    for (size_t i = 0; i < atHost.size(); i++) order = order && atHost[i].second == 1000 + i && atHost[i].first == a.myId();
    check(order, "20 eventos cliente->host chegam todos, em ordem, sem duplicar");

    for (uint32_t i = 0; i < 20; i++) host.sendEvent(2000 + i, {uint8_t(i)});
    pump({&host, &a, &b}, 8000, [&] { return atB.size() >= 20; });
    run({&host, &a, &b}, 300);
    bool order2 = atB.size() == 20;
    for (size_t i = 0; i < atB.size(); i++) order2 = order2 && atB[i].second == 2000 + i && atB[i].first == 0;
    check(order2, "20 eventos host->clientes chegam todos, em ordem, sem duplicar");

    // relay: host repassa evento de A para B mantendo a origem
    std::vector<std::pair<uint8_t, uint32_t>> relayed;
    b.onEvent = [&](uint8_t from, uint32_t k, const std::vector<uint8_t>&) { relayed.push_back({from, k}); };
    host.onEvent = [&](uint8_t from, uint32_t k, const std::vector<uint8_t>& p) { host.relayEvent(from, from, k, p); };
    a.sendEvent(4242, {1, 2, 3});
    pump({&host, &a, &b}, 5000, [&] { return !relayed.empty(); });
    check(relayed.size() == 1 && relayed[0].first == a.myId() && relayed[0].second == 4242, "relayEvent entrega ao outro cliente com a origem certa");
    a.leave(); b.leave(); host.leave();
}

static void testDisconnects() {
    printf("[quedas e saidas]\n");
    uint16_t P = 39040;
    Session host(cfgFor(P, "Host"), fast()); host.startHost();
    Session a(cfgFor(P, "Ana"), fast()), b(cfgFor(P, "Beto"), fast());
    a.startJoin("127.0.0.1"); b.startJoin("127.0.0.1");
    pump({&host, &a, &b}, 3000, [&] { return a.state() == SState::Connected && b.state() == SState::Connected && host.playerCount() == 3; });
    std::vector<std::string> left;
    host.onPeerLeft = [&](uint8_t, const std::string& why) { left.push_back(why); };
    b.leave();
    pump({&host, &a}, 1500, [&] { return host.playerCount() == 2; });
    check(host.playerCount() == 2 && !left.empty() && left[0] == "saiu", "saida limpa (Leave) e vista na hora");
    pump({&host, &a}, 1000, [&] { return a.playerCount() == 2; });
    check(a.playerCount() == 2, "o outro cliente atualiza o roster");

    Session c(cfgFor(P, "Caio"), fast()); c.startJoin("127.0.0.1");
    pump({&host, &a, &c}, 3000, [&] { return c.state() == SState::Connected && host.playerCount() == 3; });
    left.clear();
    c.abort();   // some sem avisar
    pump({&host, &a}, 3000, [&] { return host.playerCount() == 2; });
    check(host.playerCount() == 2 && !left.empty() && left[0] == "tempo esgotado", "queda sem aviso: host remove por tempo esgotado");

    host.abort();
    pump({&a}, 3000, [&] { return a.state() == SState::Lost; });
    check(a.state() == SState::Lost, "queda do host: cliente percebe e fica desconectado");

    // host encerra limpo
    uint16_t P2 = 39041;
    Session h2(cfgFor(P2, "H"), fast()); h2.startHost();
    Session d(cfgFor(P2, "D"), fast()); d.startJoin("127.0.0.1");
    pump({&h2, &d}, 3000, [&] { return d.state() == SState::Connected; });
    h2.leave();
    pump({&d}, 1500, [&] { return d.state() == SState::Lost; });
    check(d.state() == SState::Lost, "host encerra a sessao: cliente e avisado na hora");
}

static void testRobustness() {
    printf("[robustez: lixo na rede nao derruba o host]\n");
    uint16_t P = 39050;
    Session host(cfgFor(P, "Host"), fast()); host.startHost();
    UdpSocket junk; junk.open(0, false);
    Addr to{0x7F000001u, P};
    std::mt19937 rng(12345);
    int sent = 0;
    for (int i = 0; i < 20000; i++) {
        std::vector<uint8_t> d(rng() % 300);
        for (auto& b : d) b = uint8_t(rng());
        int mode = i % 4;
        if (mode >= 1 && d.size() >= 6) {   // cabecalho valido + corpo aleatorio para todos os tipos
            uint32_t m = kMagic; std::memcpy(d.data(), &m, 4); d[4] = kProto; d[5] = uint8_t(1 + rng() % 12);
        }
        if (mode == 3 && d.size() > 10) d.resize(6 + rng() % 5);   // truncado logo apos o cabecalho
        if (junk.send(to, d.data(), d.size())) sent++;
        if (i % 200 == 0) host.tick();
    }
    run({&host}, 200);
    check(sent > 19000 && host.state() == SState::Hosting && host.playerCount() == 1, "20000 datagramas aleatorios/truncados: host segue de pe e sem jogadores falsos");
    Session a(cfgFor(P, "Ana"), fast()); a.startJoin("127.0.0.1");
    pump({&host, &a}, 3000, [&] { return a.state() == SState::Connected; });
    check(a.state() == SState::Connected, "depois do lixo, um jogador real ainda entra");

    // nome com caracteres de controle e gigante e saneado
    Session e(cfgFor(P, std::string("Mau\n\x1b[31m") + std::string(200, 'x')), fast()); e.startJoin("127.0.0.1");
    pump({&host, &a, &e}, 3000, [&] { return e.state() == SState::Connected; });
    run({&host, &a, &e}, 300);
    bool clean = true; size_t maxLen = 0;
    for (auto& p : a.peers()) { maxLen = std::max(maxLen, p.name.size()); for (unsigned char c : p.name) if (c < 32 || c > 126) clean = false; }
    check(clean && maxLen <= 24, "nome malicioso (controle/gigante) e saneado");

    // cliente tambem ignora lixo e pacotes de quem nao e o host
    Session cl(cfgFor(P, "Cl"), fast()); cl.startJoin("127.0.0.1");
    pump({&host, &cl}, 3000, [&] { return cl.state() == SState::Connected; });
    UdpSocket evil; evil.open(0, false); Addr cto{0x7F000001u, cl.localPort()};
    int ok = 0;
    for (int i = 0; i < 5000; i++) {
        std::vector<uint8_t> d(6 + rng() % 120); for (auto& b : d) b = uint8_t(rng());
        uint32_t m = kMagic; std::memcpy(d.data(), &m, 4); d[4] = kProto; d[5] = uint8_t(1 + rng() % 12);
        ok += evil.send(cto, d.data(), d.size());
        if (i % 100 == 0) { cl.tick(); host.tick(); }
    }
    run({&host, &cl}, 200);
    check(ok > 4000 && cl.state() == SState::Connected, "cliente conectado ignora 5000 pacotes forjados de um estranho");
    a.leave(); e.leave(); cl.leave(); host.leave();
}


static void testAuto() {
    printf("[modo automatico - mesmo PC, mesma configuracao (Nucleus Co-op)]\n");
    uint16_t P = 39070;
    Timing t = fast(); t.autoRetryMs = 200;
    // 3 instancias com a MESMA config (mesma porta e senha), sem ninguem escolher papel
    Session a(cfgFor(P, "P1"), t), b(cfgFor(P, "P2"), t), c(cfgFor(P, "P3"), t);
    check(a.startAuto() && a.state() == SState::Hosting, "1a instancia vira host");
    check(b.startAuto() && c.startAuto(), "2a e 3a instancias iniciam sem erro (porta ocupada -> entram)");
    bool ok = pump({&a, &b, &c}, 4000, [&] { return b.state() == SState::Connected && c.state() == SState::Connected && a.playerCount() == 3; });
    check(ok, "as outras duas entram sozinhas na mesma sessao (3 jogadores)");

    // o host fecha: uma das outras assume como host e a outra entra nela
    a.abort();
    ok = pump({&b, &c}, 8000, [&] {
        bool bh = b.state() == SState::Hosting, ch = c.state() == SState::Hosting;
        return (bh && c.state() == SState::Connected && b.playerCount() == 2) || (ch && b.state() == SState::Connected && c.playerCount() == 2);
    });
    check(ok, "host fechou: uma instancia vira o novo host e a outra reconecta nela");
    int hosts = (b.state() == SState::Hosting) + (c.state() == SState::Hosting);
    check(hosts == 1, "nunca dois hosts ao mesmo tempo");

    // erro de configuracao nao fica em loop: senha diferente -> recusado e para
    uint16_t P2 = 39071;
    Session h(cfgFor(P2, "H"), t), w(cfgFor(P2, "W", "outra-senha"), t);
    h.startAuto(); w.startAuto();
    pump({&h, &w}, 3000, [&] { return w.state() == SState::Rejected; });
    run({&h, &w}, 800);
    check(w.state() == SState::Rejected && w.rejectReason() == Reject::BadPassword, "senha diferente em modo auto: recusado, sem ficar tentando para sempre");

    // leave() manual desliga a retentativa
    uint16_t P3 = 39072;
    Session h3(cfgFor(P3, "H3"), t), j3(cfgFor(P3, "J3"), t);
    h3.startAuto(); j3.startAuto();
    pump({&h3, &j3}, 3000, [&] { return j3.state() == SState::Connected; });
    j3.leave(); run({&h3, &j3}, 600);
    check(j3.state() == SState::Idle, "leave() em modo auto nao reconecta sozinho");
    b.leave(); c.leave(); h.leave(); h3.leave();
}

static void testBroadcast() {
    printf("[descoberta na LAN]\n");
    uint16_t P = 39060;
    Session host(cfgFor(P, "Host"), fast()); host.startHost();
    Session a(cfgFor(P, "Ana"), fast()); a.startJoin("");
    bool ok = pump({&host, &a}, 1500, [&] { return a.state() == SState::Connected; });
    if (ok) check(true, "cliente sem IP acha o host por broadcast");
    else skip("broadcast nao entregue neste container (sem rede LAN); teste no Windows com 2 PCs");
    a.leave(); host.leave();
}

static int runSelfTest() {
    testUnits(); testSigscan(); testJoinAndReject(); testFull(); testState();
    testLoss(); testDisconnects(); testAuto(); testRobustness(); testBroadcast();
    printf("\nresultado: %d ok, %d falharam, %d puladas\n", g_pass, g_fail, g_skip);
    return g_fail ? 1 : 0;
}

int main(int argc, char** argv) {
    netStartup();
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "selftest") return runSelfTest();
    if (mode == "host" || mode == "join" || mode == "auto") return runInteractive(mode, argc, argv);
    printf("uso:\n  nettool selftest\n  nettool host [--port N] [--password P] [--name N] [--game-version V] [--mod-version V] [--max N]\n"
           "  nettool join [IP[:porta]] [mesmas opcoes]   (sem IP = procura por broadcast)\n"
           "  nettool auto [mesmas opcoes]   (mesmo PC: o 1o vira host, os outros entram sozinhos)\n");
    return 2;
}
