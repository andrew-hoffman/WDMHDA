/*****************************************************************************
 * miniport.cpp - HDA wave miniport implementation
 *****************************************************************************
 * Copyright (c) 1997-1999 Microsoft Corporation. (Later released under MIT License)
 * Copyright 2025-2026 Drew Hoffman (Released under MIT License)
 */

#include "minwave.h"
#include "registry.h"
#include "mydma.h"


#define STR_MODULENAME "HDAwave: "



#pragma code_seg("PAGE")

/*****************************************************************************
 * CreateMiniportWaveCyclicHDA()
 *****************************************************************************
 * Creates a cyclic wave miniport object for the HDA adapter.  This uses a
 * macro from STDUNK.H to do all the work.
 */
NTSTATUS
CreateMiniportWaveCyclicHDA
(
    OUT     PUNKNOWN *  Unknown,
    IN      REFCLSID,
    IN      PUNKNOWN    UnknownOuter    OPTIONAL,
    IN      POOL_TYPE   PoolType
)
{
    PAGED_CODE();

    ASSERT(Unknown);

    STD_CREATE_BODY(CMiniportWaveCyclicHDA,Unknown,UnknownOuter,PoolType);
}

/*****************************************************************************
 * MapUsingTable()
 *****************************************************************************
 * Performs a table-based mapping, returning the table index of the indicated
 * value.  -1 is returned if the value is not found.
 */
int
MapUsingTable
(
    IN      ULONG   Value,
    IN      PULONG  Map,
    IN      ULONG   MapSize
)
{
    PAGED_CODE();

    ASSERT(Map);

    for (int result = 0; result < int(MapSize); result++)
    {
        if (*Map++ == Value)
        {
            return result;
        }
    }

    return -1;
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::ProcessResources()
 *****************************************************************************
 * Processes the resource list, setting up helper objects accordingly.
 */
NTSTATUS
CMiniportWaveCyclicHDA::
ProcessResources
(
    IN      PRESOURCELIST   ResourceList
)
{
    PAGED_CODE();

    ASSERT(ResourceList);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::ProcessResources]"));

    //
    // Get counts for the types of resources.
    //
    ULONG   countMemory = ResourceList->NumberOfMemories();
    ULONG   countIRQ    = ResourceList->NumberOfInterrupts();

	//
    // Make sure we have the expected number of resources.
	// 
	NTSTATUS ntStatus = STATUS_SUCCESS;

	if (countMemory < 1) {
        _DbgPrintF(DEBUGLVL_TERSE,("Expected device resources not found!"));
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }
    if (countIRQ < 1) {
        _DbgPrintF(DEBUGLVL_TERSE,("No IRQ resource in wave resource list - polling mode expected"));
    }

	//Create the two DMA channel objects

	//render channel
	ntStatus = CreateDmaChannel(ResourceList, FALSE);
	
	if(!NT_SUCCESS(ntStatus)){
		return ntStatus;
	}

	//capture channel 
	ntStatus = CreateDmaChannel(ResourceList, TRUE);

	if(!NT_SUCCESS(ntStatus)){
		//if capture doesn't succeed, also release the render channel
		if (DmaChannelRender){
			DmaChannelRender->Release();
			DmaChannelRender = NULL;
		}
		return ntStatus;
	}
	
    return ntStatus;
}

