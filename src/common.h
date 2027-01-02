/*****************************************************************************
 * common.h - Common code used by all the HDA miniports.
 *****************************************************************************
 * Copyright (c) 1997-1999 Microsoft Corporation.  All Rights Reserved.
 *
 * A combination of random functions that are used by all the miniports.
 * This class also handles all the interrupts for the card.
 *
 */

 /*
  * Each HDA controller instance gets its own CAdapterCommon object.
  * Multiple HDA controllers (e.g. onboard audio + dGPU HDMI) are supported.
  */

#ifndef _COMMON_H_
#define _COMMON_H_

#define PC_NEW_NAMES    1

#include "stdunk.h"
#include "portcls.h"
#include "DMusicKS.h"

//level for debug prints: blab > verbose > terse > none
#define DEBUG_LEVEL DEBUGLVL_VERBOSE
#include "ksdebug.h"
#include "debug.h"
#include "registry.h"

#define HDA_MAX_SAMPLE_RATES 11

// Supported PCM format summary returned by the codec parser.
// Sample rates are ordered descending (highest first) so KS DataRangeIntersection
// selects the highest supported rate when given a wide range.
typedef struct _HDA_FORMAT_LIST {
    ULONG   sample_rate_count;
    ULONG   sample_rates[HDA_MAX_SAMPLE_RATES];
    ULONG   sample_rate_mask;   // HDA Parameter 0x0A bits [10:0]
    ULONG   bit_depth_mask;     // HDA Parameter 0x0A bits [20:16]
    USHORT  min_bits_per_sample;
    USHORT  max_bits_per_sample;
    USHORT  max_channels;
} HDA_FORMAT_LIST, *PHDA_FORMAT_LIST;

/*****************************************************************************
 * Constants
 */

//
// DSP/DMA constants
// 
#define MAXLEN_DMA_BUFFER       0x20000 //128k


//
// Indexed mixer registers
//
#define DSP_MIX_DATARESETIDX    0x00

#define DSP_MIX_MASTERVOLIDX_L  0x00
#define DSP_MIX_MASTERVOLIDX_R  0x01
#define DSP_MIX_VOICEVOLIDX_L   0x02
#define DSP_MIX_VOICEVOLIDX_R   0x03
#define DSP_MIX_FMVOLIDX_L      0x04
#define DSP_MIX_FMVOLIDX_R      0x05
#define DSP_MIX_CDVOLIDX_L      0x06
#define DSP_MIX_CDVOLIDX_R      0x07
#define DSP_MIX_LINEVOLIDX_L    0x08
#define DSP_MIX_LINEVOLIDX_R    0x09
#define DSP_MIX_MICVOLIDX       0x0A
#define DSP_MIX_SPKRVOLIDX      0x0B
#define DSP_MIX_OUTMIXIDX       0x0C
#define DSP_MIX_ADCMIXIDX_L     0x0D
#define DSP_MIX_ADCMIXIDX_R     0x0E
#define DSP_MIX_INGAINIDX_L     0x0F
#define DSP_MIX_INGAINIDX_R     0x10
#define DSP_MIX_OUTGAINIDX_L    0x11
#define DSP_MIX_OUTGAINIDX_R    0x12
#define DSP_MIX_AGCIDX          0x13
#define DSP_MIX_TREBLEIDX_L     0x14
#define DSP_MIX_TREBLEIDX_R     0x15
#define DSP_MIX_BASSIDX_L       0x16
#define DSP_MIX_BASSIDX_R       0x17

#define DSP_MIX_BASEIDX         0x30
// Dedicated PC-speaker controls; do not reinterpret the old unused SB slot.
#define DSP_MIX_PCSPEAKER_GAIN  0x18
#define DSP_MIX_PCSPEAKER_MUTE  0x19
#define DSP_MIX_MAXREGS         (DSP_MIX_PCSPEAKER_MUTE + 1)

#define DSP_MIX_IRQCONFIG       0x80
#define DSP_MIX_DMACONFIG       0x81

//
// Bit layout for DSP_MIX_OUTMIXIDX.
//
#define MIXBIT_MIC_LINEOUT      0
#define MIXBIT_CD_LINEOUT_R     1
#define MIXBIT_CD_LINEOUT_L     2
#define MIXBIT_LINEIN_LINEOUT_R 3
#define MIXBIT_LINEIN_LINEOUT_L 4

