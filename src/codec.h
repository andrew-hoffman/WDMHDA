/*****************************************************************************
 * codec.h - Audio Codec object.
 *****************************************************************************
 * Copyright (c) 2026 Drew Hoffman
 * Released under MIT License, see LICENSE file
 * Code from BleskOS used under MIT license.
 *
 * Quirks definitions from FreeBSD used under 2-Clause BSD license:
 *
 * Copyright (c) 2006 Stephane E. Potvin <sepotvin@videotron.ca>
 * Copyright (c) 2006 Ariff Abdullah <ariff@FreeBSD.org>
 * Copyright (c) 2008-2012 Alexander Motin <mav@FreeBSD.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */


#ifndef _CODEC_H_
#define _CODEC_H_

/*****************************************************************************
 * Forward declarations
 */
struct IAdapterCommon;

/*****************************************************************************
 * Typedefs
 */
typedef ULONG (*HDA_SEND_VERB_FUNC)(IAdapterCommon* adapter, ULONG codec, ULONG node, ULONG verb, ULONG command);

#define MAX_OUTPUT_PATHS 16
#define MAX_OUTPUT_HOPS  10

#define MAX_INPUT_PATHS  4
#define MAX_INPUT_HOPS   6
#define MAX_BEEP_MIXERS  8

typedef enum _HDA_OUTPUT_MODE {
    HDA_OUTPUT_MODE_NONE = 0,
    HDA_OUTPUT_MODE_SPEAKER,
    HDA_OUTPUT_MODE_HEADPHONE,
    HDA_OUTPUT_MODE_DOCK
} HDA_OUTPUT_MODE;

typedef struct
{	
	ULONG path_type;
	ULONG audio_output_node_number;
    ULONG audio_output_node_sample_capabilities;
    ULONG audio_output_node_stream_format_capabilities;
    ULONG output_amp_node_number;
    ULONG output_amp_node_capabilities;
    ULONG mute_amp_node_number;
    ULONG mute_amp_node_capabilities;
} HDA_NODE_PATH, *PHDA_NODE_PATH;

typedef struct _HDA_OUTPUT_LIST {
    ULONG count;
    HDA_NODE_PATH paths[MAX_OUTPUT_PATHS];
} HDA_OUTPUT_LIST;

// One intermediate Mixer or Selector widget between an ADC and an input Pin.
typedef struct _HDA_INPUT_HOP {
    ULONG   node_number;        // Intermediate Mixer or Selector NID
    BOOLEAN is_mixer;           // TRUE if Audio Mixer (0x2), FALSE if Audio Selector (0x3)
    ULONG   connection_index;   // Upstream connection list index on this widget toward the pin
} HDA_INPUT_HOP;

// Input path - records one ADC->[mixer/selector...]->pin signal chain.
// NOTE: first few fields need to be in the same place as the hda_node_path struct
typedef struct
{
    ULONG path_type;                    // HDA_PIN_MIC_IN, HDA_PIN_LINE_IN, etc.
	ULONG audio_input_node_number;      // ADC (audio-input converter) NID
    ULONG audio_input_node_sample_capabilities;
    ULONG audio_input_node_stream_format_capabilities;
	ULONG input_amp_node_number;        // Node used for record level
    ULONG input_amp_node_capabilities;
	
	ULONG input_amp_conn_index;         // Connection index on input_amp_node_number
    ULONG pin_node_number;              // Input pin complex NID
    ULONG adc_conn_index;               // Index on ADC's connection list
    ULONG hop_count;                    // Number of intermediate Mixer/Selector widgets (0 = direct ADC->Pin)
    HDA_INPUT_HOP hops[MAX_INPUT_HOPS]; // Ordered from ADC-adjacent hop[0] to pin-adjacent hop[hop_count-1]   
} HDA_INPUT_PATH, *PHDA_INPUT_PATH;

typedef struct _HDA_INPUT_LIST {
    ULONG count;
    HDA_INPUT_PATH paths[MAX_INPUT_PATHS];
} HDA_INPUT_LIST;

/*****************************************************************************
 * Constants for HD Audio Codec
 *****************************************************************************
 */

// Widget types
#define HDA_WIDGET_AUDIO_OUTPUT 0x0
#define HDA_WIDGET_AUDIO_INPUT 0x1
#define HDA_WIDGET_AUDIO_MIXER 0x2
#define HDA_WIDGET_AUDIO_SELECTOR 0x3
#define HDA_WIDGET_PIN_COMPLEX 0x4
#define HDA_WIDGET_POWER_WIDGET 0x5
#define HDA_WIDGET_VOLUME_KNOB 0x6
#define HDA_WIDGET_BEEP_GENERATOR 0x7
#define HDA_WIDGET_VENDOR_DEFINED 0xF

