// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// TraySlimPayload.cpp
// Injecté dans explorer.exe par TraySlim.exe.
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
// Le réordonnancement des miniatures par glisser-déposer (voie XAML,
// Windows 11 24H2+) est adapté du mod Windhawk "Taskbar Thumbnail Reorder" de
// m417z (GPL-3.0) : https://github.com/ramensoftware/windhawk-mods
//
// Licence : GPL-3.0-or-later (voir LICENSE).

#include <windows.h>
#include <unknwn.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.h>

#include "MinHook.h"
#include "../common/Common.h"

#undef GetCurrentTime

using namespace winrt::Windows::UI::Xaml;
using winrt::Windows::Foundation::IInspectable;
namespace Controls = winrt::Windows::UI::Xaml::Controls;
namespace Media = winrt::Windows::UI::Xaml::Media;
namespace Core = winrt::Windows::UI::Core;

namespace {

// ---------------------------------------------------------------------------
// Détection automatique du constructeur IconView::IconView(void) dans
// SystemTray.dll : signature des 30 premiers octets (prologue + cadre de pile),
// unique dans la section .text de la version ciblée. Voir README.md.
// ---------------------------------------------------------------------------
constexpr BYTE kCtorSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
    0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D,
    0x6C, 0x24, 0xC9, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00,
};

// Signature de ITaskbarButton::get_MinScalableWidth (TaskListButton) dans
// Taskbar.View.dll 2610.27000.0 : utilisée pour réduire la largeur minimale
// des boutons d'applications (mode icônes seules).
constexpr BYTE kMinScalableWidthSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48,
    0x8B, 0xFA, 0x48, 0x8B, 0xD9, 0x48, 0x8D, 0x81, 0xCC, 0x03, 0x00,
    0x00, 0xB9, 0xEC, 0x03, 0x00, 0x00, 0x48, 0x85, 0xDB, 0x48,
};

// Signature de TaskListButton::UpdateVisualStates (Taskbar.View.dll
// 2610.27000.0) : point d'accroche pour réduire les boutons d'applications.
constexpr BYTE kUpdateVisualStatesSignature[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18,
    0x48, 0x89, 0x78, 0x20, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56,
    0x41, 0x57, 0x48, 0x8D, 0x68, 0xA1, 0x48, 0x81, 0xEC, 0x00,
};

enum class TrayIconKind { Unknown, Volume, Network, Battery };
// Largeur (DIP) des boutons d'applications en mode compact (icônes seules) :
// identique aux boutons épinglés (SmallTaskbarButtonExtent).
constexpr DWORD kTaskbarCompactWidth = 32;
// Bornes (DIP) de la largeur adaptative des boutons d'applications :
// 32 = icône seule, 180 = largeur maximale Windows des boutons étiquetés.
constexpr double kTaskbarAdaptiveMinWidth = 32.0;
constexpr double kTaskbarAdaptiveMaxWidth = 180.0;
// En dessous de cette largeur, le libellé est masqué (icône seule).
constexpr double kTaskbarLabelMinWidth = 48.0;

using trayslim::kRegSubKey;
using trayslim::kIconVolume;
using trayslim::kIconNetwork;
using trayslim::kIconBattery;
using trayslim::kIconsDefault;
constexpr wchar_t kTargetModule[] = L"SystemTray.dll";
constexpr wchar_t kTaskbarModule[] = L"Taskbar.View.dll";
constexpr wchar_t kTaskbarDllModule[] = L"Taskbar.dll";
constexpr wchar_t kComctlModule[] = L"comctl32.dll";

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return trayslim::Tr(trayslim::ResolveLang(), fr, en);
}

// ---------------------------------------------------------------------------
// Journal de debug (activé par HKCU\Software\TraySlim\Log = 1)
// ---------------------------------------------------------------------------
std::atomic<bool> g_logEnabled{false};
std::mutex g_logMutex;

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
    std::wstring dir = std::wstring(path) + L"\\TraySlim";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring file = dir + L"\\payload.log";
    std::lock_guard<std::mutex> lock(g_logMutex);
    trayslim::RotateLogIfTooBig(file);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[1280];
    _snwprintf_s(line, _TRUNCATE,
                 L"%02u:%02u:%02u.%03u [pid %lu] %s\r\n", st.wHour,
                 st.wMinute, st.wSecond, st.wMilliseconds,
                 GetCurrentProcessId(), msg);

    HANDLE h = CreateFileW(
        file.c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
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
std::atomic<DWORD> g_hideIcons{kIconsDefault};
// 0 = largeur Windows par défaut ; 1 = boutons d'applications compacts
// (icônes seules, largeur kTaskbarCompactWidth).
std::atomic<DWORD> g_taskbarCompact{0};
std::atomic<bool> g_hookDone{false};
std::atomic<bool> g_hookUnsupported{false};
std::mutex g_hookMutex;
std::atomic<bool> g_taskbarHookDone{false};
std::atomic<bool> g_taskbarHookUnsupported{false};
std::mutex g_taskbarHookMutex;

DWORD CurrentTaskbarCompactWidth() {
    return (g_enabled.load() && g_taskbarCompact.load()) != 0
               ? kTaskbarCompactWidth
               : 0;
}

// Écritures différées hors du loader lock (notification de chargement DLL).
std::mutex g_pendingMutex;
bool g_pendingHookStatus = false;
DWORD g_pendingHookPid = 0;
DWORD g_pendingHookEarly = 0;
bool g_pendingUnsupported = false;
DWORD g_pendingUnsupportedPid = 0;
bool g_pendingReorderSupport = false;
DWORD g_pendingReorderSupportValue = 0;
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

void QueueHookUnsupported(DWORD pid) {
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    g_pendingUnsupported = true;
    g_pendingUnsupportedPid = pid;
}

void QueueReorderSupport(DWORD value) {
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    g_pendingReorderSupport = true;
    g_pendingReorderSupportValue = value;
}

void FlushPendingHook() {
    bool hasStatus = false;
    DWORD pid = 0;
    DWORD early = 0;
    bool hasUnsupported = false;
    DWORD unsupportedPid = 0;
    bool hasReorderSupport = false;
    DWORD reorderSupport = 0;
    std::vector<std::wstring> logs;
    {
        std::lock_guard<std::mutex> lock(g_pendingMutex);
        if (g_pendingHookStatus) {
            hasStatus = true;
            pid = g_pendingHookPid;
            early = g_pendingHookEarly;
            g_pendingHookStatus = false;
        }
        if (g_pendingUnsupported) {
            hasUnsupported = true;
            unsupportedPid = g_pendingUnsupportedPid;
            g_pendingUnsupported = false;
        }
        if (g_pendingReorderSupport) {
            hasReorderSupport = true;
            reorderSupport = g_pendingReorderSupportValue;
            g_pendingReorderSupport = false;
        }
        logs.swap(g_pendingLogs);
    }
    if (hasStatus) {
        WriteRegDword(L"HookPid", pid);
        WriteRegDword(L"HookEarly", early);
    }
    if (hasUnsupported) {
        WriteRegDword(L"HookUnsupported", unsupportedPid);
    }
    if (hasReorderSupport) {
        WriteRegDword(L"ThumbnailReorderSupport", reorderSupport);
    }
    for (const auto& line : logs) {
        Log(L"%s", line.c_str());
    }
}

struct VolumeEntry {
    winrt::weak_ref<FrameworkElement> iconView;
    bool hiddenByUs = false;
    bool disabledByUs = false;
};

struct EntryState {
    bool hiddenByUs = false;
    bool disabledByUs = false;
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
TrayIconKind IdentifyTrayIcon(const winrt::hstring& text) {
    std::wstring_view sv(text);
    if (sv.size() != 1) {
        return TrayIconKind::Unknown;
    }
    switch (sv[0]) {
        // Volume.
        case L'\uE74F':
        case L'\uE992':
        case L'\uE993':
        case L'\uE994':
        case L'\uE995':
        case L'\uEA85':
        case L'\uEBC5':
            return TrayIconKind::Volume;

        // Réseau (liste du mod Windhawk taskbar-tray-system-icon-tweaks).
        case L'\uE709':
        case L'\uE7F4':
        case L'\uE839':
        case L'\uE86C':
        case L'\uE86D':
        case L'\uE86E':
        case L'\uE86F':
        case L'\uE870':
        case L'\uEAA1':
        case L'\uEAA2':
        case L'\uEAA3':
        case L'\uEAA4':
        case L'\uEAA5':
        case L'\uEAA8':
        case L'\uEC1E':
        case L'\uEC3C':
        case L'\uEC3D':
        case L'\uEC3E':
        case L'\uEC3F':
        case L'\uF384':
        case L'\uF8C0':
        case L'\uF8C1':
        case L'\uF8C2':
        case L'\uF8C3':
        case L'\uF8C4':
        case L'\uF8C5':
        case L'\uF8C6':
        case L'\uF8C7':
        case L'\uF8C8':
        case L'\uF8C9':
        case L'\uF8CA':
        case L'\uF8CB':
        case L'\uF8CC':
            return TrayIconKind::Network;

        // Batterie (TextIconContent ; BatteryIconContent est traité à part).
        case L'\uE3C1': case L'\uE3C2': case L'\uE3C3': case L'\uE3C4':
        case L'\uE3C5': case L'\uE3C6': case L'\uE3C7': case L'\uE3C8':
        case L'\uE3C9': case L'\uE3CA': case L'\uE3CB':
        case L'\uE408': case L'\uE409': case L'\uE40A': case L'\uE40B':
        case L'\uE40C': case L'\uE40D': case L'\uE40E': case L'\uE40F':
        case L'\uE410': case L'\uE411': case L'\uE412': case L'\uE413':
        case L'\uE414': case L'\uE415': case L'\uE416': case L'\uE417':
        case L'\uE418': case L'\uE419': case L'\uE41A': case L'\uE41B':
        case L'\uE41C': case L'\uE41D':
        case L'\uEBA0': case L'\uEBA1': case L'\uEBA2': case L'\uEBA3':
        case L'\uEBA4': case L'\uEBA5': case L'\uEBA6': case L'\uEBA7':
        case L'\uEBA8': case L'\uEBA9': case L'\uEBAA': case L'\uEBAB':
        case L'\uEBAC': case L'\uEBAD': case L'\uEBAE': case L'\uEBAF':
        case L'\uEBB0': case L'\uEBB1': case L'\uEBB2': case L'\uEBB3':
        case L'\uEBB4': case L'\uEBB5': case L'\uEBB6': case L'\uEBB7':
        case L'\uEBB8': case L'\uEBB9': case L'\uEBBA': case L'\uEBBB':
        case L'\uEBBC': case L'\uEBBD': case L'\uEBBE': case L'\uEBBF':
        case L'\uEBC0':
        case L'\uEB17': case L'\uEC02': case L'\uF1E8':
            return TrayIconKind::Battery;
    }
    return TrayIconKind::Unknown;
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
    g_entries.push_back({winrt::make_weak(iconView), false, false});
}

EntryState GetEntryState(FrameworkElement iconView) {
    std::lock_guard<std::mutex> lock(g_entriesMutex);
    for (const auto& e : g_entries) {
        if (e.iconView.get() == iconView) {
            return {e.hiddenByUs, e.disabledByUs};
        }
    }
    return {};
}

void SetEntryState(FrameworkElement iconView, EntryState state) {
    std::lock_guard<std::mutex> lock(g_entriesMutex);
    for (auto& e : g_entries) {
        if (e.iconView.get() == iconView) {
            e.hiddenByUs = state.hiddenByUs;
            e.disabledByUs = state.disabledByUs;
            return;
        }
    }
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

    // Icône Volume, Réseau ou Batterie (SystemTray.BatteryIconContent).
    FrameworkElement iconContent = nullptr;
    TrayIconKind kind = TrayIconKind::Unknown;
    iconContent =
        FindChildByClassName(contentGrid, L"SystemTray.BatteryIconContent");
    if (iconContent) {
        kind = TrayIconKind::Battery;
    } else {
        iconContent =
            FindChildByClassName(contentGrid, L"SystemTray.TextIconContent");
        if (!iconContent) {
            return;
        }
        Controls::TextBlock innerTextBlock = nullptr;
        child = iconContent;
        if ((child = FindChildByName(child, L"ContainerGrid")) &&
            (child = FindChildByName(child, L"Base")) &&
            (child = FindChildByName(child, L"InnerTextBlock"))) {
            innerTextBlock = child.as<Controls::TextBlock>();
        } else {
            Log(T(L"Apply: InnerTextBlock introuvable",
                  L"Apply: InnerTextBlock not found"));
            return;
        }
        kind = IdentifyTrayIcon(innerTextBlock.Text());
        if (kind == TrayIconKind::Unknown &&
            !IsRememberedVolumeEntry(iconView)) {
            return;
        }
    }
    if (kind != TrayIconKind::Unknown) {
        RememberVolumeEntry(iconView);
    }

    EntryState state = GetEntryState(iconView);
    const bool enabled = g_enabled.load();
    bool requested = false;
    if (kind == TrayIconKind::Unknown) {
        // Entrée mémorisée dont le glyphe n'est plus reconnu : conserve l'état
        // masqué tant que le masquage est actif, restaure sinon.
        requested = enabled && state.hiddenByUs;
    } else {
        const DWORD bit = kind == TrayIconKind::Volume    ? kIconVolume
                          : kind == TrayIconKind::Network ? kIconNetwork
                                                          : kIconBattery;
        requested = enabled && (g_hideIcons.load() & bit) != 0;
    }

    auto control = iconView.try_as<Controls::Control>();
    if (requested) {
        // Ne revendique (hiddenByUs) que les icônes qu'on masque réellement :
        // une icône déjà masquée par Windows n'est pas modifiée à la
        // restauration.
        if (iconContent.Visibility() != Visibility::Collapsed) {
            Log(T(L"Masquage d'une icône système",
                  L"Hiding a system icon"));
            iconContent.Visibility(Visibility::Collapsed);
            state.hiddenByUs = true;
        }
        if (state.hiddenByUs && control && control.IsEnabled()) {
            control.IsEnabled(false);
            state.disabledByUs = true;
        }
    } else if (state.hiddenByUs || state.disabledByUs) {
        Log(T(L"Restauration d'une icône système",
              L"Restoring a system icon"));
        if (state.hiddenByUs) {
            iconContent.Visibility(Visibility::Visible);
            state.hiddenByUs = false;
        }
        if (state.disabledByUs && control) {
            control.IsEnabled(true);
            state.disabledByUs = false;
        }
    }
    SetEntryState(iconView, state);
    // État observable par l'agent (vérifie que le payload est actif, sinon il
    // redémarre explorer pour injecter plus tôt).
    WriteRegDword(L"AppliedPid", enabled ? GetCurrentProcessId() : 0);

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
void HookTaskbarView(HMODULE module, bool early);
void HookTaskbarDll(HMODULE module, bool early);
void HookComctl32(HMODULE module);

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
    const std::wstring moduleName(name);
    if (_wcsicmp(moduleName.c_str(), kTargetModule) == 0) {
        HookSystemTray(static_cast<HMODULE>(data->Loaded.DllBase), true);
    } else if (_wcsicmp(moduleName.c_str(), kTaskbarModule) == 0) {
        HookTaskbarView(static_cast<HMODULE>(data->Loaded.DllBase), true);
    } else if (_wcsicmp(moduleName.c_str(), kTaskbarDllModule) == 0) {
        HookTaskbarDll(static_cast<HMODULE>(data->Loaded.DllBase), true);
    } else if (_wcsicmp(moduleName.c_str(), kComctlModule) == 0) {
        HookComctl32(static_cast<HMODULE>(data->Loaded.DllBase));
    }
}

// Recherche toutes les occurrences d'une signature dans les sections
// exécutables du module.
template <size_t N>
std::vector<BYTE*> FindSignatures(HMODULE module, const BYTE (&signature)[N]) {
    std::vector<BYTE*> found;
    const BYTE* base = reinterpret_cast<const BYTE*>(module);
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    const DWORD sizeOfImage = nt->OptionalHeader.SizeOfImage;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) {
            continue;
        }
        DWORD va = section->VirtualAddress;
        DWORD size = section->Misc.VirtualSize
                         ? section->Misc.VirtualSize
                         : section->SizeOfRawData;
        if (va >= sizeOfImage) {
            continue;
        }
        if (size > sizeOfImage - va) {
            size = sizeOfImage - va;
        }
        if (size < N) {
            continue;
        }
        BYTE* start = const_cast<BYTE*>(base) + va;
        BYTE* last = start + size - N;
        for (BYTE* p = start; p <= last; ++p) {
            if (memcmp(p, signature, N) == 0) {
                found.push_back(p);
            }
        }
    }
    return found;
}

