#define BLACK_WHITE_MODE 0
#define FPS_LIMIT 0
#define VIEWPORT_HEIGHT GetSystemMetrics(SM_CYSCREEN)
#define VIEWPORT_WIDTH  GetSystemMetrics(SM_CXSCREEN)

#include "resource.h"

#include <d3d9.h>
#include <hidusage.h>
#include <mmsystem.h>
#include <atomic>
#include <thread>
#include <vector>
#include <algorithm>
#include <chrono>

#pragma comment (lib, "winmm.lib")

D3DCOLOR black = D3DCOLOR(0x00000000);
D3DCOLOR white = D3DCOLOR(0x00FFFFFF);

template <typename T>
struct alignas(64) CacheLineAtomic {
	std::atomic<T> value;
	explicit CacheLineAtomic(T v) : value(v) {}
	T load(std::memory_order order = std::memory_order_relaxed) const { return value.load(order); }
	void store(T v, std::memory_order order = std::memory_order_relaxed) { value.store(v, order); }
};

#if BLACK_WHITE_MODE
CacheLineAtomic<D3DCOLOR> currentColor{ white };
#else
#include <iostream>
#include <iomanip>
CacheLineAtomic<D3DCOLOR> currentColor{ black };
D3DCOLOR red = D3DCOLOR(0x00FF0000);
D3DCOLOR green = D3DCOLOR(0x0000FF00);

CacheLineAtomic<long long> redToGreenTicks{ 0 };
CacheLineAtomic<long long> greenStartTicks{ 0 };
__forceinline std::chrono::high_resolution_clock::time_point loadTimePoint(const CacheLineAtomic<long long>& ticks) {
	return std::chrono::high_resolution_clock::time_point(std::chrono::high_resolution_clock::duration(ticks.load()));
}
__forceinline void storeTimePoint(CacheLineAtomic<long long>& ticks, std::chrono::high_resolution_clock::time_point tp) {
	ticks.store(tp.time_since_epoch().count());
}

std::chrono::high_resolution_clock::time_point redStartTime;
constexpr std::chrono::milliseconds DOUBLE_CLICK_GRACE_PERIOD{ 500 };
enum class Screen { Stats, Red, Green };
CacheLineAtomic<Screen> screen{ Screen::Stats };
int earlyClicks = 0;
std::vector<int64_t> clickTimes;
int64_t clickAmount = 0;

void PrintResults() {
	if (!clickTimes.empty()) {
		std::sort(clickTimes.begin(), clickTimes.end());

		size_t size = clickTimes.size();

		int64_t sum = 0;
		for (int64_t clickTime : clickTimes) {
			sum += clickTime;
		}
		int64_t average = sum / size;

		double squaredDiffs = 0.0;
		for (int64_t clickTime : clickTimes) {
			squaredDiffs += pow(clickTime - average, 2);
		}
		double stdev = sqrt(squaredDiffs / (size - 1));

		std::cout << "\nMax: " << clickTimes.back() / 1000.0 << "ms\n";
		std::cout << "Avg: " << average / 1000.0 << "ms\n";
		std::cout << "Min: " << clickTimes.front() / 1000.0 << "ms\n";
		std::cout << "STDEV: " << stdev / 1000.0 << "\n";
	}
	std::cout << "Total Clicks: " << clickAmount + earlyClicks << "\n";
	std::cout << "Successful Clicks: " << clickAmount << "\n";
	std::cout << "Early Clicks: " << earlyClicks << "\n";
}
#endif

CacheLineAtomic<bool> stop{ false };

#define WM_APP_TEARDOWN (WM_APP + 1)

static void HandleMouse(const RAWMOUSE& mouse) {
	if (!(mouse.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN))) return;

#if BLACK_WHITE_MODE
	currentColor.store(currentColor.load() == white ? black : white);
#else
	Screen curScreen = screen.load();
	if (curScreen == Screen::Stats) {
		screen.store(Screen::Red);
		currentColor.store(red);
		std::chrono::milliseconds redDuration(rand() % 4000 + 2000);
		auto now = std::chrono::high_resolution_clock::now();
		redStartTime = now;
		storeTimePoint(redToGreenTicks, now + redDuration);
	}
	else if (curScreen == Screen::Red) {
		if (std::chrono::high_resolution_clock::now() - redStartTime >= DOUBLE_CLICK_GRACE_PERIOD) {
			screen.store(Screen::Stats);
			currentColor.store(black);
			earlyClicks++;
		}
	}
	else if (curScreen == Screen::Green) {
		screen.store(Screen::Stats);
		currentColor.store(black);
		auto timeDiff = std::chrono::high_resolution_clock::now() - loadTimePoint(greenStartTicks);
		int64_t clickTime = std::chrono::duration_cast<std::chrono::microseconds>(timeDiff).count();
		clickTimes.push_back(clickTime);
		std::cout << "#" << clickAmount + 1 << ": " << clickTime / 1000.0 << "ms\n";
		clickAmount++;
	}
