/*****************************************************************************
 * codec.cpp - Audio Codec object.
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

#include <stdarg.h>
#include "common.h"
#include "codec.h"
#include "hdac_vendor.h"

#define STR_MODULENAME "HDA_Codec: "

typedef struct _HDA_CODEC_QUIRK_ENTRY {
	ULONG controller_subsystem_id;
	ULONG codec_id;
	ULONG subsystem_id;
	ULONG quirk_on, quirk_off;
	ULONG gpio;
} HDA_CODEC_QUIRK_ENTRY;

static ULONG hda_lookup_codec_quirks
(ULONG controller_subsystem_id, ULONG codec_id, ULONG subsystem_id, ULONG *p_gpio = NULL)
{
	static const HDA_CODEC_QUIRK_ENTRY quirk_table[] = {
		
	{ HDA_MATCH_ALL, 0x10EC0292, 0x102805CC, HDA_QUIRK_ALC292_DELL_M4800, 0, 0},

	// Dell Latitude E6400 (and others) with IDT 92HD71B7X: enable GPIO 0 for EAPD amplifier power
	{ HDA_MATCH_ALL, HDA_CODEC_IDT92HD71B7, HDA_MATCH_ALL, 0, 0, HDAA_GPIO_SET(0) },

	//Asus EEE PC 701
	{ 0x104382A1, 0x10EC0662, HDA_MATCH_ALL, HDA_QUIRK_EEEPC_701, 0, 0},

	//Remainder of list taken from FreeBSD.

	/*
	 * XXX Force stereo quirk. Monoural recording / playback
	 *     on few codecs (especially ALC880) seems broken or
	 *     perhaps unsupported.
	 *
	 *	(not needed by me at the moment but FYI for the future)
	 */

	{ HDA_MATCH_ALL, HDA_MATCH_ALL, HDA_MATCH_ALL,
	    HDAA_QUIRK_FORCESTEREO | HDAA_QUIRK_IVREF, 0,
	    0 },

	{ ACER_ALL_SUBVENDOR, HDA_MATCH_ALL, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ ASUS_G2K_SUBVENDOR, HDA_CODEC_ALC660, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ ASUS_M5200_SUBVENDOR, HDA_CODEC_ALC880, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ ASUS_A7M_SUBVENDOR, HDA_CODEC_ALC880, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ ASUS_A7T_SUBVENDOR, HDA_CODEC_ALC882, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ ASUS_W2J_SUBVENDOR, HDA_CODEC_ALC882, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ ASUS_U5F_SUBVENDOR, HDA_CODEC_AD1986A, HDA_MATCH_ALL,
	    HDAA_QUIRK_EAPDINV, 0,
	    0 },
	{ ASUS_A8X_SUBVENDOR, HDA_CODEC_AD1986A, HDA_MATCH_ALL,
	    HDAA_QUIRK_EAPDINV, 0,
	    0 },
	{ ASUS_F3JC_SUBVENDOR, HDA_CODEC_ALC861, HDA_MATCH_ALL,
	    HDAA_QUIRK_OVREF, 0,
	    0 },
	{ UNIWILL_9075_SUBVENDOR, HDA_CODEC_ALC861, HDA_MATCH_ALL,
	    HDAA_QUIRK_OVREF, 0, 
	    0 },
	/*{ ASUS_M2N_SUBVENDOR, HDA_CODEC_AD1988, HDA_MATCH_ALL,
	    HDAA_QUIRK_IVREF80, HDAA_QUIRK_IVREF50 | HDAA_QUIRK_IVREF100,
	    0 },*/
	{ MEDION_MD95257_SUBVENDOR, HDA_CODEC_ALC880, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(1) },
	{ LENOVO_3KN100_SUBVENDOR, HDA_CODEC_AD1986A, HDA_MATCH_ALL,
	    HDAA_QUIRK_EAPDINV | HDAA_QUIRK_SENSEINV, 0,
	    0 },
	{ SAMSUNG_Q1_SUBVENDOR, HDA_CODEC_AD1986A, HDA_MATCH_ALL,
	    HDAA_QUIRK_EAPDINV, 0,
	    0 },
	{ APPLE_MB3_SUBVENDOR, HDA_CODEC_ALC885, HDA_MATCH_ALL,
	    HDAA_QUIRK_OVREF50, 0,
	    HDAA_GPIO_SET(0) },
	{ APPLE_INTEL_MAC, HDA_CODEC_STAC9221, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) | HDAA_GPIO_SET(1) },
	{ APPLE_MACBOOKAIR31, HDA_CODEC_CS4206, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(1) | HDAA_GPIO_SET(3) },
	{ HDA_MATCH_ALL, HDA_CODEC_CS4208, APPLE_MACBOOKAIR61,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ HDA_MATCH_ALL, HDA_CODEC_CS4208, APPLE_MACBOOKAIR62,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ APPLE_MACBOOKPRO55, HDA_CODEC_CS4206, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(1) | HDAA_GPIO_SET(3) },
	{ APPLE_MACBOOKPRO71, HDA_CODEC_CS4206, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(1) | HDAA_GPIO_SET(3) },
	{ HDA_INTEL_MACBOOKPRO92, HDA_CODEC_CS4206, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(1) | HDAA_GPIO_SET(3) },
	{ DELL_D630_SUBVENDOR, HDA_CODEC_STAC9205X, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ DELL_V1400_SUBVENDOR, HDA_CODEC_STAC9228X, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(2) },
	{ DELL_V1500_SUBVENDOR, HDA_CODEC_STAC9205X, HDA_MATCH_ALL,
	    0, 0,
	    HDAA_GPIO_SET(0) },
	{ HDA_MATCH_ALL, HDA_CODEC_AD1988, HDA_MATCH_ALL,
	    HDAA_QUIRK_IVREF80, HDAA_QUIRK_IVREF50 | HDAA_QUIRK_IVREF100,
	    0 },
	{ HDA_MATCH_ALL, HDA_CODEC_AD1988B, HDA_MATCH_ALL,
	    HDAA_QUIRK_IVREF80, HDAA_QUIRK_IVREF50 | HDAA_QUIRK_IVREF100,
	    0 },
	{ HDA_MATCH_ALL, HDA_CODEC_CX20549, HDA_MATCH_ALL,
	    0, HDAA_QUIRK_FORCESTEREO,
	    0 },
	/* Mac Pro 1,1 requires ovref for proper volume level. */
	{ HDA_MATCH_ALL, HDA_CODEC_ALC885, 0x106b0c00,
	    0, HDAA_QUIRK_OVREF,
	    0 },

	{ 0, 0, 0, 0, 0 } //End of list sentinel

	};

	ULONG quirks_sum = 0;
	ULONG gpio_sum = 0;

	for (ULONG i = 0; quirk_table[i].codec_id != 0; ++i) {

		BOOLEAN match_codec		 = (codec_id     == quirk_table[i].codec_id 
								|| HDA_MATCH_ALL == quirk_table[i].codec_id
								   );

		BOOLEAN match_subsystem  = (subsystem_id == quirk_table[i].subsystem_id 
								|| HDA_MATCH_ALL == quirk_table[i].subsystem_id
								   );

		BOOLEAN match_controller = (controller_subsystem_id == quirk_table[i].controller_subsystem_id
								|| HDA_MATCH_ALL            == quirk_table[i].controller_subsystem_id
								   );

		if (match_codec && match_subsystem && match_controller) {
			//apply codec quirks from list
			DOUT(DBG_SYSINFO, ("Applying codec quirk %d", i));
			quirks_sum |= quirk_table[i].quirk_on;
			quirks_sum &= ~quirk_table[i].quirk_off;
			gpio_sum |= quirk_table[i].gpio;
		}
	}

	if (p_gpio) *p_gpio = gpio_sum;
	return quirks_sum;
}

/*****************************************************************************
 * HDA_Codec::HDA_Codec()
 *****************************************************************************
 * Constructor - Initializes a codec object
 */
HDA_Codec::HDA_Codec(BOOLEAN spdif, BOOLEAN altOut, UCHAR address, ULONG pci_sid, IAdapterCommon* adapter)
    : pAdapter(adapter),
      codec_address(address),
      useSpdif(spdif),
      useAltOut(altOut),
      codec_id(0),
	  codec_subsystem_id(0),
	  controller_subsystem_id(pci_sid),
	  codec_quirks(0),
	  codec_ven(0),
	  codec_dev(0),
	  revision_id(0),
	  isRealtek(FALSE),
	  InShutdown(FALSE),
      selected_output_mode(HDA_OUTPUT_MODE_NONE),
      length_of_node_path(0),
      afg_node_sample_capabilities(0),
      afg_node_stream_format_capabilities(0),
      afg_node_input_amp_capabilities(0),
      afg_node_output_amp_capabilities(0),
	  prev_data_format(0),
	  prev_input_data_format(0),
	  speaker_count(0),
	  headphone_count(0),
	  lineout_count(0),
	  dock_lineout_count(0),
	  pin_cd_node_number(0),
	  analog_mixer_node_number(0),
	  analog_cd_mixer_index(0xFF),
	  active_input_source(0)
{
	RtlZeroMemory(&out_paths, sizeof(out_paths));
	RtlZeroMemory(&in_paths, sizeof(in_paths));
	RtlZeroMemory(speaker_nodes, sizeof(speaker_nodes));
	RtlZeroMemory(headphone_nodes, sizeof(headphone_nodes));
	RtlZeroMemory(lineout_nodes, sizeof(lineout_nodes));
	RtlZeroMemory(dock_lineout_nodes, sizeof(dock_lineout_nodes));
}

/*****************************************************************************
 * HDA_Codec::~HDA_Codec()
 *****************************************************************************
 * Destructor - Cleans up codec object
 */
HDA_Codec::~HDA_Codec()
{
	InShutdown = TRUE;
	// Cleanup if needed
}

/*****************************************************************************
 * HDA_Codec::InitializeCodec()
 *****************************************************************************
 */

STDMETHODIMP_(NTSTATUS) HDA_Codec::InitializeCodec()
{
    PAGED_CODE ();

	if (InShutdown) return STATUS_UNSUCCESSFUL;

	// Initialize output and input paths
	RtlZeroMemory(&out_paths, sizeof(HDA_OUTPUT_LIST));
	RtlZeroMemory(&in_paths, sizeof(HDA_INPUT_LIST));

	//test if this codec exists
	codec_id = hda_send_verb(0, 0xF00, 0);
	if(codec_id == 0x00000000) {
		return STATUS_NOT_FOUND;
	}

	codec_ven = (USHORT)(codec_id >> 16);
	codec_dev = (USHORT)(codec_id & 0xFFFF);

	if(codec_ven == 0x10ec){
		isRealtek = TRUE;
	}

	revision_id = hda_send_verb(0, 0xF00, 0x02);

	//log basic codec info
	DbgPrint( "\nCodec #%d VID:0x%04X PID:0x%04X REV:0x%08X\n", 
	codec_address, codec_ven, codec_dev, revision_id);

	//Realtek ALC280 needs a longer delay after reset
	//otherwise any read but the codec ID gives an error.
	KeStallExecutionProcessor(500);

	//find Audio Function Groups
	ULONG response = hda_send_verb(0, 0xF00, 0x04);

	DOUT (DBG_SYSINFO, ( "First Audio Function Group node: 0x%x Number of AFGs: %d", 
	 (response >> 16) & 0xFF, response & 0xFF 
	 ));
	ULONG node = (response >> 16) & 0xFF;
	for(ULONG last_node = (node + (response & 0xFF)); node < last_node; node++) {
		if((hda_send_verb(node, 0xF00, 0x05) & 0x7F)==0x01) { //this is Audio Function Group
			//initialize first Audio Function Group, if it doesn't work keep trying others
			DOUT (DBG_SYSINFO, ("Init AFG node 0x%x", node));
			if ( NT_SUCCESS( hda_initialize_audio_function_group(node) )){
				DOUT (DBG_SYSINFO, ("Success"));
				return STATUS_SUCCESS;
			} else {
				DOUT (DBG_SYSINFO, ("Failed!"));
			}
		}
	}
	DOUT (DBG_ERROR, ("HDA ERROR: No AFG found in this codec"));
	return STATUS_NOT_FOUND;	
}