template <size_t N>
BYTE* FindUniqueSignature(HMODULE module, const BYTE (&signature)[N],
                          int& matches) {
    std::vector<BYTE*> found = FindSignatures(module, signature);
    matches = static_cast<int>(found.size());
    return found.size() == 1 ? found.front() : nullptr;
}

BYTE* FindIconViewCtor(HMODULE module, int& matches) {
    return FindUniqueSignature(module, kCtorSignature, matches);
}

BYTE* FindMinScalableWidth(HMODULE module, int& matches) {
    return FindUniqueSignature(module, kMinScalableWidthSignature, matches);
}

void HookSystemTray(HMODULE module, bool early) {
    std::lock_guard<std::mutex> lock(g_hookMutex);
    if (g_hookDone.load() || g_hookUnsupported.load()) {
        return;
    }

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(
        reinterpret_cast<BYTE*>(module) + dos->e_lfanew);
    const DWORD timeDateStamp = nt->FileHeader.TimeDateStamp;
    const DWORD sizeOfImage = nt->OptionalHeader.SizeOfImage;

    int matches = 0;
    BYTE* target = FindIconViewCtor(module, matches);
    if (!target) {
        g_hookUnsupported.store(true);
        QueueHookUnsupported(GetCurrentProcessId());
        QueueLog(T(L"Signature IconView introuvable ou ambiguë dans SystemTray.dll (%d occurrence(s), timestamp %08X, taille %X)",
                   L"IconView signature not found or ambiguous in SystemTray.dll (%d match(es), timestamp %08X, size %X)"),
                 matches, timeDateStamp, sizeOfImage);
        return;
    }

    MH_STATUS status = MH_CreateHook(target, reinterpret_cast<LPVOID>(&IconViewCtorHook),
                                     reinterpret_cast<LPVOID*>(&g_iconViewCtorOriginal));
    if (status != MH_OK) {
        QueueHookUnsupported(GetCurrentProcessId());
        QueueLog(T(L"MH_CreateHook a échoué: %d",
                   L"MH_CreateHook failed: %d"),
                 static_cast<int>(status));
        return;
    }
    status = MH_EnableHook(target);
    if (status != MH_OK) {
        MH_RemoveHook(target);
        QueueHookUnsupported(GetCurrentProcessId());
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
    QueueLog(T(L"Hook IconView::IconView installé (%p, RVA %X, auto-détecté)",
               L"Hook IconView::IconView installed (%p, RVA %X, auto-detected)"),
             target,
             static_cast<DWORD>(target - reinterpret_cast<BYTE*>(module)));
}

// ---------------------------------------------------------------------------
// Boutons de la barre des tâches compacts : ITaskbarButton::get_MinScalableWidth
// (TaskListButton) dans Taskbar.View.dll.
// ---------------------------------------------------------------------------
using GetMinScalableWidth_t = HRESULT(WINAPI*)(void*, float*);
GetMinScalableWidth_t g_getMinScalableWidthOriginal = nullptr;

HRESULT WINAPI MinScalableWidthHook(void* pThis, float* minWidth) {
    const HRESULT hr = g_getMinScalableWidthOriginal(pThis, minWidth);
    if (SUCCEEDED(hr) && minWidth && *minWidth > 0.0f) {
        const DWORD width = CurrentTaskbarCompactWidth();
        if (width != 0 && *minWidth > static_cast<float>(width)) {
            *minWidth = static_cast<float>(width);
        }
    }
    return hr;
}

using UpdateVisualStates_t = void(WINAPI*)(void*);
UpdateVisualStates_t g_updateVisualStatesOriginal = nullptr;

FrameworkElement ElementFromImplementation(void* pThis) {
    try {
        if (pThis) {
            FrameworkElement element = nullptr;
            ((IUnknown**)pThis)[1]->QueryInterface(
                winrt::guid_of<FrameworkElement>(), winrt::put_abi(element));
            return element;
        }
    } catch (...) {
    }
    return nullptr;
}

struct TaskbarButtonEntry {
    winrt::weak_ref<FrameworkElement> button;
    winrt::weak_ref<FrameworkElement> label;
    bool overridden = false;
    bool originalWidthKnown = false;
    double originalWidth = std::numeric_limits<double>::quiet_NaN();
    bool originalLabelVisibilityKnown = false;
    Visibility originalLabelVisibility = Visibility::Visible;
};

// Accédé uniquement sur le thread XAML de la barre des tâches.
std::vector<TaskbarButtonEntry> g_taskbarButtons;
Core::CoreDispatcher g_taskbarDispatcher{nullptr};
std::mutex g_taskbarDispatcherMutex;
winrt::weak_ref<FrameworkElement> g_taskbarRepeaterWeak;
winrt::event_token g_taskbarRepeaterSizeChangedToken{0};
void PostTaskbarReapply();

void EnsureTaskbarEntryLabel(TaskbarButtonEntry& entry,
                             FrameworkElement button) {
    if (entry.label) {
        if (entry.label.get()) {
            return;
        }
        entry.label = {};
    }
    try {
        if (auto iconPanel = FindChildByName(button, L"IconPanel")) {
            if (auto label = FindChildByName(iconPanel, L"LabelControl")) {
                entry.label = winrt::make_weak(label);
            }
        }
    } catch (...) {
    }
}

bool SameTaskbarElement(const FrameworkElement& a,
                        const FrameworkElement& b) {
    if (!a || !b) {
        return false;
    }
    return winrt::get_abi(a) == winrt::get_abi(b);
}

TaskbarButtonEntry* FindTaskbarEntry(FrameworkElement button, bool create) {
    g_taskbarButtons.erase(
        std::remove_if(g_taskbarButtons.begin(), g_taskbarButtons.end(),
                       [](const TaskbarButtonEntry& e) {
                           return !e.button.get();
                       }),
        g_taskbarButtons.end());
    for (auto& entry : g_taskbarButtons) {
        if (auto existing = entry.button.get();
            existing && SameTaskbarElement(existing, button)) {
            return &entry;
        }
    }
    if (!create) {
        return nullptr;
    }
    TaskbarButtonEntry entry;
    entry.button = winrt::make_weak(button);
    try {
        EnsureTaskbarEntryLabel(entry, button);
        if (auto dispatcher = button.Dispatcher()) {
            std::lock_guard<std::mutex> lock(g_taskbarDispatcherMutex);
            if (!g_taskbarDispatcher) {
                g_taskbarDispatcher = dispatcher;
            }
        }
    } catch (...) {
    }
    g_taskbarButtons.push_back(entry);
    return &g_taskbarButtons.back();
}

// Mémorise l'état Windows courant juste avant notre première modification :
// un bouton épinglé peut devenir « en cours avec libellé » et changer de
// largeur/visibilité entre-temps.
void SaveTaskbarOriginal(TaskbarButtonEntry& entry, FrameworkElement button) {
    if (entry.overridden) {
        return;
    }
    entry.overridden = true;
    try {
        entry.originalWidth = button.Width();
        entry.originalWidthKnown = true;
    } catch (...) {
    }
    if (auto label = entry.label.get()) {
        try {
            entry.originalLabelVisibility = label.Visibility();
            entry.originalLabelVisibilityKnown = true;
        } catch (...) {
        }
    }
}

void RestoreTaskbarEntry(TaskbarButtonEntry& entry) {
    auto button = entry.button.get();
    if (!button || !entry.overridden) {
        return;
    }
    EnsureTaskbarEntryLabel(entry, button);
    FrameworkElement label = entry.label.get();
    try {
        if (entry.originalWidthKnown) {
            const double original = entry.originalWidth;
            if (std::isnan(original)) {
                if (!std::isnan(button.Width())) {
                    button.Width(std::numeric_limits<double>::quiet_NaN());
                }
            } else if (button.Width() != original) {
                button.Width(original);
            }
        } else {
            button.ClearValue(FrameworkElement::WidthProperty());
        }
    } catch (...) {
    }
    if (label && entry.originalLabelVisibilityKnown &&
        label.Visibility() != entry.originalLabelVisibility) {
        try {
            label.Visibility(entry.originalLabelVisibility);
        } catch (...) {
        }
    }
    entry.overridden = false;
    entry.originalWidthKnown = false;
    entry.originalLabelVisibilityKnown = false;
}

bool IsRepeaterTaskbarButton(FrameworkElement button,
                             FrameworkElement* repeaterOut = nullptr) {
    try {
        auto parent = Media::VisualTreeHelper::GetParent(button)
                          .try_as<FrameworkElement>();
        if (parent && parent.Name() == L"TaskbarFrameRepeater") {
            if (repeaterOut) {
                *repeaterOut = parent;
            }
            return true;
        }
    } catch (...) {
    }
    return false;
}

bool IsRunningLabeledEntry(TaskbarButtonEntry& entry) {
    if (entry.overridden && entry.originalLabelVisibilityKnown) {
        return entry.originalLabelVisibility == Visibility::Visible;
    }
    if (auto button = entry.button.get()) {
        EnsureTaskbarEntryLabel(entry, button);
        if (auto label = entry.label.get()) {
            try {
                return label.Visibility() == Visibility::Visible;
            } catch (...) {
            }
        }
    }
    return false;
}

void RestoreAllTaskbarEntries() {
    for (auto& entry : g_taskbarButtons) {
        try {
            RestoreTaskbarEntry(entry);
        } catch (...) {
        }
    }
}

// Répartition adaptative : les boutons des applications en cours (avec
// libellé) se partagent la place disponible entre le bouton Démarrer et la
// zone de notification. Ils se réduisent progressivement ; sous
// kTaskbarLabelMinWidth le libellé est masqué et le bouton continue de se
// réduire jusqu'à kTaskbarAdaptiveMinWidth avant que Windows ne bascule les
// applications en trop dans le menu « ... ».
void ApplyAdaptiveTaskbarLayout() {
    static bool applying = false;
    if (applying) {
        return;
    }
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    } guard{applying};
    applying = true;
    try {
        g_taskbarButtons.erase(
            std::remove_if(g_taskbarButtons.begin(), g_taskbarButtons.end(),
                           [](const TaskbarButtonEntry& e) {
                               return !e.button.get();
                           }),
            g_taskbarButtons.end());
        if (CurrentTaskbarCompactWidth() == 0) {
            RestoreAllTaskbarEntries();
            return;
        }
        for (auto& entry : g_taskbarButtons) {
            if (auto button = entry.button.get()) {
                EnsureTaskbarEntryLabel(entry, button);
            }
        }
        FrameworkElement repeater = nullptr;
        for (auto& entry : g_taskbarButtons) {
            if (auto button = entry.button.get()) {
                if (IsRepeaterTaskbarButton(button, &repeater)) {
                    break;
                }
            }
        }
        if (!repeater) {
            return;
        }
        try {
            auto current = g_taskbarRepeaterWeak.get();
            if (!current ||
                winrt::get_abi(current) != winrt::get_abi(repeater)) {
                if (current) {
                    try {
                        current.SizeChanged(g_taskbarRepeaterSizeChangedToken);
                    } catch (...) {
                    }
                }
                g_taskbarRepeaterWeak = winrt::make_weak(repeater);
                g_taskbarRepeaterSizeChangedToken = repeater.SizeChanged(
                    [](IInspectable const&, SizeChangedEventArgs const&) {
                        PostTaskbarReapply();
                    });
            }
        } catch (...) {
        }
        std::vector<FrameworkElement> children;
        EnumChildElements(repeater, [&](FrameworkElement child) {
            children.push_back(child);
            return false;
        });
        if (children.empty()) {
            return;
        }
        // Limite droite : l'extension de barre des tâches la plus à droite
        // (zone de notification / horloge).
        double endX = 0.0;
        double bestRight = -1.0;
        int extensionIndex = -1;
        for (size_t i = 0; i < children.size(); ++i) {
            const std::wstring cls =
                winrt::get_class_name(children[i]).c_str();
            if (cls == L"Taskbar.TaskbarExtensionElement") {
                const auto offset = children[i].ActualOffset();
                const double right = offset.x + children[i].ActualWidth();
                if (right > bestRight) {
                    bestRight = right;
                    extensionIndex = static_cast<int>(i);
                    endX = offset.x;
                }
            }
        }
        if (extensionIndex < 0 || endX <= 0.0) {
            return;
        }
        auto isRunningChild = [&](FrameworkElement child) {
            for (auto& entry : g_taskbarButtons) {
                auto button = entry.button.get();
                if (button && SameTaskbarElement(button, child)) {
                    return IsRunningLabeledEntry(entry);
                }
            }
            return false;
        };
        double fixedWidth = 0.0;
        for (size_t i = 0; i < children.size(); ++i) {
            if (static_cast<int>(i) == extensionIndex) {
                continue;
            }
            const auto offset = children[i].ActualOffset();
            if (offset.x < 0.0) {
                continue;
            }
            if (offset.x >= 0.0 && offset.x < endX && isRunningChild(children[i])) {
                continue;
            }
            fixedWidth += children[i].ActualWidth();
        }
        auto isActiveChild = [&](FrameworkElement button) {
            for (auto& child : children) {
                if (SameTaskbarElement(child, button)) {
                    const double x = child.ActualOffset().x;
                    return x >= 0.0 && x < endX;
                }
            }
            return false;
        };
        int trackedRunning = 0;
        int runningCount = 0;
        int visibleRunning = 0;
        for (auto& entry : g_taskbarButtons) {
            auto button = entry.button.get();
            if (!button || !IsRepeaterTaskbarButton(button)) {
                continue;
            }
            if (IsRunningLabeledEntry(entry)) {
                ++trackedRunning;
                if (isActiveChild(button)) {
                    ++runningCount;
                    try {
                        if (button.Visibility() == Visibility::Visible) {
                            ++visibleRunning;
                        }
                    } catch (...) {
                    }
                }
            }
        }
        if (runningCount <= 0) {
            RestoreAllTaskbarEntries();
            return;
        }
        double width = (endX - fixedWidth) / runningCount;
        if (width > kTaskbarAdaptiveMaxWidth) {
            width = kTaskbarAdaptiveMaxWidth;
        }
        if (width < kTaskbarAdaptiveMinWidth) {
            width = kTaskbarAdaptiveMinWidth;
        }
        const bool showLabel = width >= kTaskbarLabelMinWidth;
        {
            static double lastLoggedWidth = -1.0;
            static int lastLoggedRunning = -1;
            if (width != lastLoggedWidth || runningCount != lastLoggedRunning) {
                lastLoggedWidth = width;
                lastLoggedRunning = runningCount;
                Log(L"Adaptive: endX=%.1f fixed=%.1f running=%d visible=%d (tracked=%d) children=%d width=%.1f label=%d",
                    endX, fixedWidth, runningCount, visibleRunning,
                    trackedRunning, static_cast<int>(children.size()), width,
                    showLabel ? 1 : 0);
            }
        }
        for (auto& entry : g_taskbarButtons) {
            auto button = entry.button.get();
            if (!button || !IsRepeaterTaskbarButton(button) ||
                !isActiveChild(button)) {
                continue;
            }
            if (!IsRunningLabeledEntry(entry)) {
                try {
                    RestoreTaskbarEntry(entry);
                } catch (...) {
                }
                continue;
            }
            try {
                if (auto label = entry.label.get()) {
                    SaveTaskbarOriginal(entry, button);
                    const Visibility wanted =
                        showLabel
                            ? (entry.originalLabelVisibilityKnown
                                   ? entry.originalLabelVisibility
                                   : label.Visibility())
                            : Visibility::Collapsed;
                    if (label.Visibility() != wanted) {
                        label.Visibility(wanted);
                    }
                } else {
                    SaveTaskbarOriginal(entry, button);
                }
                if (button.Width() != width) {
                    button.Width(width);
                }
            } catch (...) {
            }
        }
    } catch (...) {
    }
}

