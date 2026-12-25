/*****************************************************************************
 * common.cpp - Common code used by all the HDA miniports.
 *****************************************************************************
 * Copyright (c) 2025 Drew Hoffman
 * Released under MIT License
 * Code from BleskOS and Microsoft's driver samples used under MIT license. 
 *
 * Implementation of the common code object.  This class deals with interrupts
 * for the device, and is a collection of common code used by all the
 * miniports.
 */

#include "stdunk.h"
#include "common.h"
#include "codec.h"
#include "registry.h"
#include <wchar.h>

#define STR_MODULENAME "HDACommon: "

static
MIXERSETTING DefaultMixerSettings[] =
{
    { L"LeftMasterVol",   DSP_MIX_MASTERVOLIDX_L,     0xD8 },
    { L"RightMasterVol",  DSP_MIX_MASTERVOLIDX_R,     0xD8 },
    { L"LeftWaveVol",     DSP_MIX_VOICEVOLIDX_L,      0xD8 },
    { L"RightWaveVol",    DSP_MIX_VOICEVOLIDX_R,      0xD8 },
    { L"LeftMidiVol",     DSP_MIX_FMVOLIDX_L,         0xD8 },
    { L"RightMidiVol",    DSP_MIX_FMVOLIDX_R,         0xD8 },
    { L"LeftCDVol",       DSP_MIX_CDVOLIDX_L,         0xD8 },
    { L"RightCDVol",      DSP_MIX_CDVOLIDX_R,         0xD8 },
    { L"LeftLineInVol",   DSP_MIX_LINEVOLIDX_L,       0xD8 },
    { L"RightLineInVol",  DSP_MIX_LINEVOLIDX_R,       0xD8 },
    { L"MicVol",          DSP_MIX_MICVOLIDX,          0xD8 },
    { L"PcSpeakerGain",   DSP_MIX_PCSPEAKER_GAIN,     128 },
    { L"PcSpeakerMute",   DSP_MIX_PCSPEAKER_MUTE,     0 },
    { L"PcSpkrVol",       DSP_MIX_SPKRVOLIDX,         0x00 },
    { L"OutputMixer",     DSP_MIX_OUTMIXIDX,          0x1E },
    { L"LeftInputMixer",  DSP_MIX_ADCMIXIDX_L,        0x55 },
    { L"RightInputMixer", DSP_MIX_ADCMIXIDX_R,        0x2B },
    { L"LeftInputGain",   DSP_MIX_INGAINIDX_L,        0x00 },
    { L"RightInputGain",  DSP_MIX_INGAINIDX_R,        0x00 },
    { L"LeftOutputGain",  DSP_MIX_OUTGAINIDX_L,       0x80 },
    { L"RightOutputGain", DSP_MIX_OUTGAINIDX_R,       0x80 },
    { L"MicAGC",          DSP_MIX_AGCIDX,             0x01 },
    { L"LeftTreble",      DSP_MIX_TREBLEIDX_L,        0x80 },
    { L"RightTreble",     DSP_MIX_TREBLEIDX_R,        0x80 },
    { L"LeftBass",        DSP_MIX_BASSIDX_L,          0x80 },
    { L"RightBass",       DSP_MIX_BASSIDX_R,          0x80 },
};


#pragma code_seg("PAGE")

/*****************************************************************************
 * NewAdapterCommon()
 *****************************************************************************
 * Create a new adapter common object.
 */

NTSTATUS
NewAdapterCommon
(
    OUT     PUNKNOWN *  Unknown,
    IN      REFCLSID,
    IN      PUNKNOWN    UnknownOuter    OPTIONAL,
    IN      POOL_TYPE   PoolType
)
{
    PAGED_CODE();

    ASSERT(Unknown);

    STD_CREATE_BODY_
    (
        CAdapterCommon,
        Unknown,
        UnknownOuter,
        PoolType,
        PADAPTERCOMMON
    );
}   

/*****************************************************************************
 * CAdapterCommon::Init()
 *****************************************************************************
 * Initialize an adapter common object.
 */
NTSTATUS
CAdapterCommon::Init
(
    IN      PRESOURCELIST   ResourceList,
    IN      PDEVICE_OBJECT  DeviceObject,
	IN      PDEVICE_OBJECT  PDO
)
{
    PAGED_CODE();

    ASSERT(ResourceList);
    ASSERT(DeviceObject);
	ASSERT(PDO);

	NTSTATUS ntStatus = STATUS_SUCCESS;
	PHYSICAL_ADDRESS physAddr = {0};

    DOUT (DBG_PRINT, ("[CAdapterCommon::Init]"));
	ULONG i;
	JackPollingEnabled = 0;
	JackPollingStopping = 0;
	JackPollWorkQueued = 0;
	JackPollTimerStarted = FALSE;

	m_bPollingMode = FALSE;
	m_PollingActiveStreams = 0;
	m_bStreamPollTimerActive = FALSE;
	KeInitializeSpinLock(&StreamPollLock);
	KeInitializeTimer(&StreamPollTimer);
	KeInitializeDpc(&StreamPollDpc, StreamPollDpcRoutine, this);

	//Make sure cache line size set in FDO device object matches HDA requirement
    DOUT(DBG_SYSINFO, ("Initial FDO align was %d", 
				DeviceObject -> AlignmentRequirement));

	if (DeviceObject -> AlignmentRequirement < FILE_256_BYTE_ALIGNMENT) {
		DeviceObject -> AlignmentRequirement = FILE_256_BYTE_ALIGNMENT;
		    DOUT(DBG_SYSINFO, ("Adjusted it to %d", 
				DeviceObject -> AlignmentRequirement));
	}
        
    //
    // Save the device object
    //
    m_pDeviceObject = DeviceObject;
    m_pPDO = PDO;

	RtlZeroMemory(&m_DeviceInterfaceName, sizeof(m_DeviceInterfaceName));
	m_bDeviceInterfaceRegistered = FALSE;

	m_IrqStreamCount = 0;
	m_IrqCtrlCount = 0;
	m_IrqNoneCount = 0;

	//init mutex & spin lock protecting the communication to the codec
	ASSERT(KeGetCurrentIrql() == PASSIVE_LEVEL);
	ExInitializeFastMutex(&VerbMutex);
	KeInitializeSpinLock(&RirbLock);

	ResetCommonBufferDescriptor(&RirbBuffer);
	ResetCommonBufferDescriptor(&CorbBuffer);
	ResetCommonBufferDescriptor(&InputBdl);
	ResetCommonBufferDescriptor(&OutputBdl);
	ResetCommonBufferDescriptor(&DmaPosBuffer);
	
	//Read settings from registry	
	Settings = Registry::ReadSettings(DeviceObject);

	// Check for SSE2 / CLFLUSH support
	ULONG edx_feat;
		__asm {
			pushad
			mov eax, 1
			cpuid
			mov edx_feat, edx
			popad
    }	
	g_bHasClFlush = (edx_feat & (1 << 19)) != 0;
	
	if (! g_bHasClFlush){
		DbgPrint("SSE2 instructions not detected, cache flushes will not work!\n");
	}

	// Initialize codec array
	codecCount = 0;
	for (i = 0; i < 16; i++) {
		pCodecs[i] = NULL;
	}

	memLength = 0;

	ntStatus = InitPciConfig();
	if (!NT_SUCCESS(ntStatus)) {
		return ntStatus;
	}

    // Get the memory base address for the HDA controller registers. 
    // note we only want the first BAR
	// on Skylake and newer mobile chipsets,
	// there is a DSP interface at BAR2 for Intel Smart Sound Technology
	// TODO: fix adapter.cpp to check for this better

	DOUT(DBG_SYSINFO, ("%d Resources in List", ResourceList->NumberOfEntries() ));

    for (i = 0; i < ResourceList->NumberOfEntries(); i++) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR desc = ResourceList->FindTranslatedEntry(CmResourceTypeMemory, i);
        if (desc) {
			if (!memLength) {
				physAddr = desc->u.Memory.Start;
				memLength = desc->u.Memory.Length; 
			}
            DOUT(DBG_SYSINFO, ("Resource %d: Phys Addr = 0x%08lX%08lX, Mem Length = %lX", 
				i, physAddr.HighPart, physAddr.LowPart, memLength));
        } else {
				// get interrupt resource too if there is one
			 desc = ResourceList->FindTranslatedEntry(CmResourceTypeInterrupt, i);
			 if (desc) {
				// interrupt = desc->u.Interrupt.Vector;
				DOUT(DBG_SYSINFO, ("Resource %d: Affinity %d, Level %d, Vector = 0x%X", 
				i, desc->u.Interrupt.Affinity, desc->u.Interrupt.Level, desc->u.Interrupt.Vector));
			 }
		}
    }

	if (!memLength) {
        DOUT (DBG_ERROR, ("No memory for HD Audio controller registers"));
        return STATUS_INSUFFICIENT_RESOURCES;
	} 

	//Map the HDA controller PCI registers into kernel memory 
    m_pHDARegisters = (PUCHAR) MmMapIoSpace(physAddr, memLength, MmNonCached);

    if (!m_pHDARegisters) {
        DOUT (DBG_ERROR, ("Failed to map HD Audio registers to kernel mem"));
        return STATUS_NO_MEMORY;
    } else if (memLength < 16383) {
		DOUT (DBG_ERROR, ("BAR0 is too small to be HDA"));
		return STATUS_BUFFER_TOO_SMALL;
	} else {
        DOUT(DBG_SYSINFO, ("Virt Addr = 0x%X, Mem Length = 0x%X", m_pHDARegisters, memLength));
    }
	Base = (PUCHAR)m_pHDARegisters;

	//read capabilities
	USHORT gcaps = readUSHORT(0x00);

	//check 64OK flag
	if (pci_ven == 0x10b9) { 
		//ULI controller cannot handle 64bit addresses
		is64OK = FALSE;
	} else {
		is64OK = gcaps & 1;
	}

	//TODO check that we have at least 1 output or bidirectional stream engine

	DOUT( DBG_SYSINFO, ("Version: %d.%d", readUCHAR(0x03), readUCHAR(0x02) ));

	//offsets for stream engines
	FirstInputStream = 0;
	InputStreamBase = HDA_STREAMBASE(FirstInputStream);

	UCHAR numCaptureStreams = ((gcaps >> 8) & 0xF);
	UCHAR numPlaybackStreams = ((gcaps >> 12) & 0xf);
	if(!numCaptureStreams && !numPlaybackStreams){
		DOUT(DBG_ERROR, ("Capabilities reports no streams. Guessing 4"));
		//TODO check on ULI and ATI systems that report weird gcaps!
		FirstOutputStream = 4;
	} else {
		FirstOutputStream = numCaptureStreams;
	}

	OutputStreamBase = HDA_STREAMBASE(FirstOutputStream); //skip input streams ports
	switch((gcaps >> 1) & 0x3){
	case 0:
		nSDO = 1;
		break;
	case 1:
		nSDO = 2;
		break;
	case 2:
		nSDO = 4;
		break;
	}

	DOUT( DBG_SYSINFO, ("gcaps 0x%X: input streams:%d output streams:%d bd streams:%d SDOs:%d 64ok:%d",
		gcaps,
		((gcaps >> 8) & 0xF),
		((gcaps >> 12) & 0xF),
		((gcaps >> 3) & 0x1f),
		nSDO,
		is64OK
		));

	//allocate common buffers
	//for CORB, RIRB, BDL buffer, DMA position buffer

	//the spec doesn't tell you this, but these can NOT share a 4k page
	//so we need a separate mapping for each one.

	//fill out device description struct for our DMA channel object
	pDeviceDescription = (PDEVICE_DESCRIPTION)ExAllocatePool (PagedPool,
                                      sizeof (DEVICE_DESCRIPTION));
	if (!pDeviceDescription) {
		return STATUS_INSUFFICIENT_RESOURCES;
	}

	RtlZeroMemory(pDeviceDescription, sizeof (DEVICE_DESCRIPTION));

	pDeviceDescription -> Version			= DEVICE_DESCRIPTION_VERSION;
	pDeviceDescription -> Master			= TRUE;	 //is a bus master
	pDeviceDescription -> ScatterGather		= FALSE; //false for this purpose
	pDeviceDescription -> DemandMode		= FALSE;
	pDeviceDescription -> AutoInitialize	= FALSE;
	pDeviceDescription -> Dma32BitAddresses = TRUE;
	pDeviceDescription -> IgnoreCount		= FALSE;
	pDeviceDescription -> Reserved1			= FALSE;
	pDeviceDescription -> Dma64BitAddresses = is64OK; //it might. doesnt matter to win98
	pDeviceDescription -> DmaChannel		= 0;
	pDeviceDescription -> InterfaceType		= PCIBus; //assumed to be cache-coherent
	pDeviceDescription -> MaximumLength		= (HDA_BDL_SIZE * 2) + 4096 + 8192;

	//number of "map registers" doesn't matter at all here, but i need somewhere to put it
	ULONG nMapRegisters = 0;

	DMA_Adapter = IoGetDmaAdapter (
		PDO, //NOT Optional
		pDeviceDescription,
		&nMapRegisters );

	DOUT(DBG_SYSINFO, ("Map Registers = %d", nMapRegisters));

	//now we call the AllocateCommonBuffer function
	//pointed to by the DMA_Adapter struct
	
	//Allocate RIRB
	ntStatus = AllocateAlignedCommonBuffer(
		DMA_Adapter,
		2048,
		HDA_COMMON_BUFFER_ALIGNMENT,
		&RirbBuffer);

	if (!NT_SUCCESS(ntStatus)) {
		DOUT(DBG_ERROR, ("Couldn't allocate aligned RIRB Space (status 0x%X)", ntStatus));
		return ntStatus;
	}

	DOUT(DBG_SYSINFO, ("RIRB Virt Addr = 0x%X,", RirbBuffer.AlignedVirtualAddress));
	DOUT(DBG_SYSINFO, ("RIRB Phys Addr = 0x%X,", RirbBuffer.AlignedLogicalAddress.QuadPart));

	if (is64OK == FALSE) {
		if ( RirbBuffer.AlignedLogicalAddress.HighPart != 0)
			return STATUS_INVALID_PARAMETER;
	}

	//allocate CORB
	ntStatus = AllocateAlignedCommonBuffer(
		DMA_Adapter,
		1024,
		HDA_COMMON_BUFFER_ALIGNMENT,
		&CorbBuffer);

	if (!NT_SUCCESS(ntStatus)) {
		DOUT(DBG_ERROR, ("Couldn't allocate aligned Corb Space (status 0x%X)", ntStatus));
		return ntStatus;
	}

	DOUT(DBG_SYSINFO, ("Corb Virt Addr = 0x%X,", CorbBuffer.AlignedVirtualAddress));
	DOUT(DBG_SYSINFO, ("Corb Phys Addr = 0x%X,", CorbBuffer.AlignedLogicalAddress.QuadPart));

	if (is64OK == FALSE) {
		if ( CorbBuffer.AlignedLogicalAddress.HighPart != 0)
			return STATUS_INVALID_PARAMETER;
	}

	//allocate input BDL
	ntStatus = AllocateAlignedCommonBuffer(
		DMA_Adapter,
		HDA_BDL_SIZE,
		HDA_COMMON_BUFFER_ALIGNMENT,
		&InputBdl);

	if (!NT_SUCCESS(ntStatus)) {
		DOUT(DBG_ERROR, ("Couldn't allocate aligned BDL Space (status 0x%X)", ntStatus));
		return ntStatus;
	}

	if (is64OK == FALSE) {
		if ( InputBdl.AlignedLogicalAddress.HighPart != 0)
			return STATUS_INVALID_PARAMETER;
	}

	//allocate output BDL
	ntStatus = AllocateAlignedCommonBuffer(
		DMA_Adapter,
		HDA_BDL_SIZE,
		HDA_COMMON_BUFFER_ALIGNMENT,
		&OutputBdl);

	if (!NT_SUCCESS(ntStatus)) {
		DOUT(DBG_ERROR, ("Couldn't allocate aligned BDL Space (status 0x%X)", ntStatus));
		return ntStatus;
	}

	if (is64OK == FALSE) {
		if ( OutputBdl.AlignedLogicalAddress.HighPart != 0)
			return STATUS_INVALID_PARAMETER;
	}

	//allocate DMA Position Buffer
	ntStatus = AllocateAlignedCommonBuffer(
		DMA_Adapter,
		1024,
		HDA_COMMON_BUFFER_ALIGNMENT,
		&DmaPosBuffer);

	if (!NT_SUCCESS(ntStatus)) {
		DOUT(DBG_ERROR, ("Couldn't allocate aligned DMA Position Buffer (status 0x%X)", ntStatus));
		return ntStatus;
	}

	if (is64OK == FALSE) {
		if ( DmaPosBuffer.AlignedLogicalAddress.HighPart != 0)
			return STATUS_INVALID_PARAMETER;
	}

	// Not mapping an audio buffer here, the Wave miniport creates that.

	//
    // Reset the controller and init registers
    //
	DbgPrint( ("\nInit HDA Controller!\n"));

	ntStatus = InitHDAController ();

    if (!NT_SUCCESS (ntStatus)){
		DbgPrint( "\nInit Controller Failed! 0x%X\n", ntStatus);
        return ntStatus;
	} else {
		DbgPrint( "\nInit Controller Succeeded! 0x%X\n", ntStatus);
		ApplyInitVerbsFromRegistry();
	}

	//
    // Initialize the device power state.
    //
    m_PowerState = PowerDeviceD0;

	BOOLEAN hasIrq = (ResourceList->NumberOfInterrupts() > 0);
	m_bPollingMode = (Settings.pollingMode || !hasIrq) ? TRUE : FALSE;

	if (m_bPollingMode) {
		m_pInterruptSync = NULL;
		DbgPrint("HDA: Polling mode enabled (%s)\n",
			hasIrq ? "PollingMode registry key" : "no IRQ assigned");
	}
	if (hasIrq) {
		//
		// Hook up the interrupt (if there is one)
		//
		ntStatus = PcNewInterruptSync(				// See portcls.h
						&m_pInterruptSync,          // Save object ptr
						NULL,                       // OuterUnknown(optional).
						ResourceList,               // He gets IRQ from ResourceList.
						0,                          // Resource Index
						InterruptSyncModeNormal     // Run ISRs once until we get SUCCESS
				   );

		if (!NT_SUCCESS(ntStatus) || m_pInterruptSync == NULL) {
				DbgPrint("PcNewInterruptSync failed: 0x%X\n", ntStatus);
				if (!m_bPollingMode)
					return ntStatus;
				else return STATUS_SUCCESS; //not fatal if in polling mode
		}

		//  run this ISR first
		ntStatus = m_pInterruptSync->RegisterServiceRoutine(InterruptServiceRoutine,PVOID(this),FALSE);

		if (!NT_SUCCESS(ntStatus)) {
			DbgPrint("RegisterServiceRoutine failed: 0x%X\n", ntStatus);
			m_pInterruptSync->Release();
			m_pInterruptSync = NULL;
			if (!m_bPollingMode)
				return ntStatus;
			else return STATUS_SUCCESS; //not fatal if in polling mode
		}
		   
		ntStatus = m_pInterruptSync->Connect();

		if (!NT_SUCCESS(ntStatus)) {
			DbgPrint("InterruptSync->Connect failed: 0x%X\n", ntStatus);
			m_pInterruptSync->Release();
			m_pInterruptSync = NULL;
			if (!m_bPollingMode)
				return ntStatus;
			else return STATUS_SUCCESS; //not fatal if in polling mode
		}
	}

	// Jack polling is deferred until a stream is created in minwave.cpp
	DbgPrint("Init Finished Successfully!\n");
    return ntStatus;
}