/*****************************************************************************
 * HDA_Codec::initialize_audio_function_group
 *****************************************************************************
 */

STDMETHODIMP_(NTSTATUS) HDA_Codec::hda_initialize_audio_function_group(ULONG afg_node_number) {
	PAGED_CODE ();
	HDA_NODE_PATH path;

	RtlZeroMemory(&path, sizeof(HDA_NODE_PATH));

	//reset AFG
	hda_send_verb(afg_node_number, 0x7FF, 0x00);

	KeStallExecutionProcessor(500);

	//disable unsolicited responses
	hda_send_verb(afg_node_number, 0x708, 0x00);

	//enable power for AFG
	hda_send_verb(afg_node_number, 0x705, 0x00);

	ULONG codec_gpio_quirk = 0;
	codec_subsystem_id = hda_send_verb(afg_node_number, VERB_GET_SUBSYSTEM_ID, 0x00);
	codec_quirks = hda_lookup_codec_quirks(
		controller_subsystem_id, codec_id, codec_subsystem_id, &codec_gpio_quirk);
	DOUT (DBG_SYSINFO, ("Codec subsystem ID: 0x%08x", codec_subsystem_id));
	DOUT (DBG_SYSINFO, ("Codec quirks: 0x%08x", codec_quirks));
	DOUT (DBG_SYSINFO, ("Codec GPIO quirks: 0x%08x", codec_gpio_quirk));

	// Query GPIO capabilities on AFG node (Parameter 0x11: bits 7:0 = NumGPIOs)
	ULONG gpio_count_param = hda_send_verb(afg_node_number, 0xF00, 0x11);
	ULONG num_gpios = gpio_count_param & 0xFF;
	DOUT (DBG_SYSINFO, ("AFG GPIO capabilities: 0x%08x (num_gpios=%lu)", gpio_count_param, num_gpios));

	if (num_gpios > 0) {
		ULONG gmask = hda_send_verb(afg_node_number, 0xF16, 0);
		ULONG gdir  = hda_send_verb(afg_node_number, 0xF17, 0);
		ULONG gdata = hda_send_verb(afg_node_number, 0xF15, 0);
		DOUT(DBG_SYSINFO, ("Initial AFG GPIO mask=%08lX dir=%08lX data=%08lX", gmask, gdir, gdata));

		if (codec_gpio_quirk != 0) {
			for (ULONG b = 0; b < num_gpios; b++) {
				ULONG act = (codec_gpio_quirk >> (b * 3)) & 0x7;
				if (act == 1) { // HDAA_GPIO_SET
					gmask |= (1 << b);
					gdir  |= (1 << b);
					gdata |= (1 << b);
				} else if (act == 2) { // HDAA_GPIO_CLEAR
					gmask |= (1 << b);
					gdir  |= (1 << b);
					gdata &= ~(1 << b);
				} else if (act == 3) { // HDAA_GPIO_DISABLE
					gmask &= ~(1 << b);
				} else if (act == 4) { // HDAA_GPIO_INPUT
					gmask |= (1 << b);
					gdir  &= ~(1 << b);
				}
			}

			hda_send_verb(afg_node_number, 0x716, gmask);
			hda_send_verb(afg_node_number, 0x717, gdir);
			hda_send_verb(afg_node_number, 0x715, gdata);

			ULONG gmask_post = hda_send_verb(afg_node_number, 0xF16, 0);
			ULONG gdir_post  = hda_send_verb(afg_node_number, 0xF17, 0);
			ULONG gdata_post = hda_send_verb(afg_node_number, 0xF15, 0);
			DOUT(DBG_SYSINFO, ("Configured AFG GPIO mask=%08lX dir=%08lX data=%08lX", 
				gmask_post, gdir_post, gdata_post));
		}
	}

	if (codec_id == 0x10EC0292) {
		// Linux leaves EAPD under standard verb control on all ALC292 codecs.
		ULONG coef4 = ReadCoef(REALTEK_COEF_NODE, 0x04);
		WriteCoef(REALTEK_COEF_NODE, 0x04, (USHORT)(coef4 & ~0x8000));
	}

	if (codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) {
		ApplyAlc292HeadphoneMode();
	}

	//read available info
	afg_node_sample_capabilities = hda_send_verb(afg_node_number, 0xF00, 0x0A);
	afg_node_stream_format_capabilities = hda_send_verb(afg_node_number, 0xF00, 0x0B);
	afg_node_input_amp_capabilities = hda_send_verb(afg_node_number, 0xF00, 0x0D);
	afg_node_output_amp_capabilities = hda_send_verb(afg_node_number, 0xF00, 0x12);

	//log AFG info
	DOUT (DBG_SYSINFO, ("\nAudio Function Group node 0x%x", afg_node_number));
	DOUT (DBG_SYSINFO, ("\nAFG sample capabilities: 0x%x", afg_node_sample_capabilities));
	DOUT (DBG_SYSINFO, ("\nAFG stream format capabilities: 0x%x", afg_node_stream_format_capabilities));
	DOUT (DBG_SYSINFO, ("\nAFG input amp capabilities: 0x%x", afg_node_input_amp_capabilities));
	DOUT (DBG_SYSINFO, ("\nAFG output amp capabilities: 0x%x", afg_node_output_amp_capabilities));

	// pin_* are local to this function
	ULONG subordinate_node_count_reponse = hda_send_verb(afg_node_number, 0xF00, 0x04);
	ULONG pin_speaker_nodes[MAX_OUTPUT_PATHS];
	ULONG pin_speaker_count = 0;
	ULONG pin_headphone_nodes[MAX_OUTPUT_PATHS];
	ULONG pin_headphone_count = 0;
	ULONG pin_lineout_nodes[MAX_OUTPUT_PATHS];
	ULONG pin_lineout_count = 0;
	ULONG pin_lineout_seq0_count = 0;
	ULONG pin_digital_nodes[MAX_OUTPUT_PATHS];
	ULONG pin_digital_count = 0;
	ULONG pin_mic_in_node_number = 0;
	ULONG pin_line_in_node_number = 0;
	ULONG pin_cd_in_node_number = 0;

	RtlZeroMemory(pin_speaker_nodes, sizeof(pin_speaker_nodes));
	RtlZeroMemory(pin_headphone_nodes, sizeof(pin_headphone_nodes));
	RtlZeroMemory(pin_lineout_nodes, sizeof(pin_lineout_nodes));
	RtlZeroMemory(pin_digital_nodes, sizeof(pin_digital_nodes));
	
	//clear all stored nodes
	RtlZeroMemory(speaker_nodes, sizeof(speaker_nodes));
	RtlZeroMemory(headphone_nodes, sizeof(headphone_nodes));
	RtlZeroMemory(lineout_nodes, sizeof(lineout_nodes));
	RtlZeroMemory(dock_lineout_nodes, sizeof(dock_lineout_nodes));
	speaker_count = 0;
	headphone_count = 0;
	lineout_count = 0;
	dock_lineout_count = 0;
	selected_output_mode = HDA_OUTPUT_MODE_NONE;
	pin_cd_node_number = 0;
	analog_mixer_node_number = 0;
	analog_cd_mixer_index = 0xFF;

	
	//very simple one-shot topology parser
	//collect output pins during the scan, then initialize them at the end
	
	DbgPrint( ("\n\nLIST OF ALL NODES IN AFG:"));
	
	//For all nodes in this AFG
	for (ULONG node = ((subordinate_node_count_reponse >> 16) & 0xFF), 
		last_node = (node+(subordinate_node_count_reponse & 0xFF)), 
		type_of_node = 0; node < last_node; node++) {

		RtlZeroMemory(&path,sizeof(HDA_NODE_PATH));

		//log number of node
		DbgPrint("\n Node 0x%x ", node);
  
		//get type of node
		type_of_node = hda_get_node_type(node);

		//process node
		if(type_of_node == HDA_WIDGET_AUDIO_OUTPUT) {
			DbgPrint( ("Output Converter"));

			//disable every audio output (for now) by connecting it to stream 0
			hda_send_verb(node, 0x706, 0x00);
			//if initing a path with a pin complex numerically earlier
			//this will disable it again.
			//TODO: remove this when moving beyond one-shot parser
		}
		else if(type_of_node == HDA_WIDGET_AUDIO_INPUT) {
			DbgPrint( ("Input Converter"));
			//where to connect the input converters?
			//disable every audio input (for now) by connecting it to stream 0
			hda_send_verb(node, 0x706, 0x00);
		}
		else if(type_of_node == HDA_WIDGET_AUDIO_MIXER) {
			DbgPrint( ("Audio Mixer"));
			if (analog_mixer_node_number == 0) {
				analog_mixer_node_number = node;
			}
		}
		else if(type_of_node == HDA_WIDGET_AUDIO_SELECTOR) {
			DbgPrint( ("Audio Selector"));
		}
		else if(type_of_node == HDA_WIDGET_PIN_COMPLEX) {
			DbgPrint( ("Pin Complex "));

			//read pin_config register
			ULONG pin_config = hda_send_verb(node, 0xF1C, 0x00);

			//break out all pin config fields
			ULONG pin_connectivity		= (pin_config >> 30) & 0x3;
			ULONG pin_location_fr		= (pin_config >> 28) & 0x3;
			ULONG pin_location_geo		= (pin_config >> 24) & 0xf;
			ULONG pin_node_type			= (pin_config >> 20) & 0xF;
			ULONG pin_connection_type	= (pin_config >> 16) & 0xF;
			ULONG pin_color				= (pin_config >> 12) & 0xF;
			ULONG pin_misc				= (pin_config >> 8) & 0xF;
			ULONG pin_association		= (pin_config >> 4) & 0xF;
			ULONG pin_sequence			= pin_config & 0xF;

			if ((pin_connectivity == 0x1) ){
				DbgPrint( ("No Connect ") );
				//if (!useDisabledPins) 
					continue;
			} else if (pin_connectivity == 0x0){
				DbgPrint( ("Port ") );
			} else if (pin_connectivity == 0x2){
				DbgPrint( ("Internal ") );
			} else if (pin_connectivity == 0x3){
				DbgPrint( ("Int+Ext ") );
			}
			
			switch (pin_location_fr) {
				case 2:
				DbgPrint( ("Dock ") );
				break;				
			}
			
			switch (pin_location_geo) {
				case 1:
				DbgPrint( ("Rear ") );
				break;
				case 2:
				DbgPrint( ("Front ") );
				break;
				case 3:
				DbgPrint( ("L. Side ") );
				break;
				case 4:
				DbgPrint( ("R. Side ") );
				break;
				case 5:
				DbgPrint( ("Top ") );
				break;
				case 6:
				DbgPrint( ("Bottom ") );
				break;
				case 7:
				if (pin_location_fr == 0)
					DbgPrint( ("Rear Panel ") );
				else if (pin_location_fr == 1)
					DbgPrint( ("Riser ") );
				else if (pin_location_fr == 3)
					DbgPrint( ("Lid ") );
				break;
				case 8:
				if (pin_location_fr == 0)
					DbgPrint( ("Drive Bay ") );
				else if (pin_location_fr == 1)
					DbgPrint( ("Display ") );
				else if (pin_location_fr == 3)
					DbgPrint( ("Lid ") );
				break;
			}

			switch (pin_color){
			case 0:
				//DbgPrint( ("??? ") );
				break;
			case 1:
				DbgPrint( ("Blk ") );
				break;
			case 2:
				DbgPrint( ("Gry ") );
				break;
			case 3:
				DbgPrint( ("Blu ") );
				break;
			case 4:
				DbgPrint( ("Grn ") );
				break;
			case 5:
				DbgPrint( ("Red ") );
				break;
			case 6:
				DbgPrint( ("Ora ") );
				break;
			case 7:
				DbgPrint( ("Yel ") );
				break;
			case 8:
				DbgPrint( ("Pur ") );
				break;
			case 9:
				DbgPrint( ("Pnk ") );
				break;
			case 0xE:
				DbgPrint( ("Wht ") );
				break;
			}		

			DbgPrint("Assoc:%d Seq:%d ",
				pin_association, pin_sequence);
			
			if (pin_node_type == HDA_PIN_LINE_OUT) {
				DbgPrint( ("Line Out"));

				if ((codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) &&
					node == 0x16 && pin_config == 0x01014020) {
					if (dock_lineout_count < MAX_OUTPUT_PATHS) {
						dock_lineout_nodes[dock_lineout_count++] = node;
					}
					DbgPrint( (" (dock)"));
				} else if (pin_lineout_count < MAX_OUTPUT_PATHS) {
					// Sequence 0 is the front channels in an association group;
					// place seq-0 pins first in discovery order, followed by others.
					if (pin_sequence == 0) {
						for (ULONG shift = pin_lineout_count; shift > pin_lineout_seq0_count; --shift) {
							pin_lineout_nodes[shift] = pin_lineout_nodes[shift - 1];
						}
						pin_lineout_nodes[pin_lineout_seq0_count++] = node;
						pin_lineout_count++;
					} else {
						pin_lineout_nodes[pin_lineout_count++] = node;
					}
				}

			} else if (pin_node_type == HDA_PIN_SPEAKER) {
				DbgPrint( ("Speaker "));

				if (pin_speaker_count < MAX_OUTPUT_PATHS) {
					pin_speaker_nodes[pin_speaker_count++] = node;
				}

				//log whether pin reports output capability
				if (pin_connectivity != 0x1 && (hda_send_verb(node, 0xF00, 0x0C) & 0x10) == 0x10) {
					DbgPrint( ("connected output device"));
				} else {
					DbgPrint( ("not output capable"));
				}
			} else if (pin_node_type == HDA_PIN_HEADPHONE_OUT) {
				DbgPrint( ("Headphone Out"));

				if (pin_headphone_count < MAX_OUTPUT_PATHS) {
					pin_headphone_nodes[pin_headphone_count++] = node;
				}

			} else if (pin_node_type == HDA_PIN_CD) {
				DbgPrint( ("CD"));
				pin_cd_in_node_number = node;
				pin_cd_node_number = node;
				
			} else if (pin_node_type == HDA_PIN_SPDIF_OUT) {
				DbgPrint( ("SPDIF Out"));
	
				if (useSpdif){
					// spdif is always stereo and won't have a sequence number
					if (pin_digital_count < MAX_OUTPUT_PATHS) {
						pin_digital_nodes[pin_digital_count++] = node;
					}
					DbgPrint( (" used"));
				} else {
					DbgPrint( (" not considered"));
				}
			} else if(pin_node_type == HDA_PIN_DIGITAL_OTHER_OUT) {
				DbgPrint( ("Digital Other Out"));
				
				if (useSpdif){
					// Sequence 0 is the front channels in an
					// association group. ignore others
					if (pin_sequence == 0) {
						if (pin_digital_count < MAX_OUTPUT_PATHS) {
							pin_digital_nodes[pin_digital_count++] = node;
						}
						DbgPrint( (" used"));
					} else {
						DbgPrint( (" not used"));
					}
				} else {
					DbgPrint( (" not considered"));
				}
			} else if(pin_node_type == HDA_PIN_MODEM_LINE_SIDE) {
				DbgPrint( ("Modem Line Side"));
			} else if(pin_node_type == HDA_PIN_MODEM_HANDSET_SIDE) {
				DbgPrint( ("Modem Handset Side"));
			} else if(pin_node_type == HDA_PIN_LINE_IN) {
				DbgPrint( ("Line In"));
				if (pin_line_in_node_number == 0 || pin_sequence == 0) {
					pin_line_in_node_number = node;
				}
			} else if(pin_node_type == HDA_PIN_AUX) {
				DbgPrint( ("AUX"));
			} else if(pin_node_type == HDA_PIN_MIC_IN) {
				DbgPrint( ("Mic In"));
				if (pin_mic_in_node_number == 0 || pin_sequence == 0) {
					pin_mic_in_node_number = node;
				}
			} else if(pin_node_type == HDA_PIN_TELEPHONY) {
				DbgPrint( ("Telephony"));
			} else if(pin_node_type == HDA_PIN_SPDIF_IN) {
				DbgPrint( ("SPDIF In"));
			} else if(pin_node_type == HDA_PIN_DIGITAL_OTHER_IN) {
				DbgPrint( ("Digital Other In"));
			} else if(pin_node_type == HDA_PIN_RESERVED) {
				DbgPrint( ("Reserved"));
			} else if(pin_node_type == HDA_PIN_OTHER) {
				DbgPrint( ("Other"));
			}
		}
		//if it's not a PIN then what other type of node is it?
		else if (type_of_node == HDA_WIDGET_POWER_WIDGET) {
			DbgPrint( ("Power Widget"));
			//try to power up the power widget
			hda_send_verb(node, 0x705, 0x00);
		} else if (type_of_node == HDA_WIDGET_VOLUME_KNOB) {
			DbgPrint( ("Volume Knob"));
			// Unmute and set direct software control to max volume (0 dB attenuation)
			hda_send_verb(node, 0x70F, 0xFF);
		} else if (type_of_node == HDA_WIDGET_BEEP_GENERATOR) {
			DbgPrint( ("Beep Generator"));
		} else if (type_of_node == HDA_WIDGET_VENDOR_DEFINED) {
			DbgPrint( ("Vendor defined"));
		} else {
			DbgPrint( ("Reserved type"));
		}

		//log all connected nodes
		DbgPrint( (" "));
		UCHAR connection_entries_number = 0;
		ULONG connection_entries_node = hda_get_node_connection_entries(node, 0);
		while (connection_entries_node != 0x0000) {
			DbgPrint( "0x%x ", connection_entries_node);
			connection_entries_number++;
			connection_entries_node = hda_get_node_connection_entries(node, connection_entries_number);
		}
	}

	// Initialize output PINs
	DbgPrint( ("\n Init these output PINs: \n"));

	ULONG idx = 0;

	for (idx = 0; idx < pin_digital_count; ++idx) {
		DbgPrint("\nDigital output ");
		hda_initialize_output_pin(pin_digital_nodes[idx], path);
		if (out_paths.count < MAX_OUTPUT_PATHS) {
			out_paths.paths[out_paths.count++] = path;
		}
	}

	for (idx = 0; idx < pin_speaker_count; ++idx) {
		DbgPrint("\nSpeaker output ");
		hda_initialize_output_pin(pin_speaker_nodes[idx], path);
		if (speaker_count < MAX_OUTPUT_PATHS) {
			speaker_nodes[speaker_count++] = pin_speaker_nodes[idx];
		}
		if (out_paths.count < MAX_OUTPUT_PATHS) {
			out_paths.paths[out_paths.count++] = path;
		}
	}

	for (idx = 0; idx < pin_headphone_count; ++idx) {
		DbgPrint("\nHeadphone output ");
		hda_initialize_output_pin(pin_headphone_nodes[idx], path);
		if (headphone_count < MAX_OUTPUT_PATHS) {
			headphone_nodes[headphone_count++] = pin_headphone_nodes[idx];
		}
		if (out_paths.count < MAX_OUTPUT_PATHS) {
			out_paths.paths[out_paths.count++] = path;
		}
	}

	for (idx = 0; idx < pin_lineout_count; ++idx) {
		DbgPrint("\nLine output ");
		hda_initialize_output_pin(pin_lineout_nodes[idx], path);
		if (lineout_count < MAX_OUTPUT_PATHS) {
			lineout_nodes[lineout_count++] = pin_lineout_nodes[idx];
		}
		if (out_paths.count < MAX_OUTPUT_PATHS) {
			out_paths.paths[out_paths.count++] = path;
		}
	}

	for (idx = 0; idx < dock_lineout_count; ++idx) {
		DbgPrint("\nDock Line output ");
		hda_initialize_output_pin(dock_lineout_nodes[idx], path);
		if (out_paths.count < MAX_OUTPUT_PATHS) {
			out_paths.paths[out_paths.count++] = path;
		}
	}
	
	//and we're done.
	
	if (out_paths.count == 0) {
		//no usable output paths have been found
		DbgPrint("\nCodec does not have any usable output PINs");
		return STATUS_UNSUCCESSFUL;
	} else {
		DbgPrint("\n%d Output paths found\n", out_paths.count);
		if (speaker_count > 0)
			DbgPrint("\nNode %X selected as primary speaker\n", speaker_nodes[0]);
		else if (lineout_count > 0)
			DbgPrint("\nNode %X selected as primary line-out\n", lineout_nodes[0]);
		else if (headphone_count > 0)
			DbgPrint("\nNode %X selected as primary headphone\n", headphone_nodes[0]);
		else
			DbgPrint("Only Digital outputs");
	}

	// Initialize input PINs
	HDA_INPUT_PATH in_path;
	DbgPrint( ("\n Init these input PINs: \n"));

	if (pin_mic_in_node_number != 0) {
		DbgPrint("\nMic In input ");
		RtlZeroMemory(&in_path, sizeof(HDA_INPUT_PATH));
		if (NT_SUCCESS(hda_initialize_input_pin(pin_mic_in_node_number, in_path))) {
			if (in_paths.count < MAX_INPUT_PATHS) {
				in_paths.paths[in_paths.count++] = in_path;
			}
		}
	}

	if (pin_line_in_node_number != 0) {
		DbgPrint("\nLine In input ");
		RtlZeroMemory(&in_path, sizeof(HDA_INPUT_PATH));
		if (NT_SUCCESS(hda_initialize_input_pin(pin_line_in_node_number, in_path))) {
			if (in_paths.count < MAX_INPUT_PATHS) {
				in_paths.paths[in_paths.count++] = in_path;
			}
		}
	}

	if (pin_cd_in_node_number != 0) {
		DbgPrint("\nCD In input ");
		RtlZeroMemory(&in_path, sizeof(HDA_INPUT_PATH));
		if (NT_SUCCESS(hda_initialize_input_pin(pin_cd_in_node_number, in_path))) {
			if (in_paths.count < MAX_INPUT_PATHS) {
				in_paths.paths[in_paths.count++] = in_path;
			}
		}
	}

	// Find CD pin index on analog mixer for analog passthrough
	if (analog_mixer_node_number != 0 && pin_cd_node_number != 0) {
		ULONG mixer_conn_count = hda_send_verb(analog_mixer_node_number, 0xF00, 0x0E) & 0x7F;
		for (idx = 0; idx < mixer_conn_count; idx++) {
			if (hda_get_node_connection_entries(analog_mixer_node_number, idx) == pin_cd_node_number) {
				analog_cd_mixer_index = idx;
				DbgPrint("\nAnalog CD input found on mixer 0x%x (conn idx %d)", analog_mixer_node_number, idx);
				break;
			}
		}
	}

	DbgPrint("\n%d Input paths found\n", in_paths.count);

	// Set default active input source (prefer Mic In, else first found)
	if (pin_mic_in_node_number != 0) {
		hda_set_input_source(HDA_PIN_MIC_IN);
	} else if (in_paths.count > 0) {
		hda_set_input_source(in_paths.paths[0].path_type);
	}
	
	if (codec_quirks & HDA_QUIRK_EEEPC_701) {
		ApplyEeeInit(); 
	}
	
    // hda_check_headphone_connection_change() always runs at least once.
    hda_check_headphone_connection_change();

    return STATUS_SUCCESS;
}