NTSTATUS CMiniportWaveCyclicHDA::CreateDmaChannel (
	IN      PRESOURCELIST   ResourceList,
	IN		BOOLEAN			isCapture
)
{
	PAGED_CODE();
	NTSTATUS ntStatus = STATUS_SUCCESS;
	PDMACHANNEL DmaChannel;

	//
    // Create the DMA Channel object.
    //
	PDMACHANNEL	RealChannel; 
    
	ntStatus = Port->NewMasterDmaChannel (&RealChannel,      // OUT DmaChannel
                                          NULL,             // OuterUnknown (opt)
                                          ResourceList,      // ResourceList (opt)
										  MAXLEN_DMA_BUFFER,// MaxLength
                                          TRUE,             // Dma32BitAddresses
                                          FALSE,            // Dma64BitAddresses
                                          MaximumDmaWidth,  // DmaWidth
                                          MaximumDmaSpeed   // DmaSpeed
                                          );

	//PcNewDmaChannel is missing from Win2K DDK so i can't use my own DeviceDescription

    if (!NT_SUCCESS (ntStatus)) {
        DOUT (DBG_ERROR, ("Failed on NewMasterDmaChannel!"));
        return ntStatus;
    }

    //
    // Get the DMA adapter object.
    //
    AdapterObject = RealChannel->GetAdapterObject ();

	//now immediately wrap that IDmaChannel in a wrapper class
	if (NT_SUCCESS(ntStatus)) {
		DmaChannel = new (NonPagedPool, 'myDA') CMyDmaChannel(RealChannel);
		RealChannel->Release(); // Our wrapper holds its own AddRef
    
		if (!DmaChannel) ntStatus = STATUS_INSUFFICIENT_RESOURCES;
	}

	//
    // Allocate the buffer. start MUST be aligned to HDA_ALIGNMENT_REQUIREMENT
	// this may fail or return a smaller buffer than requested
    //

    if (NT_SUCCESS(ntStatus)) {
        ULONG  lDMABufferLength = MAXLEN_DMA_BUFFER;
            
        do {
			ntStatus = DmaChannel->AllocateBuffer(lDMABufferLength,NULL);
			lDMABufferLength -= PAGE_SIZE;
        } while (!NT_SUCCESS(ntStatus) && (lDMABufferLength > (PAGE_SIZE)));

		DOUT (DBG_SYSINFO, ("Allocated DMA buffer of size %d", DmaChannel->AllocatedBufferSize() ));
		DOUT (DBG_SYSINFO, ("Physical address %X", DmaChannel->PhysicalAddress().LowPart ));
		
		//confirm alignment
		if ( (DmaChannel->PhysicalAddress().LowPart & (HDA_ALIGNMENT_REQUIREMENT-1)) != 0) {
			DOUT (DBG_ERROR, ("DMA Buffer not properly aligned!" ));
			ntStatus = STATUS_BUFFER_TOO_SMALL;
		}
    }
	if (NT_SUCCESS(ntStatus)) {
		PVOID pSystemAddress = DmaChannel->SystemAddress();
		ULONG bufferSize = DmaChannel->AllocatedBufferSize();

	} else {
		//
		// Release instantiated objects in case of failure.
		//
		_DbgPrintF(DEBUGLVL_TERSE,("NewMasterDmaChannel Failure %X", ntStatus ));
		if (DmaChannel)
        {
            DmaChannel->Release();
            DmaChannel = NULL;
        }
	}

	//assign to the correct places in the object
	
	if(isCapture) {
		DmaChannelCapture = DmaChannel;
	} else {
		DmaChannelRender = DmaChannel;
	}

	return ntStatus;
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::ValidateFormat()
 *****************************************************************************
 * Validates a wave format.
 */
NTSTATUS
CMiniportWaveCyclicHDA::
ValidateFormat
(
    IN      PKSDATAFORMAT   Format
)
{
    PAGED_CODE();

    ASSERT(Format);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::ValidateFormat]"));
    NTSTATUS ntStatus;

    //
    // A WAVEFORMATEX structure should appear after the generic KSDATAFORMAT
    // if the GUIDs turn out as we expect.
    //
    PWAVEFORMATEX waveFormat = PWAVEFORMATEX(Format + 1);

    //
    // KSDATAFORMAT contains three GUIDs to support extensible format.  The
    // first two GUIDs identify the type of data.  The third indicates the
    // type of specifier used to indicate format specifics.  We are only
    // supporting PCM audio formats that use WAVEFORMATEX.
    //
	// Limiting this to 8000-48000 because Windows's kernel mixer will
	// try to resample anything lower to the highest supported multiple
	// native 8-11khz if even supported by the codec causes problems with buffering
	//
	// Bit depths > 16 bit only supported on Win2k+ and with registry key set

    if  (   (Format->FormatSize >= sizeof(KSDATAFORMAT_WAVEFORMATEX))
        &&  IsEqualGUIDAligned(Format->MajorFormat,KSDATAFORMAT_TYPE_AUDIO)
        &&  IsEqualGUIDAligned(Format->SubFormat,KSDATAFORMAT_SUBTYPE_PCM)
        &&  IsEqualGUIDAligned
            (
                Format->Specifier,
                KSDATAFORMAT_SPECIFIER_WAVEFORMATEX
            )
        &&  (waveFormat->wFormatTag == WAVE_FORMAT_PCM)
        &&  (   (waveFormat->wBitsPerSample == 8) 
				|| (waveFormat->wBitsPerSample == 16)
				|| (Settings.allowHighDepth 
					&& waveFormat->wBitsPerSample <= 32) 
            )
        &&  (   (waveFormat->nChannels == 1) ||
				(waveFormat->nChannels == 2)
				
            )
        &&  (waveFormat->nSamplesPerSec >= 8000)
		&&  (   Settings.allowHighRate ?
					(waveFormat->nSamplesPerSec <= 96000)
				  : 
					(waveFormat->nSamplesPerSec <= 48000)
            )
        )
    {
        ntStatus = STATUS_SUCCESS;
		
		//TODO: this doesn't know the differnce between input and output rates
		if (AdapterCommon->hda_is_supported_sample_rate(waveFormat->nSamplesPerSec)) {
			ntStatus = STATUS_SUCCESS;
		} else {
			_DbgPrintF(DEBUGLVL_VERBOSE, 
				("Codec rejected rate %d", waveFormat->nSamplesPerSec));
			ntStatus = STATUS_UNSUCCESSFUL;
		}

    }

    else {
		_DbgPrintF(DEBUGLVL_VERBOSE, ("Invalid rate parameter"));
        ntStatus = STATUS_INVALID_PARAMETER;
    }

    return ntStatus;
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::NonDelegatingQueryInterface()
 *****************************************************************************
 * Obtains an interface.  This function works just like a COM QueryInterface
 * call and is used if the object is not being aggregated.
 */
STDMETHODIMP
CMiniportWaveCyclicHDA::
NonDelegatingQueryInterface
(
    IN      REFIID  Interface,
    OUT     PVOID * Object
)
{
    PAGED_CODE();

    ASSERT(Object);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::NonDelegatingQueryInterface]"));

    if (IsEqualGUIDAligned(Interface,IID_IUnknown))
    {
        *Object = PVOID(PUNKNOWN(this));
    }
    else
    if (IsEqualGUIDAligned(Interface,IID_IMiniport))
    {
        *Object = PVOID(PMINIPORT(this));
    }
    else
    if (IsEqualGUIDAligned(Interface,IID_IMiniportWaveCyclic))
    {
        *Object = PVOID(PMINIPORTWAVECYCLIC(this));
    }
    else
    {
        *Object = NULL;
    }

    if (*Object)
    {
        //
        // We reference the interface for the caller.
        //
        PUNKNOWN(*Object)->AddRef();
        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_PARAMETER;
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::~CMiniportWaveCyclicHDA()
 *****************************************************************************
 * Destructor.
 */
CMiniportWaveCyclicHDA::
~CMiniportWaveCyclicHDA
(   void
)
{
    PAGED_CODE();

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::~CMiniportWaveCyclicHDA]"));

    if (Port)
    {
        Port->Release();
    }
	if (DmaChannelCapture)
    {
        DmaChannelCapture->Release();
    }

	if (DmaChannelRender)
    {
        DmaChannelRender->Release();
    }

    if (ServiceGroup)
    {
        ServiceGroup->Release();
    }
    if (AdapterCommon)
    {
        AdapterCommon->Release();
    }
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::Init()
 *****************************************************************************
 * Initialize-a the Miniport.
 */
STDMETHODIMP CMiniportWaveCyclicHDA::Init
(
    IN      PUNKNOWN        UnknownAdapter,
    IN      PRESOURCELIST   ResourceList,
    IN      PPORTWAVECYCLIC Port_
)
{
    PAGED_CODE();

    ASSERT(UnknownAdapter);
    ASSERT(ResourceList);
    ASSERT(Port_);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::Init]"));

    //
    // AddRef() is required because we are keeping this pointer.
    //
    Port = Port_;
    Port->AddRef();

    //
    // We want the IAdapterCommon interface on the adapter common object,
    // which is given to us as a IUnknown.  The QueryInterface call gives us
    // an AddRefed pointer to the interface we want.
    //
    NTSTATUS ntStatus =
        UnknownAdapter->QueryInterface
        (
            IID_IAdapterCommon,
            (PVOID *) &AdapterCommon
        );

	Settings = AdapterCommon->GetSettings();

    //
    // We need a service group for notifications.  We will bind all the
    // streams that are created to this single service group.  All interrupt
    // notifications ask for service on this group, so all streams will get
    // serviced.  The PcNewServiceGroup() call returns an AddRefed pointer.
    // The adapter needs a copy of the service group since it is doing the
    // ISR.
    //
    if (NT_SUCCESS(ntStatus))
    {
        ntStatus = PcNewServiceGroup(&ServiceGroup,NULL);
        if (NT_SUCCESS(ntStatus))
        {
            AdapterCommon->SetWaveServiceGroup(ServiceGroup);
        }
    }

    if (NT_SUCCESS(ntStatus))
    {
        ntStatus = ProcessResources(ResourceList);
    }

    if( !NT_SUCCESS(ntStatus) )
    {
        //
        // clean up our mess
        //

        // clean up AdapterCommon
        if( AdapterCommon )
        {
            // clean up the service group
            if( ServiceGroup )
            {
                AdapterCommon->SetWaveServiceGroup(NULL);
                ServiceGroup->Release();
                ServiceGroup = NULL;
            }

            AdapterCommon->Release();
            AdapterCommon = NULL;
        }

        // release the port
        Port->Release();
        Port = NULL;
    }

    return ntStatus;
}

/*****************************************************************************
 * PinDataRangesStream
 *****************************************************************************
 * Structures indicating range of valid format values for streaming pins.
 *
 * NOTE: These are no longer used directly by the filter descriptor.
 * BuildPinDataRanges() copies this template and adjusts MaxBitsPerSample
 * and MaxSampleFrequency based on registry keys and OS version.
 */

static
KSDATARANGE_AUDIO PinDataRangesStreamTemplate =
{
    {
        sizeof(KSDATARANGE_AUDIO),
        0,
        0,
        0,
        STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
        STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM),
        STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)
    },
    2,      // Max number of channels.
    8,      // Minimum number of bits per sample.
    16,     // Maximum number of bits per sample (default, adjusted dynamically).
    8000,   // Minimum rate. 
    48000   // Maximum rate (default, adjusted dynamically).
};

