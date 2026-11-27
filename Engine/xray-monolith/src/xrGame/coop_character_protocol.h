#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

namespace coop_character_wire
{
constexpr size_t max_body = 2048;
inline bool token(const char* s, bool comma = false)
{
    if (!*s) return false;
    for (; *s; ++s) if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
        (*s >= '0' && *s <= '9') || *s == '_' || (comma && *s == ','))) return false;
    return true;
}
template<size_t N> bool copy(char (&out)[N], const char* s)
{
    if (!s) return false;
    size_t n = 0; while (n < N && s[n]) ++n;
    if (n == N) return false;
    memcpy(out, s, n + 1); return true;
}
struct Choice
{
    char name[65] = {}, faction[33] = {}, spawn[65] = {}, icon[65] = {}, gear[1537] = {};
    bool valid() const
    {
        if (!name[0] || !token(faction) || !token(spawn) || !token(icon) || !token(gear,true)) return false;
        for (const unsigned char* p = (const unsigned char*)name; *p; ++p)
            if (*p < 32 || *p == 127) return false;
        return true;
    }
};
struct Profile
{
    Choice choice;
    char level[65] = {};
    float x = 0, y = 0, z = 0, yaw = 0, money = 0;
    bool returning = false;
};
struct Writer
{
    std::vector<uint8_t> bytes;
    template<size_t N> void str(const char (&s)[N])
    {
        size_t n = strlen(s); bytes.push_back(uint8_t(n)); bytes.push_back(uint8_t(n >> 8));
        bytes.insert(bytes.end(),s,s+n);
    }
    void number(float v) { uint32_t n; memcpy(&n,&v,4); for(unsigned i=0;i<4;++i) bytes.push_back(uint8_t(n>>(8*i))); }
    void choice(const Choice& c) { str(c.name); str(c.faction); str(c.spawn); str(c.icon); str(c.gear); }
};
struct Reader
{
    const uint8_t* data; size_t left; bool ok = true;
    Reader(const uint8_t* p,size_t n):data(p),left(n) { if(n>max_body) ok=false; }
    uint8_t byte() { if(!left){ok=false;return 0;} --left; return *data++; }
    template<size_t N> void str(char (&s)[N])
    {
        unsigned n=byte(); n|=unsigned(byte())<<8;
        if(!ok || !n || n>=N || n>left){ok=false;return;}
        memcpy(s,data,n);s[n]=0;data+=n;left-=n;
        if(memchr(s,0,n))ok=false;
    }
    float number() { uint32_t n=0;for(unsigned i=0;i<4;++i)n|=uint32_t(byte())<<(8*i);float v;memcpy(&v,&n,4);if(!std::isfinite(v))ok=false;return v; }
    void choice(Choice& c) { str(c.name);str(c.faction);str(c.spawn);str(c.icon);str(c.gear);if(!c.valid())ok=false; }
    bool done() const { return ok && !left; }
};
inline std::vector<uint8_t> encode(const Choice& c) { Writer w; w.choice(c); return w.bytes; }
inline bool decode(const uint8_t* p,size_t n,Choice& c) { Reader r(p,n);r.choice(c);return r.done(); }
inline std::vector<uint8_t> encode(const Profile& p)
{
    Writer w;w.choice(p.choice);w.str(p.level);w.number(p.x);w.number(p.y);w.number(p.z);w.number(p.yaw);w.number(p.money);w.bytes.push_back(p.returning?1:0);return w.bytes;
}
inline bool decode(const uint8_t* p,size_t n,Profile& v)
{
    Reader r(p,n);r.choice(v.choice);r.str(v.level);v.x=r.number();v.y=r.number();v.z=r.number();v.yaw=r.number();v.money=r.number();
    auto flag=r.byte();v.returning=flag==1;
    return r.done() && token(v.level) && flag<=1 && fabs(v.x)<=100000 && fabs(v.y)<=100000 && fabs(v.z)<=100000 && fabs(v.yaw)<=100 && v.money>=0 && v.money<=10000000 && floor(v.money)==v.money;
}
inline std::string hex(const Profile& p)
{
    auto bytes=encode(p); std::string result; const char* digits="0123456789abcdef";
    for(auto b:bytes){result+=digits[b>>4];result+=digits[b&15];}return result;
}
inline bool unhex(const char* text,Profile& p)
{
    if(!text)return false;const size_t n=strlen(text);if(n%2 || n>max_body*2)return false;
    std::vector<uint8_t> bytes;
    for(size_t i=0;i<n;i+=2){unsigned value=0;for(unsigned j=0;j<2;++j){char c=text[i+j];if(c>='0'&&c<='9')value=value*16+c-'0';else if(c>='a'&&c<='f')value=value*16+c-'a'+10;else return false;}bytes.push_back(uint8_t(value));}
    return decode(bytes.data(),bytes.size(),p);
}
}