STDMETHODIMP_(UCHAR) HDA_Codec::hda_get_node_type (ULONG node){
	PAGED_CODE ();
	return (UCHAR) ((hda_send_verb(node, 0xF00, 0x09) >> 20) & 0xF);
}

STDMETHODIMP_(ULONG) HDA_Codec::hda_get_node_connection_entries (ULONG node, ULONG connection_entries_number) {
	PAGED_CODE ();
	//read connection capabilities
	ULONG connection_list_capabilities = hda_send_verb(node, 0xF00, 0x0E);
	
	//test if this connection even exists
	if(connection_entries_number >= (connection_list_capabilities & 0x7F)) {
		return 0x0000;
	}

	//return number of connected node
	if((connection_list_capabilities & 0x80) == 0x00) { //short form
		return ((hda_send_verb(node, 0xF02, ((connection_entries_number/4)*4)) >> ((connection_entries_number%4)*8)) & 0xFF);
	}
	else { //long form
		return ((hda_send_verb(node, 0xF02, ((connection_entries_number/2)*2)) >> ((connection_entries_number%2)*16)) & 0xFFFF);
	}
}

//Initialize an output pin widget, then everything else in its path
STDMETHODIMP_(NTSTATUS) HDA_Codec::hda_initialize_output_pin ( ULONG pin_node_number, HDA_NODE_PATH& path) {
    PAGED_CODE ();

    NTSTATUS ntStatus = STATUS_SUCCESS;
	
	//save type of path so we can find which is headphone and which is speaker later
	ULONG pin_config = hda_send_verb(pin_node_number, 0xF1C, 0x00);
	path.path_type = (pin_config >> 20) & 0xF;
	BOOLEAN is_headphone = ( ((pin_config >> 20) & 0xF) == HDA_PIN_HEADPHONE_OUT);
	ULONG caps = hda_send_verb(pin_node_number, 0xF00, 0x09);

    DOUT (DBG_PRINT, ("[HDA_Codec::hda_initialize_output_pin] 0x%x", pin_node_number));
	//reset variables of first path
	path.audio_output_node_number = 0;
	path.audio_output_node_sample_capabilities = 0;
	path.audio_output_node_stream_format_capabilities = 0;
	path.output_amp_node_number = 0;
	path.output_amp_node_capabilities = 0;
	path.mute_amp_node_number = 0;
	path.mute_amp_node_capabilities = 0;
	
	if (!isRealtek){
		//turn on power for PIN First
		hda_send_verb(pin_node_number, 0x705, 0x00);
	}

	//disable unsolicited responses
	hda_send_verb(pin_node_number, 0x708, 0x00);
	//disable any processing
	hda_send_verb(pin_node_number, 0x703, 0x00);
	//set 16-bit stereo format
	hda_send_verb(pin_node_number, 0x200, 0x11);
	
	if (isRealtek){
		//turn on power for PIN Last
		hda_send_verb(pin_node_number, 0x705, 0x00);
	}

	//enable PIN amp and output buffers
	hda_enable_pin_output(pin_node_number, is_headphone);
	
	//if Digital output type (bit 9)
	if (caps & 0x200){

		//set DIGEN
		hda_send_verb(pin_node_number, 0x70D, 0x01);
		
		// AMD HDMI audio codec revision 3 or newer
		if (codec_id == 0x1002AA01 && (((revision_id & 0xFF00) >> 8) >= 3) ){
			//quirk: setup remappable codec for stereo
			hda_send_verb(pin_node_number, 0x772, 0x00); //clear downmix
			hda_send_verb(pin_node_number, 0x789, 0x01); //single channel mode
			hda_send_verb(pin_node_number, 0x777, 0x01); //slot 0 -> channel 0
			hda_send_verb(pin_node_number, 0x785, 0x11); //slot 1 -> stream ch 1

			hda_send_verb(pin_node_number, 0x778, 0x00); //slots 2-7 off
			hda_send_verb(pin_node_number, 0x779, 0x00);
			hda_send_verb(pin_node_number, 0x77A, 0x00);
			hda_send_verb(pin_node_number, 0x786, 0x00);
			hda_send_verb(pin_node_number, 0x787, 0x00);
			hda_send_verb(pin_node_number, 0x788, 0x00);

			hda_send_verb(pin_node_number, 0x771, 0x00); //CEA channel allocation for FL/FR
		}
	} else { 
		//enable EAPD for analog nodes. 
		//do not enable L-R swap, the channel order is correct
		ForceEapd(pin_node_number, TRUE);
	}
	
	//set ~maximal volume for PIN if it has an output amp
	ULONG pin_output_amp_capabilities = hda_send_verb(pin_node_number, 0xF00, 0x12);
	if (pin_output_amp_capabilities == 0 && (caps & 0x04) != 0 && (caps & 0x08) == 0) {
		pin_output_amp_capabilities = afg_node_output_amp_capabilities;
	}
	if(pin_output_amp_capabilities != 0) {
		hda_set_node_gain(pin_node_number, HDA_OUTPUT_NODE, pin_output_amp_capabilities, 250, 3, FALSE);
		//we will control volume by PIN node
		path.output_amp_node_number = pin_node_number;
		path.output_amp_node_capabilities = pin_output_amp_capabilities;
	}
	if((pin_output_amp_capabilities & 0x80000000UL) != 0) {
		//Keep the first amp nearest the physical output that supports mute.
		//A codec may use a different upstream amp for volume control.
		path.mute_amp_node_number = pin_node_number;
		path.mute_amp_node_capabilities = pin_output_amp_capabilities;
	}

	//start enabling path of nodes backwards from the output pin
	length_of_node_path = 0;
	ULONG connection_index = 0;

	// Dell Precision M4800: ALC292/ALC3226 headphone pin 0x15 must use
	// its second connection (0x0d -> DAC 0x03). The first is the speaker path.
	if ((codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) &&
		path.path_type == HDA_PIN_HEADPHONE_OUT &&
		pin_node_number == 0x15 &&
		hda_get_node_connection_entries(pin_node_number, 0) == 0x0c &&
		hda_get_node_connection_entries(pin_node_number, 1) == 0x0d) {
		connection_index = 1;
	}

	hda_send_verb(pin_node_number, 0x701, connection_index);
	ULONG first_connected_node_number = hda_get_node_connection_entries(pin_node_number, connection_index);
	ULONG type_of_first_connected_node = hda_get_node_type(first_connected_node_number); //get type of first node
	if(type_of_first_connected_node==HDA_WIDGET_AUDIO_OUTPUT) {
		hda_initialize_audio_output(first_connected_node_number, path);
	}
	else if(type_of_first_connected_node == HDA_WIDGET_AUDIO_MIXER) {
		hda_initialize_audio_mixer(first_connected_node_number, path);
	}
	else if(type_of_first_connected_node == HDA_WIDGET_AUDIO_SELECTOR) {
		hda_initialize_audio_selector(first_connected_node_number, path);
	}
	else {
		DOUT (DBG_PRINT, ("HDA CODEC ERROR: PIN 0x%x connects to invalid node 0x%x type 0x%x", 
			pin_node_number, first_connected_node_number, type_of_first_connected_node));
		return STATUS_INVALID_DEVICE_REQUEST;
	}
	return ntStatus;
}

