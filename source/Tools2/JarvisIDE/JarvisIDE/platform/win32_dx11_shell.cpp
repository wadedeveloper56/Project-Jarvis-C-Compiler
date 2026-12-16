#include "win32_dx11_shell.h"

#include <array>
#include <cstdlib>
#include <cwchar>

#include <dxgi.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

namespace
{
constexpr wchar_t kWindowClassName[] = L"JarvisIDE.MainWindow";
constexpr wchar_t kWindowTitle[] = L"Jarvis";
constexpr LONG kInitialClientWidth = 1440;
constexpr LONG kInitialClientHeight = 900;
constexpr float kClearColor[] = { 0.075f, 0.082f, 0.105f, 1.0f };
}

Win32Dx11Shell::~Win32Dx11Shell()
{
	ShutdownImGui();

	if (window_ != nullptr)
	{
		DestroyWindow(window_);
	}

	if (classRegistered_)
	{
		UnregisterClassW(kWindowClassName, instance_);
	}
}

int Win32Dx11Shell::Run(HINSTANCE instance, int showCommand)
{
	instance_ = instance;
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

	if (!CreateMainWindow(showCommand))
	{
		return EXIT_FAILURE;
	}

	MSG message{};
	for (;;)
	{
		while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
		{
			if (message.message == WM_QUIT)
			{
				if (FAILED(renderFailure_))
				{
					ReportFailure(L"Resizing the Direct3D 11 renderer", renderFailure_);
					return EXIT_FAILURE;
				}

				return static_cast<int>(message.wParam);
			}

			TranslateMessage(&message);
			DispatchMessageW(&message);
		}

		if (minimized_)
		{
			WaitMessage();
			continue;
		}

		const HRESULT result = Render();
		if (FAILED(result))
		{
			ReportFailure(L"Rendering the Direct3D 11 frame", result);
			return EXIT_FAILURE;
		}
	}
}

bool Win32Dx11Shell::CreateMainWindow(int showCommand)
{
	WNDCLASSEXW windowClass{};
	windowClass.cbSize = sizeof(windowClass);
	windowClass.style = CS_HREDRAW | CS_VREDRAW;
	windowClass.lpfnWndProc = &Win32Dx11Shell::WindowProc;
	windowClass.hInstance = instance_;
	windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
	windowClass.hIconSm = windowClass.hIcon;
	windowClass.lpszClassName = kWindowClassName;

	if (RegisterClassExW(&windowClass) == 0)
	{
		ReportFailure(L"Registering the main window class", HRESULT_FROM_WIN32(GetLastError()));
		return false;
	}
	classRegistered_ = true;

	constexpr DWORD windowStyle = WS_OVERLAPPEDWINDOW;
	RECT windowRect{ 0, 0, kInitialClientWidth, kInitialClientHeight };
	const UINT dpi = GetDpiForSystem();
	if (!AdjustWindowRectExForDpi(&windowRect, windowStyle, FALSE, 0, dpi))
	{
		ReportFailure(L"Adjusting the main window size", HRESULT_FROM_WIN32(GetLastError()));
		return false;
	}

	window_ = CreateWindowExW(
		0,
		kWindowClassName,
		kWindowTitle,
		windowStyle,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		windowRect.right - windowRect.left,
		windowRect.bottom - windowRect.top,
		nullptr,
		nullptr,
		instance_,
		this);
	if (window_ == nullptr)
	{
		ReportFailure(L"Creating the main window", HRESULT_FROM_WIN32(GetLastError()));
		return false;
	}

	const HRESULT deviceResult = CreateDeviceResources();
	if (FAILED(deviceResult))
	{
		ReportFailure(L"Creating the Direct3D 11 device", deviceResult);
		return false;
	}

	if (!InitializeImGui())
	{
		ReportFailure(L"Initializing the ImGui backends", E_FAIL);
		return false;
	}

	ShowWindow(window_, showCommand);
	UpdateWindow(window_);
	return true;
}

bool Win32Dx11Shell::InitializeImGui()
{
	if (!ui_.Initialize())
	{
		return false;
	}

	if (!ImGui_ImplWin32_Init(window_))
	{
		ShutdownImGui();
		return false;
	}
	win32BackendReady_ = true;

	if (!ImGui_ImplDX11_Init(device_.Get(), context_.Get()))
	{
		ShutdownImGui();
		return false;
	}
	dx11BackendReady_ = true;
	return true;
}

void Win32Dx11Shell::ShutdownImGui()
{
	if (dx11BackendReady_)
	{
		ImGui_ImplDX11_Shutdown();
		dx11BackendReady_ = false;
	}

	if (win32BackendReady_)
	{
		ImGui_ImplWin32_Shutdown();
		win32BackendReady_ = false;
	}

	ui_.Shutdown();
}