//
// Bit layout for DSP_MIX_ADCMIXIDX_L and DSP_MIX_ADCMIXIDX_R.
//
#define MIXBIT_MIC_WAVEIN       0
#define MIXBIT_CD_WAVEIN_R      1
#define MIXBIT_CD_WAVEIN_L      2
#define MIXBIT_LINEIN_WAVEIN_R  3
#define MIXBIT_LINEIN_WAVEIN_L  4
#define MIXBIT_SYNTH_WAVEIN_R   5
#define MIXBIT_SYNTH_WAVEIN_L   6

//
// Bit layout for MIXREG_MIC_AGC
//
#define MIXBIT_MIC_AGC          0


/*****************************************************************************
 * Defines for HD Audio Controller
 *****************************************************************************/

// Communication types
#define HDA_UNINITIALIZED 0
#define HDA_ERROR 1
#define HDA_CORB_RIRB 2
#define HDA_PIO 3

//base registers of the nth output stream
#define HDA_STREAMBASE(n) ((0x80+(0x20*n)))

// Stream tags:
// number from 1-15 (0 is invalid)
// only using 1 of each type of stream for now
#define HDA_INPUT_STREAM_TAG		1
#define HDA_OUTPUT_STREAM_TAG		5

#define SDCTL_RUN 0x2
#define SDCTL_IE 0x10

// Node types
#define HDA_OUTPUT_NODE 0x1
#define HDA_INPUT_NODE 0x2

// PCI space
#define HDA_PCIREG_TCSEL 0x44

// PCI Capability IDs & PCIe Device Control
#define PCI_CAP_ID_POWER            0x01
#define PCI_CAP_ID_MSI              0x05
#define PCI_CAP_ID_PCIE             0x10

#define PCI_PCIE_DEVCTL_OFFSET      0x08
#define PCI_PCIE_DEVCTL_NOSNOOP     (1 << 11)

// Defines for ATI HD Audio support in SB450 south bridge
#define ATI_SB450_HDAUDIO_MISC_CNTR2_ADDR 0x42
//disable non-snoop on ALL transactions
//see p.230 of AMD SB600 Register Reference Guide
#define ATI_SB450_HDAUDIO_ENABLE_SNOOP 0x03 

// Defines for Nvidia HDA support
#define NVIDIA_HDA_TRANSREG_ADDR 0x4e
#define NVIDIA_HDA_ENABLE_COHBITS 0x0f

#define BDLE_FLAG_IOC  0x01

// Standard HD Audio BDL Entry layout (16 bytes)
typedef struct _HDA_BDL_ENTRY {
    ULONG AddressLow;
    ULONG AddressHigh;
    ULONG LengthBytes;
    ULONG Flags; // Bit 0 = Interrupt on Completion (IOC)
} HDA_BDL_ENTRY, *PHDA_BDL_ENTRY;

#define HDA_BDL_IOC_ENABLE          0x00000001UL
#define HDA_MAX_BDL_ENTRIES         256
#define HDA_BDL_SIZE				(HDA_MAX_BDL_ENTRIES * sizeof(HDA_BDL_ENTRY))
#define HDA_BYTES_PER_PAGE          4096

#define HDA_ALIGNMENT_REQUIREMENT   256 
//spec says 128 but vmware wants buffer start on 256 byte boundary sometimes

typedef struct
{
    PWCHAR   KeyName;
    BYTE     RegisterIndex;
    BYTE     RegisterSetting;
} MIXERSETTING,*PMIXERSETTING;


typedef enum _HDA_INTERRUPT_TYPE
{
    HDAINT_NONE = 0,               // IRQ not for us (no status bits set)

    /* Controller-level interrupts (GCTL/INTSTS) */
    HDAINT_CONTROLLER,             // Non-stream controller event

    /* Stream-related interrupts */
    HDAINT_STREAM,                 // One or more streams signaled
    HDAINT_STREAM_ERROR,

    /* Fatal / reset conditions */
    HDAINT_FATAL                  // Controller halted or unrecoverable error
} HDA_INTERRUPT_TYPE;

#define ARRAY_COUNT(x) (sizeof(x) / sizeof((x)[0]))


DEFINE_GUID(IID_IAdapterCommon,
0x7eda2950, 0xbf9f, 0x11d0, 0x87, 0x1f, 0x0, 0xa0, 0xc9, 0x11, 0xb5, 0x44);