//Initialize an Audio Output Converter (DAC)
STDMETHODIMP_(void) HDA_Codec::hda_initialize_audio_output(ULONG output_node_number, HDA_NODE_PATH& path) {
	PAGED_CODE ();
	DOUT (DBG_PRINT, ("Initializing Audio Output 0x%x", output_node_number));
	path.audio_output_node_number = output_node_number;

	ULONG caps = hda_send_verb(output_node_number, 0xF00, 0x09);
	ULONG chanCount = ((caps >> 13) & 0x07) * 2 + (caps & 0x01) + 1; 

	if (!isRealtek){
		//turn on power for Audio Output first
		hda_send_verb(output_node_number, 0x705, 0x00);
		//connect Audio Output to appropriate stream, channel 0
		hda_send_verb(output_node_number, 0x706, (HDA_OUTPUT_STREAM_TAG << 4) | 0x0);
	}

	//disable unsolicited responses
	hda_send_verb(output_node_number, 0x708, 0x00);
	//disable any processing
	hda_send_verb(output_node_number, 0x703, 0x00);
	//set 16-bit stereo format after turning on power so it isn't rejected
	hda_send_verb(output_node_number, 0x200, 0x11);
	//if converter is >2 channels, set for Stereo
	if (chanCount > 2){
		hda_send_verb(output_node_number, 0x72d, 0x01);
	}

	//if Digital converter (bit 9), enable DIGEN
	if (caps & 0x200) {
		hda_send_verb(output_node_number, 0x70D, 0x01);
		
		// AMD HDMI audio codec revision 3 or newer
		if (codec_id == 0x1002AA01 && (((revision_id & 0xFF00) >> 8) >= 3) ){
			//set output converter ramp rate
			hda_send_verb(output_node_number, 0x770, 0xB4);
		}
	}

	if (isRealtek){
		//turn on power for Audio Output last
		hda_send_verb(output_node_number, 0x705, 0x00);
		//connect Audio Output to appropriate stream, channel 0
		hda_send_verb(output_node_number, 0x706, (HDA_OUTPUT_STREAM_TAG << 4) | 0x0);
	}

	//set maximum volume for Audio Output if it has an output amp
	ULONG audio_output_amp_capabilities = hda_send_verb(output_node_number, 0xF00, 0x12);
	if (audio_output_amp_capabilities == 0 && (caps & 0x04) != 0 && (caps & 0x08) == 0) {
		audio_output_amp_capabilities = afg_node_output_amp_capabilities;
	}
	if(audio_output_amp_capabilities != 0) {
		hda_set_node_gain(output_node_number, HDA_OUTPUT_NODE, audio_output_amp_capabilities, 250, 3, FALSE);
		//we will control volume by Audio Output node
		path.output_amp_node_number = output_node_number;
		path.output_amp_node_capabilities = audio_output_amp_capabilities;
	}
	if(path.mute_amp_node_number == 0 &&
		(audio_output_amp_capabilities & 0x80000000UL) != 0) {
		path.mute_amp_node_number = output_node_number;
		path.mute_amp_node_capabilities = audio_output_amp_capabilities;
	}

	//read info, if something is not present, take it from AFG node
	ULONG audio_output_sample_capabilities = hda_send_verb(output_node_number, 0xF00, 0x0A);
	if(audio_output_sample_capabilities==0) {
		path.audio_output_node_sample_capabilities = afg_node_sample_capabilities;
	}
	else {
		path.audio_output_node_sample_capabilities = audio_output_sample_capabilities;
	}
	ULONG audio_output_stream_format_capabilities = hda_send_verb(output_node_number, 0xF00, 0x0B);
	if(audio_output_stream_format_capabilities==0) {
		path.audio_output_node_stream_format_capabilities = afg_node_stream_format_capabilities;
	}
	else {
		path.audio_output_node_stream_format_capabilities = audio_output_stream_format_capabilities;
	}

	//because we are at end of node path, log all gathered info
	DOUT (DBG_PRINT, ("Sample Capabilites: 0x%x", path.audio_output_node_sample_capabilities));
	DOUT (DBG_PRINT, ("Stream Format Capabilites: 0x%x", path.audio_output_node_stream_format_capabilities));
	DOUT (DBG_PRINT, ("Volume node: 0x%x", path.output_amp_node_number));
	DOUT (DBG_PRINT, ("Volume capabilities: 0x%x", path.output_amp_node_capabilities));
}