void ReapplyTaskbarButtonsOnUIThread() {
    ApplyAdaptiveTaskbarLayout();
}

void PostTaskbarReapply() {
    Core::CoreDispatcher dispatcher{nullptr};
    {
        std::lock_guard<std::mutex> lock(g_taskbarDispatcherMutex);
        dispatcher = g_taskbarDispatcher;
    }
    if (!dispatcher) {
        return;
    }
    try {
        auto action = dispatcher.TryRunAsync(
            Core::CoreDispatcherPriority::Normal,
            []() { ReapplyTaskbarButtonsOnUIThread(); });
        (void)action;
    } catch (...) {
    }
}

DWORD WINAPI TaskbarWatchThread(LPVOID) {
    for (;;) {
        if (CurrentTaskbarCompactWidth() != 0) {
            PostTaskbarReapply();
        }
        // Repli lent : les changements de taille du répéteur et les mises à
        // jour de boutons déclenchent déjà un recalcul.
        Sleep(1000);
    }
    return 0;
}

void WINAPI UpdateVisualStatesHook(void* pThis) {
    g_updateVisualStatesOriginal(pThis);
    try {
        FrameworkElement button = ElementFromImplementation(pThis);
        if (!button) {
            return;
        }
        if (!FindTaskbarEntry(button, true)) {
            return;
        }
        ApplyAdaptiveTaskbarLayout();
    } catch (...) {
    }
}

