#include "glog/logging.h" 
#include "./DxDeviceMan.h"
#include "../../Common/Utility.h"

#pragma comment(lib,"d3d9.lib")

DxDeviceMan::DxDeviceMan()
{

}

DxDeviceMan::~DxDeviceMan()
{

}

DxDeviceMan* DxDeviceMan::makeInstance()
{
	static DxDeviceMan man;
	return &man;
}

#ifdef PLATFORM_WINDOWS

int DxDeviceMan::makeDevice(DX_DEVICE_MAN_TYPE type, unsigned long long id, HWND hwnd, int width, int height, IDirect3D9** direct3D9, IDirect3DDevice9** direct3DDevice)
{
	*direct3D9 = nullptr;
	*direct3DDevice = nullptr;

	LOG(INFO) << "prepare to lock " << type << " " << id << " " << hwnd << " ";
	AutoLockRw lock(&lockCommon, false);
	LOG(INFO) << "to lock " << id << " " << hwnd << " ";

	auto found = devices.find(id);
	if (found != devices.end())
	{
		LOG(WARNING) << "failed , device already exists " << id << " " << hwnd;
		return 1;
	}
	else
	{
		if (type == DX_DEVICE_MAN_TYPE_LOCK_RECREATE_DIRECTX)
		{			
			if (createDevice(hwnd, width, height, direct3D9, direct3DDevice) != 0)
			{
				LOG(WARNING) << " end createDevice , failed " << id << " " << hwnd;
				return -1;
			}
		}

		DxDeviceItem* item = new DxDeviceItem;
		item->type = type;
		item->hwnd = hwnd;
		item->width = width;
		item->height = height;
		item->direct3D9 = *direct3D9;
		item->direct3DDevice = *direct3DDevice;
		devices[id] = item;

		LOG(INFO) << " end createDevice , successful " << id << " " << hwnd;

		return 0;
	}
}

int DxDeviceMan::getDevice(unsigned long long id, IDirect3D9** direct3D9, IDirect3DDevice9** direct3DDevice)
{
	*direct3D9 = nullptr;
	*direct3DDevice = nullptr;

	LOG(INFO) << "prepare to lock " << id << " ";
	AutoLockRw lock(&lockCommon);
	LOG(INFO) << "to lock " << id << " ";

	auto found = devices.find(id);
	if (found == devices.end())
	{
		LOG(WARNING) << "device not found " << id;
		return -1;
	}

	if (found->second->type == DX_DEVICE_MAN_TYPE_COMMON)
	{
		if (found->second->direct3DDevice == nullptr)
		{
			if (createDevice(found->second->hwnd, found->second->width, found->second->height, direct3D9, direct3DDevice) != 0)
			{
				LOG(WARNING) << "createDevice , failed " << id << " " << found->second->hwnd;
				return -1;
			}
			
			LOG(INFO) << "recreate device successfully " << id << " " << found->second->hwnd;
			found->second->direct3D9 = *direct3D9;
			found->second->direct3DDevice = *direct3DDevice;			
		}
		else
		{
			*direct3D9 = found->second->direct3D9;
			*direct3DDevice = found->second->direct3DDevice;
		}

		return 0;
	}
	else
	{
		if (found->second->needRecreate == false)
		{
			*direct3D9 = found->second->direct3D9;
			*direct3DDevice = found->second->direct3DDevice;
			return 0;
		}

		return -1;
	}
}

int DxDeviceMan::createDevice(HWND hwnd, int width, int height, IDirect3D9** direct3D9, IDirect3DDevice9** direct3DDevice)
{
	LOG(INFO) << " prepare to createDevice " << hwnd;

	*direct3D9 = nullptr;
	*direct3DDevice = nullptr;

	auto d3d = Direct3DCreate9(D3D_SDK_VERSION);
	if (d3d == nullptr)
	{
		LOG(WARNING) << "Direct3DCreate9 failed " << hwnd;
		return -1;
	}

	LOG(INFO) << "Direct3DCreate9 , successful " << hwnd;

	D3DDISPLAYMODE d3ddm;
	d3d->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &d3ddm);

	D3DPRESENT_PARAMETERS d3dpp;
	/*
	ZeroMemory(&d3dpp, sizeof(d3dpp));
	d3dpp.Windowed = TRUE;
	d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	d3dpp.BackBufferFormat = D3DFMT_UNKNOWN;
	*/
	memset(&d3dpp, 0, sizeof(d3dpp));


	///d3dpp.BackBufferWidth = width; // suchuhui note : setting d3dpp.BackBufferWidth to width will make the render picture smaller than the exact look.
	///d3dpp.BackBufferHeight = height;

	d3dpp.Windowed = TRUE;
	d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	d3dpp.BackBufferFormat = D3DFMT_UNKNOWN;


	d3dpp.Windowed = TRUE;
	d3dpp.BackBufferCount = D3DFMT_UNKNOWN; // 0;
	d3dpp.hDeviceWindow = hwnd;
	d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	d3dpp.BackBufferFormat = d3ddm.Format;
	d3dpp.EnableAutoDepthStencil = FALSE;//  TRUE;	//  FALSE;
	d3dpp.Flags = D3DPRESENTFLAG_VIDEO;
	d3dpp.FullScreen_RefreshRateInHz = D3DPRESENT_RATE_DEFAULT;
	d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

	/*
	#define D3DCREATE_FPU_PRESERVE                  0x00000002L
	#define D3DCREATE_MULTITHREADED                 0x00000004L

	#define D3DCREATE_PUREDEVICE                    0x00000010L
	#define D3DCREATE_SOFTWARE_VERTEXPROCESSING     0x00000020L
	#define D3DCREATE_HARDWARE_VERTEXPROCESSING     0x00000040L
	#define D3DCREATE_MIXED_VERTEXPROCESSING        0x00000080L

	#define D3DCREATE_DISABLE_DRIVER_MANAGEMENT     0x00000100L
	#define D3DCREATE_ADAPTERGROUP_DEVICE           0x00000200L
	#define D3DCREATE_DISABLE_DRIVER_MANAGEMENT_EX  0x00000400L
	*/

	IDirect3DDevice9* dev = nullptr;
	HRESULT lRet = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &d3dpp, &dev); // D3DCREATE_SOFTWARE_VERTEXPROCESSING
	if (FAILED(lRet))
	{
		LOG(WARNING) << "D3d CreateDevice failed " << hwnd;
		switch (lRet)
		{
		case D3DERR_DEVICELOST:
			LOG(WARNING) << "D3d CreateDevice failed " << hwnd << " D3DERR_DEVICELOST";
			break;
		case D3DERR_INVALIDCALL:
			LOG(WARNING) << "D3d CreateDevice failed " << hwnd << " D3DERR_INVALIDCALL";
			break;
		case D3DERR_NOTAVAILABLE:
			LOG(WARNING) << "D3d CreateDevice failed " << hwnd << " D3DERR_NOTAVAILABLE";
			break;
		case D3DERR_OUTOFVIDEOMEMORY:
			LOG(WARNING) << "D3d CreateDevice failed " << hwnd << " D3DERR_OUTOFVIDEOMEMORY";
			break;
		default:
			LOG(WARNING) << "D3d CreateDevice failed " << hwnd << " " << lRet;
			break;
		}

		d3d->Release();
		return -1;
	}

	*direct3D9 = d3d;
	*direct3DDevice = dev;
	LOG(INFO) << "create d3d success " << hwnd;
	return 0;
}

