// DosEmulator.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include "MemoryBus.h"
#include "CPU386.h"
#include "DosProgramLoader.h"
#include "RealModeServices.h"
#include "VgaRenderer.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winver.h>
#include <SDL2/SDL.h>
#include <array>
#include <cstdint>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
	std::wstring_view fileVersion()
	{
		std::array<wchar_t, 32768> path{};
		const DWORD pathLength = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
		if (pathLength == 0 || pathLength >= path.size()) throw std::runtime_error("Unable to resolve the emulator executable path.");

		DWORD ignored = 0;
		const DWORD versionSize = GetFileVersionInfoSizeW(path.data(), &ignored);
		if (versionSize == 0) throw std::runtime_error("The emulator executable has no version resource.");

		std::vector<std::uint8_t> versionData(versionSize);
		if (GetFileVersionInfoW(path.data(), 0, versionSize, versionData.data()) == 0)
		{
			throw std::runtime_error("Unable to read the emulator version resource.");
		}

		wchar_t* resourceVersion = nullptr;
		UINT resourceVersionLength = 0;
		if (VerQueryValueW(versionData.data(), L"\\StringFileInfo\\040904B0\\FileVersion", reinterpret_cast<void**>(&resourceVersion), &resourceVersionLength) == 0 ||
			resourceVersion == nullptr || resourceVersionLength == 0)
		{
			throw std::runtime_error("The emulator version resource does not contain FileVersion.");
		}

		return std::wstring_view(resourceVersion, resourceVersionLength - 1);
	}

	struct SdlResources
	{
		SDL_Window* window = nullptr;
		SDL_Renderer* renderer = nullptr;
		SDL_Texture* texture = nullptr;

		~SdlResources()
		{
			if (texture != nullptr) SDL_DestroyTexture(texture);
			if (renderer != nullptr) SDL_DestroyRenderer(renderer);
			if (window != nullptr) SDL_DestroyWindow(window);
			SDL_Quit();
		}
	};

	std::uint8_t scanCode(SDL_Scancode code)
	{
		switch (code)
		{
		case SDL_SCANCODE_A: return 0x1E;
		case SDL_SCANCODE_B: return 0x30;
		case SDL_SCANCODE_C: return 0x2E;
		case SDL_SCANCODE_D: return 0x20;
		case SDL_SCANCODE_E: return 0x12;
		case SDL_SCANCODE_F: return 0x21;
		case SDL_SCANCODE_G: return 0x22;
		case SDL_SCANCODE_H: return 0x23;
		case SDL_SCANCODE_I: return 0x17;
		case SDL_SCANCODE_J: return 0x24;
		case SDL_SCANCODE_K: return 0x25;
		case SDL_SCANCODE_L: return 0x26;
		case SDL_SCANCODE_M: return 0x32;
		case SDL_SCANCODE_N: return 0x31;
		case SDL_SCANCODE_O: return 0x18;
		case SDL_SCANCODE_P: return 0x19;
		case SDL_SCANCODE_Q: return 0x10;
		case SDL_SCANCODE_R: return 0x13;
		case SDL_SCANCODE_S: return 0x1F;
		case SDL_SCANCODE_T: return 0x14;
		case SDL_SCANCODE_U: return 0x16;
		case SDL_SCANCODE_V: return 0x2F;
		case SDL_SCANCODE_W: return 0x11;
		case SDL_SCANCODE_X: return 0x2D;
		case SDL_SCANCODE_Y: return 0x15;
		case SDL_SCANCODE_Z: return 0x2C;
		case SDL_SCANCODE_1: return 0x02;
		case SDL_SCANCODE_2: return 0x03;
		case SDL_SCANCODE_3: return 0x04;
		case SDL_SCANCODE_4: return 0x05;
		case SDL_SCANCODE_5: return 0x06;
		case SDL_SCANCODE_6: return 0x07;
		case SDL_SCANCODE_7: return 0x08;
		case SDL_SCANCODE_8: return 0x09;
		case SDL_SCANCODE_9: return 0x0A;
		case SDL_SCANCODE_0: return 0x0B;
		case SDL_SCANCODE_RETURN: return 0x1C;
		case SDL_SCANCODE_ESCAPE: return 0x01;
		case SDL_SCANCODE_BACKSPACE: return 0x0E;
		case SDL_SCANCODE_TAB: return 0x0F;
		case SDL_SCANCODE_SPACE: return 0x39;
		case SDL_SCANCODE_UP: return 0x48;
		case SDL_SCANCODE_DOWN: return 0x50;
		case SDL_SCANCODE_LEFT: return 0x4B;
		case SDL_SCANCODE_RIGHT: return 0x4D;
		default: return 0;
		}
	}

	void queueKeyboardEvent(const SDL_KeyboardEvent& event, emulatorlib::RealModeServices& services)
	{
		const std::uint8_t scan = scanCode(event.keysym.scancode);
		if (scan != 0) static_cast<void>(services.tryQueueKey(static_cast<std::uint8_t>(event.keysym.sym & 0xFF), scan));
	}

	void renderFrame(SDL_Renderer* renderer, SDL_Texture* texture, const emulatorlib::MemoryBus& memory, emulatorlib::VgaVideoMode mode)
	{
		const emulatorlib::VgaFrame frame = emulatorlib::VgaRenderer::render(memory, mode);
		if (SDL_UpdateTexture(texture, nullptr, frame.rgba.data(), static_cast<int>(frame.width * 4)) != 0)
		{
			throw std::runtime_error(SDL_GetError());
		}
		if (SDL_RenderClear(renderer) != 0 || SDL_RenderCopy(renderer, texture, nullptr, nullptr) != 0)
		{
			throw std::runtime_error(SDL_GetError());
		}
		SDL_RenderPresent(renderer);
	}
}