/*****************************************************************************
 * PinDataRangesBridge
 *****************************************************************************
 * Structures indicating range of valid format values for bridge pins.
 */
static
KSDATARANGE PinDataRangesBridge[] =
{
   {
      sizeof(KSDATARANGE),
      0,
      0,
      0,
      STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
      STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG),
      STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE)
   }
};

/*****************************************************************************
 * PinDataRangePointersBridge
 *****************************************************************************
 * List of pointers to structures indicating range of valid format values
 * for bridge pins.
 */
static
PKSDATARANGE PinDataRangePointersBridge[] =
{
    &PinDataRangesBridge[0]
};

/*****************************************************************************
 * MiniportNodes
 *****************************************************************************
 * List of nodes.
 */
static
PCNODE_DESCRIPTOR MiniportNodes[] =
{
    {
        0,                      // Flags
        NULL,                   // AutomationTable
        &KSNODETYPE_ADC,        // Type
        NULL                    // Name
    },
    {
        0,                      // Flags
        NULL,                   // AutomationTable
        &KSNODETYPE_DAC,        // Type
        NULL                    // Name
    }
};

/*****************************************************************************
 * MiniportConnections
 *****************************************************************************
 * List of connections.
 */
static
PCCONNECTION_DESCRIPTOR MiniportConnections[] =
{
    { PCFILTER_NODE,  1,  0,                1 },    // Bridge in to ADC.
    { 0,              0,  PCFILTER_NODE,    0 },    // ADC to stream pin (capture).
    { PCFILTER_NODE,  2,  1,                1 },    // Stream in to DAC.
    { 1,              0,  PCFILTER_NODE,    3 }     // DAC to Bridge.
};

/*****************************************************************************
 * CMiniportWaveCyclicHDA::BuildPinDataRanges()
 *****************************************************************************
 * Builds the pin data ranges, pin descriptors, and filter descriptor
 * dynamically based on registry settings and OS version.
 *
 * Gates:
 *   - 32-bit depth requires BOTH Settings.allowHighDepth AND
 *     Settings.isWin2kOrLater (Win98 cannot handle >16 bit in pin ranges)
 *   - 96 kHz rate requires Settings.allowHighRate
 *     (avoids format negotiation lag when hardware only supports 48 kHz)
 */