HRESULT Win32Dx11Shell::CreateDeviceResources()
{
	RECT clientRect{};
	if (!GetClientRect(window_, &clientRect))
	{
		return HRESULT_FROM_WIN32(GetLastError());
	}
	if (clientRect.right <= 0 || clientRect.bottom <= 0)
	{
		return E_FAIL;
	}

	DXGI_SWAP_CHAIN_DESC swapChainDescription{};
	swapChainDescription.BufferDesc.Width = static_cast<UINT>(clientRect.right);
	swapChainDescription.BufferDesc.Height = static_cast<UINT>(clientRect.bottom);
	swapChainDescription.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDescription.SampleDesc.Count = 1;
	swapChainDescription.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDescription.BufferCount = 2;
	swapChainDescription.OutputWindow = window_;
	swapChainDescription.Windowed = TRUE;
	swapChainDescription.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

	constexpr std::array<D3D_FEATURE_LEVEL, 1> featureLevels{ D3D_FEATURE_LEVEL_11_0 };
	constexpr std::array<D3D_DRIVER_TYPE, 2> driverTypes{ D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP };
	constexpr UINT deviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

	HRESULT result = E_FAIL;
	for (const D3D_DRIVER_TYPE driverType : driverTypes)
	{
		result = D3D11CreateDeviceAndSwapChain(
			nullptr,
			driverType,
			nullptr,
			deviceFlags,
			featureLevels.data(),
			static_cast<UINT>(featureLevels.size()),
			D3D11_SDK_VERSION,
			&swapChainDescription,
			&swapChain_,
			&device_,
			nullptr,
			&context_);
		if (SUCCEEDED(result))
		{
			break;
		}

		swapChain_.Reset();
		device_.Reset();
		context_.Reset();
	}

	if (FAILED(result))
	{
		return result;
	}

	return CreateRenderTarget();
}

HRESULT Win32Dx11Shell::CreateRenderTarget()
{
	Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
	HRESULT result = swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
	if (FAILED(result))
	{
		return result;
	}

	return device_->CreateRenderTargetView(backBuffer.Get(), nullptr, &renderTarget_);
}

HRESULT Win32Dx11Shell::Resize(UINT width, UINT height)
{
	if (width == 0 || height == 0 || swapChain_ == nullptr)
	{
		return S_OK;
	}

	context_->OMSetRenderTargets(0, nullptr, nullptr);
	renderTarget_.Reset();
	const HRESULT result = swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
	if (FAILED(result))
	{
		return result;
	}

	return CreateRenderTarget();
}

HRESULT Win32Dx11Shell::Render()
{
	if (context_ == nullptr || renderTarget_ == nullptr || swapChain_ == nullptr)
	{
		return E_FAIL;
	}

	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
	ui_.Draw();
	ImGui::Render();

	context_->OMSetRenderTargets(1, renderTarget_.GetAddressOf(), nullptr);
	context_->ClearRenderTargetView(renderTarget_.Get(), kClearColor);
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	return swapChain_->Present(1, 0);
}

LRESULT CALLBACK Win32Dx11Shell::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	auto* shell = reinterpret_cast<Win32Dx11Shell*>(GetWindowLongPtrW(window, GWLP_USERDATA));
	if (message == WM_NCCREATE)
	{
		const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
		shell = static_cast<Win32Dx11Shell*>(create->lpCreateParams);
		if (shell == nullptr)
		{
			return FALSE;
		}

		SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(shell));
		shell->window_ = window;
	}

	if (shell == nullptr)
	{
		return DefWindowProcW(window, message, wParam, lParam);
	}

	if (shell->win32BackendReady_ && ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam) != 0)
	{
		return 1;
	}

	const LRESULT result = shell->HandleMessage(message, wParam, lParam);
	if (message == WM_NCDESTROY)
	{
		SetWindowLongPtrW(window, GWLP_USERDATA, 0);
		shell->window_ = nullptr;
	}
	return result;
}

LRESULT Win32Dx11Shell::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_SIZE:
		minimized_ = (wParam == SIZE_MINIMIZED);
		if (!minimized_ && swapChain_ != nullptr)
		{
			RECT clientRect{};
			if (!GetClientRect(window_, &clientRect))
			{
				renderFailure_ = HRESULT_FROM_WIN32(GetLastError());
			}
			else
			{
				renderFailure_ = Resize(
					static_cast<UINT>(clientRect.right),
					static_cast<UINT>(clientRect.bottom));
			}

			if (FAILED(renderFailure_))
			{
				PostQuitMessage(EXIT_FAILURE);
			}
		}
		return 0;

	case WM_DPICHANGED:
	{
		const auto* suggestedRect = reinterpret_cast<const RECT*>(lParam);
		if (!SetWindowPos(
				window_,
				nullptr,
				suggestedRect->left,
				suggestedRect->top,
				suggestedRect->right - suggestedRect->left,
				suggestedRect->bottom - suggestedRect->top,
				SWP_NOZORDER | SWP_NOACTIVATE))
		{
			renderFailure_ = HRESULT_FROM_WIN32(GetLastError());
			PostQuitMessage(EXIT_FAILURE);
		}
		return 0;
	}

	case WM_ERASEBKGND:
		return 1;

	case WM_PAINT:
	{
		PAINTSTRUCT paint{};
		BeginPaint(window_, &paint);
		EndPaint(window_, &paint);
		return 0;
	}

	case WM_CLOSE:
		DestroyWindow(window_);
		return 0;

	case WM_DESTROY:
		PostQuitMessage(EXIT_SUCCESS);
		return 0;

	default:
		return DefWindowProcW(window_, message, wParam, lParam);
	}
}

void Win32Dx11Shell::ReportFailure(const wchar_t* operation, HRESULT result) const
{
	wchar_t message[160]{};
	swprintf_s(message, L"%ls failed (HRESULT 0x%08X).", operation, static_cast<unsigned int>(result));
	MessageBoxW(window_, message, kWindowTitle, MB_OK | MB_ICONERROR);
}