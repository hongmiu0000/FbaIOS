// JSON rất gọn (đủ dùng cho Apps Script / thông tin trận): object, array, chuỗi, số, true/false/null.
#pragma once
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fba {

struct Json {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::map<std::string, Json> o;

    const Json& operator[](const std::string& k) const { static Json none; auto it = o.find(k); return it == o.end() ? none : it->second; }
    const Json& operator[](size_t i) const { static Json none; return i < a.size() ? a[i] : none; }
    std::string str(const std::string& def = "") const {
        if (type == STR) return s;
        if (type == NUM) { char buf[40]; snprintf(buf, sizeof buf, "%.0f", n); return buf; }
        if (type == BOOL) return b ? "true" : "false";
        return def;
    }
    double num(double def = 0) const { return type == NUM ? n : type == STR ? atof(s.c_str()) : type == BOOL ? (b ? 1 : 0) : def; }
    long long i64(long long def = 0) const { return (long long)num((double)def); }
    size_t size() const { return type == ARR ? a.size() : type == OBJ ? o.size() : 0; }

    static Json parse(const std::string& t) { size_t p = 0; Json j; parseValue(t, p, j); return j; }

private:
    static void ws(const std::string& t, size_t& p) { while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\r' || t[p] == '\t' || (unsigned char)t[p] == 0xEF || (unsigned char)t[p] == 0xBB || (unsigned char)t[p] == 0xBF)) ++p; }
    static void utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    }
    static bool parseString(const std::string& t, size_t& p, std::string& out) {
        if (p >= t.size() || t[p] != '"') return false;
        ++p;
        while (p < t.size() && t[p] != '"') {
            char c = t[p++];
            if (c != '\\') { out += c; continue; }
            if (p >= t.size()) break;
            char e = t[p++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp = (unsigned)strtoul(t.substr(p, 4).c_str(), nullptr, 16);
                    p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= t.size() && t[p] == '\\' && t[p + 1] == 'u') {
                        unsigned lo = (unsigned)strtoul(t.substr(p + 2, 4).c_str(), nullptr, 16);
                        p += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, cp);
                    break;
                }
                default: out += e;
            }
        }
        ++p;
        return true;
    }
    static void parseValue(const std::string& t, size_t& p, Json& j) {
        ws(t, p);
        if (p >= t.size()) return;
        char c = t[p];
        if (c == '{') {
            j.type = OBJ; ++p;
            while (true) {
                ws(t, p);
                if (p >= t.size() || t[p] == '}') { ++p; return; }
                std::string k;
                if (!parseString(t, p, k)) return;
                ws(t, p);
                if (p < t.size() && t[p] == ':') ++p;
                Json v; parseValue(t, p, v);
                j.o[k] = std::move(v);
                ws(t, p);
                if (p < t.size() && t[p] == ',') ++p;
            }
        } else if (c == '[') {
            j.type = ARR; ++p;
            while (true) {
                ws(t, p);
                if (p >= t.size() || t[p] == ']') { ++p; return; }
                Json v; parseValue(t, p, v);
                j.a.push_back(std::move(v));
                ws(t, p);
                if (p < t.size() && t[p] == ',') ++p;
            }
        } else if (c == '"') { j.type = STR; parseString(t, p, j.s); }
        else if (t.compare(p, 4, "true") == 0) { j.type = BOOL; j.b = true; p += 4; }
        else if (t.compare(p, 5, "false") == 0) { j.type = BOOL; p += 5; }
        else if (t.compare(p, 4, "null") == 0) { p += 4; }
        else { char* e = nullptr; j.type = NUM; j.n = strtod(t.c_str() + p, &e); p = e ? (size_t)(e - t.c_str()) : p + 1; }
    }
};

}  // namespace fba