// Pin definitions
#define HDA_PIN_LINE_OUT 0x0
#define HDA_PIN_SPEAKER 0x1
#define HDA_PIN_HEADPHONE_OUT 0x2
#define HDA_PIN_CD 0x3
#define HDA_PIN_SPDIF_OUT 0x4
#define HDA_PIN_DIGITAL_OTHER_OUT 0x5
#define HDA_PIN_MODEM_LINE_SIDE 0x6
#define HDA_PIN_MODEM_HANDSET_SIDE 0x7
#define HDA_PIN_LINE_IN 0x8
#define HDA_PIN_AUX 0x9
#define HDA_PIN_MIC_IN 0xA
#define HDA_PIN_TELEPHONY 0xB
#define HDA_PIN_SPDIF_IN 0xC
#define HDA_PIN_DIGITAL_OTHER_IN 0xD
#define HDA_PIN_RESERVED 0xE
#define HDA_PIN_OTHER 0xF

// Node types
#define HDA_OUTPUT_NODE 0x1
#define HDA_INPUT_NODE 0x2
#define REALTEK_COEF_NODE 0x20

// Definitions for Verb 0x707 (Set Pin Widget Control)
#define PIN_CTL_IN_ENABLE		0x20
#define PIN_CTL_OUT_ENABLE      0x40
#define PIN_CTL_HP_ENABLE       0x80

// Definitions for Verb 0xF1C (Pin Configuration Register)
#define PIN_CFG_DEVICE_MASK     (0x0FU << 20)
#define PIN_CFG_DEVICE_HP_OUT   (0x05U << 20)

// Definitions for Parameter 0x0C (Pin Capabilities)
#define PIN_CAP_HP_DRV          (1U << 3)
#define PIN_CAP_VREF_50         (1U << 9)
#define PIN_CAP_VREF_80         (1U << 12)
#define PIN_CAP_VREF_100        (1U << 13)

// VREF Selection Values (Bits [2:0] of Verb 0x707)
#define VREF_HIZ                0x00
#define VREF_50                 0x01
#define VREF_80                 0x04
#define VREF_100                0x05


#define HDAA_GPIO_SHIFT(n)	(n * 3)
#define HDAA_GPIO_MASK(n)	(0x7 << (n * 3))
#define HDAA_GPIO_KEEP(n)	(0x0 << (n * 3))
#define HDAA_GPIO_SET(n)	(0x1 << (n * 3))
#define HDAA_GPIO_CLEAR(n)	(0x2 << (n * 3))
#define HDAA_GPIO_DISABLE(n)	(0x3 << (n * 3))
#define HDAA_GPIO_INPUT(n)	(0x4 << (n * 3))

// Codec quirks
#define HDA_QUIRK_ALC292_DELL_M4800  1
#define HDA_QUIRK_EEEPC_701			(1 << 1)

/* 9 - 25 = anything else */
#define HDAA_QUIRK_SOFTPCMVOL	(1 << 9)
#define HDAA_QUIRK_FIXEDRATE	(1 << 10)
#define HDAA_QUIRK_FORCESTEREO	(1 << 11)
#define HDAA_QUIRK_EAPDINV		(1 << 12)
#define HDAA_QUIRK_SENSEINV		(1 << 14)

/* 26 - 31 = vrefs */
//Sets allowed voltage reference values for input/output pin widget
#define HDAA_QUIRK_IVREF50		(1 << 26)
#define HDAA_QUIRK_IVREF80		(1 << 27)
#define HDAA_QUIRK_IVREF100		(1 << 28)
#define HDAA_QUIRK_OVREF50		(1 << 29)
#define HDAA_QUIRK_OVREF80		(1 << 30)
#define HDAA_QUIRK_OVREF100		(1U << 31)

#define HDAA_QUIRK_IVREF	(HDAA_QUIRK_IVREF50 | HDAA_QUIRK_IVREF80 | \
						HDAA_QUIRK_IVREF100)
#define HDAA_QUIRK_OVREF	(HDAA_QUIRK_OVREF50 | HDAA_QUIRK_OVREF80 | \
						HDAA_QUIRK_OVREF100)
#define HDAA_QUIRK_VREF		(HDAA_QUIRK_IVREF | HDAA_QUIRK_OVREF)