/*****************************************************************************
 * IAdapterCommon
 *****************************************************************************
 * Interface for adapter common object.
 */
DECLARE_INTERFACE_(IAdapterCommon,IUnknown)
{
    STDMETHOD_(NTSTATUS,Init)
    (   THIS_
        IN      PRESOURCELIST   ResourceList,
        IN      PDEVICE_OBJECT  DeviceObject,
		IN      PDEVICE_OBJECT  PDO
    )   PURE;
    
    STDMETHOD_(PINTERRUPTSYNC,GetInterruptSync)
    (   THIS
    )   PURE;

	STDMETHOD_(PDEVICE_DESCRIPTION,GetDeviceDescription)
    (   THIS
    )   PURE;

    STDMETHOD_(PUNKNOWN *,WavePortDriverDest)
    (   THIS
    )   PURE;

    STDMETHOD_(PUNKNOWN *,MidiPortDriverDest)
    (   THIS
    )   PURE;

    STDMETHOD_(void,SetWaveServiceGroup)
    (   THIS_
        IN      PSERVICEGROUP   ServiceGroup
    )   PURE;

    STDMETHOD_(NTSTATUS,ResetController)
    (   THIS
    )   PURE;

	STDMETHOD_(NTSTATUS,ProgramDataFormat)
    (   THIS_
        IN  DWORD           dwSampleRate,
		IN  USHORT			Channels,
		IN  USHORT			BitDepth,
		IN  BOOLEAN			Input
    )   PURE;

	STDMETHOD_(UCHAR,is_supported_sample_rate)
    (   THIS_
		IN  ULONG           sample_rate,
		IN  BOOLEAN			Capture
    )   PURE;

	STDMETHOD_(void,hda_get_supported_formats)
    (   THIS_
		IN  BOOLEAN         isInput,
		OUT PHDA_FORMAT_LIST pFormats
    )   PURE;

	STDMETHOD_(void,hda_start_sound)
    (   THIS_
		IN      BOOLEAN In
    )   PURE;

	STDMETHOD_(void,hda_stop_sound)
    (   THIS_
		IN      BOOLEAN In
    )   PURE;

	STDMETHOD_(NTSTATUS,hda_stop_stream)
    (   THIS_
		IN      BOOLEAN In
    )   PURE;

	STDMETHOD_(ULONG,hda_get_actual_stream_position)
    (   THIS_
		IN      BOOLEAN In
    )   PURE;

	STDMETHOD_(NTSTATUS,hda_setup_stream_descriptor)
    (   THIS_
        IN  PDMACHANNEL DmaChannel,
		IN  USHORT  entries,
		IN      BOOLEAN In
    )   PURE;
	
	STDMETHOD_(USHORT,hda_setup_bdl)
    (   THIS_
		PDMACHANNEL    DmaChannel, 
		BOOLEAN        in,
		ULONG          sample_rate,
		USHORT         bit_depth,
		USHORT         channels,
		ULONG          target_interval_ms
	)   PURE;

    STDMETHOD_(void,MixerRegWrite)
    (   THIS_
        IN      BYTE    Index,
        IN      BYTE    Value
    )   PURE;

    STDMETHOD_(void,hda_set_gain)
    (   THIS_
        IN      BOOLEAN isInput,
        IN      ULONG   pathType,
        IN      ULONG   gain,
        IN      UCHAR   channel,
        IN      BOOLEAN mute
    )   PURE;

    STDMETHOD_(void,hda_set_input_source)
    (   THIS_
        IN      ULONG   pathType
    )   PURE;

    STDMETHOD_(void,hda_set_analog_cd_passthrough)
    (   THIS_
        IN      BOOLEAN enable,
        IN      UCHAR   gain
    )   PURE;
    
    STDMETHOD_(BYTE,MixerRegRead)
    (   THIS_
        IN      BYTE    Index
    )   PURE;

    STDMETHOD_(BOOLEAN,SupportsPcSpeaker)(THIS) PURE;

    STDMETHOD_(void,MixerReset)
    (   THIS
    )   PURE;

    STDMETHOD(RestoreMixerSettingsFromRegistry)
    (   THIS
    )   PURE;

    STDMETHOD(SaveMixerSettingsToRegistry)
    (   THIS
    )   PURE;

	STDMETHOD_(HDA_SETTINGS,GetSettings)
    (   THIS
    )   PURE;

	STDMETHOD_(ULONG,hda_send_verb)
	(   THIS_
        IN      ULONG    codec,
		IN      ULONG    node,
		IN      ULONG    verb,
		IN      ULONG    command
    )   PURE;

	STDMETHOD_(ULONG,hda_send_raw_verb)
	(   THIS_
        IN      ULONG    rawVerb
    )   PURE;

	STDMETHOD_(void,ApplyInitVerbsFromRegistry)
	(   THIS_
        IN      LONG     CodecFilter
    )   PURE;

	STDMETHOD_(void,SetDeviceInterface)
	(   THIS_
        IN      PUNICODE_STRING SymbolicLinkName
    )   PURE;

	STDMETHOD_(void,CacheLineFlush)
    (   THIS_
        IN      PVOID Destination,
        IN      ULONG ByteCount
    )   PURE;

	STDMETHOD_(NTSTATUS,StartJackPolling)
    (   THIS
    )   PURE;

	STDMETHOD_(VOID,StopJackPolling)
    (   THIS
    )   PURE;
};

