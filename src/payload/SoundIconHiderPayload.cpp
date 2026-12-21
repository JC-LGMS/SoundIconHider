// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// SoundIconHiderPayload.cpp
// Injecté dans explorer.exe par SoundIconHider.exe.
// Masque l'icône de volume de la barre d'état système (zone de notification).
//
// Principe : Windows 11 (24H2+) ne permet plus de masquer les icônes système
// (Volume/Réseau/Batterie). On s'accroche donc au constructeur C++ de
// winrt::SystemTray::implementation::IconView dans SystemTray.dll, et une fois
// l'élément XAML chargé on masque le contenu de l'icône Volume puis on recalcule
// la mise en page du bouton "ControlCenterButton" qui regroupe ces icônes.
//
// La logique de mise en page (WrapGrid/StackPanel) et la liste des glyphes de
// volume sont adaptées du mod Windhawk "Taskbar tray system icon tweaks" de
// m417z (GPL-3.0) : https://github.com/ramensoftware/windhawk-mods
//
// Licence : GPL-3.0-or-later (voir LICENSE).

#include <windows.h>
#include <unknwn.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.h>

#include "MinHook.h"
#include "../common/Lang.h"

#undef GetCurrentTime

using namespace winrt::Windows::UI::Xaml;
using winrt::Windows::Foundation::IInspectable;
namespace Controls = winrt::Windows::UI::Xaml::Controls;
namespace Media = winrt::Windows::UI::Xaml::Media;
namespace Core = winrt::Windows::UI::Core;

namespace {

// ---------------------------------------------------------------------------
// Build de SystemTray.dll prise en charge (Windows 11 26H2, build 26300).
// Voir README.md pour mettre à jour ces valeurs après une mise à jour Windows.
// ---------------------------------------------------------------------------
constexpr DWORD kExpectedTimeDateStamp = 0x6ADBF8AA;
constexpr DWORD kExpectedSizeOfImage = 0x204000;
constexpr DWORD kIconViewCtorRva = 0x3AE28;
constexpr BYTE kExpectedPrologue[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74,
    0x24, 0x18, 0x55, 0x57, 0x41, 0x54,
};

using sih::kRegSubKey;
constexpr wchar_t kTargetModule[] = L"SystemTray.dll";
constexpr ULONGLONG kMaxLogFileBytes = 2ULL << 20;

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return sih::Tr(sih::ResolveLang(), fr, en);
}

// ---------------------------------------------------------------------------
// Journal de debug (activé par HKCU\Software\SoundIconHider\Log = 1)
// ---------------------------------------------------------------------------
std::atomic<bool> g_logEnabled{false};

void Log(const wchar_t* fmt, ...) {
    if (!g_logEnabled.load()) {
        return;
    }
    wchar_t msg[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, _TRUNCATE, fmt, ap);
    va_end(ap);

    wchar_t path[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH)) {
        return;
    }
    std::wstring dir = std::wstring(path) + L"\\SoundIconHider";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring file = dir + L"\\payload.log";
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &attr)) {
        const ULONGLONG fileSize =
            (static_cast<ULONGLONG>(attr.nFileSizeHigh) << 32) |
            attr.nFileSizeLow;
        if (fileSize > kMaxLogFileBytes) {
            std::wstring oldFile = file + L".old";
            MoveFileExW(file.c_str(), oldFile.c_str(),
                        MOVEFILE_REPLACE_EXISTING);
        }
    }

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[1280];
    _snwprintf_s(line, _TRUNCATE, L"%02u:%02u:%02u.%03u [pid %lu] %s\r\n",
                 st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                 GetCurrentProcessId(), msg);

    HANDLE h = CreateFileW(file.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                           nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(h, line,
                  static_cast<DWORD>(wcslen(line) * sizeof(wchar_t)), &written,
                  nullptr);
        CloseHandle(h);
    }
}

DWORD ReadRegDword(const wchar_t* name, DWORD defaultValue) {
    DWORD value = defaultValue;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, name, RRF_RT_REG_DWORD,
                     &type, &value, &size) != ERROR_SUCCESS) {
        return defaultValue;
    }
    return value;
}

