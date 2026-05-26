/*++
Module Name:
    Driver.c  (Variant 3 - Graphics / video card)
Abstract:
    Single-file KMDF skeleton for a graphics adapter driver.
    Exposes a simulated framebuffer + mode setting via IOCTL.

    NOTE: real Windows display drivers use WDDM/DXGK. This sample is a
    plain KMDF demo intended for educational use.
--*/

#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>

// {7E1E0001-0002-0003-0004-000000000003}
DEFINE_GUID(GUID_DEVINTERFACE_VIDEO,
    0x7e1e0001, 0x0002, 0x0003, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03);

#define IOCTL_VIDEO_GET_MODE  CTL_CODE(FILE_DEVICE_VIDEO, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VIDEO_SET_MODE  CTL_CODE(FILE_DEVICE_VIDEO, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VIDEO_GET_INFO  CTL_CODE(FILE_DEVICE_VIDEO, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VIDEO_CLEAR     CTL_CODE(FILE_DEVICE_VIDEO, 0x803, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _VIDEO_MODE {
    ULONG Width;
    ULONG Height;
    ULONG BitsPerPixel;
    ULONG RefreshHz;
} VIDEO_MODE, *PVIDEO_MODE;

typedef struct _VIDEO_INFO {
    CHAR    AdapterName[64];
    ULONG   VideoMemoryMB;
    ULONG   CoreClockMHz;
    ULONG   MemClockMHz;
} VIDEO_INFO, *PVIDEO_INFO;

#define FB_SIZE  (1920 * 1080 * 4)   // simulated framebuffer in non-paged pool

typedef struct _DEVICE_CONTEXT {
    VIDEO_MODE  Mode;
    VIDEO_INFO  Info;
    PUCHAR      Framebuffer;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetDeviceContext)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
EVT_WDF_DEVICE_CONTEXT_CLEANUP EvtDeviceCleanup;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL EvtIoDeviceControl;

NTSTATUS
DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath,
                           WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}

VOID
EvtDeviceCleanup(_In_ WDFOBJECT Object)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext((WDFDEVICE)Object);
    if (ctx->Framebuffer) {
        ExFreePoolWithTag(ctx->Framebuffer, 'VidF');
        ctx->Framebuffer = NULL;
    }
}

NTSTATUS
EvtDeviceAdd(_In_ WDFDRIVER Driver, _Inout_ PWDFDEVICE_INIT DeviceInit)
{
    NTSTATUS              status;
    WDFDEVICE             device;
    WDF_OBJECT_ATTRIBUTES devAttr;
    WDFQUEUE              queue;
    WDF_IO_QUEUE_CONFIG   queueConfig;
    PDEVICE_CONTEXT       ctx;

    UNREFERENCED_PARAMETER(Driver);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&devAttr, DEVICE_CONTEXT);
    devAttr.EvtCleanupCallback = EvtDeviceCleanup;

    status = WdfDeviceCreate(&DeviceInit, &devAttr, &device);
    if (!NT_SUCCESS(status)) return status;

    ctx = GetDeviceContext(device);
    RtlZeroMemory(ctx, sizeof(*ctx));
    ctx->Mode.Width = 1920; ctx->Mode.Height = 1080;
    ctx->Mode.BitsPerPixel = 32; ctx->Mode.RefreshHz = 60;
    RtlCopyMemory(ctx->Info.AdapterName, "Generic KMDF Video Adapter", 27);
    ctx->Info.VideoMemoryMB = 256;
    ctx->Info.CoreClockMHz  = 1200;
    ctx->Info.MemClockMHz   = 6000;

    ctx->Framebuffer = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, FB_SIZE, 'VidF');
    if (!ctx->Framebuffer) return STATUS_INSUFFICIENT_RESOURCES;

    status = WdfDeviceCreateDeviceInterface(device, &GUID_DEVINTERFACE_VIDEO, NULL);
    if (!NT_SUCCESS(status)) return status;

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queueConfig, WdfIoQueueDispatchSequential);
    queueConfig.EvtIoDeviceControl = EvtIoDeviceControl;
    return WdfIoQueueCreate(device, &queueConfig, WDF_NO_OBJECT_ATTRIBUTES, &queue);
}

VOID
EvtIoDeviceControl(_In_ WDFQUEUE Queue, _In_ WDFREQUEST Request,
                   _In_ size_t OutLen, _In_ size_t InLen, _In_ ULONG Code)
{
    PDEVICE_CONTEXT ctx = GetDeviceContext(WdfIoQueueGetDevice(Queue));
    NTSTATUS  status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR info   = 0;
    PVOID     buf;

    UNREFERENCED_PARAMETER(InLen);

    switch (Code) {
    case IOCTL_VIDEO_GET_MODE:
        if (OutLen >= sizeof(VIDEO_MODE) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(VIDEO_MODE), &buf, NULL))) {
            RtlCopyMemory(buf, &ctx->Mode, sizeof(VIDEO_MODE));
            status = STATUS_SUCCESS; info = sizeof(VIDEO_MODE);
        }
        break;
    case IOCTL_VIDEO_SET_MODE:
        if (NT_SUCCESS(WdfRequestRetrieveInputBuffer(Request, sizeof(VIDEO_MODE), &buf, NULL))) {
            VIDEO_MODE m = *(PVIDEO_MODE)buf;
            if (m.Width && m.Height && m.BitsPerPixel && m.RefreshHz) {
                ctx->Mode = m;
                status = STATUS_SUCCESS;
            } else status = STATUS_INVALID_PARAMETER;
        }
        break;
    case IOCTL_VIDEO_GET_INFO:
        if (OutLen >= sizeof(VIDEO_INFO) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(VIDEO_INFO), &buf, NULL))) {
            RtlCopyMemory(buf, &ctx->Info, sizeof(VIDEO_INFO));
            status = STATUS_SUCCESS; info = sizeof(VIDEO_INFO);
        }
        break;
    case IOCTL_VIDEO_CLEAR:
        if (ctx->Framebuffer) {
            RtlZeroMemory(ctx->Framebuffer, FB_SIZE);
            status = STATUS_SUCCESS;
        }
        break;
    }
    WdfRequestCompleteWithInformation(Request, status, info);
}
