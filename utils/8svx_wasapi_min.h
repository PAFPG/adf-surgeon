#ifndef EIGHT_SVX_WASAPI_MIN_H
#define EIGHT_SVX_WASAPI_MIN_H

/*
 * Core Audio (WASAPI) declarations for the 8SVX playback backend.
 *
 * Under clang/MSVC we include the real Windows SDK headers. Under TinyCC the
 * bundled winapi headers do not ship mmdeviceapi.h / audioclient.h (and its
 * ksmedia.h chain is broken), so this header supplies a minimal, hand-written
 * subset of the Core Audio COM interfaces -- only the methods 8svx_play.c uses.
 *
 * Both paths expose the same COBJMACROS-style call surface
 * (e.g. IAudioClient_Start(p)), so 8svx_play.c compiles unchanged on either
 * toolchain. COM symbols (CoCreateInstance, PropVariantClear, ...) link via
 * -lole32, which the build already passes.
 */

#define COBJMACROS

#ifndef __TINYC__

/* Real Windows SDK (clang/MSVC). */
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <propidl.h>

typedef PROPERTYKEY EIGHT_SVX_PROPERTYKEY;

#else /* __TINYC__ : hand-written minimal Core Audio subset */

#include <objbase.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <propidl.h>
#include <winnls.h> /* WideCharToMultiByte: not pulled in by windows.h here */

/* PROPERTYKEY is absent from this TCC's headers; define it (layout-compatible). */
typedef struct
{
    GUID  fmtid;
    DWORD pid;
} EIGHT_SVX_PROPERTYKEY;

/* REFERENCE_TIME (100-ns units) lives in the missing audio headers. */
#ifndef _REFERENCE_TIME_DEFINED
#define _REFERENCE_TIME_DEFINED
typedef LONGLONG REFERENCE_TIME;
#endif

/* EDataFlow / ERole / device-state / share-mode constants. */
typedef enum
{
    eRender = 0,
    eCapture = 1,
    eAll = 2
} EDataFlow;
typedef enum
{
    eConsole = 0,
    eMultimedia = 1,
    eCommunications = 2
} ERole;
#ifndef DEVICE_STATE_ACTIVE
#define DEVICE_STATE_ACTIVE 0x00000001
#endif
typedef enum
{
    AUDCLNT_SHAREMODE_SHARED = 0,
    AUDCLNT_SHAREMODE_EXCLUSIVE = 1
} AUDCLNT_SHAREMODE;
#ifndef WAVE_FORMAT_IEEE_FLOAT
#define WAVE_FORMAT_IEEE_FLOAT 0x0003
#endif
#ifndef WAVE_FORMAT_EXTENSIBLE
#define WAVE_FORMAT_EXTENSIBLE 0xFFFE
#endif

/* WAVEFORMATEXTENSIBLE may be missing depending on the mmreg.h variant. */
#ifndef _WAVEFORMATEXTENSIBLE_
#define _WAVEFORMATEXTENSIBLE_
typedef struct
{
    WAVEFORMATEX Format;
    union
    {
        WORD wValidBitsPerSample;
        WORD wSamplesPerBlock;
        WORD wReserved;
    } Samples;
    DWORD dwChannelMask;
    GUID  SubFormat;
} WAVEFORMATEXTENSIBLE;
#endif

#ifndef IsEqualGUID
#define IsEqualGUID(a, b) (memcmp((a), (b), sizeof(GUID)) == 0)
#endif

typedef struct EIGHT_SVX_IMMDevice           EIGHT_SVX_IMMDevice;
typedef struct EIGHT_SVX_IMMDeviceCollection EIGHT_SVX_IMMDeviceCollection;
typedef struct EIGHT_SVX_IMMDeviceEnumerator EIGHT_SVX_IMMDeviceEnumerator;
typedef struct EIGHT_SVX_IAudioClient        EIGHT_SVX_IAudioClient;
typedef struct EIGHT_SVX_IAudioRenderClient  EIGHT_SVX_IAudioRenderClient;
typedef struct EIGHT_SVX_IPropertyStore      EIGHT_SVX_IPropertyStore;

