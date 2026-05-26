/*++
Module Name:
    Driver.c  (Variant 5 - Printer)
Abstract:
    Single-file KMDF skeleton for a printer driver.
    Accepts a print job via Write requests, tracks job state, exposes
    status / cancel via IOCTL.

    NOTE: real Windows printer drivers use the printer subsystem (v3/v4)
    in user mode. This sample is a KMDF demo for learning purposes.
--*/

#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>

// {7E1E0001-0002-0003-0004-000000000005}
DEFINE_GUID(GUID_DEVINTERFACE_PRINTER,
    0x7e1e0001, 0x0002, 0x0003, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05);

#define IOCTL_PRN_GET_STATUS  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x900, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_PRN_CANCEL_JOB  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x901, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_PRN_GET_INFO    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x902, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_PRN_RESET       CTL_CODE(FILE_DEVICE_UNKNOWN, 0x903, METHOD_BUFFERED, FILE_WRITE_ACCESS)

typedef enum _PRN_STATE {
    PrnIdle    = 0,
    PrnPrinting= 1,
    PrnPaused  = 2,
    PrnError   = 3
} PRN_STATE;

typedef struct _PRN_STATUS {
    ULONG     State;        // PRN_STATE
    ULONG     CurrentJobId;
    ULONG64   BytesQueued;
    ULONG64   BytesPrinted;
    ULONG     JobsCompleted;
    ULONG     JobsCancelled;
} PRN_STATUS, *PPRN_STATUS;

typedef struct _PRN_INFO {
    CHAR  Model[64];
    ULONG DpiX;
    ULONG DpiY;
    ULONG PagesPerMinute;
    BOOLEAN Color;
} PRN_INFO, *PPRN_INFO;

typedef struct _DEVICE_CONTEXT {
    PRN_STATUS Status;
    PRN_INFO   Info;
    ULONG      NextJobId;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetDeviceContext)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
EVT_WDF_IO_QUEUE_IO_WRITE          EvtIoWrite;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL EvtIoDeviceControl;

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

    UNREFERENCED_PARAMETER(Driver);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&devAttr, DEVICE_CONTEXT);

    status = WdfDeviceCreate(&DeviceInit, &devAttr, &device);
    if (!NT_SUCCESS(status)) return status;

    ctx = GetDeviceContext(device);
    RtlZeroMemory(ctx, sizeof(*ctx));
    ctx->Status.State = PrnIdle;
    ctx->NextJobId    = 1;
    RtlCopyMemory(ctx->Info.Model, "Generic KMDF Printer 1.0", 25);
    ctx->Info.DpiX = 600; ctx->Info.DpiY = 600;
    ctx->Info.PagesPerMinute = 24;
    ctx->Info.Color = TRUE;

    status = WdfDeviceCreateDeviceInterface(device, &GUID_DEVINTERFACE_PRINTER, NULL);
    if (!NT_SUCCESS(status)) return status;

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queueConfig, WdfIoQueueDispatchSequential);
    queueConfig.EvtIoWrite         = EvtIoWrite;
    queueConfig.EvtIoDeviceControl = EvtIoDeviceControl;
    return WdfIoQueueCreate(device, &queueConfig, WDF_NO_OBJECT_ATTRIBUTES, &queue);
}

VOID
EvtIoWrite(_In_ WDFQUEUE Queue, _In_ WDFREQUEST Request, _In_ size_t Length)
{
    // Simulated print: accept user buffer as if streaming to printer.
    PDEVICE_CONTEXT ctx = GetDeviceContext(WdfIoQueueGetDevice(Queue));
    PVOID buf; size_t actual;
    NTSTATUS status = WdfRequestRetrieveInputBuffer(Request, 1, &buf, &actual);
    if (!NT_SUCCESS(status)) { WdfRequestComplete(Request, status); return; }

    if (ctx->Status.State == PrnIdle) {
        ctx->Status.CurrentJobId = ctx->NextJobId++;
        ctx->Status.State        = PrnPrinting;
    }
    ctx->Status.BytesQueued  += actual;
    ctx->Status.BytesPrinted += actual;   // simulated immediate completion

    // Treat each write as the end of a small job for simplicity.
    ctx->Status.JobsCompleted++;
    ctx->Status.State = PrnIdle;

    WdfRequestCompleteWithInformation(Request, STATUS_SUCCESS, actual);
    UNREFERENCED_PARAMETER(Length);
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
    case IOCTL_PRN_GET_STATUS:
        if (OutLen >= sizeof(PRN_STATUS) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(PRN_STATUS), &buf, NULL))) {
            RtlCopyMemory(buf, &ctx->Status, sizeof(PRN_STATUS));
            status = STATUS_SUCCESS; info = sizeof(PRN_STATUS);
        }
        break;
    case IOCTL_PRN_CANCEL_JOB:
        if (ctx->Status.State == PrnPrinting) {
            ctx->Status.State = PrnIdle;
            ctx->Status.JobsCancelled++;
        }
        status = STATUS_SUCCESS;
        break;
    case IOCTL_PRN_GET_INFO:
        if (OutLen >= sizeof(PRN_INFO) &&
            NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(PRN_INFO), &buf, NULL))) {
            RtlCopyMemory(buf, &ctx->Info, sizeof(PRN_INFO));
            status = STATUS_SUCCESS; info = sizeof(PRN_INFO);
        }
        break;
    case IOCTL_PRN_RESET:
        RtlZeroMemory(&ctx->Status, sizeof(PRN_STATUS));
        ctx->Status.State = PrnIdle;
        ctx->NextJobId = 1;
        status = STATUS_SUCCESS;
        break;
    }
    WdfRequestCompleteWithInformation(Request, status, info);
}