void
CMiniportWaveCyclicHDA::BuildPinDataRanges()
{
    PAGED_CODE();

	_DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::BuildPinDataRanges]"));


    //
    // Step 1: Build the streaming pin data range from the template,
    //         adjusting max bit depth and sample rate.
    //
    DynPinDataRangesStream[0] = PinDataRangesStreamTemplate;

    // 32-bit depth: requires both the registry key AND Windows 2000+
    if (Settings.allowHighDepth && Settings.isWin2kOrLater) {
        DynPinDataRangesStream[0].MaximumBitsPerSample = 32;
        _DbgPrintF(DEBUGLVL_VERBOSE,
            ("BuildPinDataRanges: 32-bit depth enabled (OS is Win2K+)"));
    } else {
        DynPinDataRangesStream[0].MaximumBitsPerSample = 16;
        if (Settings.allowHighDepth && !Settings.isWin2kOrLater) {
            _DbgPrintF(DEBUGLVL_TERSE,
                ("BuildPinDataRanges: 32-bit depth requested but OS is Win9x, clamped to 16"));
        }
    }

    // 96 kHz rate: requires only the registry key
    if (Settings.allowHighRate) {
        DynPinDataRangesStream[0].MaximumSampleFrequency = 96000;
        _DbgPrintF(DEBUGLVL_VERBOSE,
            ("BuildPinDataRanges: 96 kHz max rate enabled"));
    } else {
        DynPinDataRangesStream[0].MaximumSampleFrequency = 48000;
    }

    //
    // Step 2: Build the pointer array for streaming data ranges.
    //
    DynPinDataRangePointersStream[0] =
        PKSDATARANGE(&DynPinDataRangesStream[0]);

    //
    // Step 3: Build the pin descriptors.
    //         Uses the dynamic streaming data range pointers for streaming pins
    //         and the static bridge pointers for bridge pins.
    //

    // Pin 0: Wave In Streaming Pin (Capture)
    RtlZeroMemory(&DynMiniportPins[0], sizeof(PCPIN_DESCRIPTOR));
    DynMiniportPins[0].MaxGlobalInstanceCount = 1;
    DynMiniportPins[0].MaxFilterInstanceCount = 1;
    DynMiniportPins[0].MinFilterInstanceCount = 0;
    DynMiniportPins[0].AutomationTable = NULL;
    DynMiniportPins[0].KsPinDescriptor.InterfacesCount = 0;
    DynMiniportPins[0].KsPinDescriptor.Interfaces = NULL;
    DynMiniportPins[0].KsPinDescriptor.MediumsCount = 0;
    DynMiniportPins[0].KsPinDescriptor.Mediums = NULL;
    DynMiniportPins[0].KsPinDescriptor.DataRangesCount =
        SIZEOF_ARRAY(DynPinDataRangePointersStream);
    DynMiniportPins[0].KsPinDescriptor.DataRanges =
        DynPinDataRangePointersStream;
    DynMiniportPins[0].KsPinDescriptor.DataFlow = KSPIN_DATAFLOW_OUT;
    DynMiniportPins[0].KsPinDescriptor.Communication = KSPIN_COMMUNICATION_SINK;
    DynMiniportPins[0].KsPinDescriptor.Category =
        (GUID *) &PINNAME_CAPTURE;
    DynMiniportPins[0].KsPinDescriptor.Name =
        &KSAUDFNAME_RECORDING_CONTROL;
    DynMiniportPins[0].KsPinDescriptor.Reserved = 0;

    // Pin 1: Wave In Bridge Pin (Capture - From Topology)
    RtlZeroMemory(&DynMiniportPins[1], sizeof(PCPIN_DESCRIPTOR));
    DynMiniportPins[1].MaxGlobalInstanceCount = 0;
    DynMiniportPins[1].MaxFilterInstanceCount = 0;
    DynMiniportPins[1].MinFilterInstanceCount = 0;
    DynMiniportPins[1].AutomationTable = NULL;
    DynMiniportPins[1].KsPinDescriptor.InterfacesCount = 0;
    DynMiniportPins[1].KsPinDescriptor.Interfaces = NULL;
    DynMiniportPins[1].KsPinDescriptor.MediumsCount = 0;
    DynMiniportPins[1].KsPinDescriptor.Mediums = NULL;
    DynMiniportPins[1].KsPinDescriptor.DataRangesCount =
        SIZEOF_ARRAY(PinDataRangePointersBridge);
    DynMiniportPins[1].KsPinDescriptor.DataRanges =
        PinDataRangePointersBridge;
    DynMiniportPins[1].KsPinDescriptor.DataFlow = KSPIN_DATAFLOW_IN;
    DynMiniportPins[1].KsPinDescriptor.Communication =
        KSPIN_COMMUNICATION_NONE;
    DynMiniportPins[1].KsPinDescriptor.Category =
        (GUID *) &KSCATEGORY_AUDIO;
    DynMiniportPins[1].KsPinDescriptor.Name = NULL;
    DynMiniportPins[1].KsPinDescriptor.Reserved = 0;

    // Pin 2: Wave Out Streaming Pin (Renderer)
    RtlZeroMemory(&DynMiniportPins[2], sizeof(PCPIN_DESCRIPTOR));
    DynMiniportPins[2].MaxGlobalInstanceCount = 1;
    DynMiniportPins[2].MaxFilterInstanceCount = 1;
    DynMiniportPins[2].MinFilterInstanceCount = 0;
    DynMiniportPins[2].AutomationTable = NULL;
    DynMiniportPins[2].KsPinDescriptor.InterfacesCount = 0;
    DynMiniportPins[2].KsPinDescriptor.Interfaces = NULL;
    DynMiniportPins[2].KsPinDescriptor.MediumsCount = 0;
    DynMiniportPins[2].KsPinDescriptor.Mediums = NULL;
    DynMiniportPins[2].KsPinDescriptor.DataRangesCount =
        SIZEOF_ARRAY(DynPinDataRangePointersStream);
    DynMiniportPins[2].KsPinDescriptor.DataRanges =
        DynPinDataRangePointersStream;
    DynMiniportPins[2].KsPinDescriptor.DataFlow = KSPIN_DATAFLOW_IN;
    DynMiniportPins[2].KsPinDescriptor.Communication = KSPIN_COMMUNICATION_SINK;
    DynMiniportPins[2].KsPinDescriptor.Category =
        (GUID *) &KSCATEGORY_AUDIO;
    DynMiniportPins[2].KsPinDescriptor.Name = NULL;
    DynMiniportPins[2].KsPinDescriptor.Reserved = 0;

    // Pin 3: Wave Out Bridge Pin (Renderer)
    RtlZeroMemory(&DynMiniportPins[3], sizeof(PCPIN_DESCRIPTOR));
    DynMiniportPins[3].MaxGlobalInstanceCount = 0;
    DynMiniportPins[3].MaxFilterInstanceCount = 0;
    DynMiniportPins[3].MinFilterInstanceCount = 0;
    DynMiniportPins[3].AutomationTable = NULL;
    DynMiniportPins[3].KsPinDescriptor.InterfacesCount = 0;
    DynMiniportPins[3].KsPinDescriptor.Interfaces = NULL;
    DynMiniportPins[3].KsPinDescriptor.MediumsCount = 0;
    DynMiniportPins[3].KsPinDescriptor.Mediums = NULL;
    DynMiniportPins[3].KsPinDescriptor.DataRangesCount =
        SIZEOF_ARRAY(PinDataRangePointersBridge);
    DynMiniportPins[3].KsPinDescriptor.DataRanges =
        PinDataRangePointersBridge;
    DynMiniportPins[3].KsPinDescriptor.DataFlow = KSPIN_DATAFLOW_OUT;
    DynMiniportPins[3].KsPinDescriptor.Communication =
        KSPIN_COMMUNICATION_NONE;
    DynMiniportPins[3].KsPinDescriptor.Category =
        (GUID *) &KSCATEGORY_AUDIO;
    DynMiniportPins[3].KsPinDescriptor.Name = NULL;
    DynMiniportPins[3].KsPinDescriptor.Reserved = 0;

    //
    // Step 4: Build the filter descriptor.
    //
    DynFilterDescriptor.Version = 0;
    DynFilterDescriptor.AutomationTable = NULL;
    DynFilterDescriptor.PinSize = sizeof(PCPIN_DESCRIPTOR);
    DynFilterDescriptor.PinCount = SIZEOF_ARRAY(DynMiniportPins);
    DynFilterDescriptor.Pins = DynMiniportPins;
    DynFilterDescriptor.NodeSize = sizeof(PCNODE_DESCRIPTOR);
    DynFilterDescriptor.NodeCount = SIZEOF_ARRAY(MiniportNodes);
    DynFilterDescriptor.Nodes = MiniportNodes;
    DynFilterDescriptor.ConnectionCount = SIZEOF_ARRAY(MiniportConnections);
    DynFilterDescriptor.Connections = MiniportConnections;
    DynFilterDescriptor.CategoryCount = 0;
    DynFilterDescriptor.Categories = NULL;

    _DbgPrintF(DEBUGLVL_VERBOSE,
        ("BuildPinDataRanges: maxDepth=%d maxRate=%d",
         DynPinDataRangesStream[0].MaximumBitsPerSample,
         DynPinDataRangesStream[0].MaximumSampleFrequency));
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::GetDescription()
 *****************************************************************************
 * Gets the topology. Returns the dynamically-built filter descriptor
 * whose pin data ranges reflect the current OS version and registry settings.
 */
STDMETHODIMP
CMiniportWaveCyclicHDA::
GetDescription
(
    OUT     PPCFILTER_DESCRIPTOR *  OutFilterDescriptor
)
{
    PAGED_CODE();

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::GetDescription]"));

	ASSERT(OutFilterDescriptor);

	//build the data range tables
	BuildPinDataRanges();

    *OutFilterDescriptor = &DynFilterDescriptor;

    return STATUS_SUCCESS;
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::DataRangeIntersection()
 *****************************************************************************
 * Tests a data range intersection.
 */
