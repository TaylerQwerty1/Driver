/*++
Module Name:
    Driver.c  (Variant 2 - Ethernet network adapter)
Abstract:
    Single-file KMDF skeleton for an Ethernet network adapter driver.
    Demonstrates: device creation, send/receive queues, link state, MAC.

    NOTE: a production Ethernet driver in Windows is an NDIS miniport.
    This sample uses plain KMDF for educational simplicity and exposes
    Send/Receive via Write/Read + IOCTL.
--*/

#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>

// {7E1E0001-0002-0003-0004-000000000002}
DEFINE_GUID(GUID_DEVINTERFACE_ETHERNET,
    0x7e1e0001, 0x0002, 0x0003, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02);

#define IOCTL_ETH_GET_MAC      CTL_CODE(FILE_DEVICE_NETWORK, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_ETH_GET_LINK     CTL_CODE(FILE_DEVICE_NETWORK, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_ETH_SET_PROMISC  CTL_CODE(FILE_DEVICE_NETWORK, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_ETH_GET_STATS    CTL_CODE(FILE_DEVICE_NETWORK, 0x803, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _ETH_STATS {
    ULONG64 TxPackets;
    ULONG64 RxPackets;
    ULONG64 TxBytes;
    ULONG64 RxBytes;
    ULONG64 TxErrors;
    ULONG64 RxErrors;
} ETH_STATS, *PETH_STATS;

typedef struct _DEVICE_CONTEXT {
    UCHAR     MacAddress[6];
    BOOLEAN   LinkUp;
    BOOLEAN   Promiscuous;
    ULONG     LinkSpeedMbps;
    ETH_STATS Stats;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetDeviceContext)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
EVT_WDF_IO_QUEUE_IO_READ           EvtIoRead;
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
    // Simulated MAC: locally administered (02:xx:xx:xx:xx:xx)
    ctx->MacAddress[0] = 0x02; ctx->MacAddress[1] = 0xAB;
    ctx->MacAddress[2] = 0xCD; ctx->MacAddress[3] = 0xEF;
    ctx->MacAddress[4] = 0x00; ctx->MacAddress[5] = 0x01;
    ctx->LinkUp        = TRUE;
    ctx->LinkSpeedMbps = 1000; // 1 Gbps

    status = WdfDeviceCreateDeviceInterface(device, &GUID_DEVINTERFACE_ETHERNET, NULL);
    if (!NT_SUCCESS(status)) return status;

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queueConfig, WdfIoQueueDispatchParallel);
    queueConfig.EvtIoRead          = EvtIoRead;
    queueConfig.EvtIoWrite         = EvtIoWrite;
    queueConfig.EvtIoDeviceControl = EvtIoDeviceControl;

    return WdfIoQueueCreate(device, &queueConfig, WDF_NO_OBJECT_ATTRIBUTES, &queue);
}

VOID
EvtIoRead(_In_ WDFQUEUE Queue, _In_ WDFREQUEST Request, _In_ size_t Length)
{
    // Simulated receive: zero-fill buffer (a real driver would copy from RX ring).
    PDEVICE_CONTEXT ctx = GetDeviceContext(WdfIoQueueGetDevice(Queue));
    PVOID    buf;
    size_t   actual;
    NTSTATUS status = WdfRequestRetrieveOutputBuffer(Request, 1, &buf, &actual);
    if (!NT_SUCCESS(status)) { WdfRequestComplete(Request, status); return; }

    RtlZeroMemory(buf, actual);
    ctx->Stats.RxPackets++;
    ctx->Stats.RxBytes += actual;
    WdfRequestCompleteWithInformation(Request, STATUS_SUCCESS, actual);
    UNREFERENCED_PARAMETER(Length);
}

VOID
EvtIoWrite(_In_ WDFQUEUE Queue, _In_ WDFREQUEST Request, _In_ size_t Length)
{
    // Simulated transmit: accept buffer (a real driver would copy to TX ring).
    PDEVICE_CONTEXT ctx = GetDeviceContext(WdfIoQueueGetDevice(Queue));
    PVOID buf; size_t actual;
    NTSTATUS status = WdfRequestRetrieveInputBuffer(Request, 14, &buf, &actual);
    if (!NT_SUCCESS(status)) { WdfRequestComplete(Request, status); return; }

    ctx->Stats.TxPackets++;
    ctx->Stats.TxBytes += actual;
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
    case IOCTL_ETH_GET_MAC:
        if (OutLen >= 6 && NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, 6, &buf, NULL))) {
            RtlCopyMemory(buf, ctx->MacAddress, 6);
            status = STATUS_SUCCESS; info = 6;
        }
        break;
    case IOCTL_ETH_GET_LINK:
        if (OutLen >= sizeof(ULONG) && NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(ULONG), &buf, NULL))) {
            *(ULONG*)buf = ctx->LinkUp ? ctx->LinkSpeedMbps : 0;
            status = STATUS_SUCCESS; info = sizeof(ULONG);
        }
        break;
    case IOCTL_ETH_SET_PROMISC:
        if (NT_SUCCESS(WdfRequestRetrieveInputBuffer(Request, sizeof(BOOLEAN), &buf, NULL))) {
            ctx->Promiscuous = *(BOOLEAN*)buf;
            status = STATUS_SUCCESS;
        }
        break;
    case IOCTL_ETH_GET_STATS:
        if (OutLen >= sizeof(ETH_STATS) && NT_SUCCESS(WdfRequestRetrieveOutputBuffer(Request, sizeof(ETH_STATS), &buf, NULL))) {
            RtlCopyMemory(buf, &ctx->Stats, sizeof(ETH_STATS));
            status = STATUS_SUCCESS; info = sizeof(ETH_STATS);
        }
        break;
    }
    WdfRequestCompleteWithInformation(Request, status, info);
}