typedef IAdapterCommon *PADAPTERCOMMON;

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
);

/*****************************************************************************
 * Aligned DMA common buffer helpers
 *****************************************************************************/
#define HDA_COMMON_BUFFER_ALIGNMENT 256 //must be power of 2

typedef struct _HDA_DMA_COMMON_BUFFER {
	volatile PULONG AlignedVirtualAddress;
	PHYSICAL_ADDRESS AlignedLogicalAddress;
	PVOID RawVirtualAddress;
	PHYSICAL_ADDRESS RawLogicalAddress;
	ULONG RawLength;
	USHORT BufferPointer;
	USHORT NumberOfEntries;
} HDA_DMA_COMMON_BUFFER, *PHDA_DMA_COMMON_BUFFER;

//clear a COMMON_BUFFER struct
static inline VOID ResetCommonBufferDescriptor(
	OUT PHDA_DMA_COMMON_BUFFER Buffer
)
{
	RtlZeroMemory(Buffer, sizeof(HDA_DMA_COMMON_BUFFER));
}

/*
 * Allocates Common Buffer to a COMMON_BUFFER struct
 * Allocates extra space to guarantee alignment
 * then returns an aligned window within that space for use
 */
static inline
NTSTATUS
AllocateAlignedCommonBuffer(
	IN      PDMA_ADAPTER            DmaAdapter,
	IN      ULONG                   BufferLength,
	IN      ULONG                   Alignment,
	OUT     PHDA_DMA_COMMON_BUFFER  Buffer
)
{
	ULONG_PTR alignedOffset;
	PHYSICAL_ADDRESS rawLogicalAddress;
	PVOID rawVirtualAddress;
	ULONG rawLength;
	
	//validate parameters
	if (!DmaAdapter || !Buffer || Alignment == 0 || (Alignment & (Alignment - 1)) != 0) {
		return STATUS_INVALID_PARAMETER;
	}

	ResetCommonBufferDescriptor(Buffer);
	rawLength = BufferLength + (Alignment - 1);

	//allocate buffer with extra room
	rawVirtualAddress = DmaAdapter->DmaOperations->AllocateCommonBuffer(
		DmaAdapter,
		rawLength,
		&rawLogicalAddress,
		FALSE);
	
	//confirm we got anything at all
	if (!rawVirtualAddress || rawLogicalAddress.QuadPart == 0) {
		return STATUS_INSUFFICIENT_RESOURCES;
	}
	
	//create the aligned offsets
	alignedOffset = (ULONG_PTR)((Alignment - (rawLogicalAddress.QuadPart & (Alignment - 1))) & (Alignment - 1));
	Buffer->AlignedVirtualAddress = (PULONG)((PUCHAR)rawVirtualAddress + alignedOffset);
	Buffer->AlignedLogicalAddress.QuadPart = rawLogicalAddress.QuadPart + alignedOffset;
	Buffer->RawVirtualAddress = rawVirtualAddress;
	Buffer->RawLogicalAddress = rawLogicalAddress;
	Buffer->RawLength = rawLength;
	
	//confirm alignment matches requirement
	if ( (((ULONG_PTR)Buffer->AlignedVirtualAddress) & (Alignment - 1) ) != 0 
		|| ((Buffer->AlignedLogicalAddress.QuadPart & (Alignment - 1)) != 0) ) {

		DmaAdapter->DmaOperations->FreeCommonBuffer(
			DmaAdapter,
			Buffer->RawLength,
			Buffer->RawLogicalAddress,
			Buffer->RawVirtualAddress,
			FALSE);

		ResetCommonBufferDescriptor(Buffer);
		return STATUS_DATATYPE_MISALIGNMENT;
	}

	//make sure to zero the usable portion of the buffer
	RtlZeroMemory(Buffer->AlignedVirtualAddress, BufferLength);
	return STATUS_SUCCESS;
}