#else

int DxDeviceMan::makeDevice(DX_DEVICE_MAN_TYPE type, unsigned long long id)
{
	AutoLockRw lock(&lockCommon, false);

	auto found = devices.find(id);
	if (found != devices.end())
	{
		LOG(WARNING) << "failed , device already exists " << id << " ";
		return 1;
	}
	else
	{
		DxDeviceItem* item = new DxDeviceItem;
		item->type = type;		
		devices[id] = item;

		LOG(INFO) << " end createDevice , successful " << id << " " ;

		return 0;
	}
}

#endif

void DxDeviceMan::recreateDevice(unsigned long long id)
{
	LOG(INFO) << "recreateDevice " << id;

	AutoLockRw lock(&lockCommon, false);

	auto found = devices.find(id);
	if (found == devices.end())
	{
		LOG(WARNING) << "device not found " << id;
		return;
	}
	
	if (found->second->type == DX_DEVICE_MAN_TYPE_COMMON)
	{
		__releaseDevice(id, false);
		return;
	}
	else
		found->second->needRecreate = true;	
}

void DxDeviceMan::releaseDevice(unsigned long long id)
{
	LOG(INFO) << "releaseDevice " << id;

	AutoLockRw lock(&lockCommon, false);

	__releaseDevice(id, true);
}

void DxDeviceMan::__releaseDevice(unsigned long long id, bool removeFromContainer)
{
	auto found = devices.find(id);
	if (found != devices.end())
	{
#ifdef PLATFORM_WINDOWS
		auto dev = found->second->direct3DDevice;
		auto d3d = found->second->direct3D9;

		LOG(INFO) << "ready to release directX device " << id;
		if (dev)
			dev->Release();

		LOG(INFO) << "ready to release directX d3d " << id;
		if (d3d)
			d3d->Release();

		found->second->direct3DDevice = nullptr;
		found->second->direct3D9 = nullptr;
#endif
		if (removeFromContainer)
		{
			delete found->second;
			devices.erase(found);
		}

		LOG(INFO) << "end release directX d3d " << id << " " << removeFromContainer;
	}
}

int DxDeviceMan::lockOneDevice(unsigned long long id, bool absLock)
{
    OsLayer::readWriteLockLockRead(&lockCommon);

	auto found = devices.find(id);
	if (found == devices.end())
	{
		LOG(WARNING) << "lockOneDevice not found " << id;
        OsLayer::readWriteLockUnlockRead(&lockCommon);

		return -1;
	}

	if (found->second->type == DX_DEVICE_MAN_TYPE_COMMON)
		return 0;

	auto needRecreate = found->second->needRecreate;

	if (needRecreate && absLock == false)
	{
		LOG(WARNING) << "DxDeviceMan::lockOneDevice need recreate " << id;
		OsLayer::readWriteLockUnlockRead(&lockCommon);

		return 1;
	}

	found->second->lockDevice.lock();
	if (needRecreate)
		return 1;

	return 0;
}

void DxDeviceMan::unlockOneDevice(unsigned long long id)
{
	auto found = devices.find(id);
	if (found == devices.end())
	{
		LOG(WARNING) << "lockOneDevice not found " << id; // unexpected . 
		OsLayer::readWriteLockUnlockRead(&lockCommon);

		return;
	}

	if (found->second->type == DX_DEVICE_MAN_TYPE_COMMON)
	{
		OsLayer::readWriteLockUnlockRead(&lockCommon);
		return;
	}

	found->second->lockDevice.unlock();

	OsLayer::readWriteLockUnlockRead(&lockCommon);
}