// ---------------------------------------------------------------------------
// Réordonnancement des miniatures de la barre des tâches par glisser-déposer.
// Voie XAML (Windows 11 24H2+ uniquement), adaptée du mod Windhawk
// « Taskbar Thumbnail Reorder » de m417z (GPL-3.0) :
// https://github.com/ramensoftware/windhawk-mods
// ---------------------------------------------------------------------------
// Signatures des fonctions ciblées (RVA dans les DLL de la build locale) :
//   Taskbar.View.dll 2610.27000.0 :
//     HoverFlyoutModel::TargetItemKey                     RVA 0x2DFBD8
//     TaskItemThumbnailList::OnPointerMoved               RVA 0x19A660
//     FlyoutFrame::UpdateFlyoutPosition                   RVA 0x2B2670
//   Taskbar.dll :
//     TaskItemThumbnail::TaskItemThumbnail (7 args)       RVA 0xC2340
//     TaskGroup::Thumbnails                               RVA 0x2D48C
//     CTaskGroup::GetNumItems                             RVA 0x686C0
//     CTaskListWnd::_GetTBGroupFromGroup                  RVA 0x69E20
//     CTaskBtnGroup::GetGroupType                         RVA 0x3CAF0
//     CTaskBtnGroup::IndexOfTaskItem                      RVA 0x66E20
//     CTaskListWnd::TaskInclusionChanged                  RVA 0x687A0
//     TaskItemFilter::IsTaskAllowed                       RVA 0x68860
//     CTaskListWnd::HandleExtendedUIClick                 RVA 0x168BA0
//     IVector<...TaskItemThumbnail>::Size                 RVA 0xC73CC
//     IVector<...TaskItemThumbnail>::GetAt                RVA 0x7B734
constexpr BYTE kHoverFlyoutTargetItemKeySignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x55,
    0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0x05, 0x4F,
};
constexpr BYTE kTaskItemThumbnailListOnPointerMovedSignature[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0x05, 0xD3, 0x59, 0x79,
    0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x44, 0x24, 0x30, 0x48, 0x89, 0x54,
    0x24, 0x28, 0x48, 0x8D, 0x41, 0xD8,
};
constexpr BYTE kFlyoutFrameUpdateFlyoutPositionSignature[] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48,
    0x89, 0x78, 0x20, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x8D, 0xA8, 0xF8, 0xFE, 0xFF, 0xFF,
};
constexpr BYTE kTaskItemThumbnailCtorSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89,
    0x4C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x49, 0x8B, 0xF8, 0x48,
    0x8B, 0xDA, 0x48, 0x8B, 0xF1,
};
constexpr BYTE kTaskGroupThumbnailsSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xD9, 0x48, 0x81, 0xEC,
    0xF0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x91,
};
constexpr BYTE kTaskGroupGetNumItemsSignature[] = {
    0x48, 0x8B, 0x51, 0x20, 0x33, 0xC0, 0x48, 0x85, 0xD2, 0x74, 0x02, 0x8B,
    0x02, 0xC3,
};
constexpr BYTE kTaskListWndGetTBGroupFromGroupSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89,
    0x74, 0x24, 0x20, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC,
    0x20, 0x4D, 0x8B, 0xE0, 0x4C, 0x8B, 0xFA, 0x4C, 0x8B, 0xF1,
};
constexpr BYTE kTaskBtnGroupGetGroupTypeSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79,
    0x20, 0x00, 0x48, 0x8B, 0xD9, 0x74, 0x0E, 0x8B, 0x43, 0x20,
};
constexpr BYTE kTaskBtnGroupIndexOfTaskItemSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20,
    0x48, 0x8B, 0x41, 0x18, 0x48, 0x83, 0xCF, 0xFF, 0x4C, 0x8B, 0xFA, 0x48,
    0x8B, 0xE9, 0x48, 0x85,
};
constexpr BYTE kTaskListWndTaskInclusionChangedSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF2, 0x48,
    0x8B, 0xE9, 0x48, 0x8B, 0x89, 0xC0, 0x01, 0x00, 0x00, 0x48, 0x8D, 0x15,
};
constexpr BYTE kTaskItemFilterIsTaskAllowedSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0xDA, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xD2, 0x74, 0x54, 0x48, 0x8B, 0x02,
    0x48, 0x8B, 0xCA,
};
constexpr BYTE kTaskListWndHandleExtendedUIClickSignature[] = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C,
    0x24, 0xD1, 0x48, 0x81, 0xEC, 0xB8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05,
};
constexpr BYTE kThumbnailVectorSizeSignature[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC,
    0x60, 0x48, 0x8B, 0x05, 0x60, 0xAC, 0x18, 0x00, 0x48, 0x33, 0xC4, 0x48,
    0x89, 0x45, 0xF0,
};
constexpr BYTE kThumbnailVectorGetAtSignature[] = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x48, 0x8B, 0xEC, 0x48, 0x83,
    0xEC, 0x60, 0x48, 0x8B, 0x05, 0xF7, 0x68, 0x1D, 0x00, 0x48, 0x33, 0xC4,
    0x48, 0x89, 0x45, 0xF8,
};

// IID WinUI 2 (MUX) : IItemsRepeater et IItemsSourceView. Le payload n'inclut
// pas la projection WinUI 2 (~3,5 Mo d'en-têtes) : appels COM bruts.
constexpr GUID kIidItemsRepeater = {
    0x0BD894F2, 0xEDFC, 0x5DDF, {0xA1, 0x66, 0x2D, 0xB1, 0x4B, 0xBF, 0xDF, 0x35}};
constexpr GUID kIidItemsSourceView = {
    0xF7F802DE, 0xE79C, 0x5C5F, {0xAB, 0xF8, 0xCC, 0xBD, 0x48, 0x6B, 0x89, 0xD6}};
// Slots vtable : IUnknown (0..2) + IInspectable (3..5) puis méthodes de
// l'interface dans l'ordre de sa déclaration (Microsoft.UI.Xaml.Controls.0.h).
constexpr size_t kItemsRepeaterSlotGetItemsSourceView = 8;
constexpr size_t kItemsRepeaterSlotTryGetElement = 20;
constexpr size_t kItemsSourceViewSlotGetCount = 6;

// État registre (HKCU\Software\TraySlim\ThumbnailReorder) : 0 par défaut.
std::atomic<bool> g_thumbnailReorder{false};

// État des hooks de réordonnancement.
std::atomic<bool> g_taskbarDllHooksDone{false};
std::atomic<bool> g_taskbarDllHooksReady{false};
std::mutex g_taskbarDllHooksMutex;
std::atomic<bool> g_comctlHooksDone{false};
std::atomic<bool> g_comctlHooksReady{false};
std::mutex g_comctlHooksMutex;
std::atomic<bool> g_taskbarViewReorderHooksDone{false};
std::atomic<bool> g_taskbarViewReorderHooksReady{false};
std::mutex g_taskbarViewReorderMutex;
std::atomic<bool> g_reorderSupportFailed{false};

// ThumbnailReorderSupport : 0 = en attente, 1 = hooks installés,
// 2 = non pris en charge (version de Windows ou signatures).
void MarkThumbnailReorderUnsupported() {
    g_reorderSupportFailed.store(true);
    QueueReorderSupport(2);
}

void RefreshThumbnailReorderSupport() {
    if (!trayslim::IsWindows11_24H2OrGreater() ||
        g_reorderSupportFailed.load()) {
        QueueReorderSupport(2);
        return;
    }
    if (g_taskbarDllHooksReady.load() &&
        g_taskbarViewReorderHooksReady.load() && g_comctlHooksReady.load()) {
        QueueReorderSupport(1);
    }
}

// Capture du DPA courant manipulé par CTaskBtnGroup::IndexOfTaskItem
// (thread UI uniquement, via le hook comctl32!DPA_GetPtr).
std::atomic<DWORD> g_getPtrCaptureForThreadId{0};
void* g_getPtrLastHdpa = nullptr;
using DpaGetPtr_t = void*(WINAPI*)(void*, INT_PTR);
using DpaDeletePtr_t = void*(WINAPI*)(void*, int);
using DpaInsertPtr_t = void*(WINAPI*)(void*, int, void*);
DpaGetPtr_t g_dpaGetPtrOriginal = nullptr;
DpaDeletePtr_t g_dpaDeletePtr = nullptr;
DpaInsertPtr_t g_dpaInsertPtr = nullptr;

struct DpaHeader {
    int cpItems;
    void** pArray;
    HANDLE hHeap;
    int cpCapacity;
    int cpGrow;
};

// Correspondance miniature XAML -> (groupe de tâches, tâche).
struct ThumbnailTaskItemMapping {
    winrt::weak_ref<IInspectable> thumbnail;
    void* taskGroup = nullptr;
    void* taskItem = nullptr;
};
std::vector<ThumbnailTaskItemMapping> g_thumbnailTaskItemMapping;
winrt::weak_ref<IInspectable> g_taskGroupThumbnails;

// État XAML (thread UI de la barre des tâches uniquement).
bool g_inHoverFlyoutModelTargetItemKey = false;
bool g_reorderingXamlThumbnails = false;
bool g_hasThumbnailAnimations = true;
bool g_taskItemFilterDisallowAll = false;
DWORD g_taskInclusionChangeLastTickCount = 0;

// Adresses résolues dans Taskbar.dll (hooks et appels directs).
void* g_taskListUiVtable = nullptr;
using TaskItemThumbnailCtor_t = void*(WINAPI*)(void*, void*, void*, void*, void*, void*, bool);
using TaskGroupThumbnails_t = void*(WINAPI*)(void*, void*);
using TaskListWndHandleExtendedUIClick_t = HRESULT(WINAPI*)(void*, void*, void*, void*);
using TaskItemFilterIsTaskAllowed_t = bool(WINAPI*)(void*, void*);
using TaskGroupGetNumItems_t = int(WINAPI*)(void*);
using TaskListWndGetTBGroupFromGroup_t = void*(WINAPI*)(void*, void*, int*);
using TaskBtnGroupGetGroupType_t = int(WINAPI*)(void*);
using TaskBtnGroupIndexOfTaskItem_t = int(WINAPI*)(void*, void*);
using TaskListWndTaskInclusionChanged_t = HRESULT(WINAPI*)(void*, void*, void*);
using ThumbnailVectorSize_t = int(WINAPI*)(void*);
using ThumbnailVectorGetAt_t = void*(WINAPI*)(void*, void**, int);
TaskItemThumbnailCtor_t g_taskItemThumbnailCtorOriginal = nullptr;
TaskGroupThumbnails_t g_taskGroupThumbnailsOriginal = nullptr;
TaskListWndHandleExtendedUIClick_t g_handleExtendedUIClickOriginal = nullptr;
TaskItemFilterIsTaskAllowed_t g_isTaskAllowedOriginal = nullptr;
TaskGroupGetNumItems_t g_taskGroupGetNumItems = nullptr;
TaskListWndGetTBGroupFromGroup_t g_getTBGroupFromGroup = nullptr;
TaskBtnGroupGetGroupType_t g_getGroupType = nullptr;
TaskBtnGroupIndexOfTaskItem_t g_indexOfTaskItem = nullptr;
TaskListWndTaskInclusionChanged_t g_taskInclusionChanged = nullptr;
ThumbnailVectorSize_t g_thumbnailVectorSize = nullptr;
ThumbnailVectorGetAt_t g_thumbnailVectorGetAt = nullptr;

// Hooks Taskbar.View.dll.
using HoverFlyoutModelTargetItemKey_t = void(WINAPI*)(void*, void*);
using TaskItemThumbnailListOnPointerMoved_t = int(WINAPI*)(void*, void*);
using FlyoutFrameUpdateFlyoutPosition_t = void(WINAPI*)(void*);
HoverFlyoutModelTargetItemKey_t g_hoverFlyoutTargetItemKeyOriginal = nullptr;
TaskItemThumbnailListOnPointerMoved_t g_onPointerMovedOriginal = nullptr;
FlyoutFrameUpdateFlyoutPosition_t g_updateFlyoutPositionOriginal = nullptr;