/* Map the SDK type names onto our hand-written structs. */
#define IMMDevice EIGHT_SVX_IMMDevice
#define IMMDeviceCollection EIGHT_SVX_IMMDeviceCollection
#define IMMDeviceEnumerator EIGHT_SVX_IMMDeviceEnumerator
#define IAudioClient EIGHT_SVX_IAudioClient
#define IAudioRenderClient EIGHT_SVX_IAudioRenderClient
#define IPropertyStore EIGHT_SVX_IPropertyStore

typedef struct
{
    void* QueryInterface;
    void* AddRef;
    ULONG(WINAPI* Release)
    (void*);
    HRESULT(WINAPI* EnumAudioEndpoints)
    (IMMDeviceEnumerator*, EDataFlow, DWORD, IMMDeviceCollection**);
    HRESULT(WINAPI* GetDefaultAudioEndpoint)
    (IMMDeviceEnumerator*, EDataFlow, ERole, IMMDevice**);
    void* GetDevice;
    void* RegisterEndpointNotificationCallback;
    void* UnregisterEndpointNotificationCallback;
} EIGHT_SVX_IMMDeviceEnumeratorVtbl;
struct EIGHT_SVX_IMMDeviceEnumerator
{
    EIGHT_SVX_IMMDeviceEnumeratorVtbl* lpVtbl;
};

typedef struct
{
    void* QueryInterface;
    void* AddRef;
    ULONG(WINAPI* Release)
    (void*);
    HRESULT(WINAPI* GetCount)
    (IMMDeviceCollection*, UINT*);
    HRESULT(WINAPI* Item)
    (IMMDeviceCollection*, UINT, IMMDevice**);
} EIGHT_SVX_IMMDeviceCollectionVtbl;
struct EIGHT_SVX_IMMDeviceCollection
{
    EIGHT_SVX_IMMDeviceCollectionVtbl* lpVtbl;
};

typedef struct
{
    void* QueryInterface;
    void* AddRef;
    ULONG(WINAPI* Release)
    (void*);
    HRESULT(WINAPI* Activate)
    (IMMDevice*, const GUID*, DWORD, void*, void**);
    HRESULT(WINAPI* OpenPropertyStore)
    (IMMDevice*, DWORD, IPropertyStore**);
    void* GetId;
    void* GetState;
} EIGHT_SVX_IMMDeviceVtbl;
struct EIGHT_SVX_IMMDevice
{
    EIGHT_SVX_IMMDeviceVtbl* lpVtbl;
};

typedef struct
{
    void* QueryInterface;
    void* AddRef;
    ULONG(WINAPI* Release)
    (void*);
    HRESULT(WINAPI* Initialize)
    (IAudioClient*, AUDCLNT_SHAREMODE, DWORD, LONGLONG, LONGLONG, const WAVEFORMATEX*, const GUID*);
    HRESULT(WINAPI* GetBufferSize)
    (IAudioClient*, UINT*);
    HRESULT(WINAPI* GetStreamLatency)
    (IAudioClient*, LONGLONG*);
    HRESULT(WINAPI* GetCurrentPadding)
    (IAudioClient*, UINT*);
    HRESULT(WINAPI* IsFormatSupported)
    (IAudioClient*, AUDCLNT_SHAREMODE, const WAVEFORMATEX*, WAVEFORMATEX**);
    HRESULT(WINAPI* GetMixFormat)
    (IAudioClient*, WAVEFORMATEX**);
    HRESULT(WINAPI* GetDevicePeriod)
    (IAudioClient*, LONGLONG*, LONGLONG*);
    HRESULT(WINAPI* Start)
    (IAudioClient*);
    HRESULT(WINAPI* Stop)
    (IAudioClient*);
    HRESULT(WINAPI* Reset)
    (IAudioClient*);
    HRESULT(WINAPI* SetEventHandle)
    (IAudioClient*, HANDLE);
    HRESULT(WINAPI* GetService)
    (IAudioClient*, const GUID*, void**);
} EIGHT_SVX_IAudioClientVtbl;
struct EIGHT_SVX_IAudioClient
{
    EIGHT_SVX_IAudioClientVtbl* lpVtbl;
};

