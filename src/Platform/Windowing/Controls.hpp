#pragma once

#include <windows.h>
#include <commctrl.h>
#include <initializer_list>
#include <string>

#include "WindowCatalog.hpp"

namespace Controls {

    /// Laid out in dialog's units and font; dialog may be the parent or the dialog a plain window borrows its scale from.
    inline HWND Create(HWND dialog, HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style,
                       RECT cell, int id, DWORD exStyle = 0) {
        MapDialogRect(dialog, &cell);
        HWND control = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, cell.left, cell.top,
                                       cell.right - cell.left, cell.bottom - cell.top, parent,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(control, WM_SETFONT, SendMessageW(dialog, WM_GETFONT, 0, 0), FALSE);
        return control;
    }

    inline std::wstring Text(HWND control) {
        std::wstring text(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
        text.resize(GetWindowTextW(control, text.data(), static_cast<int>(text.size())));
        return text;
    }

    /// The running apps, kept apart from whatever the user typed into the box.
    inline void FillAppCombo(HWND combo) {
        const std::wstring text = Text(combo);
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        for (const auto& name : WindowCatalog::AppNames()) {
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }
        SetWindowTextW(combo, text.c_str());
    }

    /// A tab-walkable container window; null when its class cannot be registered.
    inline HWND Panel(HWND page, const RECT& cell, int id, const wchar_t* className, WNDPROC proc) {
        const WNDCLASSW windowClass{.lpfnWndProc = proc, .hInstance = GetModuleHandleW(nullptr),
                                    .hCursor = LoadCursorW(nullptr, IDC_ARROW),
                                    .hbrBackground = GetSysColorBrush(COLOR_BTNFACE), .lpszClassName = className};
        if (!RegisterClassW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return nullptr;
        }
        return Create(page, page, className, L"", WS_CLIPCHILDREN, cell, id, WS_EX_CONTROLPARENT);
    }

    /// A single-select report list, full-row select, with its columns in order.
    inline HWND List(HWND dialog, HWND parent, const RECT& cell, const int id,
                     std::initializer_list<const wchar_t*> columns, const DWORD style = 0, const DWORD extended = 0) {
        const HWND list = Create(dialog, parent, WC_LISTVIEWW, L"",
                                 LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP | style, cell, id,
                                 WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | extended);
        int index = 0;
        for (const wchar_t* title : columns) {
            LVCOLUMNW column{.mask = LVCF_TEXT, .pszText = const_cast<wchar_t*>(title)};
            ListView_InsertColumn(list, index++, &column);
        }
        return list;
    }

    /// -1 when nothing is selected.
    inline int Selected(HWND list) {
        return ListView_GetNextItem(list, -1, LVNI_SELECTED);
    }

    inline void Select(HWND list, const int row) {
        ListView_SetItemState(list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, row, FALSE);
    }

    /// Call after a fill: a vertical scroll bar that appeared narrows the client.
    inline void FitColumns(HWND list, std::initializer_list<int> percents) {
        RECT client;
        GetClientRect(list, &client);
        int rest = client.right, column = 0;
        for (const int percent : percents) {
            const int width = client.right * percent / 100;
            ListView_SetColumnWidth(list, column++, width);
            rest -= width;
        }
        ListView_SetColumnWidth(list, column, rest);
    }
}