/*****************************************************************************
 * CAdapterCommon::~CAdapterCommon()
 *****************************************************************************
 * Destructor.
 */
CAdapterCommon::~CAdapterCommon (void)
{
    PAGED_CODE();
	UCHAR i;

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CAdapterCommon::~CAdapterCommon]"));

	//At least try to stop all streams before destruction

	hda_stop_stream (TRUE);
	hda_stop_stream (FALSE);
	
	//put all codecs in shutdown
	for (i = 0; i < codecCount; i++) {
		if(pCodecs[i] != NULL){
			pCodecs[i]->shutdown(TRUE);
		}
	}

	StopAllStreamPolling();
	StopJackPolling();

	if (m_bDeviceInterfaceRegistered) {
		IoSetDeviceInterfaceState(&m_DeviceInterfaceName, FALSE);
		RtlFreeUnicodeString(&m_DeviceInterfaceName);
		RtlZeroMemory(&m_DeviceInterfaceName, sizeof(m_DeviceInterfaceName));
		m_bDeviceInterfaceRegistered = FALSE;
	}

	// Clear per-device ADAPTER_COMMON_SLOT (PortCls extension slot 5)
	if (m_pDeviceObject != NULL && m_pDeviceObject->DeviceExtension != NULL) {
		(((PADAPTERCOMMON *)(m_pDeviceObject)->DeviceExtension)[5]) = NULL;
	}

	// Prevent the ISR from accessing codecs, DMA buffers, or MMIO during teardown.
    if (m_pInterruptSync)
    {
        m_pInterruptSync->Disconnect();
        m_pInterruptSync->Release();
        m_pInterruptSync = NULL;
    }

	//Delete all initialized codec objects (packed in pCodecs[0..codecCount-1])
	for (i = 0; i < codecCount; i++) {
		if (pCodecs[i] != NULL) {
			delete pCodecs[i];
			pCodecs[i] = NULL;
		}
	}

	//do NOT free the audio buffer now minwave is managing it
	
	if (DMA_Adapter) {		
		//free all DMA buffers
		
		if (RirbBuffer.RawVirtualAddress) {
			DOUT (DBG_PRINT, ("freeing rirb buffer"));
			FreeAlignedCommonBuffer(DMA_Adapter, &RirbBuffer);
		}

		if (CorbBuffer.RawVirtualAddress) {
			DOUT (DBG_PRINT, ("freeing Corb buffer"));
			FreeAlignedCommonBuffer(DMA_Adapter, &CorbBuffer);
		}

		if (InputBdl.RawVirtualAddress) {
			DOUT (DBG_PRINT, ("freeing Bdl buffer"));
			FreeAlignedCommonBuffer(DMA_Adapter, &InputBdl);
		}

		if (OutputBdl.RawVirtualAddress) {
			DOUT (DBG_PRINT, ("freeing Bdl buffer"));
			FreeAlignedCommonBuffer(DMA_Adapter, &OutputBdl);
		}

		if (DmaPosBuffer.RawVirtualAddress) {
			DOUT (DBG_PRINT, ("freeing Dma buffer"));
			FreeAlignedCommonBuffer(DMA_Adapter, &DmaPosBuffer);
		}
		
		//free DMA adapter object
		DMA_Adapter->DmaOperations->PutDmaAdapter(DMA_Adapter);
		DMA_Adapter = NULL;
	}
	
	//free device description
	if (pDeviceDescription) {
		ExFreePool(pDeviceDescription);
		pDeviceDescription = NULL;
	}
	
	//free config memory
	if (pConfigMem) {
		ExFreePool(pConfigMem);
		pConfigMem = NULL;
	}
	
	//free PCI BAR space	
    if (m_pHDARegisters) {
		MmUnmapIoSpace(m_pHDARegisters, memLength);
		m_pHDARegisters = NULL; // Ensure the pointer is set to NULL after unmapping
	}
	
	// finally, release Portcls objects
    if (m_pPortWave)
    {
        m_pPortWave->Release();
    }
    if (m_pPortUart)
    {
        m_pPortUart->Release();
    }
    if (m_pServiceGroupWave)
    {
        m_pServiceGroupWave->Release();
    }
}

/*****************************************************************************
 * CAdapterCommon::NonDelegatingQueryInterface()
 *****************************************************************************
 * Obtains an interface.
 */