//free a COMMON_BUFFER struct
static inline VOID FreeAlignedCommonBuffer(
	IN PDMA_ADAPTER DmaAdapter,
	IN OUT PHDA_DMA_COMMON_BUFFER Buffer
)
{
	if (!DmaAdapter || !Buffer || Buffer->RawVirtualAddress == NULL) {
		return;
	}

	DmaAdapter->DmaOperations->FreeCommonBuffer(
		DmaAdapter,
		Buffer->RawLength,
		Buffer->RawLogicalAddress,
		Buffer->RawVirtualAddress,
		FALSE);

	ResetCommonBufferDescriptor(Buffer);
}

static inline USHORT return_sound_data_format
(ULONG sample_rate, ULONG channels, ULONG bits_per_sample) {
	USHORT data_format = 0;

	//channels
	data_format = (USHORT)((channels-1) & 0xf);

	//bits per sample
	if(bits_per_sample==16) {
		data_format |= ((0x1)<<4);
	}
	else if(bits_per_sample==20) {
		data_format |= ((0x2)<<4);
	}
	else if(bits_per_sample==24) {
		data_format |= ((0x3)<<4);
	}
	else if(bits_per_sample==32) {
		data_format |= ((0x4)<<4);
	}

	//sample rate
	if (sample_rate == 48000) {
		data_format |= ((0x0)<<8);
	}
	//24000 is supported as a stream rate but NOT a codec format
	else if(sample_rate==16000) {
		data_format |= ((0x2)<<8);
	}
	else if(sample_rate==8000) {
		data_format |= ((0x5)<<8);
	}
	else if(sample_rate==44100) {
		data_format |= ((0x40)<<8);
	}
	else if(sample_rate==22050) {
		data_format |= ((0x41)<<8);
	}
	else if(sample_rate==11025) {
		data_format |= ((0x43)<<8);
	}
	else if(sample_rate==96000) {
		data_format |= ((0x8)<<8);
	}
	else if(sample_rate==32000) {
		data_format |= ((0xA)<<8);
	}
	else if(sample_rate==88200) {
		data_format |= ((0x48)<<8);
	}
	else if(sample_rate==176400) {
		data_format |= ((0x58)<<8);
	}
	else if(sample_rate==192000) {
		data_format |= ((0x18)<<8);
	}
	return data_format;
}

class HDA_Codec;

/*****************************************************************************
 * CAdapterCommon
 *****************************************************************************
 * Adapter common object.
 */
class CAdapterCommon
:   public IAdapterCommon,
    public IAdapterPowerManagement,
    public CUnknown
    