bool WriteRegDword(const wchar_t* name, DWORD value) {
    const LONG res = RegSetKeyValueW(HKEY_CURRENT_USER, kRegSubKey, name,
                                     REG_DWORD, &value, sizeof(value));
    if (res != ERROR_SUCCESS) {
        static std::atomic<bool> logged{false};
        if (g_logEnabled.load() && !logged.exchange(true)) {
            Log(T(L"Échec d'écriture registre %s (err=%ld)",
                  L"Registry write failed %s (err=%ld)"),
                name, res);
        }
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// État partagé
// ---------------------------------------------------------------------------
std::atomic<bool> g_enabled{false};
std::atomic<bool> g_hookDone{false};
std::atomic<bool> g_hookUnsupported{false};
std::mutex g_hookMutex;

// Écritures différées hors du loader lock (notification de chargement DLL).
std::mutex g_pendingMutex;
bool g_pendingHookStatus = false;
DWORD g_pendingHookPid = 0;
DWORD g_pendingHookEarly = 0;
std::vector<std::wstring> g_pendingLogs;

void QueueLog(const wchar_t* fmt, ...) {
    wchar_t msg[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, _TRUNCATE, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    if (g_pendingLogs.size() < 64) {
        g_pendingLogs.emplace_back(msg);
    }
}

void QueueHookStatus(DWORD pid, bool early) {
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    g_pendingHookStatus = true;
    g_pendingHookPid = pid;
    g_pendingHookEarly = early ? 1 : 0;
}

void FlushPendingHook() {
    bool hasStatus = false;
    DWORD pid = 0;
    DWORD early = 0;
    std::vector<std::wstring> logs;
    {
        std::lock_guard<std::mutex> lock(g_pendingMutex);
        if (g_pendingHookStatus) {
            hasStatus = true;
            pid = g_pendingHookPid;
            early = g_pendingHookEarly;
            g_pendingHookStatus = false;
        }
        logs.swap(g_pendingLogs);
    }
    if (hasStatus) {
        WriteRegDword(L"HookPid", pid);
        WriteRegDword(L"HookEarly", early);
    }
    for (const auto& line : logs) {
        Log(L"%s", line.c_str());
    }
}

struct VolumeEntry {
    winrt::weak_ref<FrameworkElement> iconView;
};

std::mutex g_entriesMutex;
std::vector<VolumeEntry> g_entries;
Core::CoreDispatcher g_dispatcher{nullptr};

// État UI (thread XAML uniquement).
winrt::weak_ref<FrameworkElement> g_panelWeak;
winrt::event_token g_panelSizeChangedToken{0};

// ---------------------------------------------------------------------------
// Helpers arbre visuel / XAML
// ---------------------------------------------------------------------------
FrameworkElement EnumParentElements(
    FrameworkElement element,
    const std::function<bool(FrameworkElement)>& enumCallback) {
    auto parent = element;
    while (true) {
        parent = Media::VisualTreeHelper::GetParent(parent)
                     .try_as<FrameworkElement>();
        if (!parent) {
            return nullptr;
        }
        if (enumCallback(parent)) {
            return parent;
        }
    }
}

FrameworkElement GetParentElementByName(FrameworkElement element,
                                        PCWSTR name) {
    return EnumParentElements(element, [name](FrameworkElement parent) {
        return parent.Name() == name;
    });
}

bool IsChildOfElementByName(FrameworkElement element, PCWSTR name) {
    return !!GetParentElementByName(element, name);
}

FrameworkElement EnumChildElements(
    FrameworkElement element,
    const std::function<bool(FrameworkElement)>& enumCallback) {
    int childrenCount = Media::VisualTreeHelper::GetChildrenCount(element);
    for (int i = 0; i < childrenCount; i++) {
        auto child = Media::VisualTreeHelper::GetChild(element, i)
                         .try_as<FrameworkElement>();
        if (!child) {
            continue;
        }
        if (enumCallback(child)) {
            return child;
        }
    }
    return nullptr;
}

FrameworkElement FindChildByName(FrameworkElement element, PCWSTR name) {
    return EnumChildElements(element, [name](FrameworkElement child) {
        return child.Name() == name;
    });
}

FrameworkElement FindChildByClassName(FrameworkElement element,
                                      PCWSTR className) {
    return EnumChildElements(element, [className](FrameworkElement child) {
        return winrt::get_class_name(child) == className;
    });
}

// ---------------------------------------------------------------------------
// Glyphes Segoe Fluent correspondant à l'icône Volume
// ---------------------------------------------------------------------------
bool IsVolumeGlyph(const winrt::hstring& text) {
    std::wstring_view sv(text);
    if (sv.size() != 1) {
        return false;
    }
    switch (sv[0]) {
        case L'\uE74F':  // Muet
        case L'\uE992':  // Volume 0
        case L'\uE993':  // Volume 1
        case L'\uE994':  // Volume 2
        case L'\uE995':  // Volume 3
        case L'\uEA85':  // Volume désactivé
        case L'\uEBC5':  // Barres de volume
            return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Mise en page du panneau du ControlCenterButton (adapté du mod Windhawk)
// ---------------------------------------------------------------------------
// Un WrapGrid place chaque élément dans la cellule de son index : un élément
// masqué garde sa cellule. On décale les éléments visibles avec des marges et
// on réduit les lignes devenues vides. Retourne le nombre d'éléments visibles.
std::optional<int> UpdateWrapGridHiddenItems(
    Controls::WrapGrid wrapGrid,
    const std::function<bool(FrameworkElement)>& isContainerHidden) {
    auto itemsControl = Controls::ItemsControl::GetItemsOwner(wrapGrid);
    if (!itemsControl) {
        Log(T(L"UpdateWrapGridHiddenItems: pas d'ItemsControl",
              L"UpdateWrapGridHiddenItems: no ItemsControl"));
        return std::nullopt;
    }

    int itemCount = itemsControl.Items().Size();
    auto getContainer = [&itemsControl](int index) {
        return itemsControl.ContainerFromIndex(index).try_as<FrameworkElement>();
    };

    int visibleCount = 0;
    for (int i = 0; i < itemCount; i++) {
        auto container = getContainer(i);
        if (!container || !isContainerHidden(container)) {
            visibleCount++;
        }
    }

    if (visibleCount == itemCount) {
        for (int i = 0; i < itemCount; i++) {
            if (auto container = getContainer(i)) {
                container.ClearValue(FrameworkElement::MarginProperty());
            }
        }
        wrapGrid.ClearValue(FrameworkElement::MaxHeightProperty());
        return visibleCount;
    }

    int columns = wrapGrid.MaximumRowsOrColumns();
    double itemWidth = wrapGrid.ItemWidth();
    double itemHeight = wrapGrid.ItemHeight();
    if (wrapGrid.Orientation() != Controls::Orientation::Horizontal ||
        columns < 1 || !(itemWidth > 0) || !(itemHeight > 0)) {
        Log(T(L"UpdateWrapGridHiddenItems: WrapGrid non géré",
              L"UpdateWrapGridHiddenItems: WrapGrid not handled"));
        return visibleCount;
    }

    int visibleColumns = std::min(visibleCount, columns);
    double visibleItemWidth = visibleColumns == columns
                                  ? itemWidth
                                  : itemWidth * columns / visibleColumns;

    int visibleIndex = 0;
    for (int i = 0; i < itemCount; i++) {
        auto container = getContainer(i);
        if (!container) {
            visibleIndex++;
            continue;
        }

        if (isContainerHidden(container)) {
            container.ClearValue(FrameworkElement::MarginProperty());
            continue;
        }

        int column = i % columns;
        int row = i / columns;
        int visibleColumn = visibleIndex % visibleColumns;
        int visibleRow = visibleIndex / visibleColumns;

        double x = column * itemWidth;
        double y = row * itemHeight;
        double visibleX = visibleColumn * visibleItemWidth;
        double visibleY = visibleRow * itemHeight;
        visibleIndex++;

        if (visibleX == x && visibleY == y && visibleItemWidth == itemWidth) {
            container.ClearValue(FrameworkElement::MarginProperty());
        } else {
            container.Margin(Thickness{
                visibleX - x,
                visibleY - y,
                x + itemWidth - visibleX - visibleItemWidth,
                y - visibleY,
            });
        }
    }

    int rows = (itemCount + columns - 1) / columns;
    int visibleRows = visibleColumns
                          ? (visibleCount + visibleColumns - 1) / visibleColumns
                          : 0;
    if (visibleRows < rows) {
        wrapGrid.MaxHeight(visibleRows * itemHeight);
    } else {
        wrapGrid.ClearValue(FrameworkElement::MaxHeightProperty());
    }

    return visibleCount;
}

void SetItemContainerMargin(FrameworkElement container,
                            double before,
                            double after,
                            bool vertical) {
    if (before == 0 && after == 0) {
        container.ClearValue(FrameworkElement::MarginProperty());
    } else if (vertical) {
        container.Margin(Thickness{0, before, 0, after});
    } else {
        container.Margin(Thickness{before, 0, after, 0});
    }
}

// Panneau StackPanel : un élément masqué garde son conteneur vide et le panneau
// ajoute quand même Spacing. On annule ce Spacing avec des marges négatives sur
// les éléments visibles voisins. Retourne vrai si au moins un élément est visible.
bool UpdateControlCenterButtonStackPanel(FrameworkElement stackPanel) {
    double spacing = 0;
    bool vertical = false;
    if (auto panel = stackPanel.try_as<Controls::StackPanel>()) {
        spacing = panel.Spacing();
        vertical = panel.Orientation() == Controls::Orientation::Vertical;
    }

    FrameworkElement pendingContainer = nullptr;
    double pendingBefore = 0;
    int hiddenRun = 0;

    EnumChildElements(stackPanel, [&](FrameworkElement child) {
        auto childClassName = winrt::get_class_name(child);
        if (childClassName != L"Windows.UI.Xaml.Controls.ContentPresenter") {
            Log(T(L"StackPanel: enfant non géré %s",
                  L"StackPanel: unsupported child %s"),
                childClassName.c_str());
            return false;
        }

        auto systemTrayIconElement =
            FindChildByName(child, L"SystemTrayIcon").try_as<Controls::Control>();
        if (!systemTrayIconElement) {
            return false;
        }

        if (!systemTrayIconElement.IsEnabled()) {
            hiddenRun++;
            return false;
        }

        if (pendingContainer) {
            SetItemContainerMargin(pendingContainer, pendingBefore, 0, vertical);
        }

        pendingContainer = child;
        pendingBefore = -spacing * hiddenRun;
        hiddenRun = 0;
        return false;
    });

    if (pendingContainer) {
        SetItemContainerMargin(pendingContainer, pendingBefore,
                               -spacing * hiddenRun, vertical);
    }

    return !!pendingContainer;
}

// Masque le bouton entier si toutes ses icônes sont masquées.
void UpdateControlCenterButtonPanel(FrameworkElement panel) {
    bool anyVisible;
    if (auto wrapGrid = panel.try_as<Controls::WrapGrid>()) {
        auto visibleCount =
            UpdateWrapGridHiddenItems(wrapGrid, [](FrameworkElement container) {
                auto icon = FindChildByName(container, L"SystemTrayIcon")
                                .try_as<Controls::Control>();
                return icon && !icon.IsEnabled();
            });
        if (!visibleCount) {
            return;
        }
        anyVisible = *visibleCount > 0;
    } else {
        anyVisible = UpdateControlCenterButtonStackPanel(panel);
    }

    FrameworkElement controlCenterButton =
        GetParentElementByName(panel, L"ControlCenterButton");
    if (!controlCenterButton) {
        Log(T(L"UpdateControlCenterButtonPanel: ControlCenterButton introuvable",
              L"UpdateControlCenterButtonPanel: ControlCenterButton not found"));
        return;
    }

    controlCenterButton.Visibility(anyVisible ? Visibility::Visible
                                              : Visibility::Collapsed);
}

// ---------------------------------------------------------------------------
// Application de l'état à une icône du ControlCenterButton
// ---------------------------------------------------------------------------
void RememberVolumeEntry(FrameworkElement iconView) {
    auto dispatcher = iconView.Dispatcher();
    std::lock_guard<std::mutex> lock(g_entriesMutex);
    if (!g_dispatcher) {
        g_dispatcher = dispatcher;
    }
    g_entries.erase(
        std::remove_if(g_entries.begin(), g_entries.end(),
                       [](const VolumeEntry& e) { return !e.iconView.get(); }),
        g_entries.end());
    for (const auto& e : g_entries) {
        if (e.iconView.get() == iconView) {
            return;
        }
    }
    g_entries.push_back({winrt::make_weak(iconView)});
}

bool IsRememberedVolumeEntry(FrameworkElement iconView) {
    std::lock_guard<std::mutex> lock(g_entriesMutex);
    for (const auto& e : g_entries) {
        if (e.iconView.get() == iconView) {
            return true;
        }
    }
    return false;
}

void ApplyControlCenterButtonIconStyle(FrameworkElement iconView) {
    FrameworkElement contentGrid = nullptr;

    FrameworkElement child = iconView;
    if ((child = FindChildByName(child, L"ContainerGrid")) &&
        (child = FindChildByName(child, L"ContentGrid"))) {
        contentGrid = child;
    } else {
        return;
    }

    // Seule l'icône Volume nous intéresse ; les autres (batterie...) sont ignorées.
    FrameworkElement textIconContent =
        FindChildByClassName(contentGrid, L"SystemTray.TextIconContent");
    if (!textIconContent) {
        return;
    }

    Controls::TextBlock innerTextBlock = nullptr;
    child = textIconContent;
    if ((child = FindChildByName(child, L"ContainerGrid")) &&
        (child = FindChildByName(child, L"Base")) &&
        (child = FindChildByName(child, L"InnerTextBlock"))) {
        innerTextBlock = child.as<Controls::TextBlock>();
    } else {
        Log(T(L"Apply: InnerTextBlock introuvable",
              L"Apply: InnerTextBlock not found"));
        return;
    }

    const bool volumeGlyph = IsVolumeGlyph(innerTextBlock.Text());
    if (!volumeGlyph && !IsRememberedVolumeEntry(iconView)) {
        return;
    }
    if (volumeGlyph) {
        RememberVolumeEntry(iconView);
    }

    bool hide = g_enabled.load();
    bool hidden = textIconContent.Visibility() == Visibility::Collapsed;
    if (hide != hidden) {
        Log(hide ? T(L"Masquage de l' icône volume", L"Hiding the volume icon")
                 : T(L"Restauration de l' icône volume",
                     L"Restoring the volume icon"));
        textIconContent.Visibility(hide ? Visibility::Collapsed
                                        : Visibility::Visible);
        if (auto control = iconView.try_as<Controls::Control>()) {
            control.IsEnabled(!hide);
        }
    }
    // État observable par l'agent (vérifie que l'icône a bien été prise en
    // charge, sinon il redémarre explorer pour injecter plus tôt).
    WriteRegDword(L"AppliedPid",
                  hide ? GetCurrentProcessId() : 0);

    // Le panneau parent contient [volume, réseau, batterie] ; il faut recalculer
    // ses marges dès que l'un des éléments change d'état.
    FrameworkElement parent = iconView;
    if ((parent = Media::VisualTreeHelper::GetParent(parent)
                      .try_as<FrameworkElement>()) &&
        winrt::get_class_name(parent) ==
            L"Windows.UI.Xaml.Controls.ContentPresenter" &&
        (parent = Media::VisualTreeHelper::GetParent(parent)
                      .try_as<FrameworkElement>()) &&
        parent.try_as<Controls::Panel>()) {
        if (g_panelWeak.get() != parent) {
            if (auto previous = g_panelWeak.get()) {
                previous.SizeChanged(g_panelSizeChangedToken);
            }
            g_panelWeak = winrt::make_weak(parent);
            g_panelSizeChangedToken = parent.SizeChanged(
                [](IInspectable const& sender, SizeChangedEventArgs const&) {
                    try {
                        if (auto panel = sender.try_as<FrameworkElement>()) {
                            UpdateControlCenterButtonPanel(panel);
                        }
                    } catch (...) {
                    }
                });
        }
        try {
            UpdateControlCenterButtonPanel(parent);
        } catch (...) {
        }
    }
}

// Ré-applique l'état courant à toutes les icônes connues (thread XAML).
void ReapplyAllOnUIThread() {
    std::vector<VolumeEntry> entries;
    {
        std::lock_guard<std::mutex> lock(g_entriesMutex);
        entries = g_entries;
    }
    for (const auto& entry : entries) {
        try {
            if (auto iconView = entry.iconView.get()) {
                ApplyControlCenterButtonIconStyle(iconView);
            }
        } catch (...) {
        }
    }
}

void PostReapply() {
    Core::CoreDispatcher dispatcher = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_entriesMutex);
        dispatcher = g_dispatcher;
    }
    if (!dispatcher) {
        return;
    }
    try {
        auto action = dispatcher.TryRunAsync(
            Core::CoreDispatcherPriority::Normal, []() { ReapplyAllOnUIThread(); });
        (void)action;
    } catch (...) {
    }
}

// ---------------------------------------------------------------------------
// Hook du constructeur IconView
// ---------------------------------------------------------------------------
using IconViewCtor_t = void*(WINAPI*)(void*);
IconViewCtor_t g_iconViewCtorOriginal = nullptr;

void* WINAPI IconViewCtorHook(void* pThis) {
    void* result = g_iconViewCtorOriginal(pThis);

    try {
        // pThis est l'objet d'implémentation C++/WinRT ; comme dans le mod
        // Windhawk, ((IUnknown**)pThis)[1] donne l'interface IUnknown interne
        // (composable) à partir de laquelle on récupère l'élément XAML.
        FrameworkElement iconView = nullptr;
        ((IUnknown**)pThis)[1]->QueryInterface(winrt::guid_of<FrameworkElement>(),
                                               winrt::put_abi(iconView));
        if (!iconView) {
            return result;
        }

        iconView.Loaded([](IInspectable const& sender, RoutedEventArgs const&) {
            try {
                auto element = sender.try_as<FrameworkElement>();
                if (!element) {
                    return;
                }
                if (winrt::get_class_name(element) != L"SystemTray.IconView") {
                    return;
                }
                if (element.Name() != L"SystemTrayIcon") {
                    return;
                }
                if (!IsChildOfElementByName(element, L"ControlCenterButton")) {
                    return;
                }
                ApplyControlCenterButtonIconStyle(element);
            } catch (...) {
            }
        });
    } catch (...) {
    }

    return result;
}

// ---------------------------------------------------------------------------
// Détection du chargement de SystemTray.dll
// ---------------------------------------------------------------------------
struct LdrUnicodeString {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR Buffer;
};

struct LDR_DLL_LOADED_NOTIFICATION_DATA_T {
    ULONG Flags;
    const LdrUnicodeString* FullDllName;
    const LdrUnicodeString* BaseDllName;
    PVOID DllBase;
    ULONG SizeOfImage;
};

union LDR_DLL_NOTIFICATION_DATA_T {
    ULONG Flags;
    LDR_DLL_LOADED_NOTIFICATION_DATA_T Loaded;
};

using LdrDllNotificationCallback = VOID(NTAPI*)(ULONG, const LDR_DLL_NOTIFICATION_DATA_T*, PVOID);
using LdrRegisterDllNotification_t = LONG(NTAPI*)(ULONG, LdrDllNotificationCallback, PVOID, PVOID*);

void HookSystemTray(HMODULE module, bool early);

VOID NTAPI DllNotificationCallback(ULONG reason,
                                   const LDR_DLL_NOTIFICATION_DATA_T* data,
                                   PVOID) {
    constexpr ULONG kReasonLoaded = 1;
    if (reason != kReasonLoaded || !data) {
        return;
    }
    const LdrUnicodeString* baseName = data->Loaded.BaseDllName;
    if (!baseName || !baseName->Buffer) {
        return;
    }
    std::wstring_view name(baseName->Buffer, baseName->Length / sizeof(wchar_t));
    if (_wcsicmp(std::wstring(name).c_str(), kTargetModule) == 0) {
        HookSystemTray(static_cast<HMODULE>(data->Loaded.DllBase), true);
    }
}

void HookSystemTray(HMODULE module, bool early) {
    std::lock_guard<std::mutex> lock(g_hookMutex);
    if (g_hookDone.load() || g_hookUnsupported.load()) {
        return;
    }

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(
        reinterpret_cast<BYTE*>(module) + dos->e_lfanew);
    DWORD timeDateStamp = nt->FileHeader.TimeDateStamp;
    DWORD sizeOfImage = nt->OptionalHeader.SizeOfImage;

    if (timeDateStamp != kExpectedTimeDateStamp ||
        sizeOfImage != kExpectedSizeOfImage) {
        g_hookUnsupported.store(true);
        QueueLog(T(L"SystemTray.dll non prise en charge (timestamp %08X, taille %X)",
                   L"SystemTray.dll not supported (timestamp %08X, size %X)"),
                 timeDateStamp, sizeOfImage);
        return;
    }

    BYTE* target = reinterpret_cast<BYTE*>(module) + kIconViewCtorRva;
    if (memcmp(target, kExpectedPrologue, sizeof(kExpectedPrologue)) != 0) {
        g_hookUnsupported.store(true);
        QueueLog(T(L"Prologue inattendu à RVA %X",
                   L"Unexpected prologue at RVA %X"),
                 kIconViewCtorRva);
        return;
    }

    MH_STATUS status = MH_CreateHook(target, reinterpret_cast<LPVOID>(&IconViewCtorHook),
                                     reinterpret_cast<LPVOID*>(&g_iconViewCtorOriginal));
    if (status != MH_OK) {
        QueueLog(T(L"MH_CreateHook a échoué: %d",
                   L"MH_CreateHook failed: %d"),
                 static_cast<int>(status));
        return;
    }
    status = MH_EnableHook(target);
    if (status != MH_OK) {
        MH_RemoveHook(target);
        QueueLog(T(L"MH_EnableHook a échoué: %d",
                   L"MH_EnableHook failed: %d"),
                 static_cast<int>(status));
        return;
    }

    // Statut publié seulement une fois le hook réellement actif (différé hors
    // du loader lock) : distingue un hook précoce (early=1) d'un hook tardif
    // (early=0, icônes existantes non masquées → l'agent redémarre explorer).
    g_hookDone.store(true);
    QueueHookStatus(GetCurrentProcessId(), early);
    QueueLog(T(L"Hook IconView::IconView installé (%p)",
               L"Hook IconView::IconView installed (%p)"),
             target);
}

// ---------------------------------------------------------------------------
// Surveillance de HKCU\Software\SoundIconHider\Enabled
// ---------------------------------------------------------------------------
DWORD WINAPI SettingsWatcherThread(LPVOID) {
    DWORD lastKick = ReadRegDword(L"Kick", 0);
    for (;;) {
        FlushPendingHook();
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegSubKey, 0,
                          KEY_NOTIFY | KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
            HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            RegNotifyChangeKeyValue(key, TRUE, REG_NOTIFY_CHANGE_LAST_SET,
                                    event, TRUE);

            bool enabled = ReadRegDword(L"Enabled", 0) != 0;
            bool previous = g_enabled.exchange(enabled);
            g_logEnabled.store(ReadRegDword(L"Log", 0) != 0);
            DWORD kick = ReadRegDword(L"Kick", 0);
            if (previous != enabled) {
                Log(L"Enabled -> %d", enabled ? 1 : 0);
            }
            // Kick : l'agent demande de republier AppliedPid (payload déjà
            // chargé au moment où il a détecté explorer).
            if (previous != enabled || kick != lastKick) {
                lastKick = kick;
                PostReapply();
            }

            const bool hookPending =
                !g_hookDone.load() && !g_hookUnsupported.load();
            WaitForSingleObject(event, hookPending ? 250 : 2000);
            CloseHandle(event);
            RegCloseKey(key);
        } else {
            bool previous = g_enabled.exchange(false);
            if (previous) {
                PostReapply();
            }
            Sleep(250);
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Initialisation (thread dédié, pas dans le loader lock)
// ---------------------------------------------------------------------------
DWORD WINAPI InitThread(LPVOID) {
    g_logEnabled.store(ReadRegDword(L"Log", 0) != 0);
    g_enabled.store(ReadRegDword(L"Enabled", 0) != 0);
    Log(L"Init (enabled=%d)", g_enabled.load() ? 1 : 0);

    // Si SystemTray.dll est déjà chargé, les icônes existent peut-être déjà :
    // le hook sera posé trop tard pour elles (l'agent s'en aperçoit via
    // HookEarly=0 et redémarre explorer).
    WriteRegDword(L"HookPid", 0);
    WriteRegDword(L"HookEarly", 0);

    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        Log(T(L"MH_Initialize a échoué: %d", L"MH_Initialize failed: %d"),
            static_cast<int>(status));
        g_hookUnsupported.store(true);
        return 0;
    }

    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto ldrRegister = ntdll
                           ? reinterpret_cast<LdrRegisterDllNotification_t>(
                                 GetProcAddress(ntdll, "LdrRegisterDllNotification"))
                           : nullptr;
    if (ldrRegister) {
        PVOID cookie = nullptr;
        ldrRegister(0, &DllNotificationCallback, nullptr, &cookie);
    }

    if (HMODULE module = GetModuleHandleW(kTargetModule)) {
        HookSystemTray(module, false);
    }

    HANDLE thread = CreateThread(nullptr, 0, SettingsWatcherThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    }
    return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
        if (thread) {
            CloseHandle(thread);
        }
    }
    return TRUE;
}