STDMETHODIMP
CAdapterCommon::NonDelegatingQueryInterface
(
    REFIID  Interface,
    PVOID * Object
)
{
    PAGED_CODE();

    ASSERT(Object);

    if (IsEqualGUIDAligned(Interface,IID_IUnknown))
    {
        *Object = PVOID(PUNKNOWN(PADAPTERCOMMON(this)));
    }
    else
    if (IsEqualGUIDAligned(Interface,IID_IAdapterCommon))
    {
        *Object = PVOID(PADAPTERCOMMON(this));
    }
    else
    if (IsEqualGUIDAligned(Interface,IID_IAdapterPowerManagment))
    {
        *Object = PVOID(PADAPTERPOWERMANAGMENT(this));
    }
    else
    {
        *Object = NULL;
    }

    if (*Object)
    {
        PUNKNOWN(*Object)->AddRef();
        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_PARAMETER;
}

/*****************************************************************************
 * CAdapterCommon::WavePortDriverDest()
 *****************************************************************************
 * Get a pointer to the wave port pointer.
 */
STDMETHODIMP_(PUNKNOWN *)
CAdapterCommon::WavePortDriverDest (void)
{
    PAGED_CODE();

    return (PUNKNOWN *) &m_pPortWave;
}

/*****************************************************************************
 * CAdapterCommon::GetInterruptSync()
 *****************************************************************************
 * Get a pointer to the interrupt synchronization object.
 */
STDMETHODIMP_(PINTERRUPTSYNC)
CAdapterCommon::GetInterruptSync (void)
{
    PAGED_CODE();

    return m_pInterruptSync;
}

/*****************************************************************************
 * CAdapterCommon::GetDeviceDescription()
 *****************************************************************************
 * Get a pointer to the DeviceDescription object.
 */
STDMETHODIMP_(PDEVICE_DESCRIPTION)
CAdapterCommon::GetDeviceDescription (void)
{
    PAGED_CODE();

    return pDeviceDescription;
}

/*****************************************************************************
 * CAdapterCommon::MidiPortDriverDest()
 *****************************************************************************
 * Get a pointer to the UART port pointer.
 */
STDMETHODIMP_(PUNKNOWN *)
CAdapterCommon::MidiPortDriverDest (void)
{
    PAGED_CODE();

    return (PUNKNOWN *) &m_pPortUart;
}

/*****************************************************************************
 * CAdapterCommon::SetWaveServiceGroup()
 *****************************************************************************
 * Provides a pointer to the wave service group.
 */
STDMETHODIMP_(void)
CAdapterCommon::SetWaveServiceGroup
(
    IN      PSERVICEGROUP   ServiceGroup
)
{
	PAGED_CODE ();
    if (m_pServiceGroupWave)
    {
        m_pServiceGroupWave->Release();
    }

    m_pServiceGroupWave = ServiceGroup;
    if( m_pServiceGroupWave )
    {
        m_pServiceGroupWave->AddRef();
    }
}


/*****************************************************************************
 * CAdapterCommon::InitHDAController
 *****************************************************************************
 * Initialize the HDA controller. Only call this from IRQL = Passive
 */

STDMETHODIMP CAdapterCommon::InitHDAController (void)
{
    PAGED_CODE ();
	UCHAR codec_number;
	ULONG statestsCodecCandidates = 0;
	UCHAR corbSzCap, rirbSzCap;
	int timeout;
    
	NTSTATUS ntStatus = STATUS_UNSUCCESSFUL;

    DOUT (DBG_PRINT, ("[CAdapterCommon::InitHDAController]"));

	//TODO: try to stop all possible running streams before resetting?

	//we're not supposed to write to any registers before reset

	statests = readUSHORT(0x0E);
	DOUT(DBG_SYSINFO, ("STATESTS = %X", statests ));

	//maybe skip controller reset if flag is set and there's
	//already a codec in statests

	if ((statests != 0) && Settings.skipControllerReset) {
		DOUT(DBG_SYSINFO, ("Skipping reset"));
	} else {
		
		//Reset the whole controller
		DOUT(DBG_SYSINFO, ("Resetting HDA Controller"));
		
		//write 0 to GCTL to put the controller into reset
		writeUCHAR(0x08,0x0);
		
		//wait for reset start acknowledgement
		for (timeout = 10000; timeout > 0; timeout--) {
			KeStallExecutionProcessor(1);
			if ((readUCHAR(0x08) & 0x1) == 0x0) {
				DOUT(DBG_SYSINFO, ("Controller Reset Started %d us", 10000 - timeout));
				break;
			}
		}
		if (timeout <= 0) {
			DOUT(DBG_ERROR, ("Controller Reset Start Timeout, GCTL=%X",readUCHAR(0x08)));
			return STATUS_UNSUCCESSFUL;
		}

		//try to disable interrupts immediately
		writeULONG (0x20, 0x0);

		KeStallExecutionProcessor(1000);

		//acknowledge reset
		writeUCHAR(0x08,0x1);

		//try to disable interrupts again
		writeULONG (0x20, 0x0);
	
		//wait for reset complete
		for (timeout = 10000; timeout > 0; timeout--) {
			KeStallExecutionProcessor(1);
			if ((readUCHAR(0x08) & 0x1) == 0x1) {
				DOUT(DBG_SYSINFO, ("Controller Reset Complete %d us", 10000 - timeout));
				break;
			}
		}
		if (timeout <= 0) {
				DOUT(DBG_ERROR, ("Controller Reset Start Timeout, GCTL=%X",readUCHAR(0x08)));
				return STATUS_UNSUCCESSFUL;
		}

		// now we're supposed to wait at least 521us for codec reset events before continuing
		DOUT(DBG_SYSINFO, ("waiting for codecs to enumerate on link"));
		KeStallExecutionProcessor(1000);
	}

	//disable interrupts again just to be sure
	writeULONG (0x20, 0x0);

	// clear dma position buffer address
	writeULONG (0x70, 0);
	writeULONG (0x74, 0);
 
	//disable stream synchronization at both registers it could be
	writeULONG (0x34, 0);
	writeULONG (0x38, 0);

	//stop CORB and RIRB
	writeUCHAR (0x4C, 0x0);
	writeUCHAR (0x5C, 0x0);

	//check how many codecs enumerated
	statests = readUSHORT(0x0E);
	DOUT(DBG_SYSINFO, ("STATESTS = %X", statests ));

	//this may read zero and will have to search blind
	//also other codecs can show up later with docking.
	//would need to enable WAKEEN interrupts (register 0x0C) to handle later additions

	if (Settings.forcePioMode){
		goto hda_use_pio_interface;
	}
 
	//Setup CORB:

	//1. corb memory physical address
	writeULONG (0x40, CorbBuffer.AlignedLogicalAddress.LowPart);
	if (is64OK){
		writeULONG (0x44, CorbBuffer.AlignedLogicalAddress.HighPart);
	}
	else {
		writeULONG (0x44, 0);
	}

	//2. number of corb buffer entries
	//check supported and set it to max possible 
	corbSzCap = readUCHAR (0x4E) & 0xF0;

	if (corbSzCap & 0x40){
		//max corb size is 256 entries
		DOUT (DBG_SYSINFO, ("Corb size 256 entries"));
		CorbBuffer.NumberOfEntries = 256;
		writeUCHAR (0x4E, corbSzCap | 0x2);
	} else if (corbSzCap & 0x20){
		//max corb size is 16 entries
		DOUT (DBG_SYSINFO, ("Corb size 16 entries"));
		CorbBuffer.NumberOfEntries = 16;
		writeUCHAR (0x4E, corbSzCap | 0x1);
	} else if (corbSzCap & 0x10){
		//max corb size is 2 entries
		DOUT (DBG_SYSINFO, ("Corb size 2 entries"));
		CorbBuffer.NumberOfEntries = 2;
		writeUCHAR (0x4E, corbSzCap | 0x0);
	} else {
		//CORB not supported, need to use PIO
		DOUT (DBG_ERROR, ("CORB only supports PIO"));
		goto hda_use_pio_interface;
		//return STATUS_UNSUCCESSFUL;
	}

	//3. Reset corb read pointer
	writeUSHORT (0x4A, 0x8000); //write a 1 to bit 15
	
	//wait for bit to change to 1 to indicate reset start

	//note: VMWare and Nforce chipsets never return a 1 here
	//VMWare is forced to PIO by the vendor ID.

	for (timeout = 10000; timeout > 0; timeout--) {
		KeStallExecutionProcessor(1);
		//read back the 1 to verify reset
		if (readUSHORT(0x4A) & 0x8000) break;

	}
	if (timeout <= 0) {
		//still turn off the reset line
		writeUSHORT(0x4A, 0x0000);
		DOUT(DBG_ERROR, ("CORB Reset 1 timeout"));
		//don't fall back to PIO.
		//goto hda_use_pio_interface;
	}

	//then write a 0 and read back the 0 to verify a clear
	writeUSHORT(0x4A, 0x0000);
	for (timeout = 10000; timeout > 0; timeout--) {
		KeStallExecutionProcessor(1);

		if ((readUSHORT(0x4A) & 0x8000) == 0x0) break;				
	}
	if (timeout <= 0) {
		DOUT(DBG_ERROR, ("CORB Reset 0 timeout, Falling back to PIO"));
		goto hda_use_pio_interface;
	}
	
	//4. reset CORBWP to zero
	writeUSHORT (0x48,0);
	CorbBuffer.BufferPointer = 1; //always points to next free entries

	//Setup RIRB:
	//1. memory address
	writeULONG (0x50, RirbBuffer.AlignedLogicalAddress.LowPart);
	if (is64OK){
		writeULONG (0x54, RirbBuffer.AlignedLogicalAddress.HighPart);
	}
	else {
		writeULONG (0x54, 0);
	}

	//2. rirb number of entries (each entries is 8 bytes)
	rirbSzCap = readUCHAR (0x5E) & 0xF0;
	if (rirbSzCap  & 0x40){
		//max rirb size is 256 entries
		DOUT (DBG_SYSINFO, ("rirb size 256 entries"));
		RirbBuffer.NumberOfEntries = 256;
		writeUCHAR (0x5E, rirbSzCap | 0x2);
	} else if (rirbSzCap & 0x20){
		//max rirb size is 16 entries
		DOUT (DBG_SYSINFO, ("rirb size 16 entries"));
		RirbBuffer.NumberOfEntries = 16;
		writeUCHAR (0x5E, rirbSzCap | 0x1);
	} else if (rirbSzCap & 0x10){
		//max rirb size is 2 entries
		DOUT (DBG_SYSINFO, ("rirb size 2 entries"));
		RirbBuffer.NumberOfEntries = 2;
		writeUCHAR (0x5E, rirbSzCap | 0x0);
	} else {
		//rirb not supported, need to use PIO
		DOUT (DBG_ERROR, ("RIRB only supports PIO"))
		goto hda_use_pio_interface;
	}

	//3. reset RIRB write pointer to 0th entries
	writeUSHORT (0x58, 0x8000);
	KeStallExecutionProcessor(10);
	
	//4. clear RIRB response count
	writeUSHORT(0x5A, 0);

	//5. disable RIRB interrupts
	writeUSHORT(0x5C, 0);
	RirbBuffer.BufferPointer = 1; //always points to next free entries

	//Set DMA Position Buffer physical address
	writeULONG (0x70, DmaPosBuffer.AlignedLogicalAddress.LowPart);
	if (is64OK){
		writeULONG (0x74, DmaPosBuffer.AlignedLogicalAddress.HighPart);
	}
	else {
		writeULONG (0x74, 0);
	}

	if (Settings.useDmaPos){
		// turn on dma position transfer
		writeULONG (0x70, DmaPosBuffer.AlignedLogicalAddress.LowPart | 0x1);
	}


	KeStallExecutionProcessor(10);
	
	//Start CORB and RIRB.
	//All DMA buffers should be zeroed when allocated
	//I think the HDA controller will also zero the memory on 1st start 
	writeUCHAR (0x4C, 0x2);

	//wait for CORBRUN to read back as 1
	for (timeout = 10000; timeout > 0; timeout--) {
		KeStallExecutionProcessor(1);
		if ((readUCHAR(0x4C) & 0x2) != 0) break;				
	} if (timeout <= 0) {
		DOUT(DBG_ERROR, ("CORB Run timeout, Falling back to PIO"));
		goto hda_use_pio_interface;
	}

	writeUCHAR (0x5C, 0x2);

	//wait for RIRBRUN to read back as 1
	for (timeout = 10000; timeout > 0; timeout--) {
		KeStallExecutionProcessor(1);
		if ((readUCHAR(0x5C) & 0x2) != 0) break;				
	} if (timeout <= 0) {
		DOUT(DBG_ERROR, ("RIRB Run timeout, Falling back to PIO"));
		goto hda_use_pio_interface;
	}

	communication_type = HDA_CORB_RIRB;

	//Find codecs on the link.
	//check codecs enumerated in STATESTS first if available

	//TODO: rewrite without the gotos!
	if(statests == 0) {
		if (Settings.allowBlindProbe) {
			goto blind_probe;
		} else {
			DOUT (DBG_SYSINFO, ("STATESTS reported 0 codecs and AllowBlindProbe is 0, trying PIO"));
			goto hda_use_pio_interface;
		}
	}
	
	DOUT (DBG_SYSINFO, ("Probing codecs found in STATESTS with CORB/RIRB"));
	statestsCodecCandidates = 0;

	for(codec_number = 0; codec_number < 16; codec_number++) {

		if (((statests >> codec_number) & 1) == 0)
			continue;
		statestsCodecCandidates++;
		
		ntStatus = TryInitializeCodecSlot(codec_number, "CORB/RIRB");

	}
	DOUT (DBG_SYSINFO, ("STATESTS reported %d codecs, initialized %d", statestsCodecCandidates, codecCount));

	if (codecCount > 0){
		DOUT (DBG_SYSINFO, ("Initialized %d codecs", codecCount));
		return STATUS_SUCCESS;
    }

	if (!Settings.allowBlindProbe) {
		DOUT (DBG_SYSINFO, ("No codecs initialized from STATESTS, skipping blind probe on CORB/RIRB"));
		goto hda_use_pio_interface;
	}

blind_probe:

	DOUT (DBG_SYSINFO, ("Probing codecs by CORB/RIRB blind"));

	//If we haven't found anything yet, resort to blindly trying to reset each codec
	for (codec_number = 0; codec_number < 16; codec_number++) {
		
		//send codec reset command (Realtek needs it before it will respond to IDs?)
		//there won't be a response
		hda_send_verb(codec_number, 1, 0x7ff, 0);

		//stall for at least 477 clocks for codec reset turnaround
		KeStallExecutionProcessor(500);		
		
		ntStatus = TryInitializeCodecSlot(codec_number, "CORB/RIRB");
	}
	if (codecCount == 0){
		//if we got to last codec and no codecs were successfully initialized
		DOUT (DBG_ERROR, ("No codecs found by blind probing thru CORB/RIRB, falling back to PIO"));
	} else if (codecCount > 0){
		DOUT (DBG_SYSINFO, ("Initialized %d codecs", codecCount));
		return STATUS_SUCCESS;
    }
	
hda_use_pio_interface:

	DOUT (DBG_SYSINFO, ("Using Immediate Command Interface."));
	communication_type = HDA_PIO;

	//stop CORB and RIRB:
	//Clear CORBRST and RIRBRST if they're on (if that timed out)
	if(readUSHORT (0x4A)) writeUSHORT (0x4A, 0);
	if(readUSHORT (0x58)) writeUSHORT (0x58, 0);

	//clear CORBRUN bits
	writeUCHAR (0x4C, 0x0);
	//wait for CORBRUN to read back as 0
	for (timeout = 10000; timeout > 0; timeout--) {
		KeStallExecutionProcessor(1);
		if ((readUSHORT(0x4C)  & 0x2) == 0x0) break;				
	}
	
	//clear RIRBRUN
	writeUCHAR (0x5C, 0x0);
	//wait for RIRBRUN to read back as 0
	for (timeout = 10000; timeout > 0; timeout--) {
		KeStallExecutionProcessor(1);
		if ((readUSHORT(0x5C) & 0x2) == 0x0) break;				
	}
	//Optionally clear pending RIRB interrupt status bits.
	if(readUCHAR (0x5D) & 1) writeUCHAR (0x5D, 0x1);

	//if Statests != 0 then probe codecs we know about
	if (statests != 0){
		DOUT (DBG_SYSINFO, ("Probing codecs found in STATESTS with PIO"));
		statestsCodecCandidates = 0;

		for(codec_number = 0; codec_number < 16; codec_number++) {

			if (((statests >> codec_number) & 1) == 0)
				continue;
			statestsCodecCandidates++;

			ntStatus = TryInitializeCodecSlot(codec_number, "PIO");

		}
		DOUT (DBG_SYSINFO, ("STATESTS reported %d codecs, initialized %d", statestsCodecCandidates, codecCount));

		if (codecCount > 0){
			DOUT (DBG_SYSINFO, ("Initialized %d codecs", codecCount));
			return STATUS_SUCCESS;
		}
	}

	//Otherwise probe codecs blindly if allowed
	if (!Settings.allowBlindProbe) {
		DOUT (DBG_SYSINFO, ("Skipping blind probe on PIO (AllowBlindProbe is 0)"));
		return STATUS_UNSUCCESSFUL;
	}

	DOUT (DBG_SYSINFO, ("Probing codecs by PIO blind"));
	for (codec_number = 0; codec_number < 16; codec_number++) {
		
		//send codec reset command, there won't be a response
		hda_send_verb(codec_number, 1, 0x7ff, 0);
		
		//wait 1ms
		KeStallExecutionProcessor(1000);

		ntStatus = TryInitializeCodecSlot(codec_number, "PIO");
	}
	if (codecCount == 0){
			//if we got to last codec and no responses from any of them
			DOUT (DBG_ERROR, ("No codecs found by blind probing on PIO. Giving up."));
			return STATUS_UNSUCCESSFUL;
		}
	else if (codecCount > 0){
		DOUT (DBG_SYSINFO, ("Initialized %d codecs", codecCount));
		return STATUS_SUCCESS;
    } else {        
        DOUT (DBG_ERROR, ("Initialization of HDA Codecs failed."));
		return STATUS_UNSUCCESSFUL;
    }
}

/*****************************************************************************
 * CAdapterCommon::TryInitializeCodecSlot
 *****************************************************************************/
STDMETHODIMP
CAdapterCommon::TryInitializeCodecSlot(
	IN UCHAR codec_number,
	IN PCSTR interfaceName
)
{	
	if (codecCount >= ARRAY_COUNT(pCodecs) || codec_number > 15) {
		DOUT(DBG_ERROR, ("Too many codecs found! %d %d",
			codecCount, codec_number));
		return STATUS_UNSUCCESSFUL;
	}
	
	// read vendor ID from this codec slot
	ULONG codec_id = hda_send_verb(codec_number, 0, 0xF00, 0);

	DOUT (DBG_SYSINFO, ("Codec %d response 0x%X", codec_number, codec_id));

	if((codec_id == 0x0) || (codec_id == 0xFFFFFFFF) 
		|| (codec_id == STATUS_UNSUCCESSFUL)) {
		return STATUS_UNSUCCESSFUL;
	}

	DOUT (DBG_SYSINFO, ("HDA: Codec %d VID/PID: %08X %s communication interface",
	codec_number, codec_id, interfaceName));
	
	//create and initialize codec object
	HDA_Codec* pCodec = 
		new(NonPagedPool) HDA_Codec(Settings.useSPDIF, Settings.useAltOut, codec_number, pci_sid, this);

	if (!pCodec){
		DOUT(DBG_ERROR, ("Could not create codec object!"));
		return STATUS_INSUFFICIENT_RESOURCES;
	}
	
	pCodecs[codecCount++] = pCodec;
	NTSTATUS status = pCodec->InitializeCodec();
	
	if (!NT_SUCCESS(status)) {
		// If initialization failed, clear the codec slot then keep trying other codecs
		codecCount--;
		pCodecs[codecCount] = NULL;
		delete pCodec;
		return STATUS_UNSUCCESSFUL;
	}
	
	//save codec hardware IDs in device key for display in control panel object
	NTSTATUS registryStatus = WriteHardwareIdsToRegistry(pCodec);
	if (!NT_SUCCESS(registryStatus)) {
		DOUT(DBG_ERROR, (
			"Unable to save HDA hardware IDs to the device registry key: 0x%08X",
			registryStatus));
	}
	return status;
}



/*****************************************************************************
 * CAdapterCommon::WriteHardwareIdsToRegistry
 *
 * Records controller IDs in the device key and codec IDs below
 * \Codecs\<codec address>\<codec ID>.  The address level provides a stable
 * location for a codec if the enumeration order changes.
 *****************************************************************************/
STDMETHODIMP
CAdapterCommon::WriteHardwareIdsToRegistry(
	IN HDA_Codec* Codec
)
{
	PREGISTRYKEY DeviceKey = NULL;
	PREGISTRYKEY CodecsKey = NULL;
	PREGISTRYKEY CodecAddressKey = NULL;
	PREGISTRYKEY CodecKey = NULL;
	ULONG Disposition;
	NTSTATUS Status;
	WCHAR CodecIdName[9];
	WCHAR CodecAddressName[3];

	if (Codec == NULL) {
		return STATUS_INVALID_PARAMETER;
	}
	
	//Device Key is under HKLM\Enum\PCI\<device ID string>
	Status = Registry::OpenDeviceKey(&DeviceKey, m_pDeviceObject, TRUE, KEY_ALL_ACCESS);
	if (!NT_SUCCESS(Status)) {
		goto Exit;
	}
	
	//write controller ven, dev, susbystem IDs;
	//already in the device key as the device string though
	Status = Registry::WriteDword(DeviceKey, L"ControllerVendorId", pci_ven);
	if (!NT_SUCCESS(Status)) goto Exit;
	Status = Registry::WriteDword(DeviceKey, L"ControllerDeviceId", pci_dev);
	if (!NT_SUCCESS(Status)) goto Exit;
	Status = Registry::WriteDword(DeviceKey, L"ControllerSubsystemId", pci_sid);
	if (!NT_SUCCESS(Status)) goto Exit;

	Status = Registry::OpenSubKey(DeviceKey, L"Codecs", KEY_ALL_ACCESS, &CodecsKey, &Disposition);
	if (!NT_SUCCESS(Status)) {
		goto Exit;
	}
	
	//codec IDs are saved in subtree Codecs\<codec address on bus>\<codec vendor and device ID>
	//like Codecs\01\10EC15AD

	_snwprintf(CodecAddressName, ARRAY_COUNT(CodecAddressName), L"%02X", Codec->GetCodecAddress());
	CodecAddressName[ARRAY_COUNT(CodecAddressName) - 1] = L'\0';
	Status = Registry::OpenSubKey(CodecsKey, CodecAddressName, KEY_ALL_ACCESS, &CodecAddressKey, &Disposition);
	if (!NT_SUCCESS(Status)) {
		goto Exit;
	}

	_snwprintf(CodecIdName, ARRAY_COUNT(CodecIdName), L"%08X", Codec->GetCodecId());
	CodecIdName[ARRAY_COUNT(CodecIdName) - 1] = L'\0';
	Status = Registry::OpenSubKey(CodecAddressKey, CodecIdName, KEY_ALL_ACCESS, &CodecKey, &Disposition);
	if (!NT_SUCCESS(Status)) {
		goto Exit;
	}
	
	//write codec's vendor, device, & subsystem IDs.
	//Todo: Log more topology info and read config verb overrides back
	Status = Registry::WriteDword(CodecKey, L"VendorId", Codec->GetCodecVendorId());
	if (!NT_SUCCESS(Status)) goto Exit;
	Status = Registry::WriteDword(CodecKey, L"DeviceId", Codec->GetCodecDeviceId());
	if (!NT_SUCCESS(Status)) goto Exit;
	Status = Registry::WriteDword(CodecKey, L"SubsystemId", Codec->GetCodecSubsystemId());

Exit: //cleanup
	if (CodecKey) CodecKey->Release();
	if (CodecAddressKey) CodecAddressKey->Release();
	if (CodecsKey) CodecsKey->Release();
	if (DeviceKey) DeviceKey->Release();
	return Status;
}


//***End of pageable code!********************************************************
//everything above this must have PAGED_CODE ();
#pragma code_seg() 

// Check headphone connection status for all codecs
STDMETHODIMP_(void) CAdapterCommon::hda_check_headphone_connection_change(void) {
	//TODO: schedule as a periodic task DPC
	//and make sure to clean up correctly on driver unload!
	for (int i = 0; i < codecCount; i++) {
		if (pCodecs[i] != NULL) {
			pCodecs[i]->check_headphone_connection_change();
		}
	}
}


// Check if (all) codecs support the requested sample rate
STDMETHODIMP_(UCHAR) CAdapterCommon::is_supported_sample_rate
(ULONG sample_rate, BOOLEAN Capture)
{
	if (codecCount == 0) {
		return FALSE;
	}
	for (int i = 0; i < codecCount; i++) {
		if (    pCodecs[i] == NULL 
			|| !pCodecs[i]->is_supported_sample_rate(sample_rate, Capture)) {
			return FALSE;
		}
	}
	return TRUE;
}

// Return the intersected supported PCM format list across active codecs.
STDMETHODIMP_(void) CAdapterCommon::hda_get_supported_formats(BOOLEAN isInput, PHDA_FORMAT_LIST pFormats) {
	if (!pFormats) {
		return;
	}
	if (codecCount == 0) {
		HDA_Codec::BuildFormatListFromCaps(0, pFormats);
		return;
	}

	ULONG combined_rate_mask = 0x7FF;
	ULONG combined_depth_mask = 0x1F0000;
	BOOLEAN any_codec = FALSE;

	for (int i = 0; i < codecCount; i++) {
		if (pCodecs[i] == NULL) {
			continue;
		}
		// For input, only intersect codecs that actually have input paths
		// (e.g. skip HDMI-only codecs that have no ADC).
		if (isInput && pCodecs[i]->get_sample_capabilities(TRUE) == 0) {
			continue;
		}
		HDA_FORMAT_LIST codec_fmt;
		pCodecs[i]->get_supported_formats(isInput, &codec_fmt);
		combined_rate_mask  &= codec_fmt.sample_rate_mask;
		combined_depth_mask &= codec_fmt.bit_depth_mask;
		any_codec = TRUE;
	}

	if (!any_codec && isInput) {
		// No codec reported input paths; fall back to output capabilities
		hda_get_supported_formats(FALSE, pFormats);
		return;
	}

	HDA_Codec::BuildFormatListFromCaps(combined_rate_mask | combined_depth_mask, pFormats);
}


/*****************************************************************************
 * CAdapterCommon::hda_send_verb
 *****************************************************************************
	Send a verb to the HD Audio codec, return its response in the return value
	Returns 0 on communication failure (and prints a debug message). 

*/

STDMETHODIMP_(ULONG)
CAdapterCommon::hda_send_verb
(ULONG codec, ULONG node, ULONG verb, ULONG command)
{
	//DOUT (DBG_PRINT, ("[CAdapterCommon::hda_send_verb]"));

	//TODO: check sizes of components passed in
	//note that verbs and parameters are variable length so verbs are left aligned in the fields here
	//verbs which take a 16 bit payload will be shifted left like verb 2h will be verb 0x200 in this code. 

	//TODO: check for unsolicited responses and maybe schedule a DPC to deal with them
	//TODO: check for responses with high bit set (those are the errors)
	//TODO: i will need an implementation of send_verb with a callback
	//maybe take more than one verb at once w/o blocking
	
	KIRQL oldirql;
	ULONG response = 0;
	ULONG response_ex = 0;
	BOOLEAN valid = FALSE;
	BOOLEAN unsolicited = FALSE;
	ULONG value = ((codec<<28) | (node<<20) | (verb<<8) | (command));

	//DOUT (DBG_SYSINFO, ("Write codec verb 0x%X position %d", value, CorbBuffer.BufferPointer));

	if( (communication_type != HDA_CORB_RIRB) && (communication_type != HDA_PIO) ){
		DOUT (DBG_ERROR, ("\nHDA Communication in Error State\n"));
		return 0;
	}
	//take mutex
	ExAcquireFastMutex(&VerbMutex);

	if (communication_type == HDA_CORB_RIRB) {			
		//CORB/RIRB interface

		//get current rirb pointer temp
		USHORT expected_rirb = readUSHORT (0x58);
		//write verb
		WRITE_REGISTER_ULONG(CorbBuffer.AlignedVirtualAddress + (CorbBuffer.BufferPointer), value); 
		//move write pointer
		writeUSHORT(0x48, CorbBuffer.BufferPointer);

		//wait for RIRB pointer to increment/wrap
		for (ULONG ticks = 0; ticks < 600; ++ticks) {
			KeStallExecutionProcessor(10);
			if (readUSHORT (0x58) != expected_rirb) {

				//acquire spin lock
				KeAcquireSpinLock(&RirbLock, &oldirql);
					valid = TRUE;
					//read response. each response is 8 bytes long but only the lower 4 bytes are from the codec
					response_ex = READ_REGISTER_ULONG (RirbBuffer.AlignedVirtualAddress + (RirbBuffer.BufferPointer * 2) +1);
					unsolicited = ((response_ex & 0x10) == 0x10);
					response = READ_REGISTER_ULONG (RirbBuffer.AlignedVirtualAddress + (RirbBuffer.BufferPointer * 2));
					//move RIRB pointer **only if we got a response**
					//TODO: if we have unsolicited responses on there may be more than 1 difference
					//between last read and last written
					RirbBuffer.BufferPointer++;
					if (RirbBuffer.BufferPointer == RirbBuffer.NumberOfEntries) {
						RirbBuffer.BufferPointer = 0;
					}
				KeReleaseSpinLock(&RirbLock, oldirql);

				break;
				} 
		}

		//move corb pointer (unconditionally)
		CorbBuffer.BufferPointer++;
		if(CorbBuffer.BufferPointer == CorbBuffer.NumberOfEntries) {
			CorbBuffer.BufferPointer = 0;
		}

	} else if (communication_type == HDA_PIO){		
		//Immediate command interface

		//clear Immediate Result Valid bit
		writeUSHORT(0x68, 0x2);
		//write verb
		writeULONG(0x60, value);
		//start verb transfer
		writeUSHORT(0x68, 0x1);

		//poll for response
		for (ULONG ticks = 0; ticks < 600; ++ticks) {
			KeStallExecutionProcessor(10);
			//wait for Immediate Result Valid bit = set and Immediate Command Busy bit = clear
			if ((readUSHORT(0x68) & 0x3) == 0x2) {
				valid = TRUE;
				//clear Immediate Result Valid bit
				writeUSHORT(0x68, 0x2);
				response = readULONG(0x64);
				break;
			}
		}
	}

	//release mutex
	ExReleaseFastMutex(&VerbMutex);

	if (!valid){
		//there was no response after 6 ms
		DOUT (DBG_ERROR, ("\nSend_Codec_Verb TIMEOUT: Codec %d verb 0x%X position %d",
			codec, value, CorbBuffer.BufferPointer));
	}
	if (unsolicited){
			DOUT (DBG_ERROR, ("\nUnexpected Unsolicited Response: response 0x%X EX 0x%X",
			response, response_ex));
	}
	//return response whatever it is. single point of exit
	return response;
}

/*****************************************************************************
 * CAdapterCommon::hda_send_raw_verb
 *****************************************************************************
 * Unpacks a raw 32-bit HDA verb command ([31:28] codec, [27:20] node/indirect,
 * [19:8] verb, [7:0] payload) and sends it via hda_send_verb.
 */
STDMETHODIMP_(ULONG)
CAdapterCommon::hda_send_raw_verb(ULONG rawVerb)
{
	ULONG codec   = (rawVerb >> 28) & 0x0F;
	ULONG node    = (rawVerb >> 20) & 0xFF; // preserves bit 27 (indirect NID)
	ULONG verb    = (rawVerb >> 8)  & 0xFFF;
	ULONG payload = rawVerb & 0xFF;

	return hda_send_verb(codec, node, verb, payload);
}

/*****************************************************************************
 * CAdapterCommon::SetDeviceInterface
 *****************************************************************************
 * Stores a registered device interface symbolic link name for cleanup.
 */
STDMETHODIMP_(void)
CAdapterCommon::SetDeviceInterface(IN PUNICODE_STRING SymbolicLinkName)
{
	PAGED_CODE();

	if (m_bDeviceInterfaceRegistered) {
		IoSetDeviceInterfaceState(&m_DeviceInterfaceName, FALSE);
		RtlFreeUnicodeString(&m_DeviceInterfaceName);
		RtlZeroMemory(&m_DeviceInterfaceName, sizeof(m_DeviceInterfaceName));
		m_bDeviceInterfaceRegistered = FALSE;
	}

	if (SymbolicLinkName != NULL && SymbolicLinkName->Buffer != NULL) {
		m_DeviceInterfaceName = *SymbolicLinkName;
		m_bDeviceInterfaceRegistered = TRUE;
	}
}

#pragma code_seg("PAGE")
/*****************************************************************************
 * CAdapterCommon::ApplyInitVerbsFromRegistry
 *****************************************************************************
 * Reads optional REG_DWORD count "InitVerbs" (max 255) and decimal-numbered
 * "Init0000".."Init0254" values from DriverKey\Settings and executes each
 * packed 32-bit HDA verb after normal codec initialization.
 */
STDMETHODIMP_(void)
CAdapterCommon::ApplyInitVerbsFromRegistry(void)
{
	PAGED_CODE();

	ULONG Verbs[256];
	ULONG VerbCount = 0;
	ULONG i;
	NTSTATUS Status;

	Status = Registry::ReadInitVerbs(m_pDeviceObject, Verbs, ARRAY_COUNT(Verbs), &VerbCount);
	if (!NT_SUCCESS(Status)) {
		if (Status != STATUS_OBJECT_NAME_NOT_FOUND) {
			DOUT(DBG_ERROR, ("ApplyInitVerbsFromRegistry: ReadInitVerbs failed 0x%08X", Status));
		}
		return;
	}

	if (VerbCount == 0) {
		return;
	}

	DOUT(DBG_SYSINFO, ("ApplyInitVerbsFromRegistry: Executing %d override verb(s)", VerbCount));
	for (i = 0; i < VerbCount; i++) {
		ULONG resp = hda_send_raw_verb(Verbs[i]);
		DOUT(DBG_SYSINFO, ("  InitVerb[%d]: 0x%08X -> 0x%08X", i, Verbs[i], resp));
	}
}
#pragma code_seg()

/*****************************************************************************
 * CAdapterCommon::MixerRegWrite()
 *****************************************************************************
 * Writes a mixer register.
 */
STDMETHODIMP_(void)
CAdapterCommon::MixerRegWrite
(
    IN      BYTE    index,
    IN      BYTE    Value
)
{

	//DOUT (DBG_PRINT, ("[CAdapterCommon::MixerRegWrite]"));
	//DOUT (DBG_PRINT, ("trying to write %d to %d", Value, index));

    if (index >= DSP_MIX_MAXREGS) return;
    if (index == DSP_MIX_PCSPEAKER_MUTE) Value = Value ? 1 : 0;
    MixerSettings[index] = Value;

    // only hit the hardware if we're in an acceptable power state
    if( m_PowerState <= PowerDeviceD1 ) {
        switch(index) {
        case DSP_MIX_MASTERVOLIDX_L:
        case DSP_MIX_MASTERVOLIDX_R:
            // Volume values for the master channels are 5-bit (<< by 3) and mute in the LSB
            hda_set_gain(FALSE, 0, Value & 0xF8, (index - DSP_MIX_MASTERVOLIDX_L) + 1, Value & 1);
            break;

        case DSP_MIX_VOICEVOLIDX_L:
        case DSP_MIX_VOICEVOLIDX_R:
            // Wave/PCM playback volume
            hda_set_gain(FALSE, HDA_OUTPUT_NODE, Value & 0xF8, (index - DSP_MIX_VOICEVOLIDX_L) + 1, Value & 1);
            break;

        case DSP_MIX_CDVOLIDX_L:
        case DSP_MIX_CDVOLIDX_R:
            // CD Audio volume
            hda_set_gain(TRUE, HDA_PIN_CD, Value & 0xF8, (index - DSP_MIX_CDVOLIDX_L) + 1, Value & 1);
            hda_set_analog_cd_passthrough(TRUE, (Value & 0xF8) >> 1);
            break;

        case DSP_MIX_LINEVOLIDX_L:
        case DSP_MIX_LINEVOLIDX_R:
            // Line In volume
            hda_set_gain(TRUE, HDA_PIN_LINE_IN, Value & 0xF8, (index - DSP_MIX_LINEVOLIDX_L) + 1, Value & 1);
            break;

        case DSP_MIX_MICVOLIDX:
            // Microphone volume (mono, ch 3 = both channels)
            hda_set_gain(TRUE, HDA_PIN_MIC_IN, Value & 0xF8, 3, Value & 1);
            break;

        case DSP_MIX_INGAINIDX_L:
        case DSP_MIX_INGAINIDX_R:
            // Master record gain (InGain: 2 bits 0..3; 0 is minimum unmuted gain, not mute)
            hda_set_gain(TRUE, 0, ((Value & 0x03) + 1) * 63, (index - DSP_MIX_INGAINIDX_L) + 1, FALSE);
            break;

        case DSP_MIX_OUTGAINIDX_L:
        case DSP_MIX_OUTGAINIDX_R:
            // Master output gain
            hda_set_gain(FALSE, 0, (Value & 0x03) * 85, (index - DSP_MIX_OUTGAINIDX_L) + 1, FALSE);
            break;

        case DSP_MIX_OUTMIXIDX:
            // Analog passthrough into lineout mixer
            // Bit 1: CD Right, Bit 2: CD Left
            {
                BOOLEAN cd_enable = (Value & ((1 << MIXBIT_CD_LINEOUT_R) | (1 << MIXBIT_CD_LINEOUT_L))) != 0;
                hda_set_analog_cd_passthrough(cd_enable, 0x40);
            }
            break;

        case DSP_MIX_ADCMIXIDX_L:
        case DSP_MIX_ADCMIXIDX_R:
            // Recording Source Selection
            if (Value & (1 << MIXBIT_MIC_WAVEIN)) {
                hda_set_input_source(HDA_PIN_MIC_IN);
            } else if (Value & ((1 << MIXBIT_LINEIN_WAVEIN_L) | (1 << MIXBIT_LINEIN_WAVEIN_R))) {
                hda_set_input_source(HDA_PIN_LINE_IN);
            } else if (Value & ((1 << MIXBIT_CD_WAVEIN_L) | (1 << MIXBIT_CD_WAVEIN_R))) {
                hda_set_input_source(HDA_PIN_CD);
            }
            break;

        default:
            break;
        }
        if (index == DSP_MIX_PCSPEAKER_GAIN || index == DSP_MIX_PCSPEAKER_MUTE ||
            index == DSP_MIX_MASTERVOLIDX_L || index == DSP_MIX_MASTERVOLIDX_R) {
            ApplyPcSpeakerMix();
        }
#if (DBG)
		if ((index == 20) && (debug_kludge == 1)){
			//Terrible Kludge to reset the codec
			//and dump the codec config to the console
			//when the Master Volume, then Treble sliders are moved in Audio Properties
			//(in that order)
			InitHDAController();

		}
#endif
    }

	debug_kludge = index;
}

/*****************************************************************************
 * CAdapterCommon::MixerRegRead()
 *****************************************************************************
 * Reads a mixer register.
 */
STDMETHODIMP_(BYTE)
CAdapterCommon::MixerRegRead
(
    IN      BYTE    Index
)
{
	//DOUT (DBG_PRINT, ("[CAdapterCommon::MixerRegRead]"));
	//DOUT (DBG_PRINT, ("read from mixer reg %d: %d", Index, MixerSettings[Index]));

    if(Index < DSP_MIX_MAXREGS)
    {
        return MixerSettings[Index];
    }

    return 0;
}

/*****************************************************************************
 * CAdapterCommon::MixerReset()
 *****************************************************************************
 * Resets the mixer
 */
STDMETHODIMP_(void)
CAdapterCommon::MixerReset (void)
{

	DOUT (DBG_PRINT, ("[CAdapterCommon::MixerReset]"));
    // Seed all cache entries before restoration can trigger hardware updates.
    RtlZeroMemory(MixerSettings, sizeof(MixerSettings));
    for (ULONG i = 0; i < SIZEOF_ARRAY(DefaultMixerSettings); ++i)
        MixerSettings[DefaultMixerSettings[i].RegisterIndex] = DefaultMixerSettings[i].RegisterSetting;
    RestoreMixerSettingsFromRegistry();
    ApplyPcSpeakerMix();
}

/*****************************************************************************
 * CAdapterCommon::AcknowledgeIRQ()
 *****************************************************************************
 * Acknowledge any interrupt request
 */
HDA_INTERRUPT_TYPE CAdapterCommon::AcknowledgeIRQ()
{
    ULONG intsts = readULONG(0x24);
	
	/*
	* Bits in INTSTS:
	* 31 = global interrupt (OR of all other bits)
	* 30 = controller interrupt
	* 0..29 = stream engines 0-29
	*/

	if (intsts == 0xFFFFFFFFUL) {
		//Device glitch, MMIO Bus Error or controller shut down.
		DOUT(DBG_PRINT, ("**Glitch IRQ"));
        return HDAINT_NONE;
    }
	if (! (intsts & (1UL << 31))){
		//IRQ is NOT ours unless GIS=1
		return HDAINT_NONE;
	}
 
	HDA_INTERRUPT_TYPE result = HDAINT_NONE;

    // Stream interrupts
    ULONG streamMask = intsts & 0x3FFFFFFF; // bits 0-29

    for (UCHAR stream = 0; stream < 30; ++stream) {
		    if (streamMask & (1UL << stream)) {

				UCHAR sdsts = readUCHAR(HDA_STREAMBASE(stream) + 3);

				if (sdsts) {
					// Acknowledge only asserted bits
					writeUCHAR(HDA_STREAMBASE(stream) + 3, sdsts);

					// If this is not a stream we manage, quiesce it
					if (   (stream != FirstOutputStream) 
						&& (stream != FirstInputStream) ) {						
						UCHAR ctl = readUCHAR(HDA_STREAMBASE(stream) + 0);
						ctl &= ~(SDCTL_RUN | SDCTL_IE);
						writeUCHAR(HDA_STREAMBASE(stream) + 0, ctl);
						DOUT(DBG_PRINT, ("Unexpected Stream %d IRQ: INTSTS=%08lX", 
							stream, intsts));
					}

				result = HDAINT_STREAM;
			}
        }
    }

    //Controller interrupts if GIS bit 30 is on
	if (intsts & (1UL << 30)) {
		
		//RIRB
		UCHAR rirbsts = readUCHAR(0x5D);
		if (rirbsts & 0x05) { // response interrupt or overrun
			writeUCHAR(0x5D, rirbsts);
			if (result == HDAINT_NONE)
				result = HDAINT_CONTROLLER;
		}

		//CORB Fatal Error
		UCHAR corbsts = readUCHAR(0x4D);
		if (corbsts & 0x01) { // memory error
			writeUCHAR(0x4D, corbsts);
			if (result == HDAINT_NONE)
				result = HDAINT_CONTROLLER;
		}

		//STATESTS
		USHORT statests = readUSHORT(0x0E);
		if (statests) { //link status change
			writeUSHORT(0x0E, statests);
			if (result == HDAINT_NONE)
				result = HDAINT_CONTROLLER;
		}
	}

	if (result == HDAINT_NONE) {
        // GIS was set but nothing decoded; claim to avoid spinning
        DOUT(DBG_PRINT, ("Unexpected IRQ: INTSTS=%08lX", intsts));
        return HDAINT_CONTROLLER;
    }

    return result;
}

/*****************************************************************************
 * CAdapterCommon::ResetController()
 *****************************************************************************
 * Resets the controller.
 */
STDMETHODIMP
CAdapterCommon::ResetController (void)
{
    NTSTATUS ntStatus = STATUS_UNSUCCESSFUL;

	DOUT (DBG_PRINT, ("[CAdapterCommon::ResetController]"));

	hda_stop_stream(TRUE);

	hda_stop_stream(FALSE);

	ntStatus = InitHDAController();

    return ntStatus;
}

/*****************************************************************************
 * CAdapterCommon::RestoreMixerSettingsFromRegistry()
 *****************************************************************************
 * Restores the mixer settings based on settings stored in the registry.
 */
STDMETHODIMP
CAdapterCommon::RestoreMixerSettingsFromRegistry  (void)
{
    PREGISTRYKEY    DriverKey = NULL;
    PREGISTRYKEY    SettingsKey = NULL;

    _DbgPrintF(DEBUGLVL_VERBOSE,("[RestoreMixerSettingsFromRegistry]"));
    
    NTSTATUS ntStatus = Registry::OpenDeviceKey(
		&DriverKey, m_pDeviceObject, FALSE, KEY_ALL_ACCESS);

    if(NT_SUCCESS(ntStatus))
    {
        ULONG           Disposition;

        ntStatus = Registry::OpenSubKey(DriverKey, L"Settings", KEY_ALL_ACCESS,
                                      &SettingsKey, &Disposition);
        if(NT_SUCCESS(ntStatus))
        {
            if(Disposition == REG_CREATED_NEW_KEY)
            {
                // copy default settings
                for(ULONG i = 0; i < SIZEOF_ARRAY(DefaultMixerSettings); i++)
                {
                    MixerRegWrite( DefaultMixerSettings[i].RegisterIndex,
                                   DefaultMixerSettings[i].RegisterSetting );
                }
            } else
            {
                for(UINT i = 0; i < SIZEOF_ARRAY(DefaultMixerSettings); i++)
                {
                    ULONG Value;
                    ntStatus = Registry::ReadDword(SettingsKey, DefaultMixerSettings[i].KeyName, &Value);
                    if (NT_SUCCESS(ntStatus)) {
                        MixerRegWrite(DefaultMixerSettings[i].RegisterIndex, BYTE(Value));
                    } else {
                        MixerRegWrite(DefaultMixerSettings[i].RegisterIndex,
                                      DefaultMixerSettings[i].RegisterSetting);
                    }
                }
            }

            // release the settings key
            SettingsKey->Release();
        }

        // release the driver key
        DriverKey->Release();

    }

    return ntStatus;
}

/*****************************************************************************
 * CAdapterCommon::SaveMixerSettingsToRegistry()
 *****************************************************************************
 * Saves the mixer settings to the registry.
 */
STDMETHODIMP
CAdapterCommon::SaveMixerSettingsToRegistry (void)
{
    PREGISTRYKEY    DriverKey = NULL;
    PREGISTRYKEY    SettingsKey = NULL;

    _DbgPrintF(DEBUGLVL_VERBOSE,("[SaveMixerSettingsToRegistry]"));

	if(MixerSettings == NULL || DefaultMixerSettings == NULL) {
		return STATUS_UNSUCCESSFUL;
	}
    
    NTSTATUS ntStatus = Registry::OpenDeviceKey(&DriverKey, m_pDeviceObject, FALSE, KEY_ALL_ACCESS);
    if(! NT_SUCCESS(ntStatus) || DriverKey == NULL) {
		return STATUS_UNSUCCESSFUL;
    }
    ntStatus = Registry::OpenSubKey(DriverKey, L"Settings", KEY_ALL_ACCESS,
                                  &SettingsKey, NULL);
    if(! NT_SUCCESS(ntStatus) || SettingsKey == NULL) {
		DriverKey->Release();
		return STATUS_UNSUCCESSFUL;
	}
    // loop through all mixer settings
    for(UINT i = 0; i < SIZEOF_ARRAY(DefaultMixerSettings); i++) {
		//ignore out of bounds mixer settings
		ULONG reg = DefaultMixerSettings[i].RegisterIndex;
		if (reg >= DSP_MIX_MAXREGS){
			DOUT (DBG_ERROR, ("Out of bounds mixer setting! %d",reg));
			continue;
		}

        ntStatus = Registry::WriteDword(SettingsKey, DefaultMixerSettings[i].KeyName,
                                      ULONG(MixerSettings[reg]));
        if(!NT_SUCCESS(ntStatus)) {
			break;
        }
	}

	// release the settings key
	SettingsKey->Release();

    // release the driver key
    DriverKey->Release();

    return ntStatus;
}

/*****************************************************************************
 * CAdapterCommon::ProgramDataFormat
 *****************************************************************************
 * Programs the sample rate & parameters for an input or output stream 
 * If the rate cannot be programmed, the routine returns STATUS_UNSUCCESSFUL.
 */
STDMETHODIMP CAdapterCommon::ProgramDataFormat
(
    IN  DWORD           dwSampleRate,
	IN  USHORT			Channels,
	IN  USHORT			BitDepth,
	IN  BOOLEAN         Input
)
{
    PAGED_CODE ();

	ULONG status = 0;
	DOUT (DBG_PRINT, ("[CAdapterCommon::ProgramDataFormat]"));
	DOUT (DBG_PRINT, ("rate:%d ch:%d bitdepth:%d %s",
		dwSampleRate, Channels, BitDepth, Input ? "Input" : "Output"));

	//validate parameters
	if(dwSampleRate < 8000){
		DOUT (DBG_PRINT, ("bad rate"));
		return STATUS_UNSUCCESSFUL;
	}
	if((Channels == 0) || (Channels > 2)){
		DOUT (DBG_PRINT, ("bad channels"));
		return STATUS_UNSUCCESSFUL;
	}
	if( (BitDepth != 8) 
		&& (BitDepth != 16) 
		&& (BitDepth != 20) 
		&& (BitDepth != 24) 
		&& (BitDepth != 32)){
		DOUT (DBG_PRINT, ("bad bit depth"));
		return STATUS_UNSUCCESSFUL;
	}
	//set sample rate on all codecs

	for (int i = 0; i < codecCount; i++) {
		if (pCodecs[i] != NULL) {
			status = pCodecs[i]->ProgramDataFormat(dwSampleRate, Channels, BitDepth, Input);
			if(!NT_SUCCESS(status))
				return status;
		}
	}
	// if that's ok, set stream data format
	USHORT StreamBase = Input ? InputStreamBase : OutputStreamBase;
	writeUSHORT( StreamBase + 0x12, 
		return_sound_data_format(dwSampleRate, Channels, BitDepth));

    DOUT (DBG_VSR, ("Samplerate changed to %d.", dwSampleRate));

	// Size of BDL buffer chunks has to be changed by rebuilding the stream descriptor

    return STATUS_SUCCESS;
}

/*****************************************************************************
 * CAdapterCommon::PowerChangeState()
 *****************************************************************************
 * Change power state for the device.
 */
STDMETHODIMP_(void)
CAdapterCommon::PowerChangeState
(
    IN      POWER_STATE     NewState
)
{
    UINT i;

    _DbgPrintF( DEBUGLVL_VERBOSE, ("[CAdapterCommon::PowerChangeState]"));

    // is this actually a state change??
    if( NewState.DeviceState != m_PowerState )
    {
        // switch on new state
        switch( NewState.DeviceState )
        {
            case PowerDeviceD0:
                // Insert your code here for entering the full power state (D0).
                // This code may be a function of the current power state.  Note that
                // property accesses such as volume and mute changes may occur when
                // the device is in a sleep state (D1-D3) and should be cached in
                // the driver to be restored upon entering D0.  However, it should
                // also be noted that new miniport and new streams will only be
                // attempted at D0 (portcls will place the device in D0 prior to the
                // NewStream call).
				_DbgPrintF(DEBUGLVL_VERBOSE,("  Entering D0 from D%d",ULONG(m_PowerState)-ULONG(PowerDeviceD0)));

                // Save the new state.  This local value is used to determine when to cache
                // property accesses and when to permit the driver from accessing the hardware.

				//Re-init the codec if coming from D2 or D3

				if((ULONG(m_PowerState)-ULONG(PowerDeviceD0)) >= 2){

					//take codecs out of shutdown
					for (i = 0; i < codecCount; i++) {
						if(pCodecs[i] != NULL){
							pCodecs[i]->shutdown(FALSE);
						}
					}

					InitHDAController();
				}

				m_PowerState = PowerDeviceD0;
				// restore mixer settings
				for(i = 0; i < DSP_MIX_MAXREGS; i++)
                {
                    if( i != DSP_MIX_MICVOLIDX )
                    {
                        MixerRegWrite( BYTE(i), MixerSettings[i] );
                    }
                }

				m_PowerState = NewState.DeviceState;
                break;

            case PowerDeviceD1:
                // This sleep state is the lowest latency sleep state with respect to the
                // latency time required to return to D0.  The driver can still access
                // the hardware in this state if desired.  If the driver is not being used
                // an inactivity timer in portcls will place the driver in this state after
                // a timeout period controllable via the registry.
				m_PowerState = NewState.DeviceState;
				_DbgPrintF(DEBUGLVL_VERBOSE,("  Entering D%d",ULONG(m_PowerState)-ULONG(PowerDeviceD0)));
                break;
                
            case PowerDeviceD2:
                // This is a medium latency sleep state.  In this state the device driver
                // cannot assume that it can touch the hardware so any accesses need to be
                // cached and the hardware restored upon entering D0 (or D1 conceivably).

				//TODO: actually put the hardware into a lower power state here
				StopAllStreamPolling();

				//put all codecs in shutdown (not ok to touch the hardware)
				for (i = 0; i < codecCount; i++) {
					if(pCodecs[i] != NULL){
						pCodecs[i]->shutdown(TRUE);
					}
				}

				m_PowerState = NewState.DeviceState;
				_DbgPrintF(DEBUGLVL_VERBOSE,("  Entering D%d",ULONG(m_PowerState)-ULONG(PowerDeviceD0)));
				break;
                
            case PowerDeviceD3:
                // This is a full hibernation state and is the longest latency sleep state.
                // The driver cannot access the hardware in this state and must cache any
                // hardware accesses and restore the hardware upon returning to D0 (or D1).

				//TODO: actually put the hardware into a lower power state here
				StopAllStreamPolling();
                
                // Save the new state.
                m_PowerState = NewState.DeviceState;

				//put all codecs in shutdown (not ok to touch the hardware)
				for (i = 0; i < codecCount; i++) {
					if(pCodecs[i] != NULL){
						pCodecs[i]->shutdown(TRUE);
					}
				}

                _DbgPrintF(DEBUGLVL_VERBOSE,("  Entering D%d",ULONG(m_PowerState)-ULONG(PowerDeviceD0)));
                break;
    
            default:
                _DbgPrintF(DEBUGLVL_VERBOSE,("  Unknown Device Power State"));
                break;
        }
    }
}

/*****************************************************************************
 * CAdapterCommon::QueryPowerChangeState()
 *****************************************************************************
 * Query to see if the device can
 * change to this power state
 */
STDMETHODIMP
CAdapterCommon::QueryPowerChangeState
(
    IN      POWER_STATE     NewStateQuery
)
{
    _DbgPrintF( DEBUGLVL_TERSE, ("[CAdapterCommon::QueryPowerChangeState]"));

    // Check here to see of a legitimate state is being requested
    // based on the device state and fail the call if the device/driver
    // cannot support the change requested.  Otherwise, return STATUS_SUCCESS.
    // Note: A QueryPowerChangeState() call is not guaranteed to always preceed
    // a PowerChangeState() call.

    return STATUS_SUCCESS;
}

/*****************************************************************************
 * CAdapterCommon::QueryDeviceCapabilities()
 *****************************************************************************
 * Called at startup to get the caps for the device.  This structure provides
 * the system with the mappings between system power state and device power
 * state.  This typically will not need modification by the driver.
 * 
 */
STDMETHODIMP
CAdapterCommon::
QueryDeviceCapabilities
(
    IN      PDEVICE_CAPABILITIES    PowerDeviceCaps
)
{
    _DbgPrintF( DEBUGLVL_TERSE, ("[CAdapterCommon::QueryDeviceCapabilities]"));

    return STATUS_SUCCESS;
}

/*****************************************************************************
 * InterruptServiceRoutine()
 *****************************************************************************
 * ISR. must be __cdecl
 */

NTSTATUS InterruptServiceRoutine
(
    IN      PINTERRUPTSYNC  InterruptSync,
    IN      PVOID           DynamicContext
)
{	
	//no printing in an ISR
    //_DbgPrintF( DEBUGLVL_TERSE, ("***[CAdapterCommon::InterruptServiceRoutine]"));
	
	// if the AdapterCommon object isn't inited yet we really shouldn't even be here
	// but it's possible this is happening when loading onto a shared IRQ after startup

    if (!DynamicContext) {
		return STATUS_UNSUCCESSFUL;
	}
	if (!InterruptSync) {
		return STATUS_UNSUCCESSFUL;
	}

    CAdapterCommon *that = (CAdapterCommon *) DynamicContext;

    // ACK the ISR. note we don't have any direct access to CAdapterCommon, gotta use the pointer
	// todo: call Service from a DPC fallback if the IRQ does not appear to be firing properly

    // get out of here immediately if it's not our IRQ
	HDA_INTERRUPT_TYPE irqType = that->AcknowledgeIRQ();
	if(irqType == HDAINT_NONE) {
		that->m_IrqNoneCount++;
		return STATUS_UNSUCCESSFUL;
	} else if (irqType != HDAINT_STREAM) {
		that->m_IrqCtrlCount++;
		return STATUS_SUCCESS; //without queuing the DPC
	}
	that->m_IrqStreamCount++;

    if(!(that->m_pServiceGroupWave)){
		return STATUS_UNSUCCESSFUL;
	}

    //
    // Make sure there is a wave port driver.
    //
    if (that->m_pPortWave) {
        //
        // Tell it it needs to do some work.
        //
        that->m_pPortWave->Notify(that->m_pServiceGroupWave);
    }
    return STATUS_SUCCESS;
}

//stop stream and clear all stream registers
STDMETHODIMP CAdapterCommon::hda_stop_stream (BOOLEAN In) {
	NTSTATUS ntStatus = STATUS_SUCCESS;

	DOUT (DBG_PRINT, ("[CAdapterCommon::hda_stop_stream] %s ", In ? "input" : "output"));

	USHORT StreamBase = In ? InputStreamBase : OutputStreamBase;
    
	//for first output stream: turn off IOC IRQs, disable the Run bit
	writeUCHAR(StreamBase + 0x00, 0x00);
	ULONG ticks = 0;
	while(ticks++ < 40) {
		//wait till the run bit reads 0 to confirm it has stopped
		//should be within 40 us
		KeStallExecutionProcessor(1);
		if((readUCHAR(StreamBase + 0x00) & SDCTL_RUN )== 0x0 ) {
			break;
		}
	}
	if((readUCHAR(StreamBase + 0x00) & SDCTL_RUN ) == SDCTL_RUN) {
		DOUT (DBG_ERROR, ("HDA: can not stop stream"));
		ntStatus = STATUS_TIMEOUT;
	}
 
	//reset stream registers
	writeUCHAR(StreamBase + 0x00, 0x01);
	ticks = 0;
	while(ticks++ < 10) {
		KeStallExecutionProcessor(1);
		if((readUCHAR(StreamBase + 0x00) & 0x1)==0x1) {
			break;
		}
	}
	if((readUCHAR(StreamBase + 0x00) & 0x1)==0x0) {
		DOUT (DBG_ERROR, ("HDA: can not start resetting stream"));
	}
	KeStallExecutionProcessor(5);
	writeUCHAR(StreamBase + 0x00, 0x00);
	ticks = 0;
	while(ticks++<10) {
		KeStallExecutionProcessor(1);
			if((readUCHAR(StreamBase + 0x00) & 0x1)==0x0) {
			break;
		}
	}
	if((readUCHAR(StreamBase + 0x00) & 0x1)==0x1) {
		DOUT (DBG_ERROR, ("HDA: can not stop resetting stream"));
		ntStatus = STATUS_TIMEOUT;
	}
	KeStallExecutionProcessor(5);

	//clear error bits
	writeUCHAR(StreamBase + 0x03, 0x1C);
	if (m_bPollingMode) {
		StopStreamPolling(In);
	}
	DOUT (DBG_SYSINFO, ("HDA: IRQ counts (stream=%lu ctrl=%lu none=%lu)",
		m_IrqStreamCount, m_IrqCtrlCount, m_IrqNoneCount));
    return ntStatus;
}

// Start playing or capturing from first Input or Output stream
STDMETHODIMP_(void) CAdapterCommon::hda_start_sound(BOOLEAN In) {
	DOUT (DBG_PRINT, ("[CAdapterCommon::hda_start_sound] %s ", In ? "input" : "output"));

	USHORT StreamBase = In ? InputStreamBase : OutputStreamBase;  

	DOUT (DBG_SYSINFO, ("HDA: starting output stream pos %s %d",
		In ? "input" : "output", readULONG(StreamBase + 0x04)));
	m_IrqStreamCount = 0;
	m_IrqCtrlCount = 0;
	m_IrqNoneCount = 0;
	//
    // Make sure there is a wave port driver.
    //
    if (m_pPortWave) {
        // Tell it it needs to do some work.
        m_pPortWave->Notify(m_pServiceGroupWave);
		
		if (In) {
			//tag with input stream tag, no other options
			writeUCHAR(StreamBase + 0x02, (HDA_INPUT_STREAM_TAG << 4) | 0x0);
		} else {
			//tag with output stream tag, set stream to output if it is bidi
			writeUCHAR(StreamBase + 0x02, (HDA_OUTPUT_STREAM_TAG << 4) | 0x8);
		}

		if (m_bPollingMode) {
			// Start stream without BDL IOC interrupts; timer DPC will service it
			writeUCHAR(StreamBase + 0x00, SDCTL_RUN);
			StartStreamPolling(In);
		} else {
			// Start stream with BDL IOC interrupts
			writeUCHAR(StreamBase + 0x00, 0x06);
		}
    } else {
		DOUT (DBG_ERROR, ("Can't start stream: no wave port!"));
	}

}

//stop stream but do not clear the registers
STDMETHODIMP_(void) CAdapterCommon::hda_stop_sound(BOOLEAN In) {

	USHORT StreamBase = In ? InputStreamBase : OutputStreamBase;

	DOUT (DBG_PRINT, ("[CAdapterCommon::hda_stop_sound] %s pos %d",
		In ? "input" : "output", readULONG(StreamBase + 0x04)));

	writeUCHAR(StreamBase + 0x00, 0x00);
	ULONG ticks = 0;
	while(ticks++ < 40) {
		//wait till the run bit reads 0 to confirm it has stopped
		//should be within 40 us
		KeStallExecutionProcessor(1);
		if((readUCHAR(StreamBase + 0x00) & 0x2)==0x0) {
			break;
		}
	}
	if((readUCHAR(StreamBase + 0x00) & 0x2)==0x2) {
		DOUT (DBG_ERROR, ("HDA: can not stop stream"));
	}
	if (m_bPollingMode) {
		StopStreamPolling(In);
	}
	DOUT (DBG_SYSINFO, ("HDA: stopped stream pos %d (IRQ stream=%lu ctrl=%lu none=%lu)",
		readULONG(StreamBase + 0x04), m_IrqStreamCount, m_IrqCtrlCount, m_IrqNoneCount));
}


STDMETHODIMP_(ULONG) CAdapterCommon::hda_get_actual_stream_position(BOOLEAN In) {

	USHORT StreamBase = In ? InputStreamBase : OutputStreamBase;
	USHORT stream_id = In ? FirstInputStream : FirstOutputStream; // stream 4 for most chipsets	
	
	if (Settings.useDmaPos){
		ULONG dpos = *(ULONG *)(((UCHAR *)DmaPosBuffer.AlignedVirtualAddress) + (stream_id * 8));
		ULONG lpos = readULONG(StreamBase + 0x04);

		//check if DMA position buffer is moving or if it's stuck at 0
		//TODO: dpos ever updating from 0 is not sufficient to confirm it works all the time
		// but IS sufficient to detect emulators with no support for dpos
		if (dpos != 0) {
			bad_dpos_count = 0;
			return dpos;
		} else if ((dpos == 0) && (lpos != 0)){
			//LPIB is moving but DMA isn't
			if (++bad_dpos_count > 9){
				DOUT (DBG_ERROR, ("DMA position buffer not working, falling back to LPIB"));
				Settings.useDmaPos = FALSE;
				return lpos;
			}
			return dpos;
		} else {
			return 0;
		}
	} else {
		//using LPIB
		return readULONG(StreamBase + 0x04);
	}
}

// Set gain for all audio codecs
STDMETHODIMP_(void) CAdapterCommon::hda_set_gain(BOOLEAN isInput, ULONG pathType, ULONG gain, UCHAR ch, BOOLEAN mute) {
	for (int i = 0; i < codecCount; i++) {
		if (pCodecs[i] != NULL) {
			pCodecs[i]->set_gain(isInput, pathType, gain, ch, mute);
		}
	}
}

STDMETHODIMP_(void) CAdapterCommon::hda_set_input_source(ULONG pathType) {
	for (int i = 0; i < codecCount; i++) {
		if (pCodecs[i] != NULL) {
			pCodecs[i]->set_input_source(pathType);
		}
	}
}

STDMETHODIMP_(void) CAdapterCommon::hda_set_analog_cd_passthrough(BOOLEAN enable, UCHAR gain) {
	for (int i = 0; i < codecCount; i++) {
		if (pCodecs[i] != NULL) {
			pCodecs[i]->set_analog_cd_passthrough(enable, gain);
		}
	}
}

// Sets up the Stream Descriptor for a channel
// to use the appropriate Buffer Descriptor List
// Must be called evry time the stream descriptor has been reset
// which is on stream creation, and every time the stream write pointer
// has been reset by clearing the Stream Descriptor.
// which you have to do to reset the Play pointer to zero.

STDMETHODIMP CAdapterCommon::hda_setup_stream_descriptor(
	PDMACHANNEL DmaChannel,
	IN  USHORT  entries,
	IN  BOOLEAN in	
	) {

	HDA_DMA_COMMON_BUFFER Bdl = in ? InputBdl : OutputBdl; 
	USHORT StreamBase = in ? InputStreamBase : OutputStreamBase;

	ULONG i = 0;
	NTSTATUS ntStatus = STATUS_SUCCESS;

	DOUT (DBG_PRINT, ("[CAdapterCommon::hda_setup_stream_descriptor]"));

	if (m_PowerState > PowerDeviceD1) {
		DOUT (DBG_ERROR, ("Device in low power state D%d, not ok to touch it", m_PowerState));
		return STATUS_POWER_STATE_INVALID;
	}

	if (!DmaChannel || !StreamBase) {
		return STATUS_INVALID_PARAMETER;
	}

	if (entries == 0) {
		DOUT(DBG_ERROR, ("no BDL entries created"));
		return STATUS_UNSUCCESSFUL;
	}

	ULONG audBufSize = DmaChannel->BufferSize();

	//set registers on stream descriptor
	writeULONG(StreamBase + 0x18, Bdl.AlignedLogicalAddress.LowPart);
	writeULONG(StreamBase + 0x1C, Bdl.AlignedLogicalAddress.HighPart);
	writeULONG(StreamBase + 0x08, audBufSize);
	writeUSHORT(StreamBase + 0x0C, (USHORT)(entries - 1)); //there are entries-1 entries in buffer

	//clear pending codec interrupts once, we do not care
	UCHAR rirbsts = readUCHAR(0x5D);
	DOUT(DBG_SYSINFO, ("rirb sts %X",rirbsts));
	writeUCHAR(0x5D, 0x5);
	
	if (!m_bPollingMode) {
		//global interrupt enable
		setULONGBit(0x20, 1UL << 31 );
		//enable interrupts from the stream
		setULONGBit(0x20, 1UL << (in ? FirstInputStream : FirstOutputStream) );
	}

	// Memory Fence: Ensures all flushes are globally visible 
	// before the ISR/DPC returns
	if (g_bHasClFlush) {    
		__asm { _emit 0x0F // MFENCE
			    _emit 0xAE
				_emit 0xF0
		}
	}
	// wait for Play state to actually start the stream though.
	
    return ntStatus;
}



/**
 * hda_setup_bdl
 *
 * Populates a HD Audio Buffer Descriptor List (BDL) for a WaveCyclic audio buffer.
 *
 * @param bdl_table         Pointer to contiguous memory holding the BDL array.

 * @param physical_address  Base physical address of the contiguous audio buffer.
 * @param audBufSize Total size of the audio buffer in bytes (multiple of 4096).
 * @param sample_rate       Audio sample rate (e.g., 44100, 48000).
 * @param bit_depth         Bits per sample (e.g., 16, 24, 32).
 * @param channels          Number of audio channels (e.g., 2).
 * @param target_interval_ms Target interrupt interval in milliseconds (e.g., 10).
 *
 * @return Total number of BDL entries populated, or 0 on error.
 */
STDMETHODIMP_(USHORT) CAdapterCommon::hda_setup_bdl(
	PDMACHANNEL    DmaChannel, 
	BOOLEAN        in,
    ULONG          sample_rate,
    USHORT          bit_depth,
    USHORT          channels,
    ULONG          target_interval_ms
){	

	ULONG i = 0;
	HDA_DMA_COMMON_BUFFER Bdl = in ? InputBdl : OutputBdl; 

	DOUT (DBG_PRINT, ("[CAdapterCommon::hda_setup_bdl]"));

	if (m_PowerState > PowerDeviceD1) {
		DOUT (DBG_ERROR, ("Device in low power state D%d, not ok to touch it", m_PowerState));
		return 0;
	}

	//sanity checks 1
	if (   !DmaChannel
		|| (sample_rate < 8000) || (bit_depth < 8) 
		|| (channels <= 0) || (channels > 8)
		|| (target_interval_ms == 0)
		) {
		DOUT (DBG_ERROR, ("invalid parameters"));
		return 0;
	}

	PHDA_BDL_ENTRY bdl_table = (PHDA_BDL_ENTRY)Bdl.AlignedVirtualAddress;

	//get the physical and virtual address pointers from the dma channel object
	PHYSICAL_ADDRESS physical_address = DmaChannel->PhysicalAddress();
	PVOID BufVirtualAddress = DmaChannel->SystemAddress();
	ULONG audBufSize = DmaChannel->BufferSize();
	
	// sanity checks 2
	if (!bdl_table || !BufVirtualAddress || !audBufSize) {
		DOUT (DBG_ERROR, ("invalid DmaChannel"));
		return 0;
	}

	//round up bit depth to nearest frame size
	if (bit_depth <= 8) bit_depth = 8;
	else if (bit_depth <= 16) bit_depth = 16;
	else if (bit_depth <= 32) bit_depth = 32;
	else {
		DOUT (DBG_ERROR, ("bit depth too high"));
		return 0;
	}

    ULONG bytes_per_frame = 0;
    ULONG bytes_per_sec = 0;
    ULONG target_chunk_bytes = 0;
    ULONG aligned_chunk_bytes = 0;
    ULONG current_offset = 0;
    USHORT entry_count = 0;

    // 1. Calculate frame size and PCM byte rate
    bytes_per_frame = (bit_depth / 8) * channels;

	DOUT(DBG_ERROR, ("bytes per frame %d", bytes_per_frame));
    if (bytes_per_frame == 0) {
		DOUT(DBG_ERROR, ("null frame size"));
        return 0;
    }

    bytes_per_sec = sample_rate * bytes_per_frame;
	DOUT(DBG_ERROR, ("bytes per sec %d", bytes_per_sec));

    // 2. Calculate raw target bytes drained in target_interval_ms (10ms)
    //    target = (bytes_per_sec * target_interval_ms) / 1000
    target_chunk_bytes = (ULONG)(((ULONGLONG)bytes_per_sec * target_interval_ms) / 1000);
	DOUT(DBG_ERROR, ("target chunk bytes %d", target_chunk_bytes));

    // 3. Align chunk size to requirement
    aligned_chunk_bytes = target_chunk_bytes & ~(HDA_ALIGNMENT_REQUIREMENT - 1);
	DOUT(DBG_ERROR, ("aligned chunk bytes %d", aligned_chunk_bytes));

    //    Ensure aligned_chunk_bytes is an exact multiple of PCM frame size
    if (aligned_chunk_bytes % bytes_per_frame != 0) {
        aligned_chunk_bytes -= (aligned_chunk_bytes % bytes_per_frame);
    }

    // Fallback safeguard: enforce at least cache line size
    if (aligned_chunk_bytes < HDA_ALIGNMENT_REQUIREMENT) {
        aligned_chunk_bytes = HDA_ALIGNMENT_REQUIREMENT;
        // Align up to frame boundary if necessary
        if (aligned_chunk_bytes % bytes_per_frame != 0) {
            aligned_chunk_bytes += (bytes_per_frame - (aligned_chunk_bytes % bytes_per_frame));
        }
    }

	DOUT(DBG_ERROR, ("aligned chunk bytes again %d", aligned_chunk_bytes));

    // 4. Fill BDL Entries
    while (current_offset < audBufSize) {
        ULONG remaining_bytes = audBufSize - current_offset;
        ULONG current_chunk_bytes = aligned_chunk_bytes;

        if (entry_count >= HDA_MAX_BDL_ENTRIES) {
            // Out of BDL slots
			DOUT(DBG_ERROR, ("out of BDL slots %d", entry_count));
            return 0;
        }

        // If remaining space is less than 1.5x chunk size, absorb it into the last entry
        if (remaining_bytes < (aligned_chunk_bytes + (aligned_chunk_bytes / 2))) {
            current_chunk_bytes = remaining_bytes;
        }

        // Compute physical address for this chunk
        ULONGLONG chunk_phys_addr = physical_address.QuadPart + current_offset;

        // Double check alignment rule on start address
        if ((chunk_phys_addr & (HDA_ALIGNMENT_REQUIREMENT - 1)) != 0) {
			DOUT(DBG_ERROR, ("Misalignment"))
            return 0; // Misaligned physical address
        }

        bdl_table[entry_count].AddressLow  = (ULONG)(chunk_phys_addr & 0xFFFFFFFFUL);
        bdl_table[entry_count].AddressHigh = (ULONG)((chunk_phys_addr >> 32) & 0xFFFFFFFFUL);
        bdl_table[entry_count].LengthBytes = current_chunk_bytes;
        bdl_table[entry_count].Flags       = HDA_BDL_IOC_ENABLE; // Set IOC for every chunk

        current_offset += current_chunk_bytes;
        entry_count++;

        // If we absorbed the remainder, we're done
        if (current_chunk_bytes == remaining_bytes) {
            break;
        }
    }

	//DOUT(DBG_SYSINFO, ("BDL set up"));
	
	//Flush BDL out of cache to RAM
	//to be sure controller will read correct data.
	CacheLineFlush(Bdl.RawVirtualAddress, Bdl.RawLength);

    return entry_count;
}

STDMETHODIMP_(void) CAdapterCommon::CacheLineFlush(PVOID Destination, ULONG ByteCount){
	// Manual Cache Invalidation for AMD 6xx-9xx Coherency..
	// KeFlushIoBuffers is defined to nothing in the NT DDK so do this with asm
	if (g_bHasClFlush) {        
        // We use a 64-byte stride (standard x86 cache line size)
		ULONG_PTR start = (ULONG_PTR)Destination & ~((ULONG_PTR)63);
		ULONG_PTR end = ((ULONG_PTR)Destination + ByteCount + 63) & ~((ULONG_PTR)63);
	    for (ULONG_PTR p = start; p < end; p += 64) {
		    __asm {
			    mov eax, p
                _emit 0x0F // CLFLUSH [eax]
	            _emit 0xAE
		        _emit 0x38
			}
		}
		// Memory Fence: Ensures all flushes are globally visible 
		// before the ISR/DPC returns
		__asm {
		    _emit 0x0F // MFENCE
		    _emit 0xAE
		    _emit 0xF0
		}
	}
}

//
// Headphone jack polling: schedules a DPC that creates a kernel work item
//

STDMETHODIMP_(void) CAdapterCommon::JackPollDpcRoutine(
    KDPC*,
    PVOID DeferredContext,
    PVOID,
    PVOID
)
{
    CAdapterCommon* self = (CAdapterCommon*)DeferredContext;
    if (!self)
        return;

    if (self->JackPollingStopping || !self->JackPollingEnabled)
        return;

    if (InterlockedCompareExchange(&self->JackPollWorkQueued, 1, 0) != 0)
        return;

    KeClearEvent(&self->JackPollWorkerIdleEvent);
	
	//IoQueueWorkItem is missing from Win98
	//so we must use ExQueueWorkItem which isn't safe if the device unloads under it
	//this is one reason PortCls is NOT safe for USB
	ExQueueWorkItem(&self->JackPollWorkItem, DelayedWorkQueue);
}

STDMETHODIMP_(void) CAdapterCommon::JackPollWorker(PVOID Context)
{
    CAdapterCommon* self = (CAdapterCommon*)Context;

    if (!self->JackPollingStopping) {
        self->hda_check_headphone_connection_change();
    }

    InterlockedExchange(&self->JackPollWorkQueued, 0);
	KeSetEvent(&self->JackPollWorkerIdleEvent, IO_NO_INCREMENT, FALSE);
	
}


STDMETHODIMP CAdapterCommon::StartJackPolling()
{
    if (InterlockedExchange(&JackPollingEnabled, 1) == 1)
        return STATUS_UNSUCCESSFUL;

    JackPollingStopping = 0;
    KeInitializeEvent(&JackPollWorkerIdleEvent, NotificationEvent, TRUE);

    KeInitializeTimer(&JackPollTimer);
    KeInitializeDpc(&JackPollDpc, JackPollDpcRoutine, this);

	ExInitializeWorkItem(&JackPollWorkItem, JackPollWorker, (PVOID) this);

	hda_check_headphone_connection_change();

    LARGE_INTEGER due;
    due.QuadPart = -2500000;

    KeSetTimerEx(&JackPollTimer, due, 250, &JackPollDpc);

    DOUT(DBG_SYSINFO,("Headphone Jack Polling Started"));
	return STATUS_SUCCESS;
}

STDMETHODIMP_(void) CAdapterCommon::StopJackPolling()
{
    if (InterlockedExchange(&JackPollingEnabled, 0) == 0)
        return;

    InterlockedExchange(&JackPollingStopping, 1);

    BOOLEAN wasSet = KeCancelTimer(&JackPollTimer);
    KeRemoveQueueDpc(&JackPollDpc);

    LARGE_INTEGER timeout;
    timeout.QuadPart = -10 * 1000 * 1000; // 1 sec

    NTSTATUS st = KeWaitForSingleObject(&JackPollWorkerIdleEvent, Executive, KernelMode, FALSE, &timeout);

    DOUT(DBG_SYSINFO, ("WDMHDA: HP polling STOP (wasSet=%lu wait=0x%08lX)", wasSet ? 1UL : 0UL, st));

	//delete the work queue item??
}

/*****************************************************************************
 * Stream Polling (10ms timer DPC fallback when no IRQ or PollingMode=1)
 *****************************************************************************/
STDMETHODIMP_(void) CAdapterCommon::StreamPollDpcRoutine(
	KDPC*,
	PVOID DeferredContext,
	PVOID,
	PVOID
)
{
	CAdapterCommon* self = (CAdapterCommon*)DeferredContext;
	if (!self) {
		return;
	}

	if (!self->m_bStreamPollTimerActive || self->m_PollingActiveStreams == 0) {
		return;
	}

	if (self->m_pPortWave && self->m_pServiceGroupWave) {
		self->m_pPortWave->Notify(self->m_pServiceGroupWave);
	}
}

STDMETHODIMP_(void) CAdapterCommon::StartStreamPolling(IN BOOLEAN In)
{
	KIRQL oldIrql;
	ULONG mask = In ? 0x02UL : 0x01UL;

	KeAcquireSpinLock(&StreamPollLock, &oldIrql);
	m_PollingActiveStreams |= mask;
	if (!m_bStreamPollTimerActive) {
		m_bStreamPollTimerActive = TRUE;
		LARGE_INTEGER due;
		due.QuadPart = -100000; // 10ms in 100ns relative units
		KeSetTimerEx(&StreamPollTimer, due, 10, &StreamPollDpc);
	}
	KeReleaseSpinLock(&StreamPollLock, oldIrql);
}

STDMETHODIMP_(void) CAdapterCommon::StopStreamPolling(IN BOOLEAN In)
{
	KIRQL oldIrql;
	BOOLEAN cancelTimer = FALSE;
	ULONG mask = In ? 0x02UL : 0x01UL;

	KeAcquireSpinLock(&StreamPollLock, &oldIrql);
	m_PollingActiveStreams &= ~mask;
	if (m_PollingActiveStreams == 0 && m_bStreamPollTimerActive) {
		m_bStreamPollTimerActive = FALSE;
		cancelTimer = TRUE;
	}
	KeReleaseSpinLock(&StreamPollLock, oldIrql);

	if (cancelTimer) {
		KeCancelTimer(&StreamPollTimer);
		KeRemoveQueueDpc(&StreamPollDpc);
	}
}

STDMETHODIMP_(void) CAdapterCommon::StopAllStreamPolling(void)
{
	KIRQL oldIrql;
	BOOLEAN cancelTimer = FALSE;

	KeAcquireSpinLock(&StreamPollLock, &oldIrql);
	m_PollingActiveStreams = 0;
	if (m_bStreamPollTimerActive) {
		m_bStreamPollTimerActive = FALSE;
		cancelTimer = TRUE;
	}
	KeReleaseSpinLock(&StreamPollLock, oldIrql);

	if (cancelTimer) {
		KeCancelTimer(&StreamPollTimer);
		KeRemoveQueueDpc(&StreamPollDpc);
	}
}

STDMETHODIMP_(BOOLEAN) CAdapterCommon::SupportsPcSpeaker()
{
    for (int i = 0; i < codecCount; ++i)
        if (pCodecs[i] && pCodecs[i]->SupportsPcSpeaker()) return TRUE;
    return FALSE;
}

void CAdapterCommon::ApplyPcSpeakerMix()
{
    UCHAR gain[2];
    BOOLEAN mute[2];
    for (int ch = 0; ch < 2; ++ch) {
        BYTE master = MixerSettings[DSP_MIX_MASTERVOLIDX_L + ch];
        gain[ch] = (UCHAR)(((ULONG)MixerSettings[DSP_MIX_PCSPEAKER_GAIN] * (master >> 3) + 15) / 31);
        mute[ch] = (BOOLEAN)(MixerSettings[DSP_MIX_PCSPEAKER_MUTE] || (master & 1) || !(master >> 3));
    }
    for (int i = 0; i < codecCount; ++i) {
        if (pCodecs[i]) pCodecs[i]->SetPcSpeaker(gain[0], gain[1], mute[0], mute[1]);
    }
}



