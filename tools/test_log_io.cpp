// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Auto-test de la lecture de queue des journaux et de la fenêtre glissante.
#include "../src/gui/LogIo.h"

#include <cstdio>
#include <cwchar>

namespace {

int g_failures = 0;

void Check(bool ok, const char* name) {
    if (!ok) {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
}

size_t CountLines(const std::wstring& text) {
    size_t n = 0;
    for (size_t p = text.find(L"\r\n"); p != std::wstring::npos;
         p = text.find(L"\r\n", p + 2)) {
        ++n;
    }
    return n;
}

bool WriteBytes(const std::wstring& path, const void* data, size_t size) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(h, data, static_cast<DWORD>(size), &written,
                              nullptr);
    CloseHandle(h);
    return ok && written == size;
}

std::wstring TempPath(const wchar_t* suffix) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    return std::wstring(dir) + L"TraySlim-test-" +
           std::to_wstring(GetCurrentProcessId()) + suffix;
}

void TestWindowUpdate() {
    using trayslim::ComputeLogWindowUpdate;
    {
        const std::wstring oldText = L"a\r\nb\r\n";
        const std::wstring text = L"a\r\nb\r\nc\r\n";
        const auto u = ComputeLogWindowUpdate(oldText, text);
        Check(u.reuse && u.dropLines == 0 && u.insertAt == oldText.size(),
              "append line");
    }
    {
        const std::wstring oldText = L"L001\r\nL002\r\nL003\r\nL004\r\n";
        const std::wstring text = L"L002\r\nL003\r\nL004\r\nL005\r\n";
        const auto u = ComputeLogWindowUpdate(oldText, text);
        const size_t kept = std::wstring(L"L002\r\nL003\r\nL004\r\n").size();
        Check(u.reuse && u.dropLines == 1 && u.insertAt == kept,
              "sliding window");
    }
    {
        const auto u = ComputeLogWindowUpdate(L"aaa\r\n", L"bbb\r\n");
        Check(!u.reuse && u.dropLines == 0 && u.insertAt == 0, "replacement");
    }
    {
        const std::wstring text = L"b\r\n";
        const auto u = ComputeLogWindowUpdate(L"a\r\nb\r\n", text);
        Check(u.reuse && u.dropLines == 1 && u.insertAt == text.size(),
              "suffix only");
    }
    {
        const auto u = ComputeLogWindowUpdate(L"", L"a\r\n");
        Check(!u.reuse, "empty old");
    }
}

void TestReadLogUtf8() {
    const std::wstring path = TempPath(L"-utf8.log");
    std::string content("\xEF\xBB\xBF", 3);
    for (int i = 1; i <= 300; ++i) {
        char line[64];
        std::snprintf(line, sizeof(line), "line %03d\n", i);
        content += line;
    }
    Check(WriteBytes(path, content.data(), content.size()), "write utf8 file");
    const std::wstring text = trayslim::ReadLog(path, 250);
    Check(CountLines(text) == 250, "utf8 300 lines -> 250");
    Check(text.rfind(L"line 051\r\n", 0) == 0, "utf8 first kept line 051");
    const size_t last = text.rfind(L"line 300\r\n");
    Check(last != std::wstring::npos &&
              last + std::wstring(L"line 300\r\n").size() == text.size(),
          "utf8 last line 300");
    DeleteFileW(path.c_str());
}

void TestReadLogUtf8Large() {
    const std::wstring path = TempPath(L"-utf8-large.log");
    std::string content("\xEF\xBB\xBF", 3);
    std::string block;
    for (int i = 0; i < 1000; ++i) {
        char line[128];
        std::snprintf(line, sizeof(line),
                      "22:00:00.000 [pid 9999] remplissage %05d %s\n", i,
                      "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
        block += line;
    }
    for (int i = 0; i < 24; ++i) {
        content += block;  // > 1 Mio
    }
    content += "22:59:59.000 LAST-UTF8-LINE\n";
    Check(content.size() > trayslim::kLogTailBytes, "utf8 large > 1 MiB");
    Check(WriteBytes(path, content.data(), content.size()),
          "write utf8 large file");
    const std::wstring text = trayslim::ReadLog(path, 250);
    Check(CountLines(text) == 250, "utf8 large -> 250 lines");
    const std::wstring expected = L"LAST-UTF8-LINE\r\n";
    Check(text.size() >= expected.size() &&
              text.compare(text.size() - expected.size(), expected.size(),
                           expected) == 0,
          "utf8 large last line");
    DeleteFileW(path.c_str());
}

void TestReadLogUtf16Large() {
    const std::wstring path = TempPath(L"-utf16-large.log");
    std::wstring content;
    content.reserve(1300000);
    const std::wstring tail = L"xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";
    for (int i = 0; i < 12000; ++i) {
        wchar_t prefix[32];
        std::swprintf(prefix, 32, L"L%05d ", i);
        content += prefix;
        content += tail;
        content += L"\r\n";
    }
    content += L"22:59:59.000 [pid 9999] LAST-UTF16-LINE\r\n";
    Check(content.size() * sizeof(wchar_t) > trayslim::kLogTailBytes,
          "utf16 large > 1 MiB");
    Check(WriteBytes(path, content.data(), content.size() * sizeof(wchar_t)),
          "write utf16 large file");
    const std::wstring text = trayslim::ReadLog(path, 250);
    Check(CountLines(text) == 250, "utf16 large -> 250 lines");
    const size_t last = text.rfind(L"LAST-UTF16-LINE\r\n");
    Check(last != std::wstring::npos &&
              last + std::wstring(L"LAST-UTF16-LINE\r\n").size() == text.size(),
          "utf16 large last line");
    Check(text.rfind(L"L", 0) == 0, "utf16 large aligned first line");
    DeleteFileW(path.c_str());
}

}  // namespace

int wmain() {
    TestWindowUpdate();
    TestReadLogUtf8();
    TestReadLogUtf8Large();
    TestReadLogUtf16Large();
    Check(trayslim::ReadLog(TempPath(L"-missing.log"), 250).empty(),
          "missing file");

    if (g_failures == 0) {
        std::printf("OK log io\n");
        return 0;
    }
    std::printf("%d test(s) en echec\n", g_failures);
    return 1;
}
