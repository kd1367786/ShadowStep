#pragma once

#include "Framework/Core/EngineCoreAPI.h"

#include <Windows.h>
#include <cstdint>

namespace Win32AppWindow
{
	// 既定のウィンドウタイトル。ゲーム名はアプリ側（CreateDesc::title）で渡す。
	inline constexpr const wchar_t* kDefaultTitle = L"DX12 Engine";

	using MessageHandler = bool (*)(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

	struct CreateDesc
	{
		HINSTANCE instance = nullptr;
		uint32_t width = 1280;
		uint32_t height = 720;
		bool fullScreen = false;
		bool allowResize = false;
		const wchar_t* title = kDefaultTitle;
		const wchar_t* className = L"DX12AppWindowClass";
		MessageHandler messageHandler = nullptr;
	};

	ENGINECORE_API RECT GetPrimaryMonitorRect();
	// 作成に成功し、まだメインウィンドウが無ければメインウィンドウとして記録する。
	ENGINECORE_API HWND Create(const CreateDesc& desc);
	// アプリのメインウィンドウ（Runtime がカーソル固定などに使う）。エディタの有無に依存しない。
	ENGINECORE_API HWND GetMainWindow();
	ENGINECORE_API void SetMainWindow(HWND hWnd);
	ENGINECORE_API bool SetWindowedClientSize(HWND hWnd, uint32_t width, uint32_t height, bool allowResize = false);
	ENGINECORE_API bool SetBorderlessFullscreen(HWND hWnd);
}
