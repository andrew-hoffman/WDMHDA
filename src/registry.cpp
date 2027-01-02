/*****************************************************************************
 * registry.cpp - Registry reading & writing.
 *****************************************************************************
 * Copyright (c) 2025 Drew Hoffman
 * Released under MIT License
 * Code from Microsoft's driver samples used under MIT license. 
 */

#include "registry.h"
#include <wchar.h>

#define ARRAY_COUNT(x) (sizeof(x) / sizeof((x)[0]))


#pragma code_seg("PAGE") //all registry code must be called at PASSIVE_LEVEL

/*****************************************************************************
 * Registry helpers
 *
 * Keep PortCls key creation, subkey creation, and DWORD access in one place
 * so future registry users share the same lifetime and error handling.
 *****************************************************************************/
NTSTATUS
Registry::OpenDeviceKey(
	OUT PREGISTRYKEY* RegistryKey,
	IN PDEVICE_OBJECT m_pDeviceObject, 
	IN BOOLEAN DeviceKey, 
	//true= device key false= driver key
	IN ACCESS_MASK DesiredAccess
)
{
	PAGED_CODE();

	if (RegistryKey == NULL) {
		return STATUS_INVALID_PARAMETER;
	}

	*RegistryKey = NULL;
	return PcNewRegistryKey(RegistryKey,
		NULL,
		DeviceKey ? DeviceRegistryKey : DriverRegistryKey,
		DesiredAccess,
		m_pDeviceObject,
		NULL,
		NULL,
		0,
		NULL);
}

NTSTATUS
Registry::OpenSubKey(
	IN PREGISTRYKEY ParentKey,
	IN PCWSTR Name,
	IN ACCESS_MASK DesiredAccess,
	OUT PREGISTRYKEY* RegistryKey,
	OUT PULONG Disposition OPTIONAL
)
{
	PAGED_CODE();

	UNICODE_STRING KeyName;
	ULONG LocalDisposition;

	if (ParentKey == NULL || Name == NULL || RegistryKey == NULL) {
		return STATUS_INVALID_PARAMETER;
	}

	*RegistryKey = NULL;
	RtlInitUnicodeString(&KeyName, Name);
	return ParentKey->NewSubKey(RegistryKey,
		NULL,
		DesiredAccess,
		&KeyName,
		REG_OPTION_NON_VOLATILE,
		Disposition ? Disposition : &LocalDisposition);
}

HDA_SETTINGS Registry::ReadSettings (IN PDEVICE_OBJECT Fdo){

	PAGED_CODE();
	HDA_SETTINGS settings;

	// Helper lambda or local logic to read individual values using 'Fdo'
    settings.skipControllerReset = ReadBoolean(Fdo, L"SkipControllerReset", FALSE);
    settings.skipCodecReset      = ReadBoolean(Fdo, L"SkipCodecReset",      FALSE);
    settings.skipCodecParser     = ReadBoolean(Fdo, L"SkipCodecParser",     FALSE);
    settings.useAltOut           = ReadBoolean(Fdo, L"UseAltOut",           FALSE);
    settings.useSPDIF            = ReadBoolean(Fdo, L"UseSPDIF",            TRUE);
    settings.useDisabledPins     = ReadBoolean(Fdo, L"UseDisabledPins",     FALSE);
    settings.useDmaPos           = ReadBoolean(Fdo, L"UseDmaPos",           FALSE);
    settings.forcePioMode        = ReadBoolean(Fdo, L"ForcePioMode",        FALSE);
    settings.allowHighRate       = ReadBoolean(Fdo, L"AllowHighRate",       FALSE);
    settings.allowHighDepth      = ReadBoolean(Fdo, L"AllowHighDepth",      FALSE);
    settings.allowBlindProbe     = ReadBoolean(Fdo, L"AllowBlindProbe",     FALSE);
    settings.pollingMode         = ReadBoolean(Fdo, L"PollingMode",         FALSE);
	settings.isWin2kOrLater		 = DetectOsVersion();

    return settings;
}