STDMETHODIMP 
CMiniportWaveCyclicHDA::
DataRangeIntersection
(   
    IN      ULONG           PinId,
    IN      PKSDATARANGE    MatchingDataRange,
    IN      PKSDATARANGE    DataRange,
    IN      ULONG           OutputBufferLength,
    OUT     PVOID           ResultantFormat,
    OUT     PULONG          ResultantFormatLength
)
{
    BOOLEAN                         DigitalAudio;
    NTSTATUS                        Status;
    ULONG                           RequiredSize;
    ULONG                           SampleFrequency;
    USHORT                          BitsPerSample;
    
    //
    // Let's do the complete work here.
    //
    if (!IsEqualGUIDAligned( 
            MatchingDataRange->Specifier, 
            KSDATAFORMAT_SPECIFIER_NONE )) {
            
        //
        // The miniport did not resolve this format.  If the dataformat
        // is not PCM audio and requires a specifier, bail out.
        //
        if (!IsEqualGUIDAligned( 
                MatchingDataRange->MajorFormat, KSDATAFORMAT_TYPE_AUDIO ) ||
            !IsEqualGUIDAligned(     
               MatchingDataRange->SubFormat, KSDATAFORMAT_SUBTYPE_PCM )) {
            return STATUS_INVALID_PARAMETER;
        }
        DigitalAudio = TRUE;
        
        //
        // weird enough, the specifier here does not define the format of MatchingDataRange
        // but the format that is expected to be returned in ResultantFormat.
        //
        if (IsEqualGUIDAligned( 
                MatchingDataRange->Specifier, 
                KSDATAFORMAT_SPECIFIER_DSOUND )) {
            RequiredSize = sizeof(KSDATAFORMAT_DSOUND);
        } else {
            RequiredSize = sizeof( KSDATAFORMAT_WAVEFORMATEX );
        }            
    } else {
        DigitalAudio = FALSE;
        RequiredSize = sizeof( KSDATAFORMAT );
    }
            
    //
    // Validate return buffer size, if the request is only for the
    // size of the resultant structure, return it now.
    //
    if (!OutputBufferLength) {
        *ResultantFormatLength = RequiredSize;
        return STATUS_BUFFER_OVERFLOW;
    } else if (OutputBufferLength < RequiredSize) {
        return STATUS_BUFFER_TOO_SMALL;
    }
    
    // There was a specifier ...
    if (DigitalAudio) {     
        PKSDATARANGE_AUDIO  AudioRange;
        PWAVEFORMATEX       WaveFormatEx;
        
        AudioRange = (PKSDATARANGE_AUDIO) DataRange;
        
        // Fill the structure
        if (IsEqualGUIDAligned( 
                MatchingDataRange->Specifier, 
                KSDATAFORMAT_SPECIFIER_DSOUND )) {
            PKSDATAFORMAT_DSOUND    DSoundFormat;
            
            DSoundFormat = (PKSDATAFORMAT_DSOUND) ResultantFormat;
            
            _DbgPrintF( 
                DEBUGLVL_VERBOSE, 
                ("returning KSDATAFORMAT_DSOUND format intersection") );
            
            DSoundFormat->BufferDesc.Flags = 0 ;
            DSoundFormat->BufferDesc.Control = 0 ;
            DSoundFormat->DataFormat = *MatchingDataRange;
            DSoundFormat->DataFormat.Specifier = KSDATAFORMAT_SPECIFIER_DSOUND;
            DSoundFormat->DataFormat.FormatSize = RequiredSize;
            WaveFormatEx = &DSoundFormat->BufferDesc.WaveFormatEx;
            *ResultantFormatLength = RequiredSize;
        } else {
            PKSDATAFORMAT_WAVEFORMATEX  WaveFormat;
        
            WaveFormat = (PKSDATAFORMAT_WAVEFORMATEX) ResultantFormat;
            
            _DbgPrintF( 
                DEBUGLVL_VERBOSE, 
                ("returning KSDATAFORMAT_WAVEFORMATEX format intersection") );
        
            WaveFormat->DataFormat = *MatchingDataRange;
            WaveFormat->DataFormat.Specifier = KSDATAFORMAT_SPECIFIER_WAVEFORMATEX;
            WaveFormat->DataFormat.FormatSize = RequiredSize;
            WaveFormatEx = &WaveFormat->WaveFormatEx;
            *ResultantFormatLength = RequiredSize;
        }
        
        //
        // Return a format that intersects the given audio range, 
        // using our maximum support as the "best" format.
        // 
        
        WaveFormatEx->wFormatTag = WAVE_FORMAT_PCM;
        WaveFormatEx->nChannels = 
            (USHORT) min( AudioRange->MaximumChannels, 
                          ((PKSDATARANGE_AUDIO) MatchingDataRange)->MaximumChannels );
        
        //
        // Check if the capture pin is still free
        //
        if (!PinId)
        {
            if (AllocatedCapture)
            {
                return STATUS_NO_MATCH;
            }
        }
		
        SampleFrequency = min( AudioRange->MaximumSampleFrequency,
                 ((PKSDATARANGE_AUDIO) MatchingDataRange)->MaximumSampleFrequency );


        WaveFormatEx->nSamplesPerSec = SampleFrequency;

        BitsPerSample = (USHORT) min( AudioRange->MaximumBitsPerSample,
                          ((PKSDATARANGE_AUDIO) MatchingDataRange)->MaximumBitsPerSample );


        WaveFormatEx->wBitsPerSample = BitsPerSample;
        
        WaveFormatEx->nBlockAlign = 
            (WaveFormatEx->wBitsPerSample * WaveFormatEx->nChannels) / 8;
        WaveFormatEx->nAvgBytesPerSec = 
            (WaveFormatEx->nSamplesPerSec * WaveFormatEx->nBlockAlign);
        WaveFormatEx->cbSize = 0;
        ((PKSDATAFORMAT) ResultantFormat)->SampleSize = 
            WaveFormatEx->nBlockAlign;
        
        _DbgPrintF( 
            DEBUGLVL_VERBOSE, 
            ("Channels = %d", WaveFormatEx->nChannels) );
        _DbgPrintF( 
            DEBUGLVL_VERBOSE, 
            ("Samples/sec = %d", WaveFormatEx->nSamplesPerSec) );
        _DbgPrintF( 
            DEBUGLVL_VERBOSE, 
            ("Bits/sample = %d", WaveFormatEx->wBitsPerSample) );
        
    } else {    // There was no specifier. Return only the KSDATAFORMAT structure.
        //
        // Copy the data format structure.
        //
        _DbgPrintF( 
            DEBUGLVL_VERBOSE, 
            ("returning default format intersection") );
            
        RtlCopyMemory( 
            ResultantFormat, MatchingDataRange, sizeof( KSDATAFORMAT ) );
        *ResultantFormatLength = sizeof( KSDATAFORMAT );
    } 
    
    return STATUS_SUCCESS;
}

/*****************************************************************************
 * CMiniportWaveCyclicHDA::NewStream()
 *****************************************************************************
 * Creates a new stream.  This function is called when a streaming pin is
 * created.
 *
 *In WaveOut mode the stream is often destroyed at the end of one sound
 *In DirectSound mode it may be reused including at different sample rates.
 */