#endif
}

static void HandleKeyboard(const RAWKEYBOARD& keyboard) {
	if (keyboard.Message != WM_KEYDOWN && keyboard.Message != WM_SYSKEYDOWN) return;

#if BLACK_WHITE_MODE
	if (keyboard.VKey == 'W')
		currentColor.store(white);
	else if (keyboard.VKey == 'B')
		currentColor.store(black);
#endif
	if (keyboard.VKey == VK_ESCAPE) {
#if !BLACK_WHITE_MODE
		PrintResults();
#endif
		stop.store(true, std::memory_order_release);
	}
}

using QWORD = unsigned __int64;

static bool DrainRawInput() {
	static RAWINPUT buffer[64];
	bool receivedInput = false;
	for (;;) {
		UINT size = sizeof(buffer);
		UINT count = GetRawInputBuffer(buffer, &size, sizeof(RAWINPUTHEADER));
		if (count == 0 || count == (UINT)-1) return receivedInput;
		receivedInput = true;

		RAWINPUT* input = buffer;
		for (UINT i = 0; i < count; i++) {
			if (input->header.dwType == RIM_TYPEMOUSE) HandleMouse(input->data.mouse);
			else if (input->header.dwType == RIM_TYPEKEYBOARD) HandleKeyboard(input->data.keyboard);
			input = NEXTRAWINPUTBLOCK(input);
		}
	}
}

LRESULT CALLBACK WindowProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg) {
	case WM_CLOSE:
		stop.store(true, std::memory_order_release);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	case WM_APP_TEARDOWN:
		DestroyWindow(hWnd);
		return 0;
	default:
		return DefWindowProc(hWnd, msg, wParam, lParam);
	}
}

int main()
{
#if !BLACK_WHITE_MODE
	std::cout << std::fixed << std::setprecision(2);
#endif
	int ret = WinMain(GetModuleHandle(NULL), NULL, NULL, SW_SHOWNORMAL);
	return ret;
}

#if FPS_LIMIT
float frameTimeMicro = 1000000 / FPS_LIMIT;
#endif

static void OptThreadOutOfPowerThrottling(HANDLE thread) {
	THREAD_POWER_THROTTLING_STATE state{};
	state.Version = THREAD_POWER_THROTTLING_CURRENT_VERSION;
	state.ControlMask = THREAD_POWER_THROTTLING_EXECUTION_SPEED;
	state.StateMask = 0;
	SetThreadInformation(thread, ThreadPowerThrottling, &state, sizeof(state));
}

static void OptProcessOutOfPowerThrottling(HANDLE process) {
	PROCESS_POWER_THROTTLING_STATE state{};
	state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
	state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
	state.StateMask = 0;
	SetProcessInformation(process, ProcessPowerThrottling, &state, sizeof(state));
}

static void WarmUpPresent(LPDIRECT3DDEVICE9 d3ddev) {
	for (int i = 0; i < 5; i++) {
		d3ddev->Clear(0, NULL, D3DCLEAR_TARGET, black, 0.0f, 0);
		d3ddev->Present(NULL, NULL, NULL, NULL);
	}
}

void RenderUntilStoppedThenTearDown(LPDIRECT3D9 d3d, LPDIRECT3DDEVICE9 d3ddev, HWND hWnd, D3DPRESENT_PARAMETERS d3dpp) {
#if FPS_LIMIT
	auto frameStart = std::chrono::high_resolution_clock::now();
#endif
	while (!stop.load(std::memory_order_acquire)) {
#if !BLACK_WHITE_MODE
		if (screen.load() == Screen::Red && std::chrono::high_resolution_clock::now() >= loadTimePoint(redToGreenTicks)) {
			screen.store(Screen::Green);
			currentColor.store(green);
			storeTimePoint(greenStartTicks, std::chrono::high_resolution_clock::now());
		}
#endif

#if FPS_LIMIT
		auto elapsed = std::chrono::high_resolution_clock::now() - frameStart;
		if (std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count() >= frameTimeMicro) {
			frameStart = std::chrono::high_resolution_clock::now();
#endif
			d3ddev->Clear(0, NULL, D3DCLEAR_TARGET, currentColor.load(), 0.0f, 0);
			HRESULT hr = d3ddev->Present(NULL, NULL, NULL, NULL);

			if (hr == D3DERR_DEVICELOST) {
				while (!stop.load(std::memory_order_acquire)) {
					HRESULT cooperativeLevel = d3ddev->TestCooperativeLevel();
					if (cooperativeLevel == D3D_OK) break;
					if (cooperativeLevel == D3DERR_DEVICENOTRESET && SUCCEEDED(d3ddev->Reset(&d3dpp))) break;
					Sleep(1);
				}
			}
#if FPS_LIMIT
		}
#endif
	}

	d3ddev->Release();
	d3d->Release();
	PostMessage(hWnd, WM_APP_TEARDOWN, 0, 0);
}

