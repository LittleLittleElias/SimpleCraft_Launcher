// Check.Json.h
// 1.6.0.0：由 MiniJSON.h 重命名并整理；小型、无依赖的 JSON 解析器。
// 1.4.0: depth limit, strict literal validation, array/object helpers.
#pragma once

#include <string>
#include <vector>
#include <utility>
#include <cstdlib>
#include <cstring>

namespace mj {

struct Value {
    enum Type { NUL, BOOL, NUMBER, STRING, ARRAY, OBJECT } type = NUL;
    bool        b = false;
    double      n = 0;
    std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    const Value* find(const char* k) const {
        if (type != OBJECT) return nullptr;
        for (auto& p : obj) if (p.first == k) return &p.second;
        return nullptr;
    }
    Value* find(const char* k) {
        if (type != OBJECT) return nullptr;
        for (auto& p : obj) if (p.first == k) return &p.second;
        return nullptr;
    }

    const char* strOr(const char* def) const {
        return type == STRING ? str.c_str() : def;
    }
    int intOr(int def) const {
        return type == NUMBER ? (int)n : def;
    }
    bool boolOr(bool def) const {
        return type == BOOL ? b : def;
    }
};

struct Parser {
    const char* p = nullptr;
    const char* end = nullptr;
    bool        fail = false;
    int         depth = 0;

    void ws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    }
    bool eat(char c) { ws(); if (p < end && *p == c) { p++; return true; } return false; }
    bool peek(char c) { ws(); return p < end && *p == c; }

    bool hex4(unsigned& out) {
        if (p + 4 > end) return false;
        unsigned cp = 0;
        for (int i = 0; i < 4; i++) {
            char h = p[i];
            cp <<= 4;
            if (h >= '0' && h <= '9')      cp |= (unsigned)(h - '0');
            else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
            else return false;
        }
        p += 4;
        out = cp;
        return true;
    }

    static void appendUtf8(std::string& s, unsigned cp) {
        if (cp < 0x80) {
            s += (char)cp;
        } else if (cp < 0x800) {
            s += (char)(0xC0 | (cp >> 6));
            s += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += (char)(0xE0 | (cp >> 12));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        } else {
            s += (char)(0xF0 | (cp >> 18));
            s += (char)(0x80 | ((cp >> 12) & 0x3F));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        }
    }

    std::string pstr() {
        std::string s;
        if (!eat('"')) { fail = true; return s; }
        while (p < end && *p != '"') {
            unsigned char c = (unsigned char)*p++;
            if (c == '\\' && p < end) {
                char e = *p++;
                switch (e) {
                    case 'n': s += '\n'; break;
                    case 't': s += '\t'; break;
                    case 'r': s += '\r'; break;
                    case 'b': s += '\b'; break;
                    case 'f': s += '\f'; break;
                    case '/': s += '/';  break;
                    case '\\': s += '\\'; break;
                    case '"': s += '"'; break;
                    case 'u': {
                        unsigned cp = 0;
                        if (!hex4(cp)) { fail = true; break; }
                        if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= end && p[0] == '\\' && p[1] == 'u') {
                            const char* save = p;
                            p += 2;
                            unsigned lo = 0;
                            if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                p = save;
                            }
                        }
                        appendUtf8(s, cp);
                        break;
                    }
                    default: s += e; break;
                }
            } else {
                s += (char)c;
            }
        }
        if (p < end && *p == '"') p++; else fail = true;
        return s;
    }

    bool lit(const char* word, size_t n) {
        if (p + n > end || memcmp(p, word, n) != 0) return false;
        p += n;
        return true;
    }

    Value pval() {
        Value v;
        ws();
        if (p >= end) { fail = true; return v; }
        if (++depth > 256) { fail = true; depth--; return v; }

        char c = *p;
        if (c == '{') {
            v.type = Value::OBJECT;
            p++; ws();
            if (peek('}')) { p++; depth--; return v; }
            bool closed = false;
            while (p < end) {
                ws();
                std::string k = pstr();
                if (fail) break;
                if (!eat(':')) { fail = true; break; }
                Value val = pval();
                if (fail) break;
                v.obj.emplace_back(std::move(k), std::move(val));
                ws();
                if (eat(',')) continue;
                if (eat('}')) { closed = true; break; }
                fail = true;
                break;
            }
            if (!closed) fail = true;   // 输入提前结束但对象没闭合，不能算解析成功
        } else if (c == '[') {
            v.type = Value::ARRAY;
            p++; ws();
            if (peek(']')) { p++; depth--; return v; }
            bool closed = false;
            while (p < end) {
                Value val = pval();
                if (fail) break;
                v.arr.emplace_back(std::move(val));
                ws();
                if (eat(',')) continue;
                if (eat(']')) { closed = true; break; }
                fail = true;
                break;
            }
            if (!closed) fail = true;
        } else if (c == '"') {
            v.type = Value::STRING;
            v.str = pstr();
        } else if (c == 't') {
            v.type = Value::BOOL; v.b = true;
            if (!lit("true", 4)) fail = true;
        } else if (c == 'f') {
            v.type = Value::BOOL; v.b = false;
            if (!lit("false", 5)) fail = true;
        } else if (c == 'n') {
            v.type = Value::NUL;
            if (!lit("null", 4)) fail = true;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            v.type = Value::NUMBER;
            char* ep = nullptr;
            v.n = strtod(p, &ep);
            if (ep && ep > p) p = ep; else fail = true;
        } else {
            fail = true;
        }

        depth--;
        return v;
    }
};

inline bool Parse(const std::string& s, Value& out) {
    Parser ps;
    ps.p = s.c_str();
    ps.end = s.c_str() + s.size();
    out = ps.pval();
    ps.ws();
    return !ps.fail && ps.p == ps.end;
}

inline bool Parse(const char* data, size_t len, Value& out) {
    std::string s(data, len);
    return Parse(s, out);
}

} // namespace mj