STDMETHODIMP CMiniportWaveCyclicHDA::NewStream
(
    OUT     PMINIPORTWAVECYCLICSTREAM * OutStream,
    IN      PUNKNOWN                    OuterUnknown,
    IN      POOL_TYPE                   PoolType,
    IN      ULONG                       Channel,
    IN      BOOLEAN                     isCapture,
    IN      PKSDATAFORMAT               DataFormat,
    OUT     PDMACHANNEL *               OutDmaChannel,
    OUT     PSERVICEGROUP *             OutServiceGroup
)
{
    PAGED_CODE();

    ASSERT(OutStream);
    ASSERT(DataFormat);
    ASSERT(OutDmaChannel);
    ASSERT(OutServiceGroup);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicHDA::NewStream]"));

    NTSTATUS ntStatus = STATUS_SUCCESS;
	PDMACHANNEL dmaChannel = NULL;
	PWAVEFORMATEX       waveFormat = PWAVEFORMATEX(DataFormat + 1);

    //
    // Make sure the hardware is not already in use.
	// Get the required DMA channel if it's not already in use.
    //
    if (isCapture) {
        if (AllocatedCapture){
            ntStatus = STATUS_INVALID_DEVICE_REQUEST;
        } else {
			dmaChannel = DmaChannelCapture;
		}
    } else {
        if (AllocatedRender) {
            ntStatus = STATUS_INVALID_DEVICE_REQUEST;
        } else {
			dmaChannel = DmaChannelRender;
		}
    }

	if (!NT_SUCCESS(ntStatus)){
		return ntStatus;
	}

    //
    // Determine if the data format is valid.
    //

    ntStatus = ValidateFormat(DataFormat);

	if (!NT_SUCCESS(ntStatus)) {
		_DbgPrintF( DEBUGLVL_VERBOSE, 
            ("Data format is invalid, stream not created") );
		return ntStatus;
	}
    	
    if (!dmaChannel) {
        ntStatus = STATUS_INVALID_DEVICE_REQUEST;
    } else {
        //
        // Instantiate a stream.
        //
        CMiniportWaveCyclicStreamHDA *stream =
            new(PoolType) CMiniportWaveCyclicStreamHDA(OuterUnknown);

        if (stream) {
            stream->AddRef();

            ntStatus = stream->Init (
                    this,
                    Channel,
                    isCapture,
                    DataFormat,
                    dmaChannel
                );

            if (NT_SUCCESS(ntStatus)) {
                if (isCapture) {
                    AllocatedCapture = TRUE;
                } else {
                    AllocatedRender = TRUE;
                }

                *OutStream = PMINIPORTWAVECYCLICSTREAM(stream);
                stream->AddRef();

                *OutDmaChannel = dmaChannel;
                dmaChannel->AddRef();

                *OutServiceGroup = ServiceGroup;
                ServiceGroup->AddRef();

                //
                // The stream, the DMA channel, and the service group have
                // references now for the caller.  The caller expects these
                // references to be there.
                //
            }

            //
            // This is our private reference to the stream.  The caller has
            // its own, so we can release in any case.
            //
            stream->Release();
        }
        else
        {
            ntStatus = STATUS_INSUFFICIENT_RESOURCES;
        }
    }

    return ntStatus;
}

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::NonDelegatingQueryInterface()
 *****************************************************************************
 * Obtains an interface.  This function works just like a COM QueryInterface
 * call and is used if the object is not being aggregated.
 */
STDMETHODIMP
CMiniportWaveCyclicStreamHDA::
NonDelegatingQueryInterface
(
    IN      REFIID  Interface,
    OUT     PVOID * Object
)
{
    PAGED_CODE();

    ASSERT(Object);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicStreamHDA::NonDelegatingQueryInterface]"));

    if (IsEqualGUIDAligned(Interface,IID_IUnknown))
    {
        *Object = PVOID(PUNKNOWN(this));
    }
    else
    if (IsEqualGUIDAligned(Interface,IID_IMiniportWaveCyclicStream))
    {
        *Object = PVOID(PMINIPORTWAVECYCLICSTREAM(this));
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
 * CMiniportWaveCyclicStreamHDA::~CMiniportWaveCyclicStreamHDA()
 *****************************************************************************
 * Destructor.
 */
CMiniportWaveCyclicStreamHDA::
~CMiniportWaveCyclicStreamHDA
(   void
)
{
    PAGED_CODE();

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicStreamHDA::~CMiniportWaveCyclicStreamHDA]"));

    if (DmaChannel)
    {
        DmaChannel->Release();
    }

    if (Miniport)
    {
        //
        // Clear allocation flags in the miniport
		// stop the hw streams (destroying their descriptors)
        //
        if (isCapture)
        {
            Miniport->AllocatedCapture = FALSE;
			Miniport->AdapterCommon->hda_stop_stream(TRUE);
        }
        else
        {
            Miniport->AllocatedRender = FALSE;
			Miniport->AdapterCommon->hda_stop_stream(FALSE);
        }

        // If no streams remain active, stop polling the headphone jack
        if (!Miniport->AllocatedCapture && !Miniport->AllocatedRender)
        {
            Miniport->AdapterCommon->StopJackPolling();
        }

        Miniport->AdapterCommon->SaveMixerSettingsToRegistry();
        Miniport->Release();
    }
}

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::Init()
 *****************************************************************************
 * Initializes a stream.
 */
NTSTATUS
CMiniportWaveCyclicStreamHDA::
Init
(
    IN      CMiniportWaveCyclicHDA *   Miniport_,
    IN      ULONG                       Channel_,
    IN      BOOLEAN                     Capture_,
    IN      PKSDATAFORMAT               DataFormat,
    IN      PDMACHANNEL		            DmaChannel_
)
{
	NTSTATUS ntStatus = STATUS_SUCCESS;
    PAGED_CODE();
	
	_DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicStreamHDA::Init]"));
	
    ASSERT(Miniport_);
    ASSERT(DataFormat);
    ASSERT(DmaChannel_);

    PWAVEFORMATEX waveFormat = PWAVEFORMATEX(DataFormat + 1);

    //
    // We must add references because the caller will not do it for us.
    //
    Miniport = Miniport_;
    Miniport->AddRef();

    DmaChannel = DmaChannel_;
    DmaChannel->AddRef();

    Channel				= Channel_;
    isCapture			= Capture_;
	
	FormatDirty			  = TRUE;
	StreamDescriptorValid = FALSE;
    RestoreInputMixer     = FALSE;
	State				  = KSSTATE_STOP;

	//setFormat will set the stream format to match the DataFormat
	//so we don't set it here
	FormatSampleRate	= 0;
    FormatChannels		= 0;
    FormatBitDepth		= 0;
	BdlEntries			= 0;	
	BdlBufferSize		= 0;
	BdlNotificationInterval = 0;

	// Program the initial format before computing notification chunk size so
	// FormatSampleRate / FormatChannels / FormatBitDepth are populated.

	ntStatus = SetFormat(DataFormat);

	// Start jack polling on stream setup rather than during driver install
	if (NT_SUCCESS(ntStatus) && Miniport && Miniport->AdapterCommon) {
		Miniport->AdapterCommon->StartJackPolling();
	}

    return ntStatus;
}

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::SetNotificationFreq()
 *****************************************************************************
 * Sets the notification frequency. 
 * the port driver calls this. will only ask for ~10 ms interrupts
 */