STDMETHODIMP_(void) HDA_Codec::hda_initialize_audio_mixer(ULONG audio_mixer_node_number, HDA_NODE_PATH& path) {
	PAGED_CODE ();
	if(length_of_node_path>=10) {
		DOUT (DBG_PRINT,("HDA CODEC ERROR: node connection path too long"));
		return;
	}
	DOUT (DBG_PRINT,("Initializing Audio Mixer 0x%x", audio_mixer_node_number));

	if(isRealtek){
		//set 16-bit stereo format before turning on power so it sticks
		hda_send_verb(audio_mixer_node_number, 0x200, 0x11);
		//turn on power for Audio Mixer
		hda_send_verb(audio_mixer_node_number, 0x705, 0x00);

	} else {
		//turn on power for Audio Mixer
		hda_send_verb(audio_mixer_node_number, 0x705, 0x00);
		//set 16-bit stereo format
		hda_send_verb(audio_mixer_node_number, 0x200, 0x11);
	}

	//disable unsolicited responses
	hda_send_verb(audio_mixer_node_number, 0x708, 0x00);

	ULONG mixer_caps = hda_send_verb(audio_mixer_node_number, 0xF00, 0x09);

	//set maximal volume for Audio Mixer if it has an output amp
	ULONG audio_mixer_amp_capabilities = hda_send_verb(audio_mixer_node_number, 0xF00, 0x12);
	if (audio_mixer_amp_capabilities == 0 && (mixer_caps & 0x04) != 0 && (mixer_caps & 0x08) == 0) {
		audio_mixer_amp_capabilities = afg_node_output_amp_capabilities;
	}
	if(audio_mixer_amp_capabilities != 0) {
		hda_set_node_gain(audio_mixer_node_number, HDA_OUTPUT_NODE, audio_mixer_amp_capabilities, 250, 3, FALSE);
		//we will control volume by Audio Mixer node
		path.output_amp_node_number = audio_mixer_node_number;
		path.output_amp_node_capabilities = audio_mixer_amp_capabilities;
	}
	
	if(path.mute_amp_node_number == 0 &&
		(audio_mixer_amp_capabilities & 0x80000000UL) != 0) {
		path.mute_amp_node_number = audio_mixer_node_number;
		path.mute_amp_node_capabilities = audio_mixer_amp_capabilities;
	}

	// Find the connection entry that leads to an Audio Output / Mixer / Selector
	ULONG conn_count = hda_send_verb(audio_mixer_node_number, 0xF00, 0x0E) & 0x7F;
	ULONG conn_idx = 0;
	ULONG first_connected_node_number = hda_get_node_connection_entries(audio_mixer_node_number, 0);
	ULONG type_of_first_connected_node = hda_get_node_type(first_connected_node_number);
	for (ULONG ci = 0; ci < conn_count; ++ci) {
		ULONG cand = hda_get_node_connection_entries(audio_mixer_node_number, ci);
		ULONG cand_type = hda_get_node_type(cand);
		if (cand_type == HDA_WIDGET_AUDIO_OUTPUT ||
			cand_type == HDA_WIDGET_AUDIO_MIXER ||
			cand_type == HDA_WIDGET_AUDIO_SELECTOR) {
			conn_idx = ci;
			first_connected_node_number = cand;
			type_of_first_connected_node = cand_type;
			break;
		}
	}

	// Unmute the input amp corresponding to the selected connection index
	ULONG input_amp_capabilities = hda_send_verb(audio_mixer_node_number, 0xF00, 0x0D);
	if (input_amp_capabilities == 0 && (mixer_caps & 0x02) != 0 && (mixer_caps & 0x08) == 0) {
		input_amp_capabilities = afg_node_input_amp_capabilities;
	}
	if (input_amp_capabilities != 0) {
		hda_set_node_gain(audio_mixer_node_number, HDA_INPUT_NODE,
			input_amp_capabilities, 250, 3, FALSE, (UCHAR)conn_idx);
	}

	//continue in path
	length_of_node_path++;
	if(type_of_first_connected_node == HDA_WIDGET_AUDIO_OUTPUT) {
		hda_initialize_audio_output(first_connected_node_number, path);
	}
	else if(type_of_first_connected_node == HDA_WIDGET_AUDIO_MIXER) {
		hda_initialize_audio_mixer(first_connected_node_number, path);
	}
	else if(type_of_first_connected_node == HDA_WIDGET_AUDIO_SELECTOR) {
		hda_initialize_audio_selector(first_connected_node_number, path);
	}
	else {
		DOUT (DBG_PRINT,("HDA ERROR: Mixer 0x%x connects to invalid node 0x%x type 0x%x", 
			audio_mixer_node_number, first_connected_node_number, type_of_first_connected_node));
	}
}

STDMETHODIMP_(void) HDA_Codec::hda_initialize_audio_selector(ULONG audio_selector_node_number, HDA_NODE_PATH& path) {
	PAGED_CODE ();
	if(length_of_node_path >= 10) {
		DOUT (DBG_PRINT,("HDA ERROR: too long path"));
	return;
	}
	DOUT (DBG_PRINT,("Initializing Audio Selector 0x%x", audio_selector_node_number));

	if(isRealtek){
		//set 16-bit stereo format before turning on power so it sticks
		hda_send_verb(audio_selector_node_number, 0x200, 0x11);
	}

	//turn on power for Audio Selector
	hda_send_verb(audio_selector_node_number, 0x705, 0x00);
	//disable unsolicited responses
	hda_send_verb(audio_selector_node_number, 0x708, 0x00);
	//disable any processing
	hda_send_verb(audio_selector_node_number, 0x703, 0x00);

	if(!isRealtek){
		//set 16-bit stereo format last
		hda_send_verb(audio_selector_node_number, 0x200, 0x11);
	}

	ULONG sel_caps = hda_send_verb(audio_selector_node_number, 0xF00, 0x09);

	//set maximum volume for Audio Selector if it has an output amp
	ULONG audio_selector_amp_capabilities = hda_send_verb(audio_selector_node_number, 0xF00, 0x12);
	if (audio_selector_amp_capabilities == 0 && (sel_caps & 0x04) != 0 && (sel_caps & 0x08) == 0) {
		audio_selector_amp_capabilities = afg_node_output_amp_capabilities;
	}
	if(audio_selector_amp_capabilities != 0) {
		hda_set_node_gain(audio_selector_node_number, HDA_OUTPUT_NODE, audio_selector_amp_capabilities, 250, 3, FALSE);
		//we will control volume by Audio Selector node
		path.output_amp_node_number = audio_selector_node_number;
		path.output_amp_node_capabilities = audio_selector_amp_capabilities;
	}
	if(path.mute_amp_node_number == 0 &&
		(audio_selector_amp_capabilities & 0x80000000UL) != 0) {
		path.mute_amp_node_number = audio_selector_node_number;
		path.mute_amp_node_capabilities = audio_selector_amp_capabilities;
	}
	
	//continue in path
	length_of_node_path++;
	ULONG conn_count = hda_send_verb(audio_selector_node_number, 0xF00, 0x0E) & 0x7F;
	ULONG conn_idx = 0;
	ULONG first_connected_node_number = hda_get_node_connection_entries(audio_selector_node_number, 0);
	ULONG type_of_first_connected_node = hda_get_node_type(first_connected_node_number);
	for (ULONG ci = 0; ci < conn_count; ++ci) {
		ULONG cand = hda_get_node_connection_entries(audio_selector_node_number, ci);
		ULONG cand_type = hda_get_node_type(cand);
		if (cand_type == HDA_WIDGET_AUDIO_OUTPUT ||
			cand_type == HDA_WIDGET_AUDIO_MIXER ||
			cand_type == HDA_WIDGET_AUDIO_SELECTOR) {
			conn_idx = ci;
			first_connected_node_number = cand;
			type_of_first_connected_node = cand_type;
			break;
		}
	}

	hda_send_verb(audio_selector_node_number, 0x701, conn_idx);

	ULONG input_amp_capabilities = hda_send_verb(audio_selector_node_number, 0xF00, 0x0D);
	if (input_amp_capabilities == 0 && (sel_caps & 0x02) != 0 && (sel_caps & 0x08) == 0) {
		input_amp_capabilities = afg_node_input_amp_capabilities;
	}
	if (input_amp_capabilities != 0) {
		hda_set_node_gain(audio_selector_node_number, HDA_INPUT_NODE,
			input_amp_capabilities, 250, 3, FALSE, (UCHAR)conn_idx);
	}
	if(type_of_first_connected_node == HDA_WIDGET_AUDIO_OUTPUT) {
		hda_initialize_audio_output(first_connected_node_number, path);
	}
	else if(type_of_first_connected_node == HDA_WIDGET_AUDIO_MIXER) {
		hda_initialize_audio_mixer(first_connected_node_number, path);
	}
	else if(type_of_first_connected_node == HDA_WIDGET_AUDIO_SELECTOR) {
		hda_initialize_audio_selector(first_connected_node_number, path);
	}
	else {
		DOUT (DBG_PRINT,("HDA ERROR: Selector 0x%x connects to invalid node 0x%x type 0x%x",
			audio_selector_node_number, first_connected_node_number, type_of_first_connected_node));			
	}
}

/*****************************************************************************
 * HDA_Codec::hda_initialize_input_pin
 *****************************************************************************
 * Initialises an input pin complex and walks the connection list to reach
 * the Audio Input (ADC) converter, recording path information as it goes.
 */
STDMETHODIMP_(NTSTATUS) HDA_Codec::hda_initialize_input_pin(ULONG pin_nid, HDA_INPUT_PATH& path)
{
	PAGED_CODE();

	// Save pin type and node number
	ULONG pin_config = hda_send_verb(pin_nid, VERB_GET_CONFIG_DEFAULT, 0x00);
	path.path_type       = (pin_config >> 20) & 0xF;
	path.pin_node_number = pin_nid;
	path.connection_index = 0;

	DOUT(DBG_PRINT, ("[HDA_Codec::hda_initialize_input_pin] 0x%x", pin_nid));

	BOOLEAN is_mic = (path.path_type == HDA_PIN_MIC_IN);

	// Power on and configure pin
	if (!isRealtek) {
		hda_send_verb(pin_nid, 0x705, 0x00); // power on first
	}
	hda_send_verb(pin_nid, 0x708, 0x00); // disable unsolicited responses
	hda_send_verb(pin_nid, 0x703, 0x00); // disable processing
	hda_send_verb(pin_nid, 0x200, 0x11); // 16-bit stereo format
	if (isRealtek) {
		hda_send_verb(pin_nid, 0x705, 0x00); // power on after format for Realtek
	}

	hda_enable_pin_input(pin_nid, is_mic);

	// Walk the first connection (pins source from their connection list entry 0 normally)
	ULONG first_connected = hda_get_node_connection_entries(pin_nid, 0);
	if (first_connected == 0) {
		DOUT(DBG_PRINT, ("HDA INPUT ERROR: pin 0x%x has no connections", pin_nid));
		return STATUS_INVALID_DEVICE_REQUEST;
	}

	ULONG node_type = hda_get_node_type(first_connected);

	if (node_type == HDA_WIDGET_AUDIO_INPUT) {
		// Direct pin -> ADC path (common on simple codecs)
		ULONG adc_conn_count = hda_send_verb(first_connected, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < adc_conn_count; ci++) {
			if (hda_get_node_connection_entries(first_connected, ci) == pin_nid) {
				hda_send_verb(first_connected, VERB_SET_CONNECT_SEL, ci);
				path.connection_index = ci;
				break;
			}
		}
		hda_initialize_audio_input_node(first_connected, path);
	} else if (node_type == HDA_WIDGET_AUDIO_MIXER) {
		ULONG mixer_conn_count = hda_send_verb(first_connected, 0xF00, 0x0E) & 0x7F;
		ULONG src_index = 0;
		for (ULONG ci = 0; ci < mixer_conn_count; ci++) {
			if (hda_get_node_connection_entries(first_connected, ci) == pin_nid) {
				src_index = ci;
				path.connection_index = ci;
				break;
			}
		}
		hda_initialize_mixer_for_input(first_connected, src_index, path, 0);
	} else if (node_type == HDA_WIDGET_AUDIO_SELECTOR) {
		ULONG sel_conn_count = hda_send_verb(first_connected, 0xF00, 0x0E) & 0x7F;
		ULONG src_index = 0;
		for (ULONG ci = 0; ci < sel_conn_count; ci++) {
			if (hda_get_node_connection_entries(first_connected, ci) == pin_nid) {
				src_index = ci;
				path.connection_index = ci;
				break;
			}
		}
		hda_initialize_selector_for_input(first_connected, src_index, path, 0);
	} else {
		DOUT(DBG_PRINT, ("HDA INPUT ERROR: pin 0x%x connects to unsupported node 0x%x type 0x%x",
			pin_nid, first_connected, node_type));
		return STATUS_INVALID_DEVICE_REQUEST;
	}

	if (path.audio_input_node_number == 0) {
		return STATUS_INVALID_DEVICE_REQUEST;
	}
	return STATUS_SUCCESS;
}

