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
#define DSP_MIX_MAXREGS         (DSP_MIX_BASSIDX_R + 1)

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

/* PCI space */
#define HDA_PCIREG_TCSEL 0x44

//Defines for Intel SCH HDA snoop control
#define INTEL_SCH_HDA_DEVC 0x78
#define INTEL_SCH_HDA_DEVC_NOSNOOP (1<<11)

/* Defines for ATI HD Audio support in SB450 south bridge */
#define ATI_SB450_HDAUDIO_MISC_CNTR2_ADDR 0x42
//disable non-snoop on ALL transactions
//see p.230 of AMD SB600 Register Reference Guide
#define ATI_SB450_HDAUDIO_ENABLE_SNOOP 0x03 

/* Defines for Nvidia HDA support */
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

	STDMETHOD_(UCHAR,hda_is_supported_sample_rate)
    (   THIS_
		IN  ULONG           sample_rate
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

#endif  //_COMMON_H_
