// Varredura de assinaturas (AOB) com curingas. E o que permite achar funcoes e globais do jogo
// sem endereco fixo, em qualquer versao: se a assinatura acha exatamente 1 lugar, serve.
// Portavel (sem Windows) para poder ser testado no Linux.
#pragma once
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>
#include "../common/ini.h"

namespace erl {

struct Pattern {
    std::vector<uint8_t> bytes, mask;   // mask: 1 = byte exato, 0 = curinga
    bool valid() const { return !bytes.empty(); }
};

// "48 8B 05 ?? ?? ?? ?? 48 85 C0"  ('?' ou '??' = curinga)
inline Pattern parsePattern(const std::string& s) {
    Pattern p; std::istringstream in(s); std::string tok;
    while (in >> tok) {
        if (tok == "?" || tok == "??") { p.bytes.push_back(0); p.mask.push_back(0); continue; }
        if (tok.size() != 2 || !std::isxdigit((unsigned char)tok[0]) || !std::isxdigit((unsigned char)tok[1])) return Pattern();
        p.bytes.push_back(uint8_t(std::stoi(tok, nullptr, 16))); p.mask.push_back(1);
    }
    // precisa ter pelo menos 4 bytes exatos, senao casa em qualquer lugar
    size_t exact = 0; for (auto m : p.mask) exact += m;
    if (exact < 4 || p.mask.front() == 0 || p.mask.back() == 0) return Pattern();
    return p;
}

inline std::vector<size_t> scanBuffer(const uint8_t* base, size_t size, const Pattern& p, size_t maxHits = 8) {
    std::vector<size_t> hits;
    if (!p.valid() || size < p.bytes.size()) return hits;
    size_t n = p.bytes.size(), last = size - n;
    for (size_t i = 0; i <= last && hits.size() < maxHits; i++) {
        if (base[i] != p.bytes[0]) continue;
        bool ok = true;
        for (size_t j = 1; j < n; j++) if (p.mask[j] && base[i + j] != p.bytes[j]) { ok = false; break; }
        if (ok) hits.push_back(i);
    }
    return hits;
}

// "padrao | rip=3,7 | add=16"
//   rip=D,L : o resultado e um endereco relativo a RIP: le int32 em (achado+D), alvo = achado+L+disp
//   add=N   : soma N ao resultado (apos o rip)
struct SigSpec {
    std::string name;
    Pattern pat;
    int ripDisp = -1, ripLen = 0;
    int64_t add = 0;
    std::string raw;
};

inline bool parseSigSpec(const std::string& name, const std::string& value, SigSpec& out, std::string& err) {
    out = SigSpec(); out.name = name; out.raw = value;
    std::vector<std::string> parts; std::string cur;
    for (char c : value) { if (c == '|') { parts.push_back(cur); cur.clear(); } else cur += c; }
    parts.push_back(cur);
    out.pat = parsePattern(trim(parts[0]));
    if (!out.pat.valid()) { err = "padrao invalido (use bytes hex e ??; minimo 4 bytes exatos; sem curinga nas pontas)"; return false; }
    for (size_t i = 1; i < parts.size(); i++) {
        std::string o = trim(parts[i]);
        if (o.compare(0, 4, "rip=") == 0) {
            size_t c = o.find(',');
            if (c == std::string::npos) { err = "rip= precisa de dois numeros: rip=3,7"; return false; }
            try { out.ripDisp = std::stoi(o.substr(4, c - 4)); out.ripLen = std::stoi(o.substr(c + 1)); }
            catch (...) { err = "rip= invalido"; return false; }
            if (out.ripDisp < 0 || out.ripLen < out.ripDisp + 4 || size_t(out.ripLen) > 32) { err = "rip= fora do esperado"; return false; }
        } else if (o.compare(0, 4, "add=") == 0) {
            try { out.add = std::stoll(o.substr(4), nullptr, 0); } catch (...) { err = "add= invalido"; return false; }
        } else if (!o.empty()) { err = "opcao desconhecida: " + o; return false; }
    }
    return true;
}

struct SigResult {
    std::string name;
    size_t hits = 0;          // quantos lugares casaram (0 = nao achou; >1 = ambigua, NAO usar)
    int64_t rva = -1;         // resultado final, relativo ao inicio do modulo
    bool usable() const { return hits == 1 && rva >= 0; }
};

// 'view' = bytes do modulo mapeados (base = endereco do modulo na memoria; so para calcular RVA).
inline SigResult resolveSig(const SigSpec& s, const uint8_t* view, size_t viewSize, size_t viewRva) {
    SigResult r; r.name = s.name;
    auto hits = scanBuffer(view, viewSize, s.pat, 4);
    r.hits = hits.size();
    if (hits.size() != 1) return r;
    size_t at = hits[0];
    int64_t rva = int64_t(viewRva + at);
    if (s.ripDisp >= 0) {
        if (at + size_t(s.ripDisp) + 4 > viewSize) { r.hits = 0; return r; }
        int32_t disp; std::memcpy(&disp, view + at + s.ripDisp, 4);
        rva = int64_t(viewRva + at) + s.ripLen + disp;
    }
    r.rva = rva + s.add;
    return r;
}

// Junta [*] com a secao da versao do jogo (a da versao vence). Retorna as specs validas.
inline std::vector<SigSpec> loadSigSpecs(const Ini& ini, const std::string& gameFileVersion, std::vector<std::string>* errors) {
    std::vector<SigSpec> out;
    auto add = [&](const std::string& sec) {
        for (auto& kv : ini.section(sec)) {
            SigSpec s; std::string err;
            if (!parseSigSpec(kv.first, kv.second, s, err)) { if (errors) errors->push_back(kv.first + ": " + err); continue; }
            bool replaced = false;
            for (auto& o : out) if (o.name == s.name) { o = s; replaced = true; }
            if (!replaced) out.push_back(s);
        }
    };
    add("*"); add(gameFileVersion);
    return out;
}

} // namespace erl
