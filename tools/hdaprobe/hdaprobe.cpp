/*****************************************************************************
 * hdaprobe.cpp - User-mode HD Audio codec probe utility for WDMHDA
 *****************************************************************************
 * Communicates with HDA.sys via IOCTL_AZALIABUS_SENDVERBS.
 * Build with Visual C++ 6.0 (console app, link setupapi.lib):
 *   cl /W3 hdaprobe.cpp /I..\..\src setupapi.lib
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <objbase.h>
#include <initguid.h>
#include <setupapi.h>
#include <stdio.h>
#include <stdlib.h>

#pragma comment(lib, "setupapi.lib")

#include "..\..\src\ioctls.h"

static HANDLE OpenWdmHdaDevice(DWORD index)
{
    HDEVINFO devInfo = SetupDiGetClassDevs(
        (LPGUID)&GUID_DEVINTERFACE_WDMHDA,
        NULL,
        NULL,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);

    if (devInfo == INVALID_HANDLE_VALUE) {
        printf("SetupDiGetClassDevs failed (err=%lu)\n", GetLastError());
        return INVALID_HANDLE_VALUE;
    }

    SP_DEVICE_INTERFACE_DATA ifData;
    ZeroMemory(&ifData, sizeof(ifData));
    ifData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

    if (!SetupDiEnumDeviceInterfaces(
            devInfo,
            NULL,
            (LPGUID)&GUID_DEVINTERFACE_WDMHDA,
            index,
            &ifData)) {
        printf("SetupDiEnumDeviceInterfaces(%lu) failed (err=%lu)\n", index, GetLastError());
        SetupDiDestroyDeviceInfoList(devInfo);
        return INVALID_HANDLE_VALUE;
    }

    DWORD requiredSize = 0;
    SetupDiGetDeviceInterfaceDetail(devInfo, &ifData, NULL, 0, &requiredSize, NULL);
    if (requiredSize == 0) {
        printf("SetupDiGetDeviceInterfaceDetail(size) failed (err=%lu, requiredSize=0)\n", GetLastError());
        SetupDiDestroyDeviceInfoList(devInfo);
        return INVALID_HANDLE_VALUE;
    }

    PSP_DEVICE_INTERFACE_DETAIL_DATA detail =
        (PSP_DEVICE_INTERFACE_DETAIL_DATA)malloc(requiredSize);
    if (!detail) {
        printf("malloc(%lu) failed\n", requiredSize);
        SetupDiDestroyDeviceInfoList(devInfo);
        return INVALID_HANDLE_VALUE;
    }
    ZeroMemory(detail, requiredSize);
    detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);

    HANDLE hDevice = INVALID_HANDLE_VALUE;
    if (SetupDiGetDeviceInterfaceDetail(
            devInfo, &ifData, detail, requiredSize, NULL, NULL)) {
        printf("Opening device: %s\n", detail->DevicePath);
        hDevice = CreateFile(
            detail->DevicePath,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_EXISTING,
            0,
            NULL);
        if (hDevice == INVALID_HANDLE_VALUE) {
            printf("CreateFile failed (err=%lu)\n", GetLastError());
        }
    } else {
        printf("SetupDiGetDeviceInterfaceDetail(data) failed (err=%lu)\n", GetLastError());
    }

    free(detail);
    SetupDiDestroyDeviceInfoList(devInfo);
    return hDevice;
}

static BOOL SendVerbs(HANDLE hDevice, const ULONG* verbs, ULONG* responses, ULONG count)
{
    if (count == 0 || count > WDMHDA_MAX_USER_VERBS) {
        return FALSE;
    }

    DWORD inSize  = (DWORD)(FIELD_OFFSET(UserModeCodecCommandPacket, Command) + count * sizeof(AzCorbEntry));
    DWORD outSize = (DWORD)(FIELD_OFFSET(UserModeCodecResponsePacket, Response) + count * sizeof(AzRirbEntry));

    UserModeCodecCommandPacket* inPkt = (UserModeCodecCommandPacket*)malloc(inSize);
    UserModeCodecResponsePacket* outPkt = (UserModeCodecResponsePacket*)malloc(outSize);
    if (!inPkt || !outPkt) {
        if (inPkt) free(inPkt);
        if (outPkt) free(outPkt);
        return FALSE;
    }

    inPkt->NumCommands = count;
    ULONG i;
    for (i = 0; i < count; i++) {
        inPkt->Command[i] = AzCorbEntry(verbs[i]);
    }

    DWORD bytesReturned = 0;
    BOOL ok = DeviceIoControl(
        hDevice,
        IOCTL_AZALIABUS_SENDVERBS,
        inPkt,
        inSize,
        outPkt,
        outSize,
        &bytesReturned,
        NULL);

    if (ok && outPkt->NumResponses == count) {
        for (i = 0; i < count; i++) {
            responses[i] = outPkt->Response[i].Response;
        }
    } else {
        ok = FALSE;
    }

    free(inPkt);
    free(outPkt);
    return ok;
}

static BOOL SendOneVerb(HANDLE hDevice, ULONG rawVerb, ULONG* response)
{
    return SendVerbs(hDevice, &rawVerb, response, 1);
}

static ULONG MakeVerb(ULONG codec, ULONG nid, ULONG verb, ULONG payload)
{
    return ((codec & 0x0F) << 28) | ((nid & 0x7F) << 20) | ((verb & 0xFFF) << 8) | (payload & 0xFF);
}

static const char* WidgetTypeName(ULONG type)
{
    switch (type & 0x0F) {
        case 0x0: return "Audio Output";
        case 0x1: return "Audio Input";
        case 0x2: return "Audio Mixer";
        case 0x3: return "Audio Selector";
        case 0x4: return "Pin Complex";
        case 0x5: return "Power Widget";
        case 0x6: return "Volume Knob";
        case 0x7: return "Beep Generator";
        case 0xF: return "Vendor Defined";
        default:  return "Reserved";
    }
}

static void DumpCodec(HANDLE hDevice, ULONG codec)
{
    ULONG vendorId = 0, revId = 0, subNodes = 0;
    if (!SendOneVerb(hDevice, MakeVerb(codec, 0, 0xF00, 0x00), &vendorId)) {
        printf("Failed to send verb to codec %lu\n", codec);
        return;
    }
    if (vendorId == 0 || vendorId == 0xFFFFFFFF) {
        return;
    }

    SendOneVerb(hDevice, MakeVerb(codec, 0, 0xF00, 0x02), &revId);
    SendOneVerb(hDevice, MakeVerb(codec, 0, 0xF00, 0x04), &subNodes);

    ULONG fgStart = (subNodes >> 16) & 0xFF;
    ULONG fgCount = subNodes & 0xFF;
    printf("Codec %lu: Vendor=0x%08lX Rev=0x%08lX FGs=%lu (start 0x%02lX)\n",
           codec, vendorId, revId, fgCount, fgStart);

    ULONG fg;
    for (fg = fgStart; fg < fgStart + fgCount; fg++) {
        ULONG fgType = 0, subId = 0, nodes = 0;
        SendOneVerb(hDevice, MakeVerb(codec, fg, 0xF00, 0x05), &fgType);
        if ((fgType & 0x7F) != 0x01) {
            continue; // Not an Audio Function Group
        }
        SendOneVerb(hDevice, MakeVerb(codec, fg, 0xF20, 0x00), &subId);
        SendOneVerb(hDevice, MakeVerb(codec, fg, 0xF00, 0x04), &nodes);
        ULONG startNid = (nodes >> 16) & 0xFF;
        ULONG numNids  = nodes & 0xFF;

        printf("  AFG 0x%02lX: Subsys=0x%08lX Nodes=%lu (0x%02lX..0x%02lX)\n",
               fg, subId, numNids, startNid, startNid + numNids - 1);

        ULONG nid;
        for (nid = startNid; nid < startNid + numNids; nid++) {
            ULONG wcap = 0;
            SendOneVerb(hDevice, MakeVerb(codec, nid, 0xF00, 0x09), &wcap);
            ULONG wtype = (wcap >> 20) & 0x0F;
            printf("    NID 0x%02lX: %-15s WCAP=0x%08lX", nid, WidgetTypeName(wtype), wcap);

            if (wtype == 0x04) {
                ULONG pinCap = 0, pinCfg = 0, pinCtl = 0;
                SendOneVerb(hDevice, MakeVerb(codec, nid, 0xF00, 0x0C), &pinCap);
                SendOneVerb(hDevice, MakeVerb(codec, nid, 0xF1C, 0x00), &pinCfg);
                SendOneVerb(hDevice, MakeVerb(codec, nid, 0xF07, 0x00), &pinCtl);
                printf("\n		PinCap=0x%08lX DefCfg=0x%08lX PinCtl=0x%02lX", pinCap, pinCfg, pinCtl & 0xFF);
            }
            printf("\n");
        }
    }
}

static void PrintUsage(void)
{
    printf("WDMHDA Codec Probe Utility\n");
    printf("Usage:\n");
    printf("  hdaprobe dump [codec]           Dump AFG & widgets (all codecs if omitted)\n");
    printf("  hdaprobe verb <hex> [hex ...]   Send raw 32-bit HDA verb(s)\n");
}

int main(int argc, char* argv[])
{
    if (argc < 2) {
        PrintUsage();
        return 1;
    }

    HANDLE hDevice = OpenWdmHdaDevice(0);
    if (hDevice == INVALID_HANDLE_VALUE) {
        printf("Error: Could not open WDMHDA device interface (err=%lu).\n", GetLastError());
        return 1;
    }

    if (_stricmp(argv[1], "dump") == 0) {
        if (argc >= 3) {
            ULONG codec = strtoul(argv[2], NULL, 0);
            DumpCodec(hDevice, codec);
        } else {
            ULONG c;
            for (c = 0; c < 16; c++) {
                DumpCodec(hDevice, c);
            }
        }
    } else if (_stricmp(argv[1], "verb") == 0) {
        if (argc < 3) {
            PrintUsage();
            CloseHandle(hDevice);
            return 1;
        }
        ULONG count = (ULONG)(argc - 2);
        if (count > WDMHDA_MAX_USER_VERBS) {
            count = WDMHDA_MAX_USER_VERBS;
        }
        ULONG verbs[WDMHDA_MAX_USER_VERBS];
        ULONG resps[WDMHDA_MAX_USER_VERBS];
        ULONG i;
        for (i = 0; i < count; i++) {
            verbs[i] = strtoul(argv[i + 2], NULL, 16);
        }
        if (!SendVerbs(hDevice, verbs, resps, count)) {
            printf("Error: DeviceIoControl failed (err=%lu).\n", GetLastError());
            CloseHandle(hDevice);
            return 1;
        }
        for (i = 0; i < count; i++) {
            printf("0x%08lX -> 0x%08lX\n", verbs[i], resps[i]);
        }
    } else {
        PrintUsage();
        CloseHandle(hDevice);
        return 1;
    }

    CloseHandle(hDevice);
    return 0;
}