STDMETHODIMP_(ULONG)
CMiniportWaveCyclicStreamHDA::
SetNotificationFreq
(
    IN      ULONG   Interval,
    OUT     PULONG  FramingSize    
)
{
    PAGED_CODE();

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicStreamHDA::SetNotificationFreq] %d", Interval));

    Miniport->NotificationInterval = Interval;

	ULONG bytes_per_bit_depth = ((FormatBitDepth <= 8) ? 1 
		: (FormatBitDepth <= 16) ? 2 
		: (FormatBitDepth <= 32) ? 4 
		: 8
		);

	ULONG target_chunk_bytes = FormatChannels * bytes_per_bit_depth
            * FormatSampleRate * Interval / 1000;
	DOUT(DBG_SYSINFO, ("target chunk bytes %d", target_chunk_bytes));

	//write frame size to out pointer
	//Portcls may (sometimes?) resize the buffer
	//to an exact multiple of FramingSize 
    *FramingSize = target_chunk_bytes;
	
	//Alignment to actual chunk sizes is not needed. the notification method can deal with
	//up to 2x slop on the actual vs requested rate of interrupts
	
	//Invalidate any existing descriptor
	StreamDescriptorValid = FALSE;

	//we could recalculate the actual interval in terms of our aligned chunk sizes but it is not used
    return Miniport->NotificationInterval;
}

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::SetFormat()
 *****************************************************************************
 * Sets the wave format.
 */
STDMETHODIMP
CMiniportWaveCyclicStreamHDA::
SetFormat
(
    IN      PKSDATAFORMAT   Format
)
{
    PAGED_CODE();

    ASSERT(Format);

    _DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicStreamHDA::SetFormat]"));

    NTSTATUS ntStatus = STATUS_INVALID_DEVICE_REQUEST;

	//TODO: i made another arrow antipattern

    if(State != KSSTATE_RUN) //can't change format while stream is running
    {
        ntStatus = Miniport->ValidateFormat(Format);
    
        PWAVEFORMATEX waveFormat = PWAVEFORMATEX(Format + 1);
    
        if (NT_SUCCESS(ntStatus))
        {
            PWAVEFORMATEX waveFormat = PWAVEFORMATEX(Format + 1);
			
			// keep previous BDL if it is valid & same sample rate etc. 
			BOOLEAN formatChanged = 
				   (FormatSampleRate != waveFormat->nSamplesPerSec) 
				|| (FormatBitDepth != waveFormat->wBitsPerSample) 
				|| (FormatChannels != waveFormat->nChannels);

			if (formatChanged) {
				FormatDirty = TRUE;
			}
			
            _DbgPrintF(DEBUGLVL_VERBOSE,("  %d hz %d bit %d ch",
				waveFormat->nSamplesPerSec,
				waveFormat->wBitsPerSample,
				waveFormat->nChannels));
			
			if (FormatDirty) {
				
				//set up the BDL
				
				//set notification frequency first if needed
				if (!Miniport->NotificationInterval) {
					ULONG framingSize = 0;
					SetNotificationFreq(10, &framingSize);
				}	

				BdlEntries = Miniport->AdapterCommon->hda_setup_bdl(
						DmaChannel,
						isCapture,
						waveFormat->nSamplesPerSec,
						waveFormat->wBitsPerSample,
						waveFormat->nChannels,
						Miniport->NotificationInterval //probably 10 ms
						);

				if (BdlEntries) {				
					BdlBufferSize = DmaChannel->BufferSize();
					BdlNotificationInterval = Miniport->NotificationInterval;

					ntStatus = Miniport->AdapterCommon->ProgramDataFormat(
						waveFormat->nSamplesPerSec,
						waveFormat->nChannels,
						waveFormat->wBitsPerSample,
						isCapture);	

					if (NT_SUCCESS(ntStatus)) {
						FormatDirty = FALSE;
						FormatSampleRate = waveFormat->nSamplesPerSec;
						FormatBitDepth = waveFormat->wBitsPerSample;
						FormatChannels = waveFormat->nChannels;

						//invalidate any previous stream descriptor
						StreamDescriptorValid = FALSE;

						ntStatus = STATUS_SUCCESS;
					}

				} else {
					ntStatus = STATUS_UNSUCCESSFUL;
				}
			}			
        }
    }

    return ntStatus;
}

#pragma code_seg()

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::GetPosition()
 *****************************************************************************
 * Gets the current stream position from the hardware.
 */
STDMETHODIMP CMiniportWaveCyclicStreamHDA::GetPosition (OUT PULONG Position) {

    // Not PAGED_CODE().  May be called at dispatch level.

	if (!Position || !DmaChannel || !Miniport->AdapterCommon){
		return STATUS_INVALID_PARAMETER;
	}
	
	ULONG bufferSize = DmaChannel->BufferSize();
	ULONG pos = Miniport->AdapterCommon->hda_get_actual_stream_position(isCapture);

	if (bufferSize == 0) {
		//something has gone terribly wrong
		*Position = 0;
	} else if (State == KSSTATE_RUN) {
		//bias the stream position forward when in Run mode
		//to account for the DMA engine block size and the codec's buffer.
		//or don't? may be causing a wraparound problem starting short sounds
		//in the last ~4k of the buffer

		*Position = (pos /* + 128 + 16 */) % bufferSize;
	} else {
		*Position = pos	% bufferSize;
	}

   return STATUS_SUCCESS;
}

STDMETHODIMP
CMiniportWaveCyclicStreamHDA::NormalizePhysicalPosition(
    IN OUT PLONGLONG PhysicalPosition
)

/*++

Routine Description:
    Given a physical position based on the actual number of bytes transferred,
    this function converts the position to a time-based value of 100ns units.

Arguments:
    IN OUT PLONGLONG PhysicalPosition -
        value to convert.

Return:
    STATUS_SUCCESS or an appropriate error code.

--*/

{   
	_DbgPrintF(DEBUGLVL_VERBOSE,(
		"[CMiniportWaveCyclicStreamHDA::NormalizePhysicalPosition] %d", PhysicalPosition));

	ULONG bytes_per_bit_depth = ((FormatBitDepth <= 8) ? 1 
		: (FormatBitDepth <= 16) ? 2 
		: (FormatBitDepth <= 32) ? 4 
		: 8
		);

    *PhysicalPosition =
            ( _100NS_UNITS_PER_SECOND / 
                (bytes_per_bit_depth * FormatChannels) * *PhysicalPosition) / 
                    FormatSampleRate;
    return STATUS_SUCCESS;
}
    
