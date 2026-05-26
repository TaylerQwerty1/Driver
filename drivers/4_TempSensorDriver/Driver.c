/*++
Module Name:
    Driver.c  (Variant 4 - Temperature sensor)
Abstract:
    Single-file KMDF skeleton for a temperature sensor driver.
    Exposes current temperature, min/max history and alarm threshold via IOCTL.
--*/

#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>

// {7E1E0001-0002-0003-0004-000000000004}
DEFINE_GUID(GUID_DEVINTERFACE_TEMPSENSOR,
    0x7e1e0001, 0x0002, 0x0003, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04);

#define IOCTL_TEMP_READ       CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_TEMP_GET_RANGE  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_TEMP_RESET      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x802, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_TEMP_SET_ALARM  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x803, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_TEMP_GET_ALARM  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x804, METHOD_BUFFERED, FILE_READ_ACCESS)

// All temperatures are millidegrees Celsius (e.g. 25500 = 25.5 C).
typedef struct _TEMP_RANGE {
    LONG MinMilliC;
    LONG MaxMilliC;
} TEMP_RANGE, *PTEMP_RANGE;

typedef struct _DEVICE_CONTEXT {
    LONG    CurrentMilliC;
    LONG    MinSeen;
    LONG    MaxSeen;
    LONG    AlarmThresholdMilliC;
    BOOLEAN AlarmActive;
    ULONG   Seed;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetDeviceContext)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL EvtIoDeviceControl;

static LONG SimulateReading(_Inout_ PDEVICE_CONTEXT ctx)
{
    // Simple LCG to avoid floating point; jitter +/- 2.0 C around 25.0 C.
    ctx->Seed = ctx->Seed * 1664525u + 1013904223u;
    LONG jitter = (LONG)((ctx->Seed >> 16) % 4001) - 2000; // -2000..+2000 mC
    ctx->CurrentMilliC = 25000 + jitter;
    if (ctx->CurrentMilliC < ctx->MinSeen) ctx->MinSeen = ctx->CurrentMilliC;
    if (ctx->CurrentMilliC > ctx->MaxSeen) ctx->MaxSeen = ctx->CurrentMilliC;
    ctx->AlarmActive = (ctx->CurrentMilliC >= ctx->AlarmThresholdMilliC);
    return ctx->CurrentMilliC;
}

NTSTATUS
DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath,
                           WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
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
    LARGE_INTEGER         t;

    UNREFERENCED_PARAMETER(Driver);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&devAttr, DEVICE_CONTEXT);

    status = WdfDeviceCreate(&DeviceInit, &devAttr, &device);
    if (!NT_SUCCESS(status)) return status;

    ctx = GetDeviceContext(device);
    RtlZeroMemory(ctx, sizeof(*ctx));
    KeQuerySystemTime(&t);
    ctx->Seed                 = (ULONG)t.LowPart;
    ctx->MinSeen              = MAXLONG;
    ctx->MaxSeen              = MINLONG;
    ctx->AlarmThresholdMilliC = 80000; // 80.0 C

    status = WdfDeviceCreateDeviceInterface(device, &GUID_DEVINTERFACE_TEMPSENSOR, NULL);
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
    case IOCTL_TEMP_READ:
        if (OutLen >= sizeof(LONG) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(LONG), &buf, NULL))) {
            *(LONG*)buf = SimulateReading(ctx);
            status = STATUS_SUCCESS; info = sizeof(LONG);
        }
        break;
    case IOCTL_TEMP_GET_RANGE:
        if (OutLen >= sizeof(TEMP_RANGE) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(TEMP_RANGE), &buf, NULL))) {
            TEMP_RANGE r = { ctx->MinSeen, ctx->MaxSeen };
            RtlCopyMemory(buf, &r, sizeof(TEMP_RANGE));
            status = STATUS_SUCCESS; info = sizeof(TEMP_RANGE);
        }
        break;
    case IOCTL_TEMP_RESET:
        ctx->MinSeen = MAXLONG; ctx->MaxSeen = MINLONG;
        status = STATUS_SUCCESS;
        break;
    case IOCTL_TEMP_SET_ALARM:
        if (NT_SUCCESS(WdfRequestRetrieveInputBuffer(Request, sizeof(LONG), &buf, NULL))) {
            ctx->AlarmThresholdMilliC = *(LONG*)buf;
            status = STATUS_SUCCESS;
        }
        break;
    case IOCTL_TEMP_GET_ALARM:
        if (OutLen >= sizeof(BOOLEAN) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(BOOLEAN), &buf, NULL))) {
            *(BOOLEAN*)buf = ctx->AlarmActive;
            status = STATUS_SUCCESS; info = sizeof(BOOLEAN);
        }
        break;
    }
    WdfRequestCompleteWithInformation(Request, status, info);
}
