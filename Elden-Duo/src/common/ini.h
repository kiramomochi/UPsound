// Leitor de .ini simples. Sem comentario no fim da linha (so linhas que comecam com ; ou #).
// Chaves e secoes nao diferenciam maiuscula de minuscula. Valores mantem espacos internos.
#pragma once
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace erl {

inline std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}
inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b-1])) b--;
    return s.substr(a, b - a);
}

class Ini {
public:
    bool loadFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        std::stringstream ss; ss << f.rdbuf();
        parse(ss.str());
        return true;
    }
    void parse(const std::string& text) {
        data_.clear(); order_.clear();
        std::string sec;
        std::istringstream in(text);
        std::string line;
        bool first = true;
        while (std::getline(in, line)) {
            if (first && line.size() >= 3 && (unsigned char)line[0] == 0xEF) line = line.substr(3); // BOM
            first = false;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::string t = trim(line);
            if (t.empty() || t[0] == ';' || t[0] == '#') continue;
            if (t[0] == '[') {
                size_t e = t.find(']');
                if (e != std::string::npos) sec = lower(trim(t.substr(1, e - 1)));
                continue;
            }
            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string k = lower(trim(t.substr(0, eq)));
            std::string v = trim(t.substr(eq + 1));
            data_[sec][k] = v;
            order_.push_back({sec, k});
        }
    }
    std::string get(const std::string& sec, const std::string& key, const std::string& def = "") const {
        auto s = data_.find(lower(sec)); if (s == data_.end()) return def;
        auto k = s->second.find(lower(key)); return k == s->second.end() ? def : k->second;
    }
    int getInt(const std::string& sec, const std::string& key, int def) const {
        std::string v = get(sec, key); if (v.empty()) return def;
        try { return std::stoi(v); } catch (...) { return def; }
    }
    bool getBool(const std::string& sec, const std::string& key, bool def) const {
        std::string v = lower(get(sec, key)); if (v.empty()) return def;
        return v == "1" || v == "true" || v == "yes" || v == "on";
    }
    // Todas as chaves de uma secao, na ordem do arquivo.
    std::vector<std::pair<std::string, std::string>> section(const std::string& sec) const {
        std::vector<std::pair<std::string, std::string>> r;
        std::string s = lower(sec);
        for (auto& o : order_) if (o.first == s) r.push_back({o.second, data_.at(s).at(o.second)});
        return r;
    }
    std::vector<std::string> sections() const {
        std::vector<std::string> r;
        for (auto& s : data_) r.push_back(s.first);
        return r;
    }
private:
    std::map<std::string, std::map<std::string, std::string>> data_;
    std::vector<std::pair<std::string, std::string>> order_;
};

} // namespace erl