// HDA verbs
#define VERB_GET_PARAMETER			0xF00
#define VERB_GET_CONN_LIST_ENTRY	0xF02
#define VERB_GET_CONFIG_DEFAULT		0xF1C
#define VERB_GET_SUBSYSTEM_ID		0xF20
#define VERB_GET_PIN_SENSE			0xF09
#define VERB_SET_PIN_WIDGET_CONTROL	0x707
#define VERB_SET_EAPD_BTLENABLE		0x70C
#define VERB_GET_CONN_LIST_LEN		0xF00
#define AC_PAR_CONNLIST_LEN			0x0E
#define VERB_SET_CONNECT_SEL		0x701
#define VERB_GET_CONNECT_SEL		0xF01
#define VERB_SET_COEF_INDEX			0x500
#define VERB_GET_COEF_INDEX			0xD00
#define VERB_SET_PROC_COEF			0x400
#define VERB_GET_PROC_COEF			0xC00
#define VERB_GET_PIN_WIDGET_CONTROL 0xF07
#define VERB_GET_EAPD_BTLENABLE     0xF0C
#define VERB_GET_AMP_GAIN_MUTE      0xB00
#define VERB_SET_AMP_GAIN_MUTE      0x300

// Pin Widget Control bits
#define PINCTL_OUT_EN				0x40
#define PINCTL_IN_EN				0x20

// GET_PARAMETER id's
#define AC_PAR_AUDIO_WIDGET_CAP		0x09
#define AC_PAR_PIN_CAP				0x0C

// Widget caps helpers
#define AC_WCAP_TYPE_SHIFT 20
#define AC_WCAP_TYPE_MASK  (0xF << AC_WCAP_TYPE_SHIFT)
#define AC_WCAP_TYPE_PIN   (0x4 << AC_WCAP_TYPE_SHIFT)



/*****************************************************************************
 * HDA_Codec Class Definition
 *****************************************************************************
 * HD Audio Codec object for managing individual codec instances on the link.
 * Supports up to 16 codecs per HD Audio link as per the spec.
 */
class HDA_Codec
{
private:
    IAdapterCommon* pAdapter;           // Reference to parent adapter
    UCHAR codec_address;                // Codec address on the link (0-15)

    ULONG codec_id;                     // Codec vendor ID and device ID
	ULONG codec_subsystem_id;           // Codec subsystem ID reported by the AFG
	ULONG controller_subsystem_id;		// Controller subsys ID from PCI cfg space
	ULONG revision_id;
	ULONG codec_quirks;                 // Hardware-specific initialization flags
	
	//codec device IDs
	USHORT codec_ven;
	USHORT codec_dev;

	BOOLEAN isRealtek;					// Realtek codecs need different init order
    
    BOOLEAN useSpdif;                   // Use SPDIF flag
    BOOLEAN useAltOut;                  // Use alternate output flag
    BOOLEAN skipCodecParser;            // Skip AFG topology parser flag
    
    HDA_OUTPUT_MODE selected_output_mode;
    ULONG length_of_node_path;

    ULONG afg_node_sample_capabilities;
    ULONG afg_node_stream_format_capabilities;
    ULONG afg_node_input_amp_capabilities;
    ULONG afg_node_output_amp_capabilities;

	USHORT prev_data_format;
	USHORT prev_input_data_format;

	//Codec output paths
	HDA_OUTPUT_LIST out_paths;

	//Codec input paths
	HDA_INPUT_LIST in_paths;
	
	// Saved path nodes
	
	
    ULONG speaker_nodes[MAX_OUTPUT_PATHS]; // Speakers will be muted when headphones are plugged in
    ULONG speaker_count;
    ULONG headphone_nodes[MAX_OUTPUT_PATHS];
    ULONG headphone_count;
    ULONG lineout_nodes[MAX_OUTPUT_PATHS];
    ULONG lineout_count;
    ULONG dock_lineout_nodes[MAX_OUTPUT_PATHS];
    ULONG dock_lineout_count;
    ULONG pin_digital_nodes[MAX_OUTPUT_PATHS];
    ULONG pin_digital_count;
    ULONG pin_mic_in_nodes[MAX_INPUT_PATHS];
    ULONG pin_mic_in_count;
    ULONG pin_line_in_nodes[MAX_INPUT_PATHS];
    ULONG pin_line_in_count;
    ULONG adc_nodes[MAX_INPUT_PATHS * 4];
    ULONG adc_count;
    ULONG pin_cd_node_number;
    ULONG analog_mixer_node_number;
    ULONG analog_cd_mixer_index;
    ULONG active_input_source;

    ULONG beep_node;
    ULONG beep_amp_node;
    ULONG beep_amp_index;
    ULONG beep_amp_caps;
    BOOLEAN beep_amp_is_output;
	
	LONG HpPollingEnabled;
    LONG InShutdown;

    void ForceEapd(ULONG pinNid, BOOLEAN enable);