NTSTATUS
Registry::ReadValue(
	IN PREGISTRYKEY RegistryKey,
	IN PCWSTR ValueName,
	IN ULONG ValueType,
	OUT PVOID Value,
	IN ULONG ValueLength,
	OUT PULONG ResultLength OPTIONAL
)
{
	PAGED_CODE();

	UNICODE_STRING Name;
	typedef struct _REGISTRY_VALUE_BUFFER {
		KEY_VALUE_PARTIAL_INFORMATION Information;
		ULONG Data;
	} REGISTRY_VALUE_BUFFER;
	REGISTRY_VALUE_BUFFER Buffer;
	ULONG Length;
	NTSTATUS Status;

	if (RegistryKey == NULL || ValueName == NULL || Value == NULL || ValueLength == 0) {
		return STATUS_INVALID_PARAMETER;
	}

	RtlInitUnicodeString(&Name, ValueName);
	Status = RegistryKey->QueryValueKey(&Name,
		KeyValuePartialInformation,
		&Buffer.Information,
		sizeof(Buffer),
		&Length);
	if (!NT_SUCCESS(Status)) {
		return Status;
	}
	if (Buffer.Information.Type != ValueType) {
		return STATUS_OBJECT_TYPE_MISMATCH;
	}
	if (Buffer.Information.DataLength > ValueLength) {
		return STATUS_BUFFER_TOO_SMALL;
	}

	RtlCopyMemory(Value, Buffer.Information.Data, Buffer.Information.DataLength);
	if (ResultLength) *ResultLength = Buffer.Information.DataLength;
	return STATUS_SUCCESS;
}

// Reads any Boolean value from the Registry Settings key.
// If nonexistent, returns DefaultValue
BOOLEAN
Registry::ReadBoolean(
	IN PDEVICE_OBJECT DeviceObject,
    IN  PCWSTR   ValueName,
    IN  BOOLEAN  DefaultValue
	)
{
    PAGED_CODE();

    PREGISTRYKEY   DriverKey   = NULL;
    PREGISTRYKEY   SettingsKey = NULL;
    NTSTATUS       Status;
    BOOLEAN        Result = DefaultValue;
	ULONG Value;

	Status = OpenDeviceKey(&DriverKey, DeviceObject, FALSE, KEY_READ);
	if (!NT_SUCCESS(Status)) goto Exit;

	Status = OpenSubKey(DriverKey, L"Settings", KEY_READ, &SettingsKey, NULL);
	if (!NT_SUCCESS(Status)) goto Exit;

	Status = ReadDword(SettingsKey, ValueName, &Value);
	if (NT_SUCCESS(Status)) Result = Value ? TRUE : FALSE;

Exit:
    if (SettingsKey) SettingsKey->Release();
    if (DriverKey)   DriverKey->Release();

    return Result;
}

NTSTATUS
Registry::ReadDword(
	IN PREGISTRYKEY RegistryKey,
	IN PCWSTR ValueName,
	OUT PULONG Value
)
{
	PAGED_CODE();

	ULONG ResultLength;
	NTSTATUS Status;

	Status = ReadValue(RegistryKey, ValueName, REG_DWORD, Value,
		sizeof(*Value), &ResultLength);
	return (NT_SUCCESS(Status) && ResultLength != sizeof(*Value)) ?
		STATUS_OBJECT_TYPE_MISMATCH : Status;
}

NTSTATUS
Registry::WriteDword(
	IN PREGISTRYKEY RegistryKey,
	IN PCWSTR ValueName,
	IN ULONG Value
)
{
	PAGED_CODE();

	UNICODE_STRING Name;

	if (RegistryKey == NULL || ValueName == NULL) {
		return STATUS_INVALID_PARAMETER;
	}

	RtlInitUnicodeString(&Name, ValueName);
	return RegistryKey->SetValueKey(&Name, REG_DWORD, &Value, sizeof(Value));
}

/*****************************************************************************
 * ReadVerbList()
 *****************************************************************************
 * Helper to read an optional REG_DWORD count and sequential REG_DWORD values
 * "<Prefix>0000", "<Prefix>0001", ... (4-character prefix) from
 * DriverKey\Settings. Each DWORD is a packed 32-bit HDA verb command.
 */