/*****************************************************************************
 * HDA_Codec::hda_initialize_mixer_for_input
 *****************************************************************************
 * Traverses a mixer node on the way from a pin to an ADC.
 * source_index = which of the mixer's connection list entries is our pin.
 */
STDMETHODIMP_(void) HDA_Codec::hda_initialize_mixer_for_input(
	ULONG mixer_nid, ULONG source_index, HDA_INPUT_PATH& path, ULONG depth)
{
	PAGED_CODE();
	if (depth >= 10) {
		DOUT(DBG_PRINT, ("HDA INPUT ERROR: mixer input path too long"));
		return;
	}
	DOUT(DBG_PRINT, ("Input Mixer 0x%x (src idx %d)", mixer_nid, source_index));

	// Power on
	hda_send_verb(mixer_nid, 0x705, 0x00);
	hda_send_verb(mixer_nid, 0x708, 0x00);

	// Unmute the input amp at source_index
	ULONG input_amp_caps = hda_send_verb(mixer_nid, 0xF00, 0x0D);
	if (input_amp_caps == 0) {
		ULONG mixer_caps = hda_send_verb(mixer_nid, 0xF00, 0x09);
		if ((mixer_caps & 0x02) != 0 && (mixer_caps & 0x08) == 0) {
			input_amp_caps = afg_node_input_amp_capabilities;
		}
	}
	if (input_amp_caps != 0) {
		hda_set_node_gain(mixer_nid, HDA_INPUT_NODE, input_amp_caps,
			250, 3, FALSE, (UCHAR)source_index);
		path.input_amp_node_number       = mixer_nid;
		path.input_amp_node_capabilities = input_amp_caps;
	}

	// Continue walking to ADC via the mixer's first output connection
	ULONG next_nid  = hda_get_node_connection_entries(mixer_nid, 0);
	if (next_nid == 0) return;
	ULONG next_type = hda_get_node_type(next_nid);

	if (next_type == HDA_WIDGET_AUDIO_INPUT) {
		ULONG adc_conn_count = hda_send_verb(next_nid, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < adc_conn_count; ci++) {
			if (hda_get_node_connection_entries(next_nid, ci) == mixer_nid) {
				hda_send_verb(next_nid, VERB_SET_CONNECT_SEL, ci);
				break;
			}
		}
		hda_initialize_audio_input_node(next_nid, path);
	} else if (next_type == HDA_WIDGET_AUDIO_MIXER) {
		ULONG si2 = 0;
		ULONG cnt2 = hda_send_verb(next_nid, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < cnt2; ci++) {
			if (hda_get_node_connection_entries(next_nid, ci) == mixer_nid) { si2 = ci; break; }
		}
		hda_initialize_mixer_for_input(next_nid, si2, path, depth + 1);
	} else if (next_type == HDA_WIDGET_AUDIO_SELECTOR) {
		ULONG si2 = 0;
		ULONG cnt2 = hda_send_verb(next_nid, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < cnt2; ci++) {
			if (hda_get_node_connection_entries(next_nid, ci) == mixer_nid) { si2 = ci; break; }
		}
		hda_initialize_selector_for_input(next_nid, si2, path, depth + 1);
	}
}

/*****************************************************************************
 * HDA_Codec::hda_initialize_selector_for_input
 *****************************************************************************
 * Traverses a selector node on the input path towards an ADC.
 */
STDMETHODIMP_(void) HDA_Codec::hda_initialize_selector_for_input(
	ULONG sel_nid, ULONG source_index, HDA_INPUT_PATH& path, ULONG depth)
{
	PAGED_CODE();
	if (depth >= 10) {
		DOUT(DBG_PRINT, ("HDA INPUT ERROR: selector input path too long"));
		return;
	}
	DOUT(DBG_PRINT, ("Input Selector 0x%x (src idx %d)", sel_nid, source_index));

	hda_send_verb(sel_nid, 0x705, 0x00);
	hda_send_verb(sel_nid, 0x708, 0x00);
	hda_send_verb(sel_nid, VERB_SET_CONNECT_SEL, source_index);

	ULONG next_nid  = hda_get_node_connection_entries(sel_nid, source_index);
	if (next_nid == 0) return;
	ULONG next_type = hda_get_node_type(next_nid);

	if (next_type == HDA_WIDGET_AUDIO_INPUT) {
		ULONG adc_conn_count = hda_send_verb(next_nid, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < adc_conn_count; ci++) {
			if (hda_get_node_connection_entries(next_nid, ci) == sel_nid) {
				hda_send_verb(next_nid, VERB_SET_CONNECT_SEL, ci);
				break;
			}
		}
		hda_initialize_audio_input_node(next_nid, path);
	} else if (next_type == HDA_WIDGET_AUDIO_MIXER) {
		ULONG si2 = 0;
		ULONG cnt2 = hda_send_verb(next_nid, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < cnt2; ci++) {
			if (hda_get_node_connection_entries(next_nid, ci) == sel_nid) { si2 = ci; break; }
		}
		hda_initialize_mixer_for_input(next_nid, si2, path, depth + 1);
	} else if (next_type == HDA_WIDGET_AUDIO_SELECTOR) {
		ULONG si2 = 0;
		ULONG cnt2 = hda_send_verb(next_nid, 0xF00, 0x0E) & 0x7F;
		for (ULONG ci = 0; ci < cnt2; ci++) {
			if (hda_get_node_connection_entries(next_nid, ci) == sel_nid) { si2 = ci; break; }
		}
		hda_initialize_selector_for_input(next_nid, si2, path, depth + 1);
	}
}

/*****************************************************************************
 * HDA_Codec::hda_initialize_audio_input_node
 *****************************************************************************
 * Initialises an Audio Input (ADC) converter node and records its capabilities.
 */
STDMETHODIMP_(void) HDA_Codec::hda_initialize_audio_input_node(ULONG adc_nid, HDA_INPUT_PATH& path)
{
	PAGED_CODE();
	DOUT(DBG_PRINT, ("Initializing Audio Input 0x%x", adc_nid));
	path.audio_input_node_number = adc_nid;

	if (isRealtek) {
		hda_send_verb(adc_nid, 0x200, 0x11);
		hda_send_verb(adc_nid, 0x705, 0x00);
		hda_send_verb(adc_nid, 0x708, 0x00);
		hda_send_verb(adc_nid, 0x703, 0x00);
		hda_send_verb(adc_nid, 0x706, (HDA_INPUT_STREAM_TAG << 4) | 0x0);
	} else {
		hda_send_verb(adc_nid, 0x705, 0x00);
		hda_send_verb(adc_nid, 0x706, (HDA_INPUT_STREAM_TAG << 4) | 0x0);
		hda_send_verb(adc_nid, 0x708, 0x00);
		hda_send_verb(adc_nid, 0x703, 0x00);
		hda_send_verb(adc_nid, 0x200, 0x11);
	}

	ULONG sample_caps = hda_send_verb(adc_nid, 0xF00, 0x0A);
	path.audio_input_node_sample_capabilities =
		(sample_caps != 0) ? sample_caps : afg_node_sample_capabilities;

	ULONG format_caps = hda_send_verb(adc_nid, 0xF00, 0x0B);
	path.audio_input_node_stream_format_capabilities =
		(format_caps != 0) ? format_caps : afg_node_stream_format_capabilities;

	ULONG input_amp_caps = hda_send_verb(adc_nid, 0xF00, 0x0D);
	if (input_amp_caps == 0) {
		ULONG adc_caps = hda_send_verb(adc_nid, 0xF00, 0x09);
		if ((adc_caps & 0x02) != 0 && (adc_caps & 0x08) == 0) {
			input_amp_caps = afg_node_input_amp_capabilities;
		}
	}
	if (input_amp_caps != 0 && path.input_amp_node_number == 0) {
		hda_set_node_gain(adc_nid, HDA_INPUT_NODE, input_amp_caps,
			250, 3, FALSE, (UCHAR)path.connection_index);
		path.input_amp_node_number       = adc_nid;
		path.input_amp_node_capabilities = input_amp_caps;
	}

	DOUT(DBG_PRINT, ("Input Sample Caps: 0x%x", path.audio_input_node_sample_capabilities));
	DOUT(DBG_PRINT, ("Input Format Caps: 0x%x", path.audio_input_node_stream_format_capabilities));
}

/*****************************************************************************
 * HDA_Codec::ProgramDataFormat
 *****************************************************************************
 * Programs the sample rate for all outputs paths in the codec 
 * If the rate cannot be programmed, the routine returns STATUS_UNSUCCESSFUL.
 * input parameter ignored for now
 */
