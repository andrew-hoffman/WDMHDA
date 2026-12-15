/*****************************************************************************
 * pciconfig.cpp - PCI configuration space read/write and controller quirks.
 *****************************************************************************
 * Copyright (c) 2025-2026 Drew Hoffman
 * Released under MIT License
 */

#include "common.h"

#define STR_MODULENAME "HDAPciConfig: "

#pragma code_seg("PAGE")

/*****************************************************************************
 * CAdapterCommon::InitPciConfig()
 *****************************************************************************
 * Read PCI config space, extract controller VID/PID/SSID/SVID, and apply
 * controller-specific PCI configuration space patches.
 */
STDMETHODIMP_(NTSTATUS)
CAdapterCommon::InitPciConfig(void)
{
	PAGED_CODE();

	// send an IRP to PDO asking the bus driver to read
	// all of PCI config space for our device 
	// Asking the PnP Config manager does NOT work
	// since we're still in the middle of StartDevice()
	// when this is called. 
	
	pConfigMem = (PUCHAR)ExAllocatePoolWithTag(NonPagedPool, 256, 'gfcP');
	if (!pConfigMem) {
		return STATUS_INSUFFICIENT_RESOURCES;
	}
	NTSTATUS ntStatus = ReadWriteConfigSpace(
		m_pDeviceObject,
		0,			//read
		pConfigMem,	// Buffer to store the configuration data
		0,			// Offset into the configuration space
		256         // Number of bytes to read
	);

	if (!NT_SUCCESS(ntStatus)) {
		DbgPrint("\nPCI Configspace Read Failed! 0x%X\n", ntStatus);
		ExFreePool(pConfigMem);
		pConfigMem = NULL;
		return ntStatus;
	}

	PUSHORT pConfigMemS = (PUSHORT)pConfigMem;
	PULONG  pConfigMemD = (PULONG) pConfigMem;

	//VID and PID are first 2 words of configspace
	pci_id = (ULONG) pConfigMemD[0];
	pci_ven = (USHORT) pConfigMemS[0];
	pci_dev = (USHORT) pConfigMemS[1];

	//Subsystem and Sybsystem Vendor are at 0xB(Dword) or 0x2c(Byte)
	pci_sid = (ULONG) pConfigMemD[0xB];
	pci_ssid = (USHORT)(pci_sid >> 16);
	pci_svid = (USHORT)(pci_sid & 0xFFFF);

	DbgPrint("\nHDA Controller:  VID:0x%04X  PID:0x%04X ", pci_ven, pci_dev);

	//apply device-specific config space patches depending on the VID/PID
	switch (pci_ven) {
		case 0x15AD: //VMWare
			DbgPrint("VMWare\n");
			//force PIO mode because VMWare works better like this
			Settings.forcePioMode = TRUE;
			break;
		case 0x1002: //ATI
		case 0x1022: //AMD
			if ( (pci_dev == 0x437b) || (pci_dev == 0x4383) //ATI SB
				|| (pci_dev == 0x780d) //Hudson
				|| (pci_dev == 0x1457) || (pci_dev == 0x1487) //AMD Ryzen
				|| (pci_dev == 0x157a) || (pci_dev == 0x15de) || (pci_dev == 0x15e3) //AMD APU
			) {
				DbgPrint("ATI/AMD SB450/600/APU Snoop\n");
				//Enable Snoop
				ntStatus = WriteConfigSpaceByte(0x42,
					~0x03, ATI_SB450_HDAUDIO_ENABLE_SNOOP);
				//should read back & confirm it was set.
			} else if ( (pci_dev == 0x0002) || (pci_dev == 0x1308)
				|| (pci_dev == 0x157a) || (pci_dev == 0x15b3)
			) {
				DbgPrint("ATI/AMD HDMI No Snoop\n");
				//Disable Snoop
				ntStatus = WriteConfigSpaceByte(0x42,
					~ATI_SB450_HDAUDIO_ENABLE_SNOOP, 0);
			} else if ( (pci_dev == 0x7919) || (pci_dev == 0x793b) //RS690, RS600
				|| (pci_dev == 0x960f) || (pci_dev == 0x970f) //RS780, RS880
				|| (pci_dev == 0x9840) || (pci_dev == 0x9902) //Kabini, Trinity
				|| ((pci_dev >= 0xaa00) && (pci_dev <= 0xaab0)) //R600..Oland
			) {
				DbgPrint("ATI/AMD Display Audio\n");
				ntStatus = DisablePcieNoSnoop();
			} else {
				DbgPrint("ATI/AMD Other\n");
			}
			break;
		case 0x10de: //nvidia
			if ( (pci_dev == 0x026c) || (pci_dev == 0x0371) //MCP5x
			  || (pci_dev == 0x03e4) || (pci_dev == 0x03f0) //MCP61
			  || (pci_dev == 0x044a) || (pci_dev == 0x044b) //MCP65
			  || (pci_dev == 0x055c) || (pci_dev == 0x055d) //MCP67
			  || (pci_dev == 0x0774) || (pci_dev == 0x0775) //MCP77
			  || (pci_dev == 0x0776) || (pci_dev == 0x0777) //MCP77
			  || (pci_dev == 0x07fc) || (pci_dev == 0x07fd) //MCP73
			  || (pci_dev == 0x0ac0) || (pci_dev == 0x0ac1) //MCP79
			  || (pci_dev == 0x0ac2) || (pci_dev == 0x0ac3) //MCP79
			  || (pci_dev == 0x0d94) || (pci_dev == 0x0d95) //MCP89
			  || (pci_dev == 0x0d96) || (pci_dev == 0x0d97) //MCP
			) {
				DbgPrint("Nvidia MCP\n");
				ntStatus = WriteConfigSpaceByte(0x4e,
					~NVIDIA_HDA_ENABLE_COHBITS, NVIDIA_HDA_ENABLE_COHBITS);
			} else if ( (pci_dev == 0x0be2) || (pci_dev == 0x0be3) //0BE2, 0BE3
				|| (pci_dev == 0x0be4) || (pci_dev == 0x0be5) //0BE4, GT100
				|| (pci_dev == 0x0be9) || (pci_dev == 0x0bea) //GT106, GT108
				|| (pci_dev == 0x0beb) || (pci_dev == 0x0bee) //GT104, GT116
				|| (pci_dev == 0x0e08) || (pci_dev == 0x0e09) //GF119, GF110
				|| (pci_dev == 0x0e0c) //GF110
			) {
				DbgPrint("Nvidia HDMI\n");
				ntStatus = DisablePcieNoSnoop();
			} else {
				DbgPrint("Nvidia HDMI/Other\n");
				ntStatus = DisablePcieNoSnoop();
			}
			break;
		case 0x8086: //Intel
			switch (pci_dev) {
				case 0x2668://ICH6
				case 0x27D8://ICH7
					DbgPrint("Intel ICH6/7\n");
					//set device 27 function 0 configspace offset 40h bit 0 to 1
					//to enable HDA link mode (if it isnt already)
					ntStatus = WriteConfigSpaceByte(0x40, 0xfe, 0x01);
					ntStatus = DisablePcieNoSnoop();
					break;
				//ICH
				case 0x269a:
				case 0x284b:
				case 0x2911:
				case 0x293e:
				case 0x293f:
				case 0x3a3e: //ICH8
				case 0x3a6e: //ICH9
					DbgPrint("Intel ICH8/9\n");
					ntStatus = DisablePcieNoSnoop();
					break;
				//PCH
				case 0x1c20:
				case 0x1d20:
				case 0x1e20:
				case 0x8c20:
				case 0x8ca0:
				case 0x8d20:
				case 0x8d21:
				case 0xa1f0:
				case 0xa270:
				case 0x9c20:
				case 0x9c21:
				case 0x9ca0:
				case 0x7270: //MacBookPro9,2

				//SKL
				case 0xa170:
				case 0x9d70:
				case 0xa171:
				case 0x9d71:
				case 0xa2f0:
				case 0xa348:
				case 0x9dc8:
				case 0x02c8:
				case 0x06c8:
				case 0xf1c8:
				case 0xa3f0:
				case 0xf0c8:
				case 0x34c8:
				case 0x3dc8:
				case 0x4dc8:
				case 0xa0c8:
				case 0x43c8:
				case 0x490d:
				case 0x7da0:
				case 0x51c8:
				case 0x51cc:
				case 0x4b55:
				case 0x4b58:
				case 0x5a98:
				case 0x1a98:
				case 0x3198:
				case 0x38c8: //Jasper Lake
				case 0x7a50: //Raptor Lake
				case 0x7ad0: //Alder Lake-S
				case 0x54c8: //Alder Lake-N
				case 0x51cd: //Alder Lake-P
				case 0x51c9: //Alder Lake-PS
				case 0x51ca: //Raptor Lake-P
				case 0x51cb: //Raptor Lake-P
				case 0x7e28: //Meteor Lake
				case 0x7f50: //Arrow Lake-S
				case 0x7728: //Arrow Lake
				case 0xa828: //Lunar Lake-P

				//HDMI
				case 0x0a0c:
				case 0x0c0c:
				case 0x0d0c:
				case 0x160c:

				//SCH
				case 0x3b56: //PCH
				case 0x3b57: //PCH2
				case 0x811b:
				case 0x080a:
				case 0x0f04:
				case 0x2284:				
					DbgPrint("Intel PCH/SCH/SKL/HDMI\n");
					//disable no-snoop transaction feature (clear bit 11) if it is set
					ntStatus = DisablePcieNoSnoop();
					break;

				//just in case
				default:
					DbgPrint("Intel Unknown\n");
					//disable no-snoop transaction feature (clear bit 11) if it is set
					ntStatus = DisablePcieNoSnoop();
					break;
			}
			break;
		case 0x10b9://ULI M1697/M5461
			DbgPrint("ULI\n");
			// disable and zero out BAR1 on this hardware;
			// it advertises 64 bit addressing support but can't deliver
			// (not that we can use it anyway in 9x but XP might). 
			// this is according to ALSA.
			// TODO: test this if i can find this rare chipset
			ntStatus = WriteConfigSpaceWord(0x40, 0xffef, 0x0010);
			ntStatus = WriteConfigSpaceWord(0x14, 0x0000, 0x0000);
			ntStatus = WriteConfigSpaceWord(0x16, 0x0000, 0x0000);
			break;
		default:
			DbgPrint("unknown or no special patches\n");
			break;
	}

	// Set TCSEL (offset 44h in config space, lowest 3 bits) to 0
	// to avoid crackling/static on some hardware.
	// the Watlers and MPXPlay drivers set this byte on all but ATI controllers

	// Traffic class 0 is the default "best effort" priority
	// but it is the only one guaranteed to be set up on non PCIe aware OSes.
	// some HDA hardware defaults to traffic class 7

	if (pci_ven != 0x1002 && pci_ven != 0x1022 && pci_ven != 0x1102) {
		ntStatus = WriteConfigSpaceByte(0x44, 0xf8, 0x0);
	}

	if (!NT_SUCCESS(ntStatus)) {
		DbgPrint("\nPCI Config Space Write Failed! 0x%X\n", ntStatus);
		//return ntStatus; //is failure fatal? i dont think so
	}

	DbgPrint("     Subsystem: SSID:0x%04X SVID:0x%04X\n\n", pci_ssid, pci_svid);

	return STATUS_SUCCESS;
}

