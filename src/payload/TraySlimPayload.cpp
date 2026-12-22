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
#include <winrt/Windows.UI.Xaml.Controls.h>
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

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return trayslim::Tr(trayslim::ResolveLang(), fr, en);
}

// ---------------------------------------------------------------------------
// Journal de debug (activé par HKCU\Software\TraySlim\Log = 1)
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
    std::wstring dir = std::wstring(path) + L"\\TraySlim";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring file = dir + L"\\payload.log";
    trayslim::RotateLogIfTooBig(file);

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

void FlushPendingHook() {
    bool hasStatus = false;
    DWORD pid = 0;
    DWORD early = 0;
    bool hasUnsupported = false;
    DWORD unsupportedPid = 0;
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
        logs.swap(g_pendingLogs);
    }
    if (hasStatus) {
        WriteRegDword(L"HookPid", pid);
        WriteRegDword(L"HookEarly", early);
    }
    if (hasUnsupported) {
        WriteRegDword(L"HookUnsupported", unsupportedPid);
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
        Sleep(400);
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

void HookTaskbarView(HMODULE module, bool) {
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
            if (previous != enabled) {
                Log(L"Enabled -> %d", enabled ? 1 : 0);
            }
            if (previousCompact != taskbarCompact) {
                Log(L"TaskbarCompact -> %lu", taskbarCompact);
                PostTaskbarReapply();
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
    Log(L"Init (enabled=%d, icons=%lu, taskbarCompact=%lu)",
        g_enabled.load() ? 1 : 0, g_hideIcons.load(),
        g_taskbarCompact.load());

    // Si SystemTray.dll est déjà chargé, les icônes existent peut-être déjà :
    // le hook sera posé trop tard pour elles (l'agent s'en aperçoit via
    // HookEarly=0 et redémarre explorer).
    WriteRegDword(L"HookPid", 0);
    WriteRegDword(L"HookEarly", 0);
    WriteRegDword(L"HookUnsupported", 0);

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