struct ComUnknownGuard {
    void* ptr;
    ~ComUnknownGuard() {
        if (ptr) {
            reinterpret_cast<IUnknown*>(ptr)->Release();
        }
    }
};

bool InstallReorderHook(BYTE* target, LPVOID detour, LPVOID* original,
                        const wchar_t* name) {
    MH_STATUS status = MH_CreateHook(target, detour, original);
    if (status != MH_OK) {
        QueueLog(T(L"MH_CreateHook %s a échoué: %d",
                   L"MH_CreateHook %s failed: %d"),
                 name, static_cast<int>(status));
        return false;
    }
    status = MH_EnableHook(target);
    if (status != MH_OK) {
        MH_RemoveHook(target);
        QueueLog(T(L"MH_EnableHook %s a échoué: %d",
                   L"MH_EnableHook %s failed: %d"),
                 name, static_cast<int>(status));
        return false;
    }
    return true;
}

// RtlQueryFeatureConfiguration(60511437) : animations des miniatures. Comme
// dans le mod, l'absence de configuration (défaut) vaut activé ; le
// contournement de FlyoutFrame::UpdateFlyoutPosition ne sert que si la
// fonctionnalité est explicitement désactivée.
bool QueryThumbnailAnimationsFeature() {
    constexpr UINT32 kThumbnailAnimationsFeature = 60511437;
#pragma pack(push, 1)
    struct RtlFeatureConfiguration {
        unsigned int featureId;
        unsigned __int32 group : 4;
        unsigned __int32 enabledState : 2;
        unsigned __int32 enabledStateOptions : 1;
        unsigned __int32 unused1 : 1;
        unsigned __int32 variant : 6;
        unsigned __int32 variantPayloadKind : 2;
        unsigned __int32 unused2 : 16;
        unsigned int payload;
    };
#pragma pack(pop)
    using RtlQueryFeatureConfiguration_t =
        int(NTAPI*)(UINT32, int, INT64*, RtlFeatureConfiguration*);
    static RtlQueryFeatureConfiguration_t query = []() {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        return ntdll ? reinterpret_cast<RtlQueryFeatureConfiguration_t>(
                           GetProcAddress(ntdll, "RtlQueryFeatureConfiguration"))
                     : nullptr;
    }();
    if (!query) {
        return true;
    }
    RtlFeatureConfiguration feature{};
    INT64 changeStamp = 0;
    const HRESULT hr = static_cast<HRESULT>(
        query(kThumbnailAnimationsFeature, 1, &changeStamp, &feature));
    if (SUCCEEDED(hr)) {
        if (feature.enabledState == 1) {  // désactivée
            return false;
        }
        if (feature.enabledState == 2) {  // activée
            return true;
        }
    }
    return true;
}

bool LookupThumbnailTaskItem(void* thumbnailPtr, void** taskItem,
                             void** taskGroup) {
    for (const auto& item : g_thumbnailTaskItemMapping) {
        auto thumbnail = item.thumbnail.get();
        if (!thumbnail) {
            continue;
        }
        if (winrt::get_abi(thumbnail) == thumbnailPtr) {
            *taskItem = item.taskItem;
            *taskGroup = item.taskGroup;
            return true;
        }
    }
    return false;
}

void AddTaskItemThumbnailMapping(IInspectable const& thumbnail,
                                 void* taskGroup,
                                 void* taskItem) {
    g_thumbnailTaskItemMapping.erase(
        std::remove_if(g_thumbnailTaskItemMapping.begin(),
                       g_thumbnailTaskItemMapping.end(),
                       [&](const ThumbnailTaskItemMapping& item) {
                           auto existing = item.thumbnail.get();
                           if (!existing) {
                               return true;
                           }
                           if (winrt::get_abi(existing) ==
                               winrt::get_abi(thumbnail)) {
                               return true;
                           }
                           return item.taskGroup == taskGroup &&
                                  item.taskItem == taskItem;
                       }),
        g_thumbnailTaskItemMapping.end());
    ThumbnailTaskItemMapping entry;
    entry.thumbnail = winrt::make_weak(thumbnail);
    entry.taskGroup = taskGroup;
    entry.taskItem = taskItem;
    g_thumbnailTaskItemMapping.push_back(std::move(entry));
}

void* WINAPI TaskItemThumbnailCtorHook(void* pThis, void* taskItemRef,
                                       void* taskGroup, void* taskItem,
                                       void* taskListUi, void* imagingFactory,
                                       bool flag) {
    void* result = g_taskItemThumbnailCtorOriginal(
        pThis, taskItemRef, taskGroup, taskItem, taskListUi, imagingFactory,
        flag);
    if (g_taskbarDllHooksReady.load() && g_thumbnailReorder.load() &&
        result) {
        try {
            // L'inner IUnknown composable est à result + 2 pointeurs (0x10).
            IInspectable obj = nullptr;
            reinterpret_cast<IUnknown*>(static_cast<BYTE*>(result) +
                                        2 * sizeof(void*))
                ->QueryInterface(winrt::guid_of<IInspectable>(),
                                 winrt::put_abi(obj));
            if (obj) {
                AddTaskItemThumbnailMapping(obj, taskGroup, taskItem);
            }
        } catch (...) {
        }
    }
    return result;
}

void* WINAPI TaskGroupThumbnailsHook(void* pThis, void* sret) {
    void* result = g_taskGroupThumbnailsOriginal(pThis, sret);
    if (g_taskbarDllHooksReady.load() && g_thumbnailReorder.load() &&
        g_inHoverFlyoutModelTargetItemKey && result) {
        try {
            IInspectable obj = nullptr;
            IUnknown* vector = *static_cast<IUnknown**>(result);
            if (vector) {
                vector->QueryInterface(winrt::guid_of<IInspectable>(),
                                       winrt::put_abi(obj));
            }
            if (obj) {
                const bool assign = [&]() {
                    auto current = g_taskGroupThumbnails.get();
                    return !current || winrt::get_abi(current) !=
                                            winrt::get_abi(obj);
                }();
                if (assign) {
                    g_taskGroupThumbnails = winrt::make_weak(obj);
                    g_thumbnailTaskItemMapping.erase(
                        std::remove_if(
                            g_thumbnailTaskItemMapping.begin(),
                            g_thumbnailTaskItemMapping.end(),
                            [](const ThumbnailTaskItemMapping& item) {
                                return !item.thumbnail.get();
                            }),
                        g_thumbnailTaskItemMapping.end());
                }
            }
        } catch (...) {
        }
    }
    return result;
}

bool WINAPI TaskItemFilterIsTaskAllowedHook(void* pThis, void* taskItem) {
    if (g_taskbarDllHooksReady.load() && g_taskItemFilterDisallowAll) {
        return false;
    }
    return g_isTaskAllowedOriginal(pThis, taskItem);
}

HRESULT WINAPI HandleExtendedUIClickHook(void* pThis, void* taskGroup,
                                         void* taskItem, void* launcherOptions) {
    if (g_taskbarDllHooksReady.load() && g_reorderingXamlThumbnails) {
        g_reorderingXamlThumbnails = false;
        return S_OK;
    }
    return g_handleExtendedUIClickOriginal(pThis, taskGroup, taskItem,
                                           launcherOptions);
}

void* WINAPI DpaGetPtrHook(void* hdpa, INT_PTR index) {
    if (g_getPtrCaptureForThreadId.load() == GetCurrentThreadId()) {
        g_getPtrLastHdpa = hdpa;
    }
    return g_dpaGetPtrOriginal(hdpa, index);
}

DpaHeader* GetTaskItemsArray(void* taskGroup) {
    if (!taskGroup || !g_taskGroupGetNumItems) {
        return nullptr;
    }
    // CTaskGroup::GetNumItems se réduit à lire l'entier pointé par le champ
    // taskItemsArray (offset 0x20 dans CTaskGroup). En l'appelant sur un faux
    // objet (tableau de pointeurs vers des entiers), on récupère l'offset du
    // champ sous forme d'indice de pointeur.
    static const size_t offset = []() -> size_t {
        constexpr int kIntArraySize = 256;
        int arrayOfInts[kIntArraySize];
        int* arrayOfIntPtrs[kIntArraySize];
        for (int i = 0; i < kIntArraySize; ++i) {
            arrayOfInts[i] = i;
            arrayOfIntPtrs[i] = &arrayOfInts[i];
        }
        return static_cast<size_t>(g_taskGroupGetNumItems(arrayOfIntPtrs));
    }();
    return static_cast<DpaHeader*>(
        reinterpret_cast<void**>(taskGroup)[offset]);
}

// Retrouve le sous-objet ITaskListUI dans CTaskListWnd en cherchant le pointeur
// de vtable (CTaskListWnd::vftable{for ITaskListUI}) dans l'objet.
void* QueryTaskListUiViaVtable(void* taskListWnd) {
    if (!taskListWnd || !g_taskListUiVtable) {
        return nullptr;
    }
    for (size_t i = 0; i < 32; ++i) {
        void** slot = static_cast<void**>(taskListWnd) + i;
        if (*slot == g_taskListUiVtable) {
            return slot;
        }
    }
    return nullptr;
}