/*****************************************************************************
 * CAdapterCommon::FindPciCapability()
 *****************************************************************************
 * Walk the PCI Capabilities linked list in pConfigMem to locate a capability
 * by ID. Returns the config space offset, or 0 if not present.
 */
STDMETHODIMP_(UCHAR)
CAdapterCommon::FindPciCapability(UCHAR targetCapId)
{
	PAGED_CODE();
	ASSERT(pConfigMem);

	// Capabilities pointer is only valid for Type 0 headers when Status bit 4 is set
	UCHAR headerType = pConfigMem[0x0E] & 0x7F;
	USHORT pciStatus = *((PUSHORT)(pConfigMem + 0x06));
	if (headerType != 0x00 || (pciStatus & 0x0010) == 0) {
		return 0;
	}
	
	// follow capabilities pointer starting at 0x34
	// two LSBs of byte address must be zero for dword alignment
	UCHAR capPtr = pConfigMem[0x34] & 0xFC;
	
	// walk the list
	// 48 is the max # of caps from 0x40 to 0xff
	// if each capability were only 1 dword long. 
	for (ULONG i = 0; i < 48 && capPtr >= 0x40 && capPtr <= 0xFE; i++) {
		
		UCHAR capId = pConfigMem[capPtr];
		
		if (capId == targetCapId) {
			return capPtr;
		}
		
		UCHAR nextPtr = pConfigMem[capPtr + 1] & 0xFC;
		
		if (nextPtr == 0 || nextPtr == capPtr) {
			break;
		}
		capPtr = nextPtr;
	}
	return 0;
}