    ULONG ReadCoef(USHORT node, USHORT idx);
    void WriteCoef(USHORT node, USHORT idx, USHORT val);
    void ApplyAlc292HeadphoneMode();
	BOOLEAN IsDockLineoutPresent();
    void SetOutAmpLR(ULONG nid, BOOLEAN mute, UCHAR gain);
    void ApplyEeeInit();
    ULONG get_amp_caps(ULONG nid, BOOLEAN is_output);
    void init_input_source_node(ULONG nid, BOOLEAN is_mic, BOOLEAN set_format);
    void configure_input_hop(ULONG hop_nid, ULONG hop_conn, BOOLEAN is_mixer, BOOLEAN unmute_input, PULONG p_in_amp_caps);
    void DiscoverPcSpeakerPath(ULONG afg_node_number, ULONG beep_pin_fallback);


public:
    BOOLEAN SupportsPcSpeaker() { return (BOOLEAN)(beep_amp_node != 0 && beep_amp_caps != 0); }
    void SetPcSpeaker(UCHAR left, UCHAR right, BOOLEAN muteLeft, BOOLEAN muteRight);
    explicit HDA_Codec(UCHAR num, ULONG pci_sid, HDA_SETTINGS Settings, IAdapterCommon* adapter);
    ~HDA_Codec();

	STDMETHODIMP InitializeCodec();
	STDMETHODIMP_(ULONG) send_verb(
        ULONG Node,
        ULONG Verb,
        ULONG Payload
    );

	STDMETHODIMP initialize_audio_function_group(ULONG afg_node_number); 
	STDMETHODIMP_(UCHAR) get_node_type(ULONG node);
	STDMETHODIMP_(ULONG) get_node_connection_entries(ULONG node, ULONG connection_entries_number);

	STDMETHODIMP initialize_output_pin(ULONG pin_node_number, HDA_NODE_PATH& path);
	STDMETHODIMP initialize_audio_output(ULONG output_node_number, HDA_NODE_PATH& path);
	STDMETHODIMP initialize_audio_mixer(ULONG audio_mixer_node_number, HDA_NODE_PATH& path);
	STDMETHODIMP initialize_audio_selector(ULONG audio_selector_node_number, HDA_NODE_PATH& path);

	STDMETHODIMP initialize_input_pin(ULONG pin_node_number, HDA_INPUT_PATH& path);
	STDMETHODIMP_(BOOLEAN) find_input_path_from_adc(ULONG adc_nid, ULONG target_pin_nid, HDA_INPUT_PATH& path);
	STDMETHODIMP_(void) initialize_audio_input_node(ULONG adc_nid, HDA_INPUT_PATH& path);

	STDMETHODIMP_(BOOLEAN) is_headphone_connected(void);
	STDMETHODIMP_(void) check_headphone_connection_change(void);

	STDMETHODIMP_(void) set_gain(BOOLEAN isInput, ULONG pathType, ULONG gain, UCHAR ch, BOOLEAN mute);
	STDMETHODIMP_(void) set_input_source(ULONG path_type);
	STDMETHODIMP_(void) set_analog_cd_passthrough(BOOLEAN enable, UCHAR gain);
	STDMETHODIMP_(void) set_node_gain(ULONG node, ULONG node_type, ULONG capabilities, ULONG gain, UCHAR ch, BOOLEAN mute, UCHAR index = 0);

	STDMETHODIMP_(UCHAR) is_supported_channel_size(UCHAR size);
	STDMETHODIMP_(UCHAR) is_supported_sample_rate(ULONG sample_rate, BOOLEAN Capture);
	STDMETHODIMP_(ULONG) get_sample_capabilities(BOOLEAN isInput);
	STDMETHODIMP_(void) get_supported_formats(BOOLEAN isInput, PHDA_FORMAT_LIST pFormats);
	static void BuildFormatListFromCaps(ULONG sample_caps, PHDA_FORMAT_LIST pFormats);
	
	STDMETHODIMP_(void) enable_pin_input(ULONG pin_node, BOOLEAN is_microphone);
	STDMETHODIMP_(void) enable_pin_output(ULONG pin_node, BOOLEAN is_headphone);
	STDMETHODIMP_(void) disable_pin(ULONG pin_node);

	STDMETHODIMP ProgramDataFormat(
	IN  DWORD dwSampleRate,
	IN  USHORT			Channels,
	IN  USHORT			BitDepth,
	IN  BOOLEAN         Input);

	STDMETHODIMP_(void) shutdown(BOOLEAN down);
    
    // Accessors
    UCHAR GetCodecAddress() const { return codec_address; }
    ULONG GetCodecId() const { return codec_id; }
    USHORT GetCodecVendorId() const { return codec_ven; }
    USHORT GetCodecDeviceId() const { return codec_dev; }
    ULONG GetCodecSubsystemId() const { return codec_subsystem_id; }
    BOOLEAN IsInitialized() const { return (BOOLEAN) (out_paths.count > 0); }
};

typedef HDA_Codec *PHDACODEC;

#endif // _CODEC_H_