bool MoveTaskInTaskList(HWND hTaskListWnd, void* pTaskListWnd,
                        void* taskGroup, void* taskItemFrom, void* taskItemTo,
                        const std::vector<void*>& taskItemsToReposition) {
    if (!g_getTBGroupFromGroup || !g_getGroupType || !g_indexOfTaskItem ||
        !g_taskInclusionChanged || !g_dpaDeletePtr || !g_dpaInsertPtr) {
        return false;
    }
    void* taskBtnGroup =
        g_getTBGroupFromGroup(pTaskListWnd, taskGroup, nullptr);
    if (!taskBtnGroup) {
        return false;
    }
    const int groupType = g_getGroupType(taskBtnGroup);
    if (groupType != 1 && groupType != 3) {
        return false;
    }
    void* pThisTaskListUi = QueryTaskListUiViaVtable(pTaskListWnd);
    if (!pThisTaskListUi) {
        Log(L"MoveTaskInTaskList: ITaskListUI introuvable (taskListWnd=%p)",
            pTaskListWnd);
        return false;
    }

    g_getPtrLastHdpa = nullptr;
    g_getPtrCaptureForThreadId.store(GetCurrentThreadId());
    const int indexFrom = g_indexOfTaskItem(taskBtnGroup, taskItemFrom);
    g_getPtrCaptureForThreadId.store(0);
    if (indexFrom == -1) {
        return false;
    }
    DpaHeader* buttonsArray = static_cast<DpaHeader*>(g_getPtrLastHdpa);
    if (!buttonsArray) {
        return false;
    }
    g_getPtrLastHdpa = nullptr;

    g_getPtrCaptureForThreadId.store(GetCurrentThreadId());
    const int indexTo = g_indexOfTaskItem(taskBtnGroup, taskItemTo);
    g_getPtrCaptureForThreadId.store(0);
    if (indexTo == -1) {
        return false;
    }
    if (static_cast<DpaHeader*>(g_getPtrLastHdpa) != buttonsArray) {
        return false;
    }

    void* button = g_dpaDeletePtr(buttonsArray, indexFrom);
    if (!button) {
        return false;
    }
    g_dpaInsertPtr(buttonsArray, indexTo, button);

    g_taskInclusionChangeLastTickCount = GetTickCount();

    HWND hThumbnailWnd = GetCapture();
    if (hThumbnailWnd) {
        wchar_t className[32];
        if (GetClassNameW(hThumbnailWnd, className, 32) == 0 ||
            _wcsicmp(className, L"TaskListThumbnailWnd") != 0) {
            hThumbnailWnd = nullptr;
        }
    }
    if (hThumbnailWnd) {
        SendMessageW(hThumbnailWnd, WM_SETREDRAW, FALSE, 0);
    }

    // Retire puis réinsère chaque tâche décalée avec TaskItemFilter bloqué,
    // pour que Windows recalcule leur position sans toucher à la miniature
    // glissée (qui garde son état « Pressed »).
    g_taskItemFilterDisallowAll = true;
    for (void* taskItem : taskItemsToReposition) {
        g_taskInclusionChanged(pThisTaskListUi, taskGroup, taskItem);
    }
    g_taskItemFilterDisallowAll = false;
    for (void* taskItem : taskItemsToReposition) {
        g_taskInclusionChanged(pThisTaskListUi, taskGroup, taskItem);
    }

    if (hThumbnailWnd) {
        SendMessageW(hThumbnailWnd, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(hThumbnailWnd, nullptr, nullptr,
                     RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    (void)hTaskListWnd;
    return true;
}

struct TaskbarEnumContext {
    void* taskGroup;
    void* taskItemFrom;
    void* taskItemTo;
    const std::vector<void*>* taskItemsToReposition;
};

BOOL CALLBACK EnumTaskbarWindowsProc(HWND hWnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<TaskbarEnumContext*>(lParam);
    wchar_t className[32];
    if (GetClassNameW(hWnd, className, 32) == 0) {
        return TRUE;
    }
    bool secondary;
    if (_wcsicmp(className, L"Shell_TrayWnd") == 0) {
        secondary = false;
    } else if (_wcsicmp(className, L"Shell_SecondaryTrayWnd") == 0) {
        secondary = true;
    } else {
        return TRUE;
    }
    const HWND hTaskSwWnd =
        secondary ? FindWindowExW(hWnd, nullptr, L"WorkerW", nullptr)
                  : static_cast<HWND>(GetPropW(hWnd, L"TaskbandHWND"));
    if (!hTaskSwWnd) {
        return TRUE;
    }
    const HWND hTaskListWnd =
        FindWindowExW(hTaskSwWnd, nullptr, L"MSTaskListWClass", nullptr);
    if (!hTaskListWnd) {
        return TRUE;
    }
    void* pTaskListWnd =
        reinterpret_cast<void*>(GetWindowLongPtrW(hTaskListWnd, 0));
    if (!pTaskListWnd) {
        return TRUE;
    }
    if (!MoveTaskInTaskList(hTaskListWnd, pTaskListWnd, ctx->taskGroup,
                            ctx->taskItemFrom, ctx->taskItemTo,
                            *ctx->taskItemsToReposition)) {
        Log(L"MoveTaskInTaskList: échec (taskbar=%p)", hTaskListWnd);
    }
    return TRUE;
}

bool MoveTaskInGroup(void* taskGroup, void* taskItemFrom, void* taskItemTo,
                     const std::vector<void*>& taskItemsToReposition) {
    DpaHeader* taskItemsArray = GetTaskItemsArray(taskGroup);
    if (!taskItemsArray) {
        return false;
    }
    const int taskItemsCount = taskItemsArray->cpItems;
    void** taskItems = taskItemsArray->pArray;
    if (!taskItems || taskItemsCount <= 0) {
        return false;
    }
    int indexFrom = -1;
    int indexTo = -1;
    for (int i = 0; i < taskItemsCount; ++i) {
        if (taskItems[i] == taskItemFrom) {
            indexFrom = i;
            break;
        }
    }
    if (indexFrom == -1) {
        return false;
    }
    for (int i = 0; i < taskItemsCount; ++i) {
        if (taskItems[i] == taskItemTo) {
            indexTo = i;
            break;
        }
    }
    if (indexTo == -1) {
        return false;
    }
    void* temp = taskItems[indexFrom];
    if (indexFrom < indexTo) {
        memmove(&taskItems[indexFrom], &taskItems[indexFrom + 1],
                (indexTo - indexFrom) * sizeof(void*));
    } else {
        memmove(&taskItems[indexTo + 1], &taskItems[indexTo],
                (indexFrom - indexTo) * sizeof(void*));
    }
    taskItems[indexTo] = temp;

    TaskbarEnumContext ctx{
        taskGroup, taskItemFrom, taskItemTo, &taskItemsToReposition};
    EnumThreadWindows(GetCurrentThreadId(), &EnumTaskbarWindowsProc,
                      reinterpret_cast<LPARAM>(&ctx));
    return true;
}

void MoveItemsFromXAMLThumbnail(int indexFrom, int indexTo) {
    const int diff = indexFrom - indexTo;
    if (diff != 1 && diff != -1) {
        return;  // Miniatures adjacentes uniquement.
    }
    try {
        auto thumbnails = g_taskGroupThumbnails.get();
        if (!thumbnails) {
            return;
        }
        void* thumbnailsPtr = winrt::get_abi(thumbnails);
        if (!g_thumbnailVectorSize || !g_thumbnailVectorGetAt) {
            return;
        }
        const int thumbnailsSize = g_thumbnailVectorSize(&thumbnailsPtr);
        if (indexFrom < 0 || indexFrom >= thumbnailsSize || indexTo < 0 ||
            indexTo >= thumbnailsSize) {
            return;
        }

        void* fromRaw = nullptr;
        g_thumbnailVectorGetAt(&thumbnailsPtr, &fromRaw, indexFrom);
        if (!fromRaw) {
            return;
        }
        void* taskItemFrom = nullptr;
        void* taskGroupFrom = nullptr;
        const bool fromOk =
            LookupThumbnailTaskItem(fromRaw, &taskItemFrom, &taskGroupFrom);
        reinterpret_cast<IUnknown*>(fromRaw)->Release();
        if (!fromOk) {
            Log(L"MoveItemsFromXAMLThumbnail: correspondance source absente");
            return;
        }

        void* toRaw = nullptr;
        g_thumbnailVectorGetAt(&thumbnailsPtr, &toRaw, indexTo);
        if (!toRaw) {
            return;
        }
        void* taskItemTo = nullptr;
        void* taskGroupTo = nullptr;
        const bool toOk =
            LookupThumbnailTaskItem(toRaw, &taskItemTo, &taskGroupTo);
        reinterpret_cast<IUnknown*>(toRaw)->Release();
        if (!toOk || taskGroupFrom != taskGroupTo) {
            return;
        }

        std::vector<void*> taskItemsToReposition;
        const int step = indexFrom < indexTo ? 1 : -1;
        for (int i = indexFrom + step; i != indexTo + step; i += step) {
            void* raw = nullptr;
            g_thumbnailVectorGetAt(&thumbnailsPtr, &raw, i);
            if (!raw) {
                return;
            }
            void* taskItem = nullptr;
            void* taskGroup = nullptr;
            const bool ok = LookupThumbnailTaskItem(raw, &taskItem, &taskGroup);
            reinterpret_cast<IUnknown*>(raw)->Release();
            if (!ok || taskGroup != taskGroupFrom) {
                return;
            }
            taskItemsToReposition.push_back(taskItem);
        }

        if (!MoveTaskInGroup(taskGroupFrom, taskItemFrom, taskItemTo,
                             taskItemsToReposition)) {
            Log(L"MoveItemsFromXAMLThumbnail: MoveTaskInGroup a échoué");
        }
    } catch (...) {
    }
}

bool IsPointerInsideElement(const UIElement& element,
                            const Input::PointerRoutedEventArgs& args) {
    auto pointerPos = args.GetCurrentPoint(element).Position();
    const float width = element.RenderSize().Width;
    const float height = element.RenderSize().Height;
    return pointerPos.X >= 0 && pointerPos.X < width && pointerPos.Y >= 0 &&
           pointerPos.Y < height;
}

void WINAPI HoverFlyoutModelTargetItemKeyHook(void* pThis, void* param1) {
    if (!g_thumbnailReorder.load() || !g_taskbarViewReorderHooksReady.load()) {
        g_hoverFlyoutTargetItemKeyOriginal(pThis, param1);
        return;
    }
    g_inHoverFlyoutModelTargetItemKey = true;
    struct Guard {
        ~Guard() { g_inHoverFlyoutModelTargetItemKey = false; }
    } guard;
    g_hoverFlyoutTargetItemKeyOriginal(pThis, param1);
}

void WINAPI FlyoutFrameUpdateFlyoutPositionHook(void* pThis) {
    if (!g_thumbnailReorder.load() || !g_taskbarViewReorderHooksReady.load()) {
        g_reorderingXamlThumbnails = false;
        g_updateFlyoutPositionOriginal(pThis);
        return;
    }
    // Builds avec animations activées : pas besoin du contournement.
    if (g_hasThumbnailAnimations) {
        g_updateFlyoutPositionOriginal(pThis);
        return;
    }
    // Saute l'appel tant que le réordonnancement est en cours (capture souris
    // active), sinon le flyout des miniatures peut sortir de l'écran.
    if (g_reorderingXamlThumbnails) {
        if (GetCapture()) {
            return;
        }
        g_reorderingXamlThumbnails = false;
    }
    g_updateFlyoutPositionOriginal(pThis);
}

int WINAPI TaskItemThumbnailListOnPointerMovedHook(void* pThis, void* pArgs) {
    auto callOriginal = [&]() {
        return g_onPointerMovedOriginal(pThis, pArgs);
    };
    if (!g_thumbnailReorder.load() ||
        !g_taskbarViewReorderHooksReady.load() ||
        !g_taskbarDllHooksReady.load() || !g_comctlHooksReady.load()) {
        g_reorderingXamlThumbnails = false;
        return callOriginal();
    }
    if (!GetCapture()) {
        g_reorderingXamlThumbnails = false;
        return callOriginal();
    }
    if (GetTickCount() - g_taskInclusionChangeLastTickCount <= 60) {
        return callOriginal();
    }
    try {
        [&]() {
            FrameworkElement element = nullptr;
            reinterpret_cast<IUnknown*>(pThis)->QueryInterface(
                winrt::guid_of<FrameworkElement>(), winrt::put_abi(element));
            if (!element) {
                return;
            }
            const auto className = winrt::get_class_name(element);
            FrameworkElement repeaterElement = nullptr;
            if (className == L"Taskbar.TaskItemThumbnailList") {
                repeaterElement = FindChildByName(
                    element, L"TaskItemThumbnailListRepeater");
            } else if (className ==
                       L"Taskbar.TaskItemThumbnailScrollableList") {
                FrameworkElement child = element;
                if ((child = FindChildByName(
                         child,
                         L"TaskItemThumbnailScrollableListScrollViewer")) &&
                    (child = FindChildByName(child, L"Root")) &&
                    (child = FindChildByClassName(
                         child, L"Windows.UI.Xaml.Controls.Grid")) &&
                    (child = FindChildByName(child, L"ScrollContentPresenter")) &&
                    (child = FindChildByName(
                         child, L"TaskItemThumbnailListRepeater"))) {
                    repeaterElement = child;
                }
            } else {
                return;
            }
            if (!repeaterElement) {
                return;
            }
            void* repeater = nullptr;
            if (FAILED(reinterpret_cast<IUnknown*>(
                           winrt::get_abi(repeaterElement))
                           ->QueryInterface(kIidItemsRepeater, &repeater)) ||
                !repeater) {
                return;
            }
            ComUnknownGuard repeaterGuard{repeater};
            void** repeaterVtbl = *reinterpret_cast<void***>(repeater);
            auto getItemsSourceView =
                reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, void**)>(
                    repeaterVtbl[kItemsRepeaterSlotGetItemsSourceView]);
            void* sourceView = nullptr;
            if (FAILED(getItemsSourceView(repeater, &sourceView)) ||
                !sourceView) {
                return;
            }
            ComUnknownGuard sourceViewGuard{sourceView};
            void** sourceViewVtbl = *reinterpret_cast<void***>(sourceView);
            auto getCount =
                reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, int32_t*)>(
                    sourceViewVtbl[kItemsSourceViewSlotGetCount]);
            int32_t count = 0;
            if (FAILED(getCount(sourceView, &count)) || count <= 0) {
                return;
            }
            Input::PointerRoutedEventArgs args = nullptr;
            if (pArgs) {
                reinterpret_cast<IUnknown*>(pArgs)->QueryInterface(
                    winrt::guid_of<Input::PointerRoutedEventArgs>(),
                    winrt::put_abi(args));
            }
            if (!args) {
                return;
            }
            auto tryGetElement =
                reinterpret_cast<HRESULT(STDMETHODCALLTYPE*)(void*, int32_t,
                                                             void**)>(
                    repeaterVtbl[kItemsRepeaterSlotTryGetElement]);
            int indexPressed = -1;
            int indexHovered = -1;
            for (int index = 0;
                 index < count && (indexPressed == -1 || indexHovered == -1);
                 ++index) {
                void* rawElement = nullptr;
                if (FAILED(tryGetElement(repeater, index, &rawElement)) ||
                    !rawElement) {
                    continue;
                }
                FrameworkElement child = nullptr;
                reinterpret_cast<IUnknown*>(rawElement)->QueryInterface(
                    winrt::guid_of<FrameworkElement>(),
                    winrt::put_abi(child));
                reinterpret_cast<IUnknown*>(rawElement)->Release();
                if (!child) {
                    continue;
                }
                if (winrt::get_class_name(child) !=
                    L"Taskbar.TaskItemThumbnailView") {
                    continue;
                }
                FrameworkElement grid = FindChildByClassName(
                    child, L"Windows.UI.Xaml.Controls.Grid");
                if (!grid) {
                    continue;
                }
                if (indexPressed == -1) {
                    VisualState currentState = nullptr;
                    for (const auto& v :
                         VisualStateManager::GetVisualStateGroups(grid)) {
                        if (v.Name() == L"CommonStates") {
                            currentState = v.CurrentState();
                            break;
                        }
                    }
                    if (currentState) {
                        const auto stateName = currentState.Name();
                        if (stateName == L"Pressed" ||
                            stateName == L"RequestingAttentionPressed") {
                            indexPressed = index;
                        }
                    }
                }
                if (indexHovered == -1 &&
                    IsPointerInsideElement(child, args)) {
                    indexHovered = index;
                }
            }
            if (indexPressed != -1 && indexHovered != -1 &&
                indexPressed != indexHovered) {
                const int diff = indexPressed - indexHovered;
                if (diff == 1 || diff == -1) {
                    g_reorderingXamlThumbnails = true;
                    MoveItemsFromXAMLThumbnail(indexPressed, indexHovered);
                }
            }
        }();
    } catch (...) {
    }
    return callOriginal();
}

void HookComctl32(HMODULE module) {
    if (!trayslim::IsWindows11_24H2OrGreater()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_comctlHooksMutex);
    if (g_comctlHooksDone.load()) {
        return;
    }
    auto dpaGetPtr =
        reinterpret_cast<DpaGetPtr_t>(GetProcAddress(module, "DPA_GetPtr"));
    g_dpaDeletePtr =
        reinterpret_cast<DpaDeletePtr_t>(GetProcAddress(module, "DPA_DeletePtr"));
    g_dpaInsertPtr =
        reinterpret_cast<DpaInsertPtr_t>(GetProcAddress(module, "DPA_InsertPtr"));
    if (!dpaGetPtr || !g_dpaDeletePtr || !g_dpaInsertPtr) {
        QueueLog(T(L"Exports DPA introuvables dans comctl32.dll",
                   L"DPA exports not found in comctl32.dll"));
        MarkThumbnailReorderUnsupported();
        return;
    }
    if (!InstallReorderHook(reinterpret_cast<BYTE*>(dpaGetPtr),
                            reinterpret_cast<LPVOID>(&DpaGetPtrHook),
                            reinterpret_cast<LPVOID*>(&g_dpaGetPtrOriginal),
                            L"comctl32!DPA_GetPtr")) {
        MarkThumbnailReorderUnsupported();
        return;
    }
    g_comctlHooksDone.store(true);
    g_comctlHooksReady.store(true);
    QueueLog(T(L"Hook comctl32!DPA_GetPtr installé (%p)", L"Hook comctl32!DPA_GetPtr installed (%p)"),
             dpaGetPtr);
    RefreshThumbnailReorderSupport();
}

// Localise la vftable contenant `function` au slot `slot` en scannant les
// sections en lecture seule du module.
BYTE* FindVtableForFunction(HMODULE module, BYTE* function, DWORD slot) {
    const BYTE* base = reinterpret_cast<const BYTE*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    const uintptr_t fn = reinterpret_cast<uintptr_t>(function);
    const uintptr_t imageBase = reinterpret_cast<uintptr_t>(base);
    const uintptr_t imageEnd =
        imageBase + nt->OptionalHeader.SizeOfImage;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0 ||
            (section->Characteristics & IMAGE_SCN_MEM_READ) == 0) {
            continue;
        }
        DWORD size = section->Misc.VirtualSize
                         ? section->Misc.VirtualSize
                         : section->SizeOfRawData;
        if (!size || section->VirtualAddress >= nt->OptionalHeader.SizeOfImage) {
            continue;
        }
        if (size > nt->OptionalHeader.SizeOfImage - section->VirtualAddress) {
            size = nt->OptionalHeader.SizeOfImage - section->VirtualAddress;
        }
        const BYTE* start = base + section->VirtualAddress;
        const size_t count = size / sizeof(void*);
        for (size_t j = slot; j < count; ++j) {
            void* value = nullptr;
            memcpy(&value, start + j * sizeof(void*), sizeof(void*));
            if (reinterpret_cast<uintptr_t>(value) != fn) {
                continue;
            }
            BYTE* vtable =
                const_cast<BYTE*>(start) + (j - slot) * sizeof(void*);
            void* firstSlot = nullptr;
            memcpy(&firstSlot, vtable, sizeof(void*));
            const uintptr_t first = reinterpret_cast<uintptr_t>(firstSlot);
            if (first >= imageBase && first < imageEnd) {
                return vtable;
            }
        }
    }
    return nullptr;
}