int main(int argc, char* argv[])
{
	try
	{
		std::wcout << L"DosEmulator -- a dos emulation utility v1.00.00 (C) Copyright 2025-2026 Christopher D. Wade." << std::endl;
	}
	catch (const std::exception& error)
	{
		std::cerr << "Unable to read emulator version: " << error.what() << '\n';
		return 1;
	}

	SDL_SetMainReady();
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
	{
		std::cerr << "SDL initialization failed: " << SDL_GetError() << '\n';
		SDL_Quit();
		return 1;
	}

	SdlResources sdl;
	try
	{
		const int windowWidth = static_cast<int>(emulatorlib::VgaRenderer::TextWidth * 2);
		const int windowHeight = static_cast<int>(emulatorlib::VgaRenderer::TextHeight * 2);
		sdl.window = SDL_CreateWindow("Jarvis DOS Emulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, windowWidth, windowHeight, SDL_WINDOW_RESIZABLE);
		if (sdl.window == nullptr) throw std::runtime_error(SDL_GetError());
		sdl.renderer = SDL_CreateRenderer(sdl.window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
		if (sdl.renderer == nullptr) sdl.renderer = SDL_CreateRenderer(sdl.window, -1, SDL_RENDERER_SOFTWARE);
		if (sdl.renderer == nullptr) throw std::runtime_error(SDL_GetError());
		sdl.texture = SDL_CreateTexture(sdl.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
			static_cast<int>(emulatorlib::VgaRenderer::TextWidth), static_cast<int>(emulatorlib::VgaRenderer::TextHeight));
		if (sdl.texture == nullptr) throw std::runtime_error(SDL_GetError());

		emulatorlib::MemoryBus memory;
		emulatorlib::CPU386 cpu;
		emulatorlib::RealModeServices services;
		if (argc > 1)
		{
			const std::filesystem::path imagePath(argv[1]);
			std::ifstream input(imagePath, std::ios::binary);
			if (!input) throw std::runtime_error("Unable to open program image: " + imagePath.string());
			const std::vector<char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
			std::vector<std::uint8_t> image;
			image.reserve(bytes.size());
			for (const char value : bytes) image.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(value)));
			std::string extension = imagePath.extension().string();
			for (char& value : extension) value = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
			if (extension == ".com") emulatorlib::DosProgramLoader::loadCom(image, cpu, memory);
			else emulatorlib::DosProgramLoader::loadMzExe(image, cpu, memory, 0x1010);
		}
		bool running = true;
		emulatorlib::VgaVideoMode mode = emulatorlib::VgaVideoMode::Text80x25;
		while (running)
		{
			const Uint64 frameStart = SDL_GetPerformanceCounter();
			SDL_Event event{};
			while (SDL_PollEvent(&event) != 0)
			{
				if (event.type == SDL_QUIT) running = false;
				if (event.type == SDL_KEYDOWN && event.key.repeat == 0)
				{
					if (event.key.keysym.sym == SDLK_ESCAPE) running = false;
					else if (event.key.keysym.sym == SDLK_F1)
					{
						mode = emulatorlib::VgaVideoMode::Text80x25;
						SDL_DestroyTexture(sdl.texture);
						sdl.texture = SDL_CreateTexture(sdl.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
							static_cast<int>(emulatorlib::VgaRenderer::TextWidth), static_cast<int>(emulatorlib::VgaRenderer::TextHeight));
						if (sdl.texture == nullptr) throw std::runtime_error(SDL_GetError());
					}
					else if (event.key.keysym.sym == SDLK_F2)
					{
						mode = emulatorlib::VgaVideoMode::Mode13h;
						SDL_DestroyTexture(sdl.texture);
						sdl.texture = SDL_CreateTexture(sdl.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
							static_cast<int>(emulatorlib::VgaRenderer::GraphicsWidth), static_cast<int>(emulatorlib::VgaRenderer::GraphicsHeight));
						if (sdl.texture == nullptr) throw std::runtime_error(SDL_GetError());
					}
					else queueKeyboardEvent(event.key, services);
				}
			}
			if (!running) break;
			if (argc > 1 && !cpu.halted() && !services.terminated())
			{
				try
				{
					for (std::uint32_t instruction = 0; instruction < 20000 && !cpu.halted() && !services.terminated(); ++instruction)
					{
						cpu.step(memory, services);
					}
				}
				catch (const emulatorlib::KeyboardInputUnavailable&)
				{
				}
				if (services.videoMode() == 0x13 && mode != emulatorlib::VgaVideoMode::Mode13h)
				{
					mode = emulatorlib::VgaVideoMode::Mode13h;
					SDL_DestroyTexture(sdl.texture);
					sdl.texture = SDL_CreateTexture(sdl.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
						static_cast<int>(emulatorlib::VgaRenderer::GraphicsWidth), static_cast<int>(emulatorlib::VgaRenderer::GraphicsHeight));
					if (sdl.texture == nullptr) throw std::runtime_error(SDL_GetError());
				}
				if (services.terminated()) running = false;
				if (cpu.halted() && !services.terminated()) SDL_Delay(16);
			}
			renderFrame(sdl.renderer, sdl.texture, memory, mode);
			const Uint64 elapsed = SDL_GetPerformanceCounter() - frameStart;
			const double elapsedMs = static_cast<double>(elapsed) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
			if (elapsedMs < 16.0) SDL_Delay(static_cast<Uint32>(16.0 - elapsedMs));
		}
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << "Emulator UI error: " << error.what() << '\n';
		return 1;
	}
}