typedef struct
{
    void* QueryInterface;
    void* AddRef;
    ULONG(WINAPI* Release)
    (void*);
    HRESULT(WINAPI* GetBuffer)
    (IAudioRenderClient*, UINT, BYTE**);
    HRESULT(WINAPI* ReleaseBuffer)
    (IAudioRenderClient*, UINT, DWORD);
} EIGHT_SVX_IAudioRenderClientVtbl;
struct EIGHT_SVX_IAudioRenderClient
{
    EIGHT_SVX_IAudioRenderClientVtbl* lpVtbl;
};

typedef struct
{
    void* QueryInterface;
    void* AddRef;
    ULONG(WINAPI* Release)
    (void*);
    HRESULT(WINAPI* GetCount)
    (IPropertyStore*, DWORD*);
    HRESULT(WINAPI* GetAt)
    (IPropertyStore*, DWORD, EIGHT_SVX_PROPERTYKEY*);
    HRESULT(WINAPI* GetValue)
    (IPropertyStore*, const EIGHT_SVX_PROPERTYKEY*, PROPVARIANT*);
    void* SetValue;
    void* Commit;
} EIGHT_SVX_IPropertyStoreVtbl;
struct EIGHT_SVX_IPropertyStore
{
    EIGHT_SVX_IPropertyStoreVtbl* lpVtbl;
};

/* COBJMACROS-style call wrappers (mirror the SDK's generated macros). */
#define IMMDeviceEnumerator_EnumAudioEndpoints(p, a, b, c) (p)->lpVtbl->EnumAudioEndpoints(p, a, b, c)
#define IMMDeviceEnumerator_GetDefaultAudioEndpoint(p, a, b, c) (p)->lpVtbl->GetDefaultAudioEndpoint(p, a, b, c)
#define IMMDeviceEnumerator_Release(p) (p)->lpVtbl->Release(p)
#define IMMDeviceCollection_GetCount(p, a) (p)->lpVtbl->GetCount(p, a)
#define IMMDeviceCollection_Item(p, a, b) (p)->lpVtbl->Item(p, a, b)
#define IMMDeviceCollection_Release(p) (p)->lpVtbl->Release(p)
#define IMMDevice_Activate(p, a, b, c, d) (p)->lpVtbl->Activate(p, a, b, c, d)
#define IMMDevice_OpenPropertyStore(p, a, b) (p)->lpVtbl->OpenPropertyStore(p, a, b)
#define IMMDevice_Release(p) (p)->lpVtbl->Release(p)
#define IAudioClient_Initialize(p, a, b, c, d, e, f) (p)->lpVtbl->Initialize(p, a, b, c, d, e, f)
#define IAudioClient_GetBufferSize(p, a) (p)->lpVtbl->GetBufferSize(p, a)
#define IAudioClient_GetCurrentPadding(p, a) (p)->lpVtbl->GetCurrentPadding(p, a)
#define IAudioClient_GetMixFormat(p, a) (p)->lpVtbl->GetMixFormat(p, a)
#define IAudioClient_GetService(p, a, b) (p)->lpVtbl->GetService(p, a, b)
#define IAudioClient_Start(p) (p)->lpVtbl->Start(p)
#define IAudioClient_Stop(p) (p)->lpVtbl->Stop(p)
#define IAudioClient_Release(p) (p)->lpVtbl->Release(p)
#define IAudioRenderClient_GetBuffer(p, a, b) (p)->lpVtbl->GetBuffer(p, a, b)
#define IAudioRenderClient_ReleaseBuffer(p, a, b) (p)->lpVtbl->ReleaseBuffer(p, a, b)
#define IAudioRenderClient_Release(p) (p)->lpVtbl->Release(p)
#define IPropertyStore_GetValue(p, a, b) (p)->lpVtbl->GetValue(p, a, b)
#define IPropertyStore_Release(p) (p)->lpVtbl->Release(p)

#endif /* __TINYC__ */

#endif  // EIGHT_SVX_WASAPI_MIN_H
