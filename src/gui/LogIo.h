// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Lecture bornée de la fin des journaux (UTF-8 / UTF-16LE) et calcul de mise à
// jour glissante pour l'affichage RichEdit.
#pragma once

#include <windows.h>

#include <cstring>
#include <string>
#include <vector>

namespace trayslim {

constexpr size_t kLogTailBytes = 1024 * 1024;
constexpr size_t kLogChunkBytes = 64 * 1024;

inline std::wstring TailLines(const std::wstring& in, size_t maxLines) {
    std::wstring text;
    text.reserve(in.size() + in.size() / 16);
    for (wchar_t c : in) {
        if (c == L'\r') {
            continue;
        }
        if (c == L'\n') {
            text += L"\r\n";
        } else {
            text += c;
        }
    }
    size_t lines = 0;
    for (wchar_t c : text) {
        if (c == L'\n') {
            ++lines;
        }
    }
    if (lines <= maxLines) {
        return text;
    }
    size_t skip = lines - maxLines;
    size_t pos = 0;
    while (skip-- > 0) {
        pos = text.find(L'\n', pos);
        if (pos == std::wstring::npos) {
            return text;
        }
        ++pos;
    }
    return text.substr(pos);
}

// Lit uniquement la fin du fichier : au plus kLogTailBytes, et seulement les
// derniers blocs de kLogChunkBytes nécessaires pour couvrir maxLines lignes.
inline std::wstring ReadLog(const std::wstring& path, size_t maxLines) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return L"";
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0) {
        CloseHandle(h);
        return L"";
    }

    // Encodage détecté sur les premiers octets (BOM ou motif UTF-16LE brut).
    unsigned char head[3]{};
    DWORD headRead = 0;
    ReadFile(h, head, sizeof(head), &headRead, nullptr);
    bool utf16 = false;
    bool utf8Bom = false;
    if (headRead >= 2 && head[0] == 0xFF && head[1] == 0xFE) {
        utf16 = true;
    } else if (headRead >= 3 && head[0] == 0xEF && head[1] == 0xBB &&
               head[2] == 0xBF) {
        utf8Bom = true;
    } else if (headRead >= 2 && head[0] != 0 && head[1] == 0) {
        utf16 = true;
    }

    const LONGLONG tail = static_cast<LONGLONG>(kLogTailBytes);
    LONGLONG maxStart = size.QuadPart > tail ? size.QuadPart - tail : 0;
    if (utf16 && (maxStart & 1)) {
        --maxStart;
    }
    LONGLONG scanStart = size.QuadPart;
    if (utf16 && (scanStart & 1)) {
        --scanStart;
    }

    // Remonte par blocs depuis la fin jusqu'à couvrir assez de lignes.
    size_t newlines = 0;
    std::vector<char> chunk;
    while (scanStart > maxStart) {
        LONGLONG next =
            scanStart - static_cast<LONGLONG>(kLogChunkBytes);
        if (next < maxStart) {
            next = maxStart;
        }
        if (next < 0) {
            next = 0;
        }
        const size_t chunkBytes = static_cast<size_t>(scanStart - next);
        chunk.resize(chunkBytes);
        LARGE_INTEGER pos{};
        pos.QuadPart = next;
        DWORD got = 0;
        if (!SetFilePointerEx(h, pos, nullptr, FILE_BEGIN) ||
            !ReadFile(h, chunk.data(), static_cast<DWORD>(chunkBytes), &got,
                      nullptr) ||
            got != chunkBytes) {
            CloseHandle(h);
            return L"";
        }
        if (utf16) {
            for (size_t i = 0; i + 1 < got; i += 2) {
                if (chunk[i] == '\n' && chunk[i + 1] == '\0') {
                    ++newlines;
                }
            }
        } else {
            for (size_t i = 0; i < got; ++i) {
                if (chunk[i] == '\n') {
                    ++newlines;
                }
            }
        }
        scanStart = next;
        if (newlines > maxLines + 1) {
            break;
        }
    }

    const LONGLONG start = scanStart;
    const size_t toRead = static_cast<size_t>(size.QuadPart - start);
    std::vector<char> data(toRead);
    LARGE_INTEGER pos{};
    pos.QuadPart = start;
    DWORD read = 0;
    if (!SetFilePointerEx(h, pos, nullptr, FILE_BEGIN) ||
        (toRead && (!ReadFile(h, data.data(), static_cast<DWORD>(toRead), &read,
                              nullptr) ||
                    read != toRead))) {
        CloseHandle(h);
        return L"";
    }
    CloseHandle(h);

    size_t offset = 0;
    if (start > 0) {
        // Bloc pris au milieu du fichier : ignorer la première ligne partielle.
        bool found = false;
        if (utf16) {
            for (size_t i = 0; i + 1 < data.size(); i += 2) {
                if (data[i] == '\n' && data[i + 1] == '\0') {
                    offset = i + 2;
                    found = true;
                    break;
                }
            }
        } else {
            for (size_t i = 0; i < data.size(); ++i) {
                if (data[i] == '\n') {
                    offset = i + 1;
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            return L"";
        }
    } else if (utf16) {
        if (headRead >= 2 && head[0] == 0xFF && head[1] == 0xFE) {
            offset = 2;
        }
    } else if (utf8Bom) {
        offset = 3;
    }
    if (offset >= data.size()) {
        return L"";
    }

    std::wstring text;
    if (utf16) {
        size_t bytes = data.size() - offset;
        bytes &= ~static_cast<size_t>(1);
        text.resize(bytes / sizeof(wchar_t));
        if (bytes) {
            memcpy(text.data(), data.data() + offset, bytes);
        }
    } else {
        const char* begin = data.data() + offset;
        const int bytes = static_cast<int>(data.size() - offset);
        const int n = MultiByteToWideChar(CP_UTF8, 0, begin, bytes, nullptr, 0);
        if (n > 0) {
            text.resize(static_cast<size_t>(n));
            MultiByteToWideChar(CP_UTF8, 0, begin, bytes, text.data(), n);
        }
    }
    return TailLines(text, maxLines);
}

struct LogWindowUpdate {
    bool reuse = false;
    size_t dropLines = 0;
    size_t insertAt = 0;
};

// Détecte le cas courant où le nouveau texte est un suffixe de l'ancien
// (fenêtre glissante des dernières lignes) suivi de nouvelles lignes.
inline LogWindowUpdate ComputeLogWindowUpdate(const std::wstring& oldText,
                                              const std::wstring& text) {
    LogWindowUpdate update;
    if (oldText.empty() || text == oldText) {
        return update;
    }
    size_t boundary = 0;
    while (boundary < oldText.size()) {
        const size_t remaining = oldText.size() - boundary;
        if (remaining <= text.size() &&
            text.compare(0, remaining, oldText, boundary, remaining) == 0) {
            update.reuse = true;
            for (size_t i = 0; i < boundary; ++i) {
                if (oldText[i] == L'\n') {
                    ++update.dropLines;
                }
            }
            update.insertAt = remaining;
            return update;
        }
        const size_t nl = oldText.find(L'\n', boundary);
        if (nl == std::wstring::npos) {
            break;
        }
        boundary = nl + 1;
    }
    return update;
}

}  // namespace trayslim