STDMETHODIMP_(NTSTATUS) HDA_Codec::ProgramDataFormat
(
    IN  DWORD           dwSampleRate,
	IN  USHORT			Channels,
	IN  USHORT			BitDepth,
	IN  BOOLEAN         Input
)
{
    PAGED_CODE ();

	DOUT (DBG_PRINT, ("[HDA_Codec::ProgramDataFormat]"));

	if (InShutdown) return STATUS_UNSUCCESSFUL;

	if (Input) {
		if (in_paths.count == 0) {
			DOUT(DBG_ERROR, ("No input paths inited yet!"));
			return STATUS_UNSUCCESSFUL;
		}

		USHORT in_format = hda_return_sound_data_format(dwSampleRate, Channels, BitDepth);
		DOUT(DBG_VSR, ("Input sound data format 0x%X", in_format));

		if (in_format == prev_input_data_format) {
			return STATUS_SUCCESS;
		}

		if ((Channels == 0) || (Channels > 2)) {
			DOUT(DBG_PRINT, ("bad channels (input)"));
			return STATUS_UNSUCCESSFUL;
		}
		if ((BitDepth != 8) && (BitDepth != 16) && (BitDepth != 32)) {
			DOUT(DBG_PRINT, ("bad bit depth (input)"));
			return STATUS_UNSUCCESSFUL;
		}

		ULONG in_successes = 0;
		for (ULONG i = 0; i < in_paths.count; ++i) {
			ULONG st = hda_send_verb(in_paths.paths[i].audio_input_node_number, 0x200, in_format);
			if (st == 0xFFFFFFFF) {
				DOUT(DBG_ERROR, ("Input path %d node 0x%x rejected format 0x%X",
					i, in_paths.paths[i].audio_input_node_number, in_format));
			}
			st = hda_send_verb(in_paths.paths[i].audio_input_node_number, 0xA00, 0x0);
			if (st == in_format) {
				++in_successes;
			} else {
				DOUT(DBG_ERROR, ("Input path %d node 0x%x readback 0x%X expected 0x%X",
					i, in_paths.paths[i].audio_input_node_number, st, in_format));
			}
		}
		if (in_successes == 0) {
			DOUT(DBG_ERROR, ("No input codec paths accepted that sample rate"));
			return STATUS_UNSUCCESSFUL;
		}
		DOUT(DBG_VSR, ("Set input format successfully"));
		prev_input_data_format = in_format;
		return STATUS_SUCCESS;
	}

    WORD     wOldRateReg, wCodecReg;
	ULONG status = 0;
	ULONG successes = 0;

	if (out_paths.count == 0){
			DOUT (DBG_ERROR, ("No output paths inited yet!"));
            return STATUS_UNSUCCESSFUL;
	}

	if (!hda_is_supported_channel_size((UCHAR)BitDepth) ) {
		// Not a supported sample rate
		DOUT (DBG_VSR, ("Bit depth %d not supported by codec", BitDepth));
		return STATUS_NOT_SUPPORTED;
	}

	if (!hda_is_supported_sample_rate(dwSampleRate)) {
		// Not a supported sample rate
		DOUT (DBG_VSR, ("Sample rate %d hz not supported by codec", dwSampleRate));
		return STATUS_NOT_SUPPORTED;
	}



	USHORT format = hda_return_sound_data_format(dwSampleRate, Channels, BitDepth);


	DOUT (DBG_VSR, ("Sound data format 0x%X", format));

	//Skip setting the format if it's already been set
	//to save on unneeded message traffic and avoid delays on system sound starts
	if (format == prev_data_format){
		return STATUS_SUCCESS;
	}

	//validate parameters
	if((Channels == 0) || (Channels > 2)){
		DOUT (DBG_PRINT, ("bad channels"));
		return STATUS_UNSUCCESSFUL;
	}
	if( (BitDepth != 8) && (BitDepth != 16) && (BitDepth != 32)){
		DOUT (DBG_PRINT, ("bad bit depth"));
		return STATUS_UNSUCCESSFUL;
	}

	//set Audio Output nodes data format for all paths
	for (ULONG i = 0; i < out_paths.count; ++i){
		status = hda_send_verb(out_paths.paths[i].audio_output_node_number, 0x200, format);
		if (status == 0xFFFFFFFF) {
			DOUT (DBG_ERROR, ("Path %d Node 0x%x rejected audio format 0x%X", 
				i, out_paths.paths[i].audio_output_node_number, format));
		}
		//read it back to confirm
		status = hda_send_verb(out_paths.paths[i].audio_output_node_number, 0xA00, 0x0);
		if (status == format){
			++successes;		
		} else{
			DOUT (DBG_ERROR, ("Path %d Node 0x%x read back format 0x%X, expected 0x%X",
				i, out_paths.paths[i].audio_output_node_number, status, format));
		}
	}
	if (successes == 0){
		DOUT (DBG_ERROR, ("No codec paths accepted that sample rate"));
		return STATUS_UNSUCCESSFUL;
	} else {
		DOUT (DBG_VSR, ("Set format successfully"));
		prev_data_format = format;
		return STATUS_SUCCESS;
	}

}

//***End of pageable code!***
//everything above this must have PAGED_CODE ();
#pragma code_seg() 

//Set EAPD state for a pin accounting for Quirks
void HDA_Codec::ForceEapd(ULONG pinNid, BOOLEAN enable)
{
	if (InShutdown) return;

	DOUT(DBG_SYSINFO, ("ForceEAPD nid=%lu enable=%lu inveapd=%lu", 
		pinNid, enable ? 1UL : 0UL, (codec_quirks & HDAA_QUIRK_EAPDINV)? 1UL : 0UL));

    // 0x02 (EAPD) or 0x03 (EAPD+BTL) - 0x02 is safe for ALC662
	if ( codec_quirks & HDAA_QUIRK_EAPDINV){
		enable = !enable;
	}
    ULONG v = enable ? 0x02 : 0x00;

    hda_send_verb(pinNid, VERB_SET_EAPD_BTLENABLE, v);
}

void HDA_Codec::SetOutAmpLR(ULONG nid, BOOLEAN mute, UCHAR gain)
{	
	if (InShutdown) return;

    ULONG base  = 0x8000 | (mute ? 0x0080 : 0x0000) | (gain & 0x7F);
    ULONG left  = base | 0x2000;
    ULONG right = base | 0x1000;

    DOUT(DBG_SYSINFO, ("OutAmpLR nid=%lu mute=%lu gain=%u L=0x%04lX R=0x%04lX",
            nid, mute ? 1UL : 0UL, (ULONG)gain, left, right));

    hda_send_verb(nid, VERB_SET_AMP_GAIN_MUTE, left);
    hda_send_verb(nid, VERB_SET_AMP_GAIN_MUTE, right);
}


// Read/Write DSP coefficients from codec
ULONG HDA_Codec::ReadCoef(USHORT node, USHORT idx)
{	
	if (InShutdown) return 0;

	hda_send_verb(node, VERB_SET_COEF_INDEX, idx);
	return hda_send_verb(node, VERB_GET_PROC_COEF, 0);
}

void HDA_Codec::WriteCoef(USHORT node, USHORT idx, USHORT val)
{	
	if (InShutdown) return;

	hda_send_verb(node, VERB_SET_COEF_INDEX, idx);
	hda_send_verb(node, VERB_SET_PROC_COEF, val);
}

void HDA_Codec::ApplyAlc292HeadphoneMode()
{	
	if (InShutdown) return;

	if (!(codec_quirks & HDA_QUIRK_ALC292_DELL_M4800))
		return;

	// Realtek ALC292 normal-headphone mode, as used by Linux's Dell fixup.
	WriteCoef(REALTEK_COEF_NODE, 0x0a, 0x0f81);
	WriteCoef(REALTEK_COEF_NODE, 0x76, 0x000e);
	WriteCoef(REALTEK_COEF_NODE, 0x6c, 0x2400);
	WriteCoef(REALTEK_COEF_NODE, 0x6b, 0xc429);
	WriteCoef(REALTEK_COEF_NODE, 0x18, 0x7308);
}

//quirks for EEE PC 701
//Realtek ALC662 with what subsystem ID?
//can't apply this generally.
void HDA_Codec::ApplyEeeInit()
{	
	if (InShutdown) return;

    DOUT(DBG_SYSINFO, ("ApplyEeeInit"));
	//turn on pins 20(14h) and 27 (1Bh)
	hda_enable_pin_output(20, FALSE);
	hda_enable_pin_output(27, FALSE);

    hda_send_verb(20, 0x701, 0x00); 
    hda_send_verb(27, 0x701, 0x00);

    SetOutAmpLR(20, FALSE, 0x40);
    SetOutAmpLR(27, FALSE, 0x40);

    SetOutAmpLR(2, FALSE, 0x00);
    SetOutAmpLR(3, FALSE, 0x00);
    SetOutAmpLR(4, FALSE, 0x00);
}

STDMETHODIMP_(void) HDA_Codec::hda_check_headphone_connection_change(void) {
	//scheduled as a periodic task 
	//make sure to clean up correctly on driver unload!
	if (InShutdown) return;
	
	// If no speaker pins exist, fall back to analog line-out pins so desktop
	// front-panel headphone jack sense mutes/unmutes line-out as expected.
	ULONG* primary_nodes = speaker_nodes;
	ULONG primary_count = speaker_count;
	if (primary_count == 0) {
		if (lineout_count > 0) {
			primary_nodes = lineout_nodes;
			primary_count = lineout_count;
		} else if (headphone_count > 0) {
			primary_nodes = headphone_nodes;
			primary_count = headphone_count;
		} else {
			return;
		}
	}

	BOOLEAN headphone_present = hda_is_headphone_connected();
	BOOLEAN dock_present = (codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) && IsDockLineoutPresent();
	HDA_OUTPUT_MODE desired_mode = HDA_OUTPUT_MODE_SPEAKER;

	if (headphone_present)
		desired_mode = HDA_OUTPUT_MODE_HEADPHONE;
	if (dock_present)
		desired_mode = HDA_OUTPUT_MODE_DOCK;

	if (desired_mode == selected_output_mode)
		return; //no change required
    
	ULONG idx = 0;

	//Change state
    if (desired_mode == HDA_OUTPUT_MODE_DOCK) {
        DOUT(DBG_SYSINFO, ("SwitchOutput -> DOCK LINE OUT"));

        if (codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) {
            WriteCoef(REALTEK_COEF_NODE, 0x0a, 0x0f81);
        }

        for (idx = 0; idx < dock_lineout_count; ++idx) {
            hda_enable_pin_output(dock_lineout_nodes[idx], FALSE);
            ForceEapd(dock_lineout_nodes[idx], TRUE);
        }
        for (idx = 0; idx < primary_count; ++idx) {
            hda_disable_pin(primary_nodes[idx]);
        }
    } 
    else if (desired_mode == HDA_OUTPUT_MODE_HEADPHONE) {
        DOUT(DBG_SYSINFO, ("SwitchOutput -> HEADPHONES"));

        if (codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) {
            ApplyAlc292HeadphoneMode();
        }

        for (idx = 0; idx < headphone_count; ++idx) {
            hda_enable_pin_output(headphone_nodes[idx], TRUE);
            ForceEapd(headphone_nodes[idx], TRUE);
        }
        for (idx = 0; idx < primary_count; ++idx) {
            hda_disable_pin(primary_nodes[idx]);
        }
    } 
    else {
        DOUT(DBG_SYSINFO, ("SwitchOutput -> SPEAKERS"));

        for (idx = 0; idx < primary_count; ++idx) {
            hda_enable_pin_output(primary_nodes[idx], FALSE);
            ForceEapd(primary_nodes[idx], TRUE);
        }
		//don't disable headphone output on unplug event (for now)
    }
	
	//mark selected mode
	selected_output_mode = desired_mode;
}

BOOLEAN HDA_Codec::IsDockLineoutPresent()
{
	if (InShutdown) return FALSE;
	for (ULONG i = 0; i < dock_lineout_count; ++i) {
		hda_send_verb(dock_lineout_nodes[i], 0x709, 0x00);
		if ((hda_send_verb(dock_lineout_nodes[i], VERB_GET_PIN_SENSE, 0x00) & 0x80000000) != 0) {
			return TRUE;
		}
	}
	return FALSE;
}


STDMETHODIMP_(UCHAR) HDA_Codec::hda_is_supported_channel_size(UCHAR size) {
	UCHAR channel_sizes[5] = {8, 16, 20, 24, 32};
	ULONG mask=0x00010000;
	UCHAR i = 0;
 
	//get bit of requested size in capabilities
	for(i=0; i < 5; i++) {
		if(channel_sizes[i] == size) {
			break;
		}
		mask <<= 1;
	}
	
	//find the union of capabilities of all connected output paths
	for( i = 0; i < out_paths.count; ++i){ 
		if (! ((out_paths.paths[i].audio_output_node_sample_capabilities & mask) == mask) ) {
			return FALSE;
		}
	}
	return TRUE;
}

STDMETHODIMP_(UCHAR) HDA_Codec::hda_is_supported_sample_rate(ULONG sample_rate) {
	//sample rate bits in order of spec
	ULONG sample_rates[11] = {8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000};
	ULONG mask=0x0000001;

	ULONG caps = 0x7ff; //i don't think win98 will actually ask for anything > 96khz though
	
	//
    // Check what sample rates we support based on
	// audio_output_node_sample_capabilities
    //

	//if (!afg_node_sample_capabilities){
	//	    DOUT (DBG_SYSINFO, ("AFG node reports no sample rates supported"));
	//		//VIA codecs report 0 here, must defer to the pin sample rate support
	//}
	
	//find the union of capabilities of all connected output paths
	for (ULONG i = 0; i < out_paths.count; ++i){
		//DOUT(DBG_ERROR, ("caps %X", out_paths.paths[i].audio_output_node_sample_capabilities));
		caps &= out_paths.paths[i].audio_output_node_sample_capabilities;
	}

	if (caps == 0){
		//fallback: 48khz is always (supposed to be) supported
		DOUT(DBG_ERROR, ("Using fallback 48khz sample rate"));
		caps |= (1<<6);
	}		
 
	//get bit of requested sample rate in capabilities
	for (ULONG j = 0; j < 11; j++) {
		if (sample_rates[j] == sample_rate) {
			break;
		}
		mask <<= 1;
	}

	//check if this sample rate is supported
	if((caps & mask) == mask) {
		return TRUE;
	}
	else {
		return FALSE;
	}
}