static NTSTATUS
ReadVerbList(
	IN PDEVICE_OBJECT DeviceObject,
	IN PCWSTR CountValueName,
	IN PCWSTR Prefix,
	OUT PULONG Verbs,
	IN ULONG MaxVerbs,
	OUT PULONG VerbCount
)
{
	PAGED_CODE();

	PREGISTRYKEY DriverKey   = NULL;
	PREGISTRYKEY SettingsKey = NULL;
	ULONG RequestedCount = 0;
	ULONG FoundCount = 0;
	ULONG i;
	NTSTATUS Status;

	if (VerbCount == NULL) {
		return STATUS_INVALID_PARAMETER;
	}
	*VerbCount = 0;

	if (DeviceObject == NULL || CountValueName == NULL || Prefix == NULL ||
		Verbs == NULL || MaxVerbs == 0) {
		return STATUS_INVALID_PARAMETER;
	}

	Status = Registry::OpenDeviceKey(&DriverKey, DeviceObject, FALSE, KEY_READ);
	if (!NT_SUCCESS(Status)) goto Exit;

	Status = Registry::OpenSubKey(DriverKey, L"Settings", KEY_READ, &SettingsKey, NULL);
	if (!NT_SUCCESS(Status)) goto Exit;

	Status = Registry::ReadDword(SettingsKey, CountValueName, &RequestedCount);
	if (!NT_SUCCESS(Status)) goto Exit;

	if (RequestedCount == 0) {
		Status = STATUS_SUCCESS;
		goto Exit;
	}

	if (RequestedCount > MaxVerbs) {
		RequestedCount = MaxVerbs;
	}

	for (i = 0; i < RequestedCount; i++) {
		WCHAR NameBuf[9];
		ULONG Verb = 0;
		NTSTATUS ItemStatus;

		NameBuf[0] = Prefix[0];
		NameBuf[1] = Prefix[1];
		NameBuf[2] = Prefix[2];
		NameBuf[3] = Prefix[3];
		NameBuf[4] = (WCHAR)(L'0' + ((i / 1000) % 10));
		NameBuf[5] = (WCHAR)(L'0' + ((i / 100) % 10));
		NameBuf[6] = (WCHAR)(L'0' + ((i / 10) % 10));
		NameBuf[7] = (WCHAR)(L'0' + (i % 10));
		NameBuf[8] = L'\0';

		ItemStatus = Registry::ReadDword(SettingsKey, NameBuf, &Verb);
		if (NT_SUCCESS(ItemStatus)) {
			Verbs[FoundCount++] = Verb;
		}
	}

	*VerbCount = FoundCount;
	Status = STATUS_SUCCESS;

Exit:
	if (SettingsKey) SettingsKey->Release();
	if (DriverKey)   DriverKey->Release();

	return Status;
}

/*****************************************************************************
 * Registry::ReadInitVerbs()
 *****************************************************************************
 * Reads optional REG_DWORD count "InitVerbs" and sequential REG_DWORD values
 * "Init0000", "Init0001", ... from DriverKey\Settings (applied before the
 * codec parser runs).
 */
NTSTATUS
Registry::ReadInitVerbs(
	IN PDEVICE_OBJECT DeviceObject,
	OUT PULONG Verbs,
	IN ULONG MaxVerbs,
	OUT PULONG VerbCount
)
{
	PAGED_CODE();
	return ReadVerbList(DeviceObject, L"InitVerbs", L"Init", Verbs, MaxVerbs, VerbCount);
}

/*****************************************************************************
 * Registry::ReadPostVerbs()
 *****************************************************************************
 * Reads optional REG_DWORD count "PostVerbs" and sequential REG_DWORD values
 * "Post0000", "Post0001", ... from DriverKey\Settings (applied after the
 * codec parser has run).
 */
NTSTATUS
Registry::ReadPostVerbs(
	IN PDEVICE_OBJECT DeviceObject,
	OUT PULONG Verbs,
	IN ULONG MaxVerbs,
	OUT PULONG VerbCount
)
{
	PAGED_CODE();
	return ReadVerbList(DeviceObject, L"PostVerbs", L"Post", Verbs, MaxVerbs, VerbCount);
}

/*****************************************************************************
 * Registry::DetectOsVersion()
 *****************************************************************************
 * Detects the running OS version and caches the result.
 * PsGetVersion is available on both Win9x WDM and NT-based kernels.
 * Windows 2000 = NT 5.0, Windows 98 = 4.x
 * Win98/ME cannot handle >16 bit audio in the pin data ranges.
 */
BOOLEAN Registry::DetectOsVersion()
{
	PAGED_CODE();

	//WDM 1.10 available = Windows 2000 and later
	//todo: check service pack as well
	return IoIsWdmVersionAvailable(1, 0x10);
}

