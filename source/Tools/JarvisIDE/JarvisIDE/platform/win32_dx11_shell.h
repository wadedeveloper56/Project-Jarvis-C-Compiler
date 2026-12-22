#pragma once

#include <d3d11.h>
#include <windows.h>
#include <wrl/client.h>

#include "../ui/ide_ui.h"

class Win32Dx11Shell final
{
public:
	Win32Dx11Shell() = default;
	Win32Dx11Shell(const Win32Dx11Shell&) = delete;
	Win32Dx11Shell& operator=(const Win32Dx11Shell&) = delete;
	~Win32Dx11Shell();

	int Run(HINSTANCE instance, int showCommand);

private:
	static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

	bool CreateMainWindow(int showCommand);
	bool InitializeImGui();
	void ShutdownImGui();
	HRESULT CreateDeviceResources();
	HRESULT CreateRenderTarget();
	HRESULT Resize(UINT width, UINT height);
	HRESULT Render();
	LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
	void ReportFailure(const wchar_t* operation, HRESULT result) const;

	HINSTANCE instance_{};
	HWND window_{};
	bool classRegistered_{};
	bool minimized_{};
	bool win32BackendReady_{};
	bool dx11BackendReady_{};
	HRESULT renderFailure_{S_OK};
	IdeUi ui_;
	Microsoft::WRL::ComPtr<IDXGISwapChain> swapChain_;
	Microsoft::WRL::ComPtr<ID3D11Device> device_;
	Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> renderTarget_;
};