void HookTaskbarDll(HMODULE module, bool) {
    if (!trayslim::IsWindows11_24H2OrGreater()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_taskbarDllHooksMutex);
    if (g_taskbarDllHooksDone.load()) {
        return;
    }
    g_taskbarDllHooksDone.store(true);

    int mCtor = 0, mThumbs = 0, mGetNum = 0, mGetTBGroup = 0, mGetGroupType = 0;
    int mIndex = 0, mInclusion = 0, mIsAllowed = 0, mClick = 0, mSize = 0;
    int mGetAt = 0;
    BYTE* ctor = FindUniqueSignature(module, kTaskItemThumbnailCtorSignature, mCtor);
    BYTE* thumbnails = FindUniqueSignature(module, kTaskGroupThumbnailsSignature, mThumbs);
    BYTE* getNumItems = FindUniqueSignature(module, kTaskGroupGetNumItemsSignature, mGetNum);
    BYTE* getTBGroup = FindUniqueSignature(module, kTaskListWndGetTBGroupFromGroupSignature, mGetTBGroup);
    BYTE* getGroupType = FindUniqueSignature(module, kTaskBtnGroupGetGroupTypeSignature, mGetGroupType);
    BYTE* indexOfTaskItem = FindUniqueSignature(module, kTaskBtnGroupIndexOfTaskItemSignature, mIndex);
    BYTE* inclusion = FindUniqueSignature(module, kTaskListWndTaskInclusionChangedSignature, mInclusion);
    BYTE* isAllowed = FindUniqueSignature(module, kTaskItemFilterIsTaskAllowedSignature, mIsAllowed);
    BYTE* extendedClick = FindUniqueSignature(module, kTaskListWndHandleExtendedUIClickSignature, mClick);
    BYTE* vectorSize = FindUniqueSignature(module, kThumbnailVectorSizeSignature, mSize);
    BYTE* vectorGetAt = FindUniqueSignature(module, kThumbnailVectorGetAtSignature, mGetAt);
    if (!ctor || !thumbnails || !getNumItems || !getTBGroup || !getGroupType ||
        !indexOfTaskItem || !inclusion || !isAllowed || !extendedClick ||
        !vectorSize || !vectorGetAt) {
        QueueLog(T(L"Signatures de réordonnancement introuvables ou ambiguës dans Taskbar.dll (ctor=%d thumbs=%d getNum=%d getTBGroup=%d groupType=%d index=%d inclusion=%d isAllowed=%d click=%d size=%d getAt=%d)",
                   L"Reorder signatures not found or ambiguous in Taskbar.dll (ctor=%d thumbs=%d getNum=%d getTBGroup=%d groupType=%d index=%d inclusion=%d isAllowed=%d click=%d size=%d getAt=%d)"),
                 mCtor, mThumbs, mGetNum, mGetTBGroup, mGetGroupType, mIndex,
                 mInclusion, mIsAllowed, mClick, mSize, mGetAt);
        MarkThumbnailReorderUnsupported();
        return;
    }
    BYTE* taskListUiVtable = FindVtableForFunction(module, inclusion, 14);
    if (!taskListUiVtable) {
        QueueLog(T(L"Vtable ITaskListUI introuvable dans Taskbar.dll",
                   L"ITaskListUI vtable not found in Taskbar.dll"));
        MarkThumbnailReorderUnsupported();
        return;
    }
    g_taskListUiVtable = taskListUiVtable;
    g_taskGroupGetNumItems = reinterpret_cast<TaskGroupGetNumItems_t>(getNumItems);
    g_getTBGroupFromGroup =
        reinterpret_cast<TaskListWndGetTBGroupFromGroup_t>(getTBGroup);
    g_getGroupType = reinterpret_cast<TaskBtnGroupGetGroupType_t>(getGroupType);
    g_indexOfTaskItem =
        reinterpret_cast<TaskBtnGroupIndexOfTaskItem_t>(indexOfTaskItem);
    g_taskInclusionChanged =
        reinterpret_cast<TaskListWndTaskInclusionChanged_t>(inclusion);
    g_thumbnailVectorSize = reinterpret_cast<ThumbnailVectorSize_t>(vectorSize);
    g_thumbnailVectorGetAt =
        reinterpret_cast<ThumbnailVectorGetAt_t>(vectorGetAt);

    bool ok = true;
    ok = InstallReorderHook(
             ctor, reinterpret_cast<LPVOID>(&TaskItemThumbnailCtorHook),
             reinterpret_cast<LPVOID*>(&g_taskItemThumbnailCtorOriginal),
             L"TaskItemThumbnail::TaskItemThumbnail") &&
         ok;
    ok = InstallReorderHook(
             thumbnails, reinterpret_cast<LPVOID>(&TaskGroupThumbnailsHook),
             reinterpret_cast<LPVOID*>(&g_taskGroupThumbnailsOriginal),
             L"TaskGroup::Thumbnails") &&
         ok;
    ok = InstallReorderHook(
             isAllowed, reinterpret_cast<LPVOID>(&TaskItemFilterIsTaskAllowedHook),
             reinterpret_cast<LPVOID*>(&g_isTaskAllowedOriginal),
             L"TaskItemFilter::IsTaskAllowed") &&
         ok;
    ok = InstallReorderHook(
             extendedClick, reinterpret_cast<LPVOID>(&HandleExtendedUIClickHook),
             reinterpret_cast<LPVOID*>(&g_handleExtendedUIClickOriginal),
             L"CTaskListWnd::HandleExtendedUIClick") &&
         ok;
    if (!ok) {
        QueueLog(T(L"Hooks de réordonnancement Taskbar.dll incomplets",
                   L"Taskbar.dll reorder hooks incomplete"));
        MarkThumbnailReorderUnsupported();
        return;
    }
    g_taskbarDllHooksReady.store(true);
    QueueLog(T(L"Hooks réordonnancement installés dans Taskbar.dll (%p, vtable=%p)",
               L"Reorder hooks installed in Taskbar.dll (%p, vtable=%p)"),
             module, taskListUiVtable);
    RefreshThumbnailReorderSupport();
}