/*****************************************************************************
 * CAdapterCommon::DisablePcieNoSnoop()
 *****************************************************************************
 * Locate the PCIe Capability and clear the No Snoop Enable bit (bit 11) in
 * Device Control if set.
 */
STDMETHODIMP_(NTSTATUS)
CAdapterCommon::DisablePcieNoSnoop(void)
{
	PAGED_CODE();
	ASSERT(pConfigMem);

	UCHAR pcieCap = FindPciCapability(PCI_CAP_ID_PCIE);
	if (pcieCap == 0 || ((ULONG)pcieCap + PCI_PCIE_DEVCTL_OFFSET + sizeof(USHORT)) > 256) {
		DbgPrint("No PCIe capability found (snoop untouched)\n");
		return STATUS_SUCCESS;
	}

	UCHAR devCtlOffset = (UCHAR)(pcieCap + PCI_PCIE_DEVCTL_OFFSET);
	USHORT devCtl = *((PUSHORT)(pConfigMem + devCtlOffset));
	if ((devCtl & PCI_PCIE_DEVCTL_NOSNOOP) != 0) {
		DbgPrint("PCIe Cap@0x%02X DEVCTL=0x%04X - disabling nosnoop transactions\n",
			pcieCap, devCtl);
		return WriteConfigSpaceWord(devCtlOffset,
			~((USHORT)PCI_PCIE_DEVCTL_NOSNOOP), 0);
	}

	DbgPrint("PCIe Cap@0x%02X DEVCTL=0x%04X - snoop already ok\n", pcieCap, devCtl);
	return STATUS_SUCCESS;
}

