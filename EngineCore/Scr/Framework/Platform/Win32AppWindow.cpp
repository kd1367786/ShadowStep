#include "Pch.h"
#include "Framework/Platform/Win32AppWindow.h"

namespace
{
	Win32AppWindow::MessageHandler g_messageHandler = nullptr;

	LRESULT CALLBACK AppWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		if (g_messageHandler && g_messageHandler(hWnd, msg, wParam, lParam))
			return 1;

		switch (msg)
		{
		case WM_DESTROY:
			::PostQuitMessage(0);
			return 0;

		default:
			break;
		}

		return ::DefWindowProcW(hWnd, msg, wParam, lParam);
	}
}

namespace Win32AppWindow
{
	RECT GetPrimaryMonitorRect()
	{
		POINT point{ 0, 0 };
		HMONITOR monitor = ::MonitorFromPoint(point, MONITOR_DEFAULTTOPRIMARY);

		MONITORINFO info{};
		info.cbSize = sizeof(info);
		if (monitor && ::GetMonitorInfoW(monitor, &info))
			return info.rcMonitor;

		RECT rect{};
		rect.left = 0;
		rect.top = 0;
		rect.right = ::GetSystemMetrics(SM_CXSCREEN);
		rect.bottom = ::GetSystemMetrics(SM_CYSCREEN);
		return rect;
	}

	namespace
	{
		HWND g_mainWindow = nullptr;
	}

	HWND GetMainWindow()
	{
		return g_mainWindow;
	}

	void SetMainWindow(HWND hWnd)
	{
		g_mainWindow = hWnd;
	}

	HWND Create(const CreateDesc& desc)
	{
		if (!desc.instance || desc.width == 0 || desc.height == 0)
			return nullptr;

		g_messageHandler = desc.messageHandler;

		WNDCLASSEXW wc{};
		wc.cbSize = sizeof(WNDCLASSEXW);
		wc.style = CS_HREDRAW | CS_VREDRAW;
		wc.lpfnWndProc = AppWndProc;
		wc.hInstance = desc.instance;
		wc.hCursor = ::LoadCursor(nullptr, IDC_ARROW);
		wc.hIcon = ::LoadIcon(nullptr, IDI_APPLICATION);
		wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
		wc.lpszClassName = desc.className;

		if (!::RegisterClassExW(&wc))
		{
			const DWORD error = ::GetLastError();
			if (error != ERROR_CLASS_ALREADY_EXISTS)
				return nullptr;
		}

		const DWORD style = desc.fullScreen
			? WS_POPUP
			: (desc.allowResize
				? WS_OVERLAPPEDWINDOW
				: (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX));
		constexpr DWORD exStyle = 0;

		RECT rect{ 0, 0, static_cast<LONG>(desc.width), static_cast<LONG>(desc.height) };
		if (!desc.fullScreen)
			::AdjustWindowRect(&rect, style, FALSE);

		HWND hWnd = ::CreateWindowExW(
			exStyle,
			desc.className,
			desc.title,
			style,
			desc.fullScreen ? 0 : CW_USEDEFAULT,
			desc.fullScreen ? 0 : CW_USEDEFAULT,
			desc.fullScreen ? static_cast<int>(desc.width) : static_cast<int>(rect.right - rect.left),
			desc.fullScreen ? static_cast<int>(desc.height) : static_cast<int>(rect.bottom - rect.top),
			nullptr,
			nullptr,
			desc.instance,
			nullptr);

		if (!hWnd) return nullptr;

		if (desc.fullScreen)
		{
			SetBorderlessFullscreen(hWnd);
		}

		::ShowWindow(hWnd, SW_SHOW);
		::UpdateWindow(hWnd);
		if (!GetMainWindow()) SetMainWindow(hWnd);
		return hWnd;
	}
	bool SetWindowedClientSize(HWND hWnd, uint32_t width, uint32_t height, bool allowResize)
	{
		if (!hWnd || width == 0 || height == 0)
			return false;

		const DWORD style = allowResize
			? WS_OVERLAPPEDWINDOW
			: (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX);
		constexpr DWORD exStyle = 0;

		RECT rect{ 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
		::AdjustWindowRectEx(&rect, style, FALSE, exStyle);

		::SetWindowLongPtrW(hWnd, GWL_STYLE, static_cast<LONG_PTR>(style));
		::SetWindowLongPtrW(hWnd, GWL_EXSTYLE, static_cast<LONG_PTR>(exStyle));

		const int windowW = static_cast<int>(rect.right - rect.left);
		const int windowH = static_cast<int>(rect.bottom - rect.top);

		RECT monitor = GetPrimaryMonitorRect();
		const int monW = static_cast<int>(monitor.right - monitor.left);
		const int monH = static_cast<int>(monitor.bottom - monitor.top);
		const int x = monitor.left + (std::max)(0, (monW - windowW) / 2);
		const int y = monitor.top + (std::max)(0, (monH - windowH) / 2);

		::ShowWindow(hWnd, SW_RESTORE);
		return ::SetWindowPos(
			hWnd,
			HWND_NOTOPMOST,
			x,
			y,
			windowW,
			windowH,
			SWP_FRAMECHANGED | SWP_SHOWWINDOW) != FALSE;
	}

	bool SetBorderlessFullscreen(HWND hWnd)
	{
		if (!hWnd)
			return false;

		const RECT monitor = GetPrimaryMonitorRect();
		::SetWindowLongPtrW(hWnd, GWL_STYLE, static_cast<LONG_PTR>(WS_POPUP));
		::SetWindowLongPtrW(hWnd, GWL_EXSTYLE, 0);
		::ShowWindow(hWnd, SW_RESTORE);
		return ::SetWindowPos(
			hWnd,
			HWND_TOP,
			monitor.left,
			monitor.top,
			static_cast<int>(monitor.right - monitor.left),
			static_cast<int>(monitor.bottom - monitor.top),
			SWP_FRAMECHANGED | SWP_SHOWWINDOW) != FALSE;
	}
}
