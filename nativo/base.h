#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#ifndef VERSAO
#define VERSAO L"2.0.0"
#endif

template <class T>
struct Com {
    T* p = nullptr;
    Com() = default;
    Com(const Com& o) : p(o.p) { if (p) p->AddRef(); }
    Com(Com&& o) noexcept : p(o.p) { o.p = nullptr; }
    Com& operator=(Com o) noexcept { std::swap(p, o.p); return *this; }
    ~Com() { if (p) p->Release(); }
    T** put() { if (p) { p->Release(); p = nullptr; } return &p; }
    void solta() { put(); }
    T* operator->() const { return p; }
    operator T*() const { return p; }
};

using Str = std::wstring;
using Vis = std::wstring_view;

inline Str largo(std::string_view s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    Str r(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n);
    return r;
}
inline std::string utf8(Vis s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string r(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n, nullptr, nullptr);
    return r;
}
inline Str minusculas(Vis s) {
    Str r(s);
    if (!r.empty()) CharLowerBuffW(r.data(), (DWORD)r.size());
    return r;
}
inline Str nomeDe(const Str& c) { auto p = c.find_last_of(L"\\/"); return p == Str::npos ? c : c.substr(p + 1); }
inline Str pastaDe(const Str& c) { auto p = c.find_last_of(L"\\/"); return p == Str::npos ? L"." : c.substr(0, p); }
inline Str extDe(const Str& c) { Str n = nomeDe(c); auto p = n.rfind(L'.'); return p == Str::npos ? L"" : minusculas(n.substr(p)); }
inline bool ehMd(const Str& c) { Str e = extDe(c); return e == L".md" || e == L".markdown" || e == L".mdown" || e == L".mkd" || e == L".txt"; }
inline bool ehImagem(const Str& c) { Str e = extDe(c); return e == L".png" || e == L".jpg" || e == L".jpeg" || e == L".gif" || e == L".webp" || e == L".bmp" || e == L".avif" || e == L".ico" || e == L".tif" || e == L".tiff" || e == L".svg"; }
inline bool existe(const Str& c) { DWORD a = GetFileAttributesW(c.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
inline bool mesmoCaminho(const Str& a, const Str& b) { return !a.empty() && CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }
