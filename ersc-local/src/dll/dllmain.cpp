// erlocal.dll - Seamless Local (base de rede + descoberta de versao).
// Carregada pelo Mod Engine 2 (external_dlls). NAO instala nenhum hook no jogo: so le a memoria
// do modulo (somente leitura) para procurar assinaturas, e roda a sessao de rede em outra thread.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <psapi.h>
#include <atomic>
#include <cstdio>
#include <memory>
#include <string>
#include "../common/ini.h"
#include "../core/bridge.h"
#include "../core/session.h"
#include "sigscan.h"

using namespace erl;

static const char* kModVersion = "0.2.0";

static HMODULE g_self = nullptr;
static std::atomic<bool> g_stop{false};
static FILE* g_log = nullptr;
static bool g_console = false;
static std::string g_dir;

static void modLog(const std::string& m) {
    SYSTEMTIME t; GetLocalTime(&t);
    char head[32]; snprintf(head, sizeof head, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    std::string line = std::string(head) + m + "\n";
    if (g_log) { fputs(line.c_str(), g_log); fflush(g_log); }
    if (g_console) fputs(line.c_str(), stdout);
}

static std::string toStr(unsigned long v) { return std::to_string(v); }
static std::string lowerStr(std::string s) { for (auto& c : s) c = char(tolower((unsigned char)c)); return s; }

static std::string exePath() { char b[MAX_PATH] = {0}; GetModuleFileNameA(nullptr, b, MAX_PATH); return b; }

// "1.16.1.0" a partir do recurso de versao do .exe
static std::string exeFileVersion() {
    std::string p = exePath();
    DWORD h = 0, sz = GetFileVersionInfoSizeA(p.c_str(), &h);
    if (!sz) return "unknown";
    std::string buf(sz, '\0');
    if (!GetFileVersionInfoA(p.c_str(), 0, sz, &buf[0])) return "unknown";
    VS_FIXEDFILEINFO* fi = nullptr; UINT len = 0;
    if (!VerQueryValueA(&buf[0], "\\", reinterpret_cast<LPVOID*>(&fi), &len) || !fi) return "unknown";
    char v[48];
    snprintf(v, sizeof v, "%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
    return v;
}

struct ModInfo { uint8_t* base = nullptr; size_t size = 0; uint32_t stamp = 0; };
static ModInfo mainModule() {
    ModInfo m; HMODULE h = GetModuleHandleA(nullptr);
    m.base = reinterpret_cast<uint8_t*>(h);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(m.base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return ModInfo();
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(m.base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return ModInfo();
    m.size = nt->OptionalHeader.SizeOfImage; m.stamp = nt->FileHeader.TimeDateStamp;
    return m;
}

static bool hasEacModule() {
    HMODULE mods[1024]; DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return false;
    for (DWORD i = 0; i < need / sizeof(HMODULE) && i < 1024; i++) {
        char n[MAX_PATH] = {0};
        if (GetModuleFileNameA(mods[i], n, MAX_PATH) && lowerStr(n).find("easyanticheat") != std::string::npos) return true;
    }
    return false;
}

// Varre as secoes legiveis do .exe (somente leitura). Cada acerto e contado; so vale se for UNICO.
static void runSigScan(const Ini& sigs, const std::string& fileVer, const ModInfo& m) {
    std::vector<std::string> errs;
    auto specs = loadSigSpecs(sigs, fileVer, &errs);
    for (auto& e : errs) modLog("[assinaturas] ERRO no signatures.ini: " + e);
    std::string reportPath = g_dir + "erlocal_sigreport-" + std::to_string(GetCurrentProcessId()) + ".txt";
    FILE* rep = fopen(reportPath.c_str(), "w");
    if (rep) fprintf(rep, "jogo %s (build 0x%08X, imagem %zu bytes)\n", fileVer.c_str(), m.stamp, m.size);
    if (specs.empty()) {
        modLog("[assinaturas] nenhuma assinatura em signatures.ini para a versao " + fileVer + ": nada a procurar");
        if (rep) { fprintf(rep, "nenhuma assinatura configurada\n"); fclose(rep); }
        return;
    }
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(m.base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(m.base + dos->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int usable = 0;
    for (auto& s : specs) {
        size_t total = 0; int64_t rva = -1;
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
            if (!(sec[i].Characteristics & IMAGE_SCN_MEM_READ) || (sec[i].Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
            size_t vsz = sec[i].Misc.VirtualSize; if (!vsz) continue;
            uint8_t* start = m.base + sec[i].VirtualAddress;
            MEMORY_BASIC_INFORMATION mbi;     // so le onde a memoria esta de fato comprometida e legivel
            size_t off = 0;
            while (off < vsz) {
                if (!VirtualQuery(start + off, &mbi, sizeof mbi)) break;
                size_t regionEnd = size_t(static_cast<uint8_t*>(mbi.BaseAddress) + mbi.RegionSize - start);
                size_t len = std::min(regionEnd, vsz) - off;
                bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && mbi.Protect != 0;
                if (readable && len >= s.pat.bytes.size()) {
                    SigResult r = resolveSig(s, start + off, len, sec[i].VirtualAddress + off);
                    total += r.hits; if (r.usable()) rva = r.rva;
                }
                off += len ? len : vsz;
            }
        }
        bool ok = total == 1 && rva >= 0;
        usable += ok;
        char line[200];
        if (ok) snprintf(line, sizeof line, "%s: OK  RVA=0x%llX", s.name.c_str(), (unsigned long long)rva);
        else if (total == 0) snprintf(line, sizeof line, "%s: NAO ACHADA (assinatura desatualizada para esta versao)", s.name.c_str());
        else snprintf(line, sizeof line, "%s: AMBIGUA (%zu achados) - NAO USAR", s.name.c_str(), total);
        modLog(std::string("[assinaturas] ") + line);
        if (rep) fprintf(rep, "%s\n", line);
    }
    modLog("[assinaturas] " + std::to_string(usable) + "/" + std::to_string(specs.size()) + " utilizaveis nesta versao");
    if (rep) fclose(rep);
}

static SessionConfig buildConfig(const Ini& ini, const std::string& gameVersion) {
    SessionConfig c;
    c.password = ini.get("PASSWORD", "cooppassword", "");
    c.playerName = ini.get("PLAYER", "name", "Tarnished");
    // duas instancias com a mesma config (Nucleus Co-op) teriam o mesmo nome: acrescenta o final do PID
    if (c.playerName == "Tarnished") c.playerName += "-" + toStr(GetCurrentProcessId() % 1000);
    c.gameVersion = gameVersion; c.modVersion = kModVersion;
    c.port = uint16_t(ini.getInt("NETWORK", "port", kDefaultPort));
    c.maxPlayers = ini.getInt("NETWORK", "max_players", kMaxPlayers);
    Rules& r = c.rules;
    r.allowInvaders = ini.getBool("GAMEPLAY", "allow_invaders", true);
    r.deathDebuffs = ini.getBool("GAMEPLAY", "death_debuffs", true);
    r.allowSummons = ini.getBool("GAMEPLAY", "allow_summons", true);
    r.overheadDisplay = uint8_t(ini.getInt("GAMEPLAY", "overhead_player_display", 0));
    r.enemyHealthPct = uint16_t(ini.getInt("SCALING", "enemy_health_scaling", 35));
    r.enemyDamagePct = uint16_t(ini.getInt("SCALING", "enemy_damage_scaling", 0));
    r.enemyPosturePct = uint16_t(ini.getInt("SCALING", "enemy_posture_scaling", 15));
    r.bossHealthPct = uint16_t(ini.getInt("SCALING", "boss_health_scaling", 100));
    r.bossDamagePct = uint16_t(ini.getInt("SCALING", "boss_damage_scaling", 0));
    r.bossPosturePct = uint16_t(ini.getInt("SCALING", "boss_posture_scaling", 20));
    return c;
}

static bool ownWindowFocused() {
    HWND w = GetForegroundWindow(); DWORD pid = 0;
    if (!w) return false;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}
static bool chord(int vk) { return (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) && (GetAsyncKeyState(vk) & 0x8000); }

static DWORD WINAPI mainThread(LPVOID) {
    char p[MAX_PATH] = {0}; GetModuleFileNameA(g_self, p, MAX_PATH);
    g_dir = p; g_dir = g_dir.substr(0, g_dir.find_last_of("\\/") + 1);
    g_log = fopen((g_dir + "erlocal-" + std::to_string(GetCurrentProcessId()) + ".log").c_str(), "w");

    Ini ini; bool haveIni = ini.loadFile(g_dir + "erlocal.ini");
    g_console = ini.getBool("DEBUG", "console", false);
    if (g_console && AllocConsole()) { freopen("CONOUT$", "w", stdout); SetConsoleTitleA("Seamless Local"); }

    modLog(std::string("Seamless Local ") + kModVersion + " carregado");
    modLog(haveIni ? "config: " + g_dir + "erlocal.ini" : "AVISO: erlocal.ini nao encontrado em " + g_dir + " - usando padroes (senha vazia!)");

    std::string proc = lowerStr(exePath());
    bool isGame = proc.size() >= 13 && proc.compare(proc.size() - 13, 13, "eldenring.exe") == 0;
    if (!isGame && !ini.getBool("DEBUG", "allow_any_process", false)) {
        modLog("processo " + exePath() + " nao e o eldenring.exe: encerrando sem fazer nada.");
        return 0;
    }
    if (hasEacModule()) {
        modLog("ERRO: Easy Anti-Cheat detectado neste processo. Este mod so deve rodar OFFLINE, sem EAC");
        modLog("(inicie pelo launchmod_eldenring.bat do Mod Engine 2). Nao conecte ao online oficial com mods. Encerrando.");
        MessageBeep(MB_ICONERROR);
        return 0;
    }

    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
    ModInfo mod = mainModule();
    std::string fileVer = exeFileVersion();
    char build[16]; snprintf(build, sizeof build, "%08X", mod.stamp);
    std::string gameVersion = ini.get("DEBUG", "game_version_override", fileVer + "/" + build);
    modLog("jogo: " + gameVersion + (mod.base ? "" : " (cabecalho PE ilegivel)"));

    Ini sigs; if (!sigs.loadFile(g_dir + "signatures.ini")) modLog("[assinaturas] signatures.ini nao encontrado");
    if (mod.base) runSigScan(sigs, fileVer, mod);

    std::unique_ptr<IGameBridge> bridge;
    if (ini.getBool("DEBUG", "simulate_player", false)) bridge.reset(new SimBridge(modLog, float(GetCurrentProcessId() % 7)));
    else bridge.reset(new NullBridge());
    modLog(std::string("ponte com o jogo: ") + bridge->name());
    if (!bridge->ready())
        modLog("AVISO: sem ponte com o jogo, os outros jogadores NAO aparecem no mundo. A rede e a sessao funcionam (teste conexao, senha, versao).");

    SessionConfig cfg = buildConfig(ini, gameVersion);
    if (cfg.password.empty()) modLog("AVISO: senha vazia. Defina cooppassword em erlocal.ini (igual para todos).");
    Session sess(cfg);
    sess.onLog = [](const std::string& m) { modLog("[rede] " + m); };
    sess.onPeerJoined = [](const PeerInfo& p) { modLog("[rede] + " + p.name + " (#" + std::to_string(p.id) + ")"); };
    sess.onPeerLeft = [&](uint8_t id, const std::string& why) { modLog("[rede] - jogador #" + std::to_string(id) + " (" + why + ")"); bridge->removeRemote(id); };

    std::string joinAddr = ini.get("NETWORK", "join_address", "");
    auto showIps = [&] {
        modLog("[rede] diga aos amigos (se for em outro PC) um destes IPs (UDP " + std::to_string(cfg.port) + "):");
        for (auto& a : localAddresses()) modLog("[rede]   " + a);
    };
    auto doHost = [&] {
        std::string err;
        if (!sess.startHost(&err)) { modLog("[rede] ERRO ao hospedar: " + err); return; }
        showIps();
    };
    auto doJoin = [&] { std::string err; if (!sess.startJoin(joinAddr, &err)) modLog("[rede] ERRO ao entrar: " + err); };
    auto doAuto = [&] {
        std::string err;
        if (!sess.startAuto(&err)) { modLog("[rede] ERRO no modo automatico: " + err); return; }
        if (sess.isHost()) modLog("[rede] modo automatico: esta instancia e o HOST (as outras neste PC entram sozinhas)");
        else modLog("[rede] modo automatico: ja existe um host neste PC, entrando nele");
    };
    // mode: auto (padrao; mesmo PC / Nucleus Co-op) | host | join | off (so atalhos)
    std::string mode = lowerStr(ini.get("NETWORK", "mode", "auto"));
    modLog("modo de rede: " + mode);
    if (mode == "auto") { if (joinAddr.empty()) doAuto(); else doJoin(); }
    else if (mode == "host") doHost();
    else if (mode == "join") doJoin();
    else if (mode != "off") modLog("AVISO: mode=\"" + mode + "\" desconhecido (use auto, host, join ou off)");
    modLog("atalhos (janela do jogo em foco): Ctrl+Alt+H hospedar | Ctrl+Alt+J entrar | Ctrl+Alt+L sair | Ctrl+Alt+S status");

    bool prevH = false, prevJ = false, prevL = false, prevS = false;
    ULONGLONG lastBridge = 0, lastStatus = 0; std::string lastText;
    int stopAfter = ini.getInt("DEBUG", "exit_after_seconds", 0);   // so para testes automatizados
    ULONGLONG t0 = GetTickCount64();
    while (!g_stop) {
        sess.tick();
        ULONGLONG now = GetTickCount64();
        if (stopAfter > 0 && (now - t0) > ULONGLONG(stopAfter) * 1000) { sess.leave(); modLog("exit_after_seconds atingido"); break; }
        if (ownWindowFocused()) {
            bool h = chord('H'), j = chord('J'), l = chord('L'), s = chord('S');
            if (h && !prevH) doHost();
            if (j && !prevJ) doJoin();
            if (l && !prevL) { sess.leave(); }
            if (s && !prevS) lastText.clear();   // forca imprimir o status
            prevH = h; prevJ = j; prevL = l; prevS = s;
        }
        if (now - lastBridge >= 50) {
            lastBridge = now;
            if (sess.state() == SState::Connected || sess.state() == SState::Hosting) {
                PlayerState st; if (bridge->readLocal(st)) sess.setLocalState(st);
                for (auto& pe : sess.peers()) if (pe.hasState) bridge->applyRemote(pe.id, pe.name, pe.state);
            }
        }
        std::string txt = sess.stateText();
        if (txt != lastText || (now - lastStatus) >= 30000) {   // muda de estado ou a cada 30 s
            modLog("[status] " + txt);
            lastText = txt; lastStatus = now;
        }
        Sleep(8);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst; DisableThreadLibraryCalls(inst);
        HANDLE t = CreateThread(nullptr, 0, mainThread, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_stop = true;
    }
    return TRUE;
}