struct InputThreadContext {
	HINSTANCE hInstance;
	HWND hWnd = nullptr;
};

static bool PeekMessageExceptRawInput(MSG& msg) {
	return PeekMessage(&msg, NULL, 0, WM_INPUT - 1, PM_REMOVE) ||
		PeekMessage(&msg, NULL, WM_INPUT + 1, MAXUINT, PM_REMOVE);
}

static void BusyPollInputUntilQuit() {
	MSG msg;
	for (;;) {
		bool receivedInput = DrainRawInput();
		if (PeekMessageExceptRawInput(msg)) {
			if (msg.message == WM_QUIT) break;
			DispatchMessage(&msg);
		}
		else if (!receivedInput) {
			YieldProcessor();
		}
	}
}

void InputThreadMain(InputThreadContext* ctx, std::atomic<bool>* windowReady, DWORD_PTR affinityMask) {
	if (affinityMask) SetThreadAffinityMask(GetCurrentThread(), affinityMask);
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
	OptThreadOutOfPowerThrottling(GetCurrentThread());

	WNDCLASSEX wc;
	ZeroMemory(&wc, sizeof(WNDCLASSEX));

	wc.cbSize = sizeof(WNDCLASSEX);
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = WindowProc;
	wc.hInstance = ctx->hInstance;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hIcon = LoadIcon(ctx->hInstance, MAKEINTRESOURCE(IDI_APPICON));
	wc.hIconSm = wc.hIcon;
	wc.lpszClassName = L"somewindowclass";

	RegisterClassEx(&wc);

	HWND hWnd = CreateWindowEx(0, L"somewindowclass", L"test",
		WS_EX_TOPMOST | WS_POPUP,
		0, 0, (UINT)GetSystemMetrics(SM_CXSCREEN), (UINT)GetSystemMetrics(SM_CYSCREEN),
		NULL, NULL, ctx->hInstance, NULL);

	if (!hWnd) {
		windowReady->store(true, std::memory_order_release);
		return;
	}

	RAWINPUTDEVICE Keyboard;
	Keyboard.usUsagePage = HID_USAGE_PAGE_GENERIC;
	Keyboard.usUsage = HID_USAGE_GENERIC_KEYBOARD;
	Keyboard.dwFlags = RIDEV_NOLEGACY;
	Keyboard.hwndTarget = hWnd;

	RAWINPUTDEVICE Mouse;
	Mouse.usUsagePage = HID_USAGE_PAGE_GENERIC;
	Mouse.usUsage = HID_USAGE_GENERIC_MOUSE;
	Mouse.dwFlags = RIDEV_NOLEGACY;
	Mouse.hwndTarget = hWnd;

	if (!RegisterRawInputDevices(&Keyboard, 1, sizeof(RAWINPUTDEVICE)) ||
		!RegisterRawInputDevices(&Mouse, 1, sizeof(RAWINPUTDEVICE))) {
		DestroyWindow(hWnd);
		windowReady->store(true, std::memory_order_release);
		return;
	}

	ShowWindow(hWnd, SW_SHOWNORMAL);
	ShowCursor(FALSE);
	SetCursor(NULL);

	ctx->hWnd = hWnd;
	windowReady->store(true, std::memory_order_release);

	BusyPollInputUntilQuit();
}