#pragma code_seg()

/*****************************************************************************
 * CAdapterCommon::ReadWriteConfigSpace()
 *****************************************************************************
 * Read/write PCI configuration space using IRP to PDO
 * Source: this KB article:
https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/obtaining-device-configuration-information-at-irql---passive-level
 * It's the only working example i found.
 */
STDMETHODIMP_(NTSTATUS)
CAdapterCommon::ReadWriteConfigSpace(
    IN PDEVICE_OBJECT  DeviceObject,
    IN ULONG  ReadOrWrite,  // 0 for read, 1 for write
    IN PVOID  Buffer, //must be in NONpaged heap
    IN ULONG  Offset,
    IN ULONG  Length
    )
{
    KEVENT event;
    NTSTATUS status;
    PIRP irp;
    IO_STATUS_BLOCK ioStatusBlock;
    PIO_STACK_LOCATION irpStack;
    PDEVICE_OBJECT targetObject;

    KeInitializeEvent(&event, NotificationEvent, FALSE);
    if (m_pPDO) {
        targetObject = m_pPDO;
        ObReferenceObject(targetObject);
    } else {
        targetObject = IoGetAttachedDeviceReference(DeviceObject);
    }
    irp = IoBuildSynchronousFsdRequest(IRP_MJ_PNP,
                                       targetObject,
                                       NULL,
                                       0,
                                       NULL,
                                       &event,
                                       &ioStatusBlock);
    if (irp == NULL) {
        status = STATUS_INSUFFICIENT_RESOURCES;
        goto End;
    }
    irpStack = IoGetNextIrpStackLocation(irp);
    if (ReadOrWrite == 0) {
        irpStack->MinorFunction = IRP_MN_READ_CONFIG;
    } else {
        irpStack->MinorFunction = IRP_MN_WRITE_CONFIG;
    }
    irpStack->Parameters.ReadWriteConfig.WhichSpace = PCI_WHICHSPACE_CONFIG;
    irpStack->Parameters.ReadWriteConfig.Buffer = Buffer;
    irpStack->Parameters.ReadWriteConfig.Offset = Offset;
    irpStack->Parameters.ReadWriteConfig.Length = Length;

    // Initialize the status to error in case the bus driver does not
    // set it correctly.
    irp->IoStatus.Status = STATUS_NOT_SUPPORTED;
    status = IoCallDriver(targetObject, irp);
    if (status == STATUS_PENDING) {
        KeWaitForSingleObject(&event, Executive, KernelMode, FALSE, NULL);
        status = ioStatusBlock.Status;
    }
End:
    // Done with reference
    ObDereferenceObject(targetObject);
    return status;
}

//set flag in our mirror of configspace and then write it back
STDMETHODIMP_(NTSTATUS) CAdapterCommon::WriteConfigSpaceByte(UCHAR offset, UCHAR andByte, UCHAR orByte)
{
	ASSERT(m_pDeviceObject);
	ASSERT(pConfigMem);
	pConfigMem[offset] = (pConfigMem[offset] & andByte) | orByte;
	return ReadWriteConfigSpace(
		m_pDeviceObject,
		1,			//write
		pConfigMem + offset,	// Buffer to store the configuration data
		offset,			// Offset into the configuration space
		1         // Number of bytes to write
		);
}

//set flag in our mirror of configspace and then write it back
STDMETHODIMP_(NTSTATUS) CAdapterCommon::WriteConfigSpaceWord(UCHAR offset, USHORT andWord, USHORT orWord)
{
	ASSERT(m_pDeviceObject);
	ASSERT(pConfigMem);
	//cast to get a PUSHORT at arbitrary offset
	PUSHORT ptemp = (PUSHORT)(&pConfigMem[offset]);
	*ptemp = (*ptemp & andWord) | orWord;
	return ReadWriteConfigSpace(
		m_pDeviceObject,
		1,			//write
		pConfigMem + offset,	// Buffer to store the configuration data
		offset,			// Offset into the configuration space
		2         // Number of bytes to write
		);
}