{
private:
	PMDL mdl;
	KSPIN_LOCK RirbLock;
	FAST_MUTEX VerbMutex;
	PDMA_ADAPTER DMA_Adapter;
	PDEVICE_DESCRIPTION pDeviceDescription;
	
	//PCI IDs
	ULONG pci_id;
	USHORT pci_ven;
	USHORT pci_dev;
	
	ULONG pci_sid;
	USHORT pci_ssid;
	USHORT pci_svid;

	PUCHAR pConfigMem;
	USHORT codec_ven;
	USHORT codec_dev;

	// MMIO registers
	volatile PUCHAR m_pHDARegisters;     
	PUCHAR Base;

	//TODO: find everything that assumes an output stream base
    USHORT InputStreamBase;
    USHORT OutputStreamBase;

	// CORB/RIRB buffers for commands to/from codec
	// Must be in different 4k pages
	HDA_DMA_COMMON_BUFFER RirbBuffer;
    HDA_DMA_COMMON_BUFFER CorbBuffer;
	
	//Buffer Description Lists for stream engines
	HDA_DMA_COMMON_BUFFER InputBdl;
	HDA_DMA_COMMON_BUFFER OutputBdl;

	HDA_DMA_COMMON_BUFFER DmaPosBuffer;
	ULONG bad_dpos_count;

	UCHAR interrupt;
	ULONG memLength;
	UCHAR codecNumber;
	UCHAR nSDO;

	UCHAR FirstInputStream;
	UCHAR FirstOutputStream;
	USHORT statests;

	BOOLEAN is64OK;
	BOOLEAN g_bHasClFlush;

	ULONG communication_type;

	ULONG debug_kludge;

	HDA_SETTINGS Settings; //registry settings for this device instance

	// Codec array - packed array of initialized codecs (not sparse)
	HDA_Codec* pCodecs[16];
	UCHAR codecCount;  // Number of actually initialized codecs

    BOOLEAN m_bDMAInitialized;   // DMA initialized flag
    BOOLEAN m_bCORBInitialized;  // CORB initialized flag
    BOOLEAN m_bRIRBInitialized;  // RIRB initialized flag
    PDEVICE_OBJECT m_pDeviceObject;     // Device object used for registry access.
    PDEVICE_OBJECT m_pPDO;              // Physical Device Object for PCI bus access.
    DEVICE_POWER_STATE m_PowerState;    // Current power state of the device.

    PINTERRUPTSYNC          m_pInterruptSync;
    PUCHAR                  m_pWaveBase;
    PUCHAR                  m_pUartBase;
    PPORTWAVECYCLIC         m_pPortWave;
    PPORTDMUS               m_pPortUart;
    PSERVICEGROUP           m_pServiceGroupWave;
    ULONGLONG               m_startTime;
    BOOL                    m_bCaptureActive;
    BYTE                    MixerSettings[DSP_MIX_MAXREGS];

	// ISR diagnostic counters (incremented in InterruptServiceRoutine)
	volatile ULONG          m_IrqStreamCount;
	volatile ULONG          m_IrqCtrlCount;
	volatile ULONG          m_IrqNoneCount;

	//Jack Polling state
	KTIMER JackPollTimer;
	KDPC JackPollDpc;
	WORK_QUEUE_ITEM JackPollWorkItem;

	LONG JackPollingEnabled;
	LONG JackPollingStopping;
	LONG JackPollWorkQueued;
	KEVENT JackPollWorkerIdleEvent;
	BOOLEAN JackPollTimerStarted;

	// Stream Polling state (used when no IRQ is assigned or PollingMode is enabled)
	KTIMER StreamPollTimer;
	KDPC StreamPollDpc;
	KSPIN_LOCK StreamPollLock;
	ULONG m_PollingActiveStreams;
	BOOLEAN m_bStreamPollTimerActive;
	BOOLEAN m_bPollingMode;

	// User-mode IOCTL device interface symbolic link
	UNICODE_STRING m_DeviceInterfaceName;
	BOOLEAN m_bDeviceInterfaceRegistered;

    HDA_INTERRUPT_TYPE AcknowledgeIRQ
    (   void
    );
    BOOLEAN AdapterISR
    (   void
    );
	STDMETHODIMP_(BOOLEAN) StartCorbRirb(void);
	STDMETHODIMP_(void) StopCorbRirb(void);
	STDMETHODIMP_(NTSTATUS) ProbeCodecsOnInterface(
		IN PCSTR interfaceName
	);
	STDMETHODIMP_(NTSTATUS) TryInitializeCodecSlot(
		IN UCHAR codec_number,
		IN PCSTR interfaceName
	);
	STDMETHODIMP_(NTSTATUS) InitPciConfig(void);
	STDMETHODIMP_(NTSTATUS) ReadWriteConfigSpace(
    IN PDEVICE_OBJECT  DeviceObject,
    IN ULONG  ReadOrWrite,  // 0 for read, 1 for write
    IN PVOID  Buffer,
    IN ULONG  Offset,
    IN ULONG  Length
    );

	STDMETHODIMP_(NTSTATUS) WriteConfigSpaceByte(UCHAR offset, UCHAR andByte, UCHAR orByte);
	STDMETHODIMP_(NTSTATUS) WriteConfigSpaceWord(UCHAR offset, USHORT andWord, USHORT orWord);
	STDMETHODIMP_(UCHAR) FindPciCapability(UCHAR targetCapId);
	STDMETHODIMP_(NTSTATUS) DisablePcieNoSnoop(void);

	//Registry manipulation
	STDMETHODIMP_(NTSTATUS) WriteHardwareIdsToRegistry(
		IN HDA_Codec* Codec
	);

	//registry functions moved to registry.cpp

	STDMETHODIMP_(NTSTATUS) StartJackPolling (void);
	STDMETHODIMP_(VOID) StopJackPolling (void);

	static STDMETHODIMP_(VOID) JackPollDpcRoutine(
		KDPC*,
		PVOID DeferredContext,
		PVOID,
		PVOID
	);
	static STDMETHODIMP_(VOID) JackPollWorker(PVOID Context);

	STDMETHODIMP_(VOID) StartStreamPolling(IN BOOLEAN In);
	STDMETHODIMP_(VOID) StopStreamPolling(IN BOOLEAN In);
	STDMETHODIMP_(VOID) StopAllStreamPolling(void);
	static STDMETHODIMP_(VOID) StreamPollDpcRoutine(
		KDPC*,
		PVOID DeferredContext,
		PVOID,
		PVOID
	);

	STDMETHODIMP_(USHORT) hda_setup_bdl(
		PDMACHANNEL    DmaChannel, 
		BOOLEAN        in,
		ULONG          sample_rate,
		USHORT         bit_depth,
		USHORT         channels,
		ULONG          target_interval_ms
	);


public:
    DECLARE_STD_UNKNOWN();
    DEFINE_STD_CONSTRUCTOR(CAdapterCommon);
    ~CAdapterCommon();

    /*****************************************************************************
     * IAdapterCommon methods
     */


    STDMETHODIMP_(NTSTATUS) Init
    (
        IN      PRESOURCELIST   ResourceList,
        IN      PDEVICE_OBJECT  DeviceObject,
		IN      PDEVICE_OBJECT  PDO
    );
    STDMETHODIMP_(PINTERRUPTSYNC) GetInterruptSync
    (   void
    );
	STDMETHODIMP_(PDEVICE_DESCRIPTION) GetDeviceDescription
    (   void
    );
    STDMETHODIMP_(PUNKNOWN *) WavePortDriverDest
    (   void
    );
    STDMETHODIMP_(PUNKNOWN *) MidiPortDriverDest
    (   void
    );
    STDMETHODIMP_(void) SetWaveServiceGroup
    (
        IN      PSERVICEGROUP   ServiceGroup
    );
    STDMETHODIMP_(NTSTATUS) ResetController
    (   void
    );
	STDMETHODIMP_(NTSTATUS) hda_stop_stream
    (   BOOLEAN In
    );
    STDMETHODIMP_(void) MixerRegWrite
    (
        IN      BYTE    Index,
        IN      BYTE    Value
    );
    STDMETHODIMP_(BYTE) MixerRegRead
    (
        IN      BYTE    Index
    );
    STDMETHODIMP_(BOOLEAN) SupportsPcSpeaker();
    void ApplyPcSpeakerMix();
    STDMETHODIMP_(void) MixerReset
    (   void
    );
    STDMETHODIMP RestoreMixerSettingsFromRegistry
    (   void
    );
    STDMETHODIMP SaveMixerSettingsToRegistry
    (   void
    );

	STDMETHODIMP_(HDA_SETTINGS) GetSettings (void) { return Settings; }

	STDMETHODIMP_(NTSTATUS) ProgramDataFormat
    (
        IN  DWORD   dwSampleRate,
		IN  USHORT  Channels,
		IN  USHORT  BitDepth,
		IN  BOOLEAN Input
    );


	STDMETHODIMP_(NTSTATUS) InitHDAController (void);

	STDMETHODIMP_(ULONG)	hda_send_verb(ULONG codec, ULONG node, ULONG verb, ULONG command);
	STDMETHODIMP_(ULONG)	hda_send_raw_verb(ULONG rawVerb);
	STDMETHODIMP_(void)		ApplyInitVerbsFromRegistry(IN LONG CodecFilter = -1);
	STDMETHODIMP_(void)		ApplyPostVerbsFromRegistry(void);
	STDMETHODIMP_(void)		SetDeviceInterface(IN PUNICODE_STRING SymbolicLinkName);
	static ULONG SendVerb(CAdapterCommon* pAdapter, ULONG codec, ULONG node, ULONG verb, ULONG command);
	STDMETHODIMP_(PULONG)	get_bdl_mem(void);
	STDMETHODIMP_(ULONG)	hda_get_actual_stream_position(IN BOOLEAN In);
	STDMETHODIMP_(UCHAR)	hda_get_node_type(ULONG codec, ULONG node);
	STDMETHODIMP_(ULONG)	hda_get_node_connection_entries(ULONG codec, ULONG node, ULONG connection_entries_number);
	STDMETHODIMP_(BOOLEAN)	hda_is_headphone_connected (void);
	STDMETHODIMP_(void)		hda_set_gain(BOOLEAN isInput, ULONG pathType, ULONG gain, UCHAR ch, BOOLEAN mute);
	STDMETHODIMP_(void)		hda_set_input_source(ULONG pathType);
	STDMETHODIMP_(void)		hda_set_analog_cd_passthrough(BOOLEAN enable, UCHAR gain);
	STDMETHODIMP_(void)		hda_start_sound (IN BOOLEAN In);
	STDMETHODIMP_(void)		hda_stop_sound (IN BOOLEAN In);

	STDMETHODIMP_(void)		hda_check_headphone_connection_change(void);
	STDMETHODIMP_(UCHAR)	is_supported_sample_rate(ULONG sample_rate, BOOLEAN Capture);
	STDMETHODIMP_(void)		hda_get_supported_formats(BOOLEAN isInput, PHDA_FORMAT_LIST pFormats);
	STDMETHODIMP_(void)		hda_enable_pin_output(ULONG codec, ULONG pin_node);
	STDMETHODIMP_(void)		hda_disable_pin_output(ULONG codec, ULONG pin_node);
	STDMETHODIMP_(NTSTATUS)	hda_setup_stream_descriptor(
		PDMACHANNEL DmaChannel,
		IN  USHORT  entries, 
		IN  BOOLEAN in
		);

	// HDA controller register read and write functions
	STDMETHODIMP_(UCHAR) readUCHAR(USHORT reg)
	{
		return READ_REGISTER_UCHAR((PUCHAR)(m_pHDARegisters + reg));
	}
	STDMETHODIMP_(void) writeUCHAR(USHORT cmd, UCHAR value)
	{
		WRITE_REGISTER_UCHAR((PUCHAR)(m_pHDARegisters + cmd), value);
	}
	STDMETHODIMP_(void) setUCHARBit(USHORT reg, UCHAR flag)
	{
		writeUCHAR(reg, readUCHAR(reg) | flag);
	}
	STDMETHODIMP_(void) clearUCHARBit(USHORT reg, UCHAR flag)
	{
		writeUCHAR(reg, readUCHAR(reg) & ~flag);
	}
	STDMETHODIMP_(USHORT) readUSHORT(USHORT reg)
	{
		return READ_REGISTER_USHORT((PUSHORT)(m_pHDARegisters + reg));
	}
	STDMETHODIMP_(void) writeUSHORT(USHORT cmd, USHORT value)
	{
		WRITE_REGISTER_USHORT((PUSHORT)(m_pHDARegisters + cmd), value);
	}
	STDMETHODIMP_(ULONG) readULONG(USHORT reg)
	{
		return READ_REGISTER_ULONG((PULONG)(m_pHDARegisters + reg));
	}
	STDMETHODIMP_(void) writeULONG(USHORT cmd, ULONG value)
	{
		WRITE_REGISTER_ULONG((PULONG)(m_pHDARegisters + cmd), value);
	}
	STDMETHODIMP_(void) setULONGBit(USHORT reg, ULONG flag)
	{
		writeULONG(reg, readULONG(reg) | flag);
	}
	STDMETHODIMP_(void) clearULONGBit(USHORT reg, ULONG flag)
	{
		writeULONG(reg, readULONG(reg) & ~flag);
	}

	STDMETHODIMP_(void)		CacheLineFlush(PVOID Destination, ULONG ByteCount);

    
    /*************************************************************************
     * IAdapterPowerManagement implementation
     *
     * This macro is from PORTCLS.H.  It lists all the interface's functions.
     */
    IMP_IAdapterPowerManagement;

    friend
    NTSTATUS
    NewAdapterCommon
    (
        OUT     PADAPTERCOMMON *    OutAdapterCommon,
        IN      PRESOURCELIST       ResourceList
    );
    friend
    NTSTATUS
    InterruptServiceRoutine
    (
        IN      PINTERRUPTSYNC  InterruptSync,
        IN      PVOID           DynamicContext
    );
};

#endif  //_COMMON_H_