STDMETHODIMP_(void) HDA_Codec::hda_set_gain(BOOLEAN isInput, ULONG pathType, ULONG gain, UCHAR ch, BOOLEAN mute) {

	if (InShutdown) return;

	if (!isInput) {
		//Set volume on the selected gain amp and mute on a separate mute-capable
		//amp when the codec path uses different widgets for those controls.
		for (ULONG i = 0; i < out_paths.count; ++i){
			HDA_NODE_PATH& path = out_paths.paths[i];
			if (path.output_amp_node_number != 0) {
				hda_set_node_gain(
					path.output_amp_node_number,
					HDA_OUTPUT_NODE,
					path.output_amp_node_capabilities,
					gain,
					ch,
					mute
				);
			}

			if(path.mute_amp_node_number != 0 &&
				path.mute_amp_node_number != path.output_amp_node_number) {
				hda_set_node_gain(
					path.mute_amp_node_number,
					HDA_OUTPUT_NODE,
					path.mute_amp_node_capabilities,
					250,
					ch,
					mute
				);
			}
		}
	} else {
		// Input gain
		if (pathType == 0) {
			// Master In / Wave In: set gain on the active ADC(s)
			for (ULONG i = 0; i < in_paths.count; ++i) {
				HDA_INPUT_PATH& path = in_paths.paths[i];
				if (path.audio_input_node_number != 0) {
					ULONG caps = hda_send_verb(path.audio_input_node_number, 0xF00, 0x0D);
					if (caps != 0) {
						hda_set_node_gain(
							path.audio_input_node_number,
							HDA_INPUT_NODE,
							caps,
							gain,
							ch,
							mute
						);
					}
				}
			}
		} else {
			// Specific input path (Mic, Line In, CD)
			for (ULONG i = 0; i < in_paths.count; ++i) {
				HDA_INPUT_PATH& path = in_paths.paths[i];
				if (path.path_type == pathType) {
					if (path.input_amp_node_number != 0) {
						hda_set_node_gain(
							path.input_amp_node_number,
							HDA_INPUT_NODE,
							path.input_amp_node_capabilities,
							gain,
							ch,
							mute,
							(UCHAR)path.connection_index
						);
					}
					if (path.pin_node_number != 0) {
						ULONG pin_amp_caps = hda_send_verb(path.pin_node_number, 0xF00, 0x0D);
						if (pin_amp_caps != 0) {
							hda_set_node_gain(
								path.pin_node_number,
								HDA_INPUT_NODE,
								pin_amp_caps,
								gain,
								ch,
								mute
							);
						}
					}
				}
			}
		}
	}
}

STDMETHODIMP_(void) HDA_Codec::hda_set_input_source(ULONG path_type) {
	if (InShutdown) return;

	for (ULONG i = 0; i < in_paths.count; ++i) {
		HDA_INPUT_PATH& path = in_paths.paths[i];
		if (path.path_type == path_type) {
			DOUT(DBG_PRINT, ("Select input source 0x%lX (pin=0x%lX, adc=0x%lX, idx=%lu)",
			        path_type, path.pin_node_number, path.audio_input_node_number, path.connection_index));
			hda_send_verb(path.audio_input_node_number, VERB_SET_CONNECT_SEL, path.connection_index);
			if (path.input_amp_node_number != 0) {
				hda_set_node_gain(
					path.input_amp_node_number,
					HDA_INPUT_NODE,
					path.input_amp_node_capabilities,
					250,
					3,
					FALSE,
					(UCHAR)path.connection_index
				);
			}
			active_input_source = path_type;
			return;
		}
	}

	DOUT(DBG_PRINT, ("Input source 0x%lX not found in in_paths", path_type));
}

STDMETHODIMP_(void) HDA_Codec::hda_set_analog_cd_passthrough(BOOLEAN enable, UCHAR gain) {
	if (InShutdown) return;

	if (analog_mixer_node_number != 0 && analog_cd_mixer_index != 0xFF) {
		DOUT(DBG_PRINT, ("CD passthrough mixer=0x%lX idx=%lu enable=%d gain=0x%x",
		        analog_mixer_node_number, analog_cd_mixer_index, enable, gain));
		ULONG input_amp_caps = hda_send_verb(analog_mixer_node_number, 0xF00, 0x0D);
		if (input_amp_caps == 0) {
			ULONG mixer_caps = hda_send_verb(analog_mixer_node_number, 0xF00, 0x09);
			if ((mixer_caps & 0x02) != 0 && (mixer_caps & 0x08) == 0) {
				input_amp_caps = afg_node_input_amp_capabilities;
			}
		}
		if (input_amp_caps != 0) {
			hda_set_node_gain(
				analog_mixer_node_number,
				HDA_INPUT_NODE,
				input_amp_caps,
				enable ? (gain ? gain : 0x40) : 0,
				3,
				!enable,
				(UCHAR)analog_cd_mixer_index
			);
		}
	}
}

STDMETHODIMP_(void) HDA_Codec::hda_set_node_gain(ULONG node, ULONG node_type, ULONG capabilities, ULONG gain, UCHAR ch, BOOLEAN mute, UCHAR index) {
	
	if (InShutdown || node == 0 || capabilities == 0) return;
	
	//ch bit 0: left channel bit 1: right channel
	ch &= 3;
	ULONG payload = ch << 12;

	//set type of node
	if((node_type & HDA_OUTPUT_NODE) == HDA_OUTPUT_NODE) {
		payload |= 0x8000;
	}
	if((node_type & HDA_INPUT_NODE) == HDA_INPUT_NODE) {
		payload |= 0x4000;
		payload |= ((ULONG)(index & 0x0F)) << 8;
	}

	//set number of gain, preserving the codec mute bit separately
	payload |= (((capabilities>>8) & 0x7F) * gain/256); //recalculate range
	if(mute || (gain == 0 && (capabilities & 0x80000000) == 0x80000000)) {
		payload |= 0x80; //mute
	}

	//change gain
	hda_send_verb(node, 0x300, payload);
}

/*****************************************************************************
 * HDA_Codec::hda_send_verb()
 *****************************************************************************
 * Helper function that sends a verb command to this codec.
 * Wraps the adapter's hda_send_verb with this codec's address.
 */
STDMETHODIMP_(ULONG) HDA_Codec::hda_send_verb(ULONG node, ULONG verb, ULONG command)
{	
	if (InShutdown) return 0;
	ULONG st = pAdapter->hda_send_verb(codec_address, node, verb, command);
	DOUT(DBG_CONNS, ("verb node=0x%02lX verb=0x%03lX cmd=0x%04lX -> 0x%08lX", node, verb, command, st));
	return st;
}


STDMETHODIMP_(void) HDA_Codec::hda_enable_pin_input(ULONG pin_node, BOOLEAN is_microphone) {
	if (InShutdown) return;
	
	//ignore how pin control was already set
	ULONG pin_ctl = PIN_CTL_IN_ENABLE;

	//check pin capabilities
	ULONG pin_caps = hda_send_verb(pin_node, VERB_GET_PARAMETER, AC_PAR_PIN_CAP);

	if (is_microphone) {
		//Handle Input VREF Bias
		UCHAR selected_vref = VREF_HIZ;
	
		if ((codec_quirks & HDAA_QUIRK_IVREF80) && (pin_caps & PIN_CAP_VREF_80)) {
		    selected_vref = VREF_80;
		} else if ((codec_quirks & HDAA_QUIRK_IVREF100) && (pin_caps & PIN_CAP_VREF_100)) {
			selected_vref = VREF_100;
	    } else if ((codec_quirks & HDAA_QUIRK_IVREF50) && (pin_caps & PIN_CAP_VREF_50)) {
		    selected_vref = VREF_50;
		} else {
			// Standard default selection for input pins. 80 is preferred if no quirk
			if (pin_caps & PIN_CAP_VREF_80)       selected_vref = VREF_80;
			else if (pin_caps & PIN_CAP_VREF_100) selected_vref = VREF_100;
			else if (pin_caps & PIN_CAP_VREF_50)  selected_vref = VREF_50;
		}	
		pin_ctl |= selected_vref;
	}

    DOUT(DBG_SYSINFO, ("Pin input enabled nid=0x%02lX pin_ctl=0x%02lX",
		 pin_node, pin_ctl));

	hda_send_verb(pin_node, VERB_SET_PIN_WIDGET_CONTROL, pin_ctl);
}

STDMETHODIMP_(void) HDA_Codec::hda_enable_pin_output(ULONG pin_node, BOOLEAN is_headphone) {
	if (InShutdown) return;

	//ignore how pin control was already set
	ULONG pin_ctl = PIN_CTL_OUT_ENABLE;

	//check pin capabilities
	ULONG pin_caps = hda_send_verb(pin_node, VERB_GET_PARAMETER, AC_PAR_PIN_CAP);
	BOOLEAN supports_hp = (pin_caps & PIN_CAP_HP_DRV) != 0;

    if (is_headphone && supports_hp) {
        // Dell M4800 quirk: Dock line-out pin shouldn't drive HP amp mode
        BOOLEAN is_dock_pin = FALSE;
        for (ULONG i = 0; i < dock_lineout_count; ++i) {
            if (pin_node == dock_lineout_nodes[i]) {
                is_dock_pin = TRUE;
                break;
            }
        }
        if (!( (codec_quirks & HDA_QUIRK_ALC292_DELL_M4800) && is_dock_pin )) {
            pin_ctl |= PIN_CTL_HP_ENABLE;
        }
    }

	//Handle Output VREF Bias
    UCHAR selected_vref = VREF_HIZ;
	
	//Only turn on VREF on an output pin if there is a quirk
    if ((codec_quirks & HDAA_QUIRK_OVREF100) && (pin_caps & PIN_CAP_VREF_100)) {
        selected_vref = VREF_100;
    } else if ((codec_quirks & HDAA_QUIRK_OVREF80) && (pin_caps & PIN_CAP_VREF_80)) {
        selected_vref = VREF_80;
    } else if ((codec_quirks & HDAA_QUIRK_OVREF50) && (pin_caps & PIN_CAP_VREF_50)) {
        selected_vref = VREF_50;
    }

    pin_ctl |= selected_vref;

	DOUT(DBG_SYSINFO, ("Pin output enabled nid=0x%02lX pin_ctl=0x%02lX",
		 pin_node, pin_ctl));

    hda_send_verb(pin_node, VERB_SET_PIN_WIDGET_CONTROL, pin_ctl);
}

STDMETHODIMP_(void) HDA_Codec::hda_disable_pin(ULONG pin_node) {
	if (InShutdown) return;
	hda_send_verb(pin_node, VERB_SET_PIN_WIDGET_CONTROL, 0x0);
	DOUT(DBG_SYSINFO, ("Pin disabled nid=0x%02lX", pin_node));
}

STDMETHODIMP_(BOOLEAN) HDA_Codec::hda_is_headphone_connected ( void ) {
	if (InShutdown) return FALSE;

	for (ULONG i = 0; i < headphone_count; ++i) {
		hda_send_verb(headphone_nodes[i], 0x709, 0x00);
		BOOLEAN sense = (hda_send_verb(headphone_nodes[i], 0xF09, 0x00) & 0x80000000) == 0x80000000;
		if (codec_quirks & HDAA_QUIRK_SENSEINV) {
			sense = !sense;
		}
		if (sense) {
			return TRUE;
		}
	}
	return FALSE;
}


inline STDMETHODIMP_(USHORT) HDA_Codec::hda_return_sound_data_format(ULONG sample_rate, ULONG channels, ULONG bits_per_sample) {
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

STDMETHODIMP_(void) HDA_Codec::shutdown(BOOLEAN down)
{
	InShutdown = down;	
}