#pragma code_seg("PAGE")

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::SetupStreamDescriptor()
 *****************************************************************************
 * Programs the data format and stream descriptor for the hardware stream.
 */
NTSTATUS
CMiniportWaveCyclicStreamHDA::SetupStreamDescriptor()
{
    PAGED_CODE();

	_DbgPrintF(DEBUGLVL_VERBOSE,("[CMiniportWaveCyclicStreamHDA::SetupStreamDescriptor]"));

    if (StreamDescriptorValid) {
        return STATUS_SUCCESS;
    }

	//set notification frequency if nothing ever set it yet somehow
	if (!Miniport->NotificationInterval) {
		ULONG framingSize = 0;
		SetNotificationFreq(10, &framingSize);
	}	

    // Rebuild the BDL if PortCls changed DmaChannel->BufferSize() or
    // NotificationInterval after SetFormat() ran in Init().
    if (!BdlEntries ||
        BdlBufferSize != DmaChannel->BufferSize() ||
        BdlNotificationInterval != Miniport->NotificationInterval)
    {
        BdlEntries = Miniport->AdapterCommon->hda_setup_bdl(
            DmaChannel,
            isCapture,
            FormatSampleRate,
            FormatBitDepth,
            FormatChannels,
            Miniport->NotificationInterval);

        if (!BdlEntries) {
            return STATUS_UNSUCCESSFUL;
        }

        BdlBufferSize = DmaChannel->BufferSize();
        BdlNotificationInterval = Miniport->NotificationInterval;
    }

    NTSTATUS ntStatus = Miniport->AdapterCommon->ProgramDataFormat(
        FormatSampleRate,
        FormatChannels,
        FormatBitDepth,
        isCapture);

    if (!NT_SUCCESS(ntStatus)) {
        return ntStatus;
    }

    ntStatus = Miniport->AdapterCommon->hda_setup_stream_descriptor(
        DmaChannel, BdlEntries, isCapture);

    if (!NT_SUCCESS(ntStatus)) {
        return ntStatus;
    }

    StreamDescriptorValid = TRUE;
    return STATUS_SUCCESS;
}

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::SetState()
 *****************************************************************************
 * Sets the state of the channel

 States always progress in in the order of:
 DmaChannel created -> KSSTATE_STOP -> KSSTATE_ACQUIRE -> KSSTATE_PAUSE -> KSSTATE_RUN (Playing)
 (Playing) KSSTATE_RUN -> KSSTATE_PAUSE -> KSSTATE_ACQUIRE -> KSSTATE_STOP -> DmaChannel Destroyed

 The KMixer will often take the stream up to Pause and then back down again
 as a dry-run before playing sound. Especially if audio acceleration is off.
*/


STDMETHODIMP
CMiniportWaveCyclicStreamHDA::SetState (IN KSSTATE NewState){
    PAGED_CODE();

    _DbgPrintF(DEBUGLVL_TERSE,("CMiniportWaveCyclicStreamHDA[%p]::SetState(%d)", this, NewState));

    NTSTATUS ntStatus = STATUS_SUCCESS;

	//validations
	if (! DmaChannel) {
		_DbgPrintF(DEBUGLVL_TERSE,("no dma channel"));
        return STATUS_INVALID_DEVICE_REQUEST;
    } else if (!DmaChannel->BufferSize()) {
		_DbgPrintF(DEBUGLVL_TERSE,("no dma buffer"));
		return STATUS_INSUFFICIENT_RESOURCES;
	}

    if (State == NewState) {
		return ntStatus;
	}

    switch (NewState) {
		
		case KSSTATE_STOP:
			
			//stream descriptor will be destroyed when the WaveCyclicStream is.
			//StreamDescriptorValid = FALSE;

			// don't need to silence if we already did that in Pause.
            //Silence(DmaChannel->SystemAddress(), DmaChannel->BufferSize());
			

            break;

		case KSSTATE_ACQUIRE:

			break;

        case KSSTATE_PAUSE:

            if (State == KSSTATE_RUN) { 
				
				//Run -> Pause 

                ULONG bufferSize = DmaChannel->BufferSize();
				ULONG pos = Miniport->AdapterCommon->hda_get_actual_stream_position(isCapture);

				ULONG position = bufferSize ? (pos % bufferSize) : 0 ;

                // If playback pauses with the hardware pointer in the
                // final 20% of the cyclic buffer, reset the stream and
                // rebuild the descriptor now.  Doing this work while
                // entering Pause keeps the later transition back to Run
                // lightweight enough for short system sounds.

                BOOLEAN recreateDescriptor =
					(!StreamDescriptorValid || (position >= (bufferSize - (bufferSize / 5))));
                
                if (recreateDescriptor) {
					
					//StopStream is the only way to reset the hardware pointer
					//but it also clears the descriptor.
                    ntStatus = Miniport->AdapterCommon->hda_stop_stream(isCapture);

                    StreamDescriptorValid = FALSE;

					if (!NT_SUCCESS(ntStatus)) {
                        break;
                    }
					
					//reset the data format and descriptor
					//descriptor loses this on a reset
                    ntStatus = SetupStreamDescriptor();
                    if (!NT_SUCCESS(ntStatus)) {
                        break;
                    }

                } else {
                    // Stop DMA but keep the programmed descriptor
					// (and write pointer nonzero)
					// when the pointer is safely away from the buffer wrap point.
                    Miniport->AdapterCommon->hda_stop_sound(isCapture);
                }

				// clear out the buffer
				// does anything expect us to keep buffer contents in Pause?
				// if we don't clear it then there's trouble
				// with system sounds while media is paused...
                Silence(DmaChannel->SystemAddress(), DmaChannel->BufferSize());

            } else {

				// Acquire -> Pause 

			}

            break;

        case KSSTATE_RUN: 
			
			if (State == KSSTATE_PAUSE) {
				// Pause -> Run

				// create stream descriptor
				// if it was invalidated by a change while in Pause
				ntStatus = SetupStreamDescriptor();
				if (!NT_SUCCESS(ntStatus)) {
				    break;
				}

				// Start DMA.
				Miniport->AdapterCommon->hda_start_sound(isCapture);

			}

			//do nothing if it was already in Run
                      
            break;
    }

    if (NT_SUCCESS(ntStatus)) {
        State = NewState;
    }
    return ntStatus;
}


#pragma code_seg()

/*****************************************************************************
 * CMiniportWaveCyclicStreamHDA::Silence()
 *****************************************************************************
 * Fills a buffer with silence.
 */
STDMETHODIMP_(void)
CMiniportWaveCyclicStreamHDA::
Silence
(
    IN      PVOID   Buffer,
    IN      ULONG   ByteCount
)
{
    RtlFillMemory(Buffer,ByteCount, (FormatBitDepth > 8) ? 0 : 0x7f);
}