void HookTaskbarViewReorder(HMODULE module) {
    if (!trayslim::IsWindows11_24H2OrGreater()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_taskbarViewReorderMutex);
    if (g_taskbarViewReorderHooksDone.load()) {
        return;
    }
    g_taskbarViewReorderHooksDone.store(true);
    int mTargetKey = 0, mPointer = 0, mFlyout = 0;
    BYTE* targetItemKey = FindUniqueSignature(
        module, kHoverFlyoutTargetItemKeySignature, mTargetKey);
    BYTE* onPointerMoved = FindUniqueSignature(
        module, kTaskItemThumbnailListOnPointerMovedSignature, mPointer);
    BYTE* updateFlyout = FindUniqueSignature(
        module, kFlyoutFrameUpdateFlyoutPositionSignature, mFlyout);
    if (!targetItemKey || !onPointerMoved || !updateFlyout) {
        QueueLog(T(L"Signatures de réordonnancement introuvables ou ambiguës dans Taskbar.View.dll (%d, %d, %d)",
                   L"Reorder signatures not found or ambiguous in Taskbar.View.dll (%d, %d, %d)"),
                 mTargetKey, mPointer, mFlyout);
        MarkThumbnailReorderUnsupported();
        return;
    }
    g_hasThumbnailAnimations = QueryThumbnailAnimationsFeature();
    bool ok = true;
    ok = InstallReorderHook(
             targetItemKey,
             reinterpret_cast<LPVOID>(&HoverFlyoutModelTargetItemKeyHook),
             reinterpret_cast<LPVOID*>(&g_hoverFlyoutTargetItemKeyOriginal),
             L"HoverFlyoutModel::TargetItemKey") &&
         ok;
    ok = InstallReorderHook(
             onPointerMoved,
             reinterpret_cast<LPVOID>(&TaskItemThumbnailListOnPointerMovedHook),
             reinterpret_cast<LPVOID*>(&g_onPointerMovedOriginal),
             L"TaskItemThumbnailList::OnPointerMoved") &&
         ok;
    ok = InstallReorderHook(
             updateFlyout,
             reinterpret_cast<LPVOID>(&FlyoutFrameUpdateFlyoutPositionHook),
             reinterpret_cast<LPVOID*>(&g_updateFlyoutPositionOriginal),
             L"FlyoutFrame::UpdateFlyoutPosition") &&
         ok;
    if (!ok) {
        QueueLog(T(L"Hooks de réordonnancement Taskbar.View.dll incomplets",
                   L"Taskbar.View.dll reorder hooks incomplete"));
        MarkThumbnailReorderUnsupported();
        return;
    }
    g_taskbarViewReorderHooksReady.store(true);
    QueueLog(T(L"Hooks réordonnancement installés dans Taskbar.View.dll (%p, animations=%d)",
               L"Reorder hooks installed in Taskbar.View.dll (%p, animations=%d)"),
             module, g_hasThumbnailAnimations ? 1 : 0);
    RefreshThumbnailReorderSupport();
}

void HookTaskbarView(HMODULE module, bool early) {
    HookTaskbarViewReorder(module);
    std::lock_guard<std::mutex> lock(g_taskbarHookMutex);
    if (g_taskbarHookDone.load() || g_taskbarHookUnsupported.load()) {
        return;
    }

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(
        reinterpret_cast<BYTE*>(module) + dos->e_lfanew);
    const DWORD timeDateStamp = nt->FileHeader.TimeDateStamp;
    const DWORD sizeOfImage = nt->OptionalHeader.SizeOfImage;

    int matches = 0;
    BYTE* target = FindMinScalableWidth(module, matches);
    if (!target) {
        g_taskbarHookUnsupported.store(true);
        QueueLog(T(L"Signature MinScalableWidth introuvable ou ambiguë dans Taskbar.View.dll (%d occurrence(s), timestamp %08X, taille %X)",
                   L"MinScalableWidth signature not found or ambiguous in Taskbar.View.dll (%d match(es), timestamp %08X, size %X)"),
                 matches, timeDateStamp, sizeOfImage);
        return;
    }

    MH_STATUS status = MH_CreateHook(
        target, reinterpret_cast<LPVOID>(&MinScalableWidthHook),
        reinterpret_cast<LPVOID*>(&g_getMinScalableWidthOriginal));
    if (status != MH_OK) {
        QueueLog(T(L"MH_CreateHook MinScalableWidth a échoué: %d",
                   L"MH_CreateHook MinScalableWidth failed: %d"),
                 static_cast<int>(status));
        return;
    }
    status = MH_EnableHook(target);
    if (status != MH_OK) {
        MH_RemoveHook(target);
        QueueLog(T(L"MH_EnableHook MinScalableWidth a échoué: %d",
                   L"MH_EnableHook MinScalableWidth failed: %d"),
                 static_cast<int>(status));
        return;
    }
    g_taskbarHookDone.store(true);
    QueueLog(T(L"Hook MinScalableWidth installé (%p, RVA %X, compact=%lu)",
               L"Hook MinScalableWidth installed (%p, RVA %X, compact=%lu)"),
             target,
             static_cast<DWORD>(target - reinterpret_cast<BYTE*>(module)),
             g_taskbarCompact.load());

    int uvMatches = 0;
    BYTE* updateVisualStates =
        FindUniqueSignature(module, kUpdateVisualStatesSignature, uvMatches);
    if (updateVisualStates) {
        MH_STATUS uvStatus = MH_CreateHook(
            updateVisualStates, reinterpret_cast<LPVOID>(&UpdateVisualStatesHook),
            reinterpret_cast<LPVOID*>(&g_updateVisualStatesOriginal));
        if (uvStatus == MH_OK) {
            uvStatus = MH_EnableHook(updateVisualStates);
            if (uvStatus != MH_OK) {
                MH_RemoveHook(updateVisualStates);
            }
        }
        QueueLog(T(L"Hook UpdateVisualStates %s (%p, RVA %X)",
                   L"Hook UpdateVisualStates %s (%p, RVA %X)"),
                 uvStatus == MH_OK ? L"installé" : L"échec",
                 updateVisualStates,
                 static_cast<DWORD>(updateVisualStates -
                                    reinterpret_cast<BYTE*>(module)));
    } else {
        QueueLog(T(L"Signature UpdateVisualStates introuvable ou ambiguë (%d occurrence(s))",
                   L"UpdateVisualStates signature not found or ambiguous (%d match(es))"),
                 uvMatches);
    }
}

// ---------------------------------------------------------------------------
// Surveillance de HKCU\Software\TraySlim\Enabled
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
            const DWORD hideIcons =
                ReadRegDword(L"HideIcons", kIconsDefault) & 7;
            const DWORD previousIcons = g_hideIcons.exchange(hideIcons);
            const DWORD taskbarCompact = ReadRegDword(L"TaskbarCompact", 0);
            const DWORD previousCompact =
                g_taskbarCompact.exchange(taskbarCompact);
            DWORD kick = ReadRegDword(L"Kick", 0);
            const DWORD thumbnailReorder =
                ReadRegDword(L"ThumbnailReorder", 0);
            const DWORD previousThumbnailReorder =
                g_thumbnailReorder.exchange(thumbnailReorder != 0) ? 1 : 0;
            if (previous != enabled) {
                Log(L"Enabled -> %d", enabled ? 1 : 0);
            }
            if (previousCompact != taskbarCompact) {
                Log(L"TaskbarCompact -> %lu", taskbarCompact);
            }
            if (previousThumbnailReorder != (thumbnailReorder != 0 ? 1u : 0u)) {
                Log(L"ThumbnailReorder -> %lu", thumbnailReorder);
            }
            // Kick : l'agent demande de republier AppliedPid (payload déjà
            // chargé au moment où il a détecté explorer).
            if (previous != enabled || previousIcons != hideIcons ||
                kick != lastKick) {
                lastKick = kick;
                PostReapply();
            }
            if (previous != enabled || previousCompact != taskbarCompact) {
                PostTaskbarReapply();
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
    g_hideIcons.store(ReadRegDword(L"HideIcons", kIconsDefault) & 7);
    g_taskbarCompact.store(ReadRegDword(L"TaskbarCompact", 0));
    const DWORD thumbnailReorder = ReadRegDword(L"ThumbnailReorder", 0);
    g_thumbnailReorder.store(thumbnailReorder != 0);
    const bool reorderOsSupported = trayslim::IsWindows11_24H2OrGreater();
    Log(L"Init (enabled=%d, icons=%lu, taskbarCompact=%lu, thumbnailReorder=%lu)",
        g_enabled.load() ? 1 : 0, g_hideIcons.load(),
        g_taskbarCompact.load(), thumbnailReorder);
    if (!reorderOsSupported) {
        Log(T(L"Réordonnancement des miniatures non pris en charge sur cette version de Windows (Windows 11 24H2+ requis)",
              L"Thumbnail reordering not supported on this Windows version (Windows 11 24H2+ required)"));
    }

    // Si SystemTray.dll est déjà chargé, les icônes existent peut-être déjà :
    // le hook sera posé trop tard pour elles (l'agent s'en aperçoit via
    // HookEarly=0 et redémarre explorer).
    WriteRegDword(L"HookPid", 0);
    WriteRegDword(L"HookEarly", 0);
    WriteRegDword(L"HookUnsupported", 0);
    WriteRegDword(L"ThumbnailReorderSupport", reorderOsSupported ? 0 : 2);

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

    if (HMODULE module = GetModuleHandleW(kTaskbarModule)) {
        HookTaskbarView(module, false);
    }
    if (HMODULE module = GetModuleHandleW(kTargetModule)) {
        HookSystemTray(module, false);
    }
    if (reorderOsSupported) {
        HMODULE taskbarDll = GetModuleHandleW(kTaskbarDllModule);
        if (!taskbarDll) {
            taskbarDll = LoadLibraryExW(kTaskbarDllModule, nullptr,
                                       LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        if (taskbarDll) {
            HookTaskbarDll(taskbarDll, false);
        } else {
            QueueLog(T(L"Taskbar.dll introuvable : réordonnancement des miniatures non pris en charge",
                       L"Taskbar.dll not found: thumbnail reordering not supported"));
            MarkThumbnailReorderUnsupported();
        }
        if (HMODULE comctl = GetModuleHandleW(kComctlModule)) {
            HookComctl32(comctl);
        }
    }

    HANDLE thread = CreateThread(nullptr, 0, SettingsWatcherThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    }
    HANDLE taskbarThread =
        CreateThread(nullptr, 0, TaskbarWatchThread, nullptr, 0, nullptr);
    if (taskbarThread) {
        CloseHandle(taskbarThread);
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