static bool PickTwoPhysicalCores(DWORD_PTR processAffinityMask, DWORD_PTR& inputMask, DWORD_PTR& renderMask) {
	DWORD len = 0;
	GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
	if (len == 0) return false;

	std::vector<BYTE> buffer(len);
	auto* infoBase = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data());
	if (!GetLogicalProcessorInformationEx(RelationProcessorCore, infoBase, &len)) return false;

	std::vector<DWORD_PTR> coreMasks;
	BYTE* ptr = buffer.data();
	BYTE* end = buffer.data() + len;
	while (ptr < end) {
		auto* info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(ptr);
		if (info->Relationship == RelationProcessorCore) {
			DWORD_PTR mask = (DWORD_PTR)info->Processor.GroupMask[0].Mask & processAffinityMask;
			if (mask) coreMasks.push_back(mask);
		}
		ptr += info->Size;
	}

	if (coreMasks.size() < 2) return false;

	std::sort(coreMasks.begin(), coreMasks.end(), [](DWORD_PTR a, DWORD_PTR b) {
		return (a & 1) < (b & 1);
		});

	inputMask = coreMasks[0];
	renderMask = coreMasks[1];
	return true;
}

static void PickFirstTwoLogicalProcessors(DWORD_PTR processAffinityMask, DWORD_PTR& inputMask, DWORD_PTR& renderMask) {
	for (DWORD_PTR mask = 1; mask && !renderMask; mask <<= 1) {
		if (!(mask & processAffinityMask)) continue;
		if (!inputMask) inputMask = mask;
		else renderMask = mask;
	}
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
	srand(static_cast<unsigned int>(time(NULL)));

	timeBeginPeriod(1);

	HANDLE process = GetCurrentProcess();
	DWORD_PTR processAffinityMask, systemAffinityMask;
	DWORD_PTR inputCoreMask = 0, renderCoreMask = 0;

	if (GetProcessAffinityMask(process, &processAffinityMask, &systemAffinityMask) &&
		!PickTwoPhysicalCores(processAffinityMask, inputCoreMask, renderCoreMask)) {
		PickFirstTwoLogicalProcessors(processAffinityMask, inputCoreMask, renderCoreMask);
	}

	SetPriorityClass(process, HIGH_PRIORITY_CLASS);
	OptProcessOutOfPowerThrottling(process);

	InputThreadContext inputCtx{ hInstance };
	std::atomic<bool> windowReady{ false };
	std::thread inputThread(InputThreadMain, &inputCtx, &windowReady, inputCoreMask);

	while (!windowReady.load(std::memory_order_acquire))
		std::this_thread::yield();

	if (!inputCtx.hWnd) {
		inputThread.join();
		timeEndPeriod(1);
		return -1;
	}
	HWND hWnd = inputCtx.hWnd;

	LPDIRECT3D9 d3d;
	LPDIRECT3DDEVICE9 d3ddev;
	D3DPRESENT_PARAMETERS d3dpp;

	d3d = Direct3DCreate9(D3D_SDK_VERSION);

	ZeroMemory(&d3dpp, sizeof(d3dpp));
	d3dpp.Windowed = FALSE;
	d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	d3dpp.hDeviceWindow = hWnd;
	d3dpp.BackBufferFormat = D3DFMT_X8R8G8B8;
	d3dpp.BackBufferWidth = (UINT)GetSystemMetrics(SM_CXSCREEN);
	d3dpp.BackBufferHeight = (UINT)GetSystemMetrics(SM_CYSCREEN);
	d3dpp.BackBufferCount = 1;
	d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

	d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hWnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &d3dpp, &d3ddev);
	if (d3ddev == NULL) {
		stop.store(true, std::memory_order_release);
		PostMessage(hWnd, WM_APP_TEARDOWN, 0, 0);
		inputThread.join();
		d3d->Release();
		timeEndPeriod(1);
		return -1;
	}

	D3DVIEWPORT9 pViewport = { 0, 0, (DWORD)VIEWPORT_WIDTH, (DWORD)VIEWPORT_HEIGHT,0.0,1.0 };
	if (d3ddev->SetViewport(&pViewport) != S_OK) {
		stop.store(true, std::memory_order_release);
		d3ddev->Release();
		PostMessage(hWnd, WM_APP_TEARDOWN, 0, 0);
		inputThread.join();
		d3d->Release();
		timeEndPeriod(1);
		return -1;
	}

	d3ddev->ShowCursor(FALSE);

	WarmUpPresent(d3ddev);

	if (renderCoreMask) SetThreadAffinityMask(GetCurrentThread(), renderCoreMask);
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
	OptThreadOutOfPowerThrottling(GetCurrentThread());

	RenderUntilStoppedThenTearDown(d3d, d3ddev, hWnd, d3dpp);

	inputThread.join();

	timeEndPeriod(1);
	ShowCursor(true);

#if !BLACK_WHITE_MODE
	std::cout << "\nPress Enter to Continue\n";
	getchar();
#endif

	return 0;
}
