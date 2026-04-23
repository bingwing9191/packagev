#pragma once

#include <mutex>
#ifdef PLATFORM_WINDOWS
#include <d3d9.h>
#endif
#include <map>
#include "OsLayer/OsLayer.h"

enum DX_DEVICE_MAN_TYPE
{
	DX_DEVICE_MAN_TYPE_COMMON,
	DX_DEVICE_MAN_TYPE_LOCK_RECREATE_DIRECTX,
};

class DxDeviceItem
{
public:
	DxDeviceItem() {
		type = DX_DEVICE_MAN_TYPE_COMMON;
#ifdef PLATFORM_WINDOWS
		hwnd = nullptr;
		width = height = 0;
		direct3D9 = nullptr;
		direct3DDevice = nullptr;
#endif
		needRecreate = false;
	}

	DX_DEVICE_MAN_TYPE type;
#ifdef PLATFORM_WINDOWS
	HWND hwnd;  // dxva2 or common player uses it.
	int width;  // not in use currently . 
	int height; // not in use currently . 
	IDirect3D9* direct3D9;
	IDirect3DDevice9* direct3DDevice;
#endif
	bool needRecreate;		// re-create by FrameDecoder. 
	std::mutex lockDevice;
};

class DxDeviceMan
{
public:
	DxDeviceMan();

	~DxDeviceMan();

	static DxDeviceMan* makeInstance();

#ifdef PLATFORM_WINDOWS
	int makeDevice(DX_DEVICE_MAN_TYPE type, unsigned long long id, HWND hwnd, int width, int height, IDirect3D9** direct3D9, IDirect3DDevice9** direct3DDevice);

	int getDevice(unsigned long long id, IDirect3D9** direct3D9, IDirect3DDevice9** direct3DDevice);
#else
	int makeDevice(DX_DEVICE_MAN_TYPE type, unsigned long long id);
#endif

	void recreateDevice(unsigned long long id);

	void releaseDevice(unsigned long long id);

	int lockOneDevice(unsigned long long id, bool absLock = false);

	void unlockOneDevice(unsigned long long id);

private:
#ifdef PLATFORM_WINDOWS
	int createDevice(HWND hwnd, int width, int height, IDirect3D9** direct3D9, IDirect3DDevice9** direct3DDevice);
#endif

	void __releaseDevice(unsigned long long id, bool removeFromContainer);

private:
	OsLayer::THREAD_READ_WRITE_LOCK lockCommon;
	std::map<unsigned long long, DxDeviceItem*> devices;

};

