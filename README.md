# HD Audio driver for Windows 98SE, ME, 2000, XP

This project is a High Definition Audio aka Azalia codec and controller driver for retro Windows OSes. It supports the motherboard onboard audio for Intel 915 and later chipsets as well as other manufacturer's chipsets and sound cards that conform to the UAA HD Audio standard.

[Releases](https://github.com/andrew-hoffman/WDMHDA/releases)
[Issues tracker](https://github.com/andrew-hoffman/WDMHDA/issues)

## Supported Operating Systems

|           OS           | Supported |                   Notes                        |
|------------------------|-----------|------------------------------------------------|
| Windows 3.x            | No        | Use SBEMU or Watler's World HDA driver instead |
| Windows NT 3.x, 4.0    | No        | May work if used with WINWDM[^1]               |
| Windows 95 all versions| No        | May work if used with WINWDM[^1]               |
| Windows 98 1st Edition | Yes[^2]   | Loads but has known unfixable issues.          |
| Windows 98se and Me    | Yes       | Limited to 16-bit audio, 96 khz sample rate    |
| Windows 2000           | Yes       | Pre-SP3 limited to 16 bit audio                |
| Windows XP             | Yes       | Already has official HDA bus driver (KB888111) |

[^1]: [WINWDM](https://github.com/Retro-Driver-Consortium/rdc-winwdm), a project of the Retro Driver Consortium to support Windows Driver Model drivers on pre-1998 Microsoft OSes
[^2]: Windows 98 First Edition has known issues with sample rate and bit depth conversion, DirectSound and DOS sound. Microsoft does not recommend the use of WDM audio drivers with this OS.

## Supported Hardware

Although much effort has been spent on compatibility testing, because the HD Audio spec covers thousands of devices manufactured over 22 years, compatibility cannot be guaranteed with all possible hardware. You may experience failure to load, crashes or hangs, complete silence, garbled or glitchy audio, possibly horrible screeching and popping noises or static.

This driver should generally function well in VMware, VirtualBox, and QEMU; with Intel, Nvidia, AMD & VIA chipset HD Audio controllers; and with Realtek, VIA, IDT, and Analog Devices HDA Codecs. There is experimental support for a few Creative Labs X-Fi cards which support the UAA spec (CA0110 and CA0112 based devices only). 

Audio over HDMI and DisplayPort is supported on Intel platforms through 3rd Gen Core-i series chipsets with any graphics driver, and on select other AMD & Intel integrated and discrete GPUs with [Velocity9x](https://velocitydrivers.org/) drivers version 1.3.0 and newer.

Platforms which do not provide a legacy IRQ to the HD Audio controller but need Message Signaled Interrupts (MSI) are supported using polling. Intel Atom SoC platforms with Smart Sound Technology (SST) only that have no HD Audio fallback will not be supported. AMD platforms with AMD ACP only will not be supported. AC'97 and all Creative cards without a UAA compatible interface are out of scope for this project. 

Audio input is now working since version 0.28 with the following remaining issues:

- There is only one Input stream returning to the KMixer (a design inherited from the SB16 sample code). The highest priority input which is not muted in the mixer is connected to the single input. Mic > Line > CD
- Only one microphone is supported so for laptops with internal and external mic, only the first microphone node found in the codec's node list will be used. Jack detection needs to be added for microphones, and impedance sensing for mic or line level as well if available.

This driver is dependent on the BIOS Pin Configuration defaults for selecting the correct output paths. Incorrect pin configurations may be overridden by adding Registry keys to set up the codec manually. 

If you want to use this software in some kind of business critical production application, I would highly recommend using a Sound Blaster Live, CMI8738 or any $2 USB Audio dongle instead. (Seriously, almost all of the cheapest USB Audio 1.0 class adapters work perfectly in 98se/Me.)

Windows 9x may need to be patched to function at all on modern hardware and > 512mb of RAM even when virtualized. For Intel 12th gen and newer this is Mandatory. See [JHRobotics' Patcher9x project](https://github.com/JHRobotics/patcher9x) which now includes [Sweetlow's patch for memory resource conflict issues](https://msfn.org/board/topic/186768-bug-fix-vmmvxd-on-handling-4gib-addresses-and-description-of-problems-with-resource-manager-on-newer-bioses/). Or for a prepatched solution, try [Windows 98 QuickInstall from Oerg866](https://github.com/oerg866/win98-quickinstall/releases).

## Installation

- Install HDA.inf with Device Manager on the HD Audio Controller device.
  - On Windows 98se/Me the device is listed in "Other Devices" as **"PCI Card"** with class code **0403** (you can run `hwinfo /ui` to see the vendor /device info on unknown devices). After install it will be listed in "Multimedia Devices" as "HD Audio Controller (WDM)" or similar.
  - On Windows 2000/XP if you have the official KB888111 update installed, the audio controller will be listed in the "System Devices" section as **"Microsoft UAA Bus Device"** or similar. **Do not install on the HD Audio Codec device** (this will have a device ID string that starts with "HDAUDIO\") as this will not function.
- If you get a dialog box saying "A file being copied is older than the file currently in use" for ksuser.dll and stream.sys, **Always keep the newer file.**
- After first installation, wait a few  minutes to see if the speaker icon appears in the taskbar (the WDM audio components are installing and loading in the background). You must then restart for audio to work. If the Volume Control still does not appear after a restart, open the Multimedia control panel, click to select the "Show volume control on the taskbar" check box, then click OK and restart the computer again. If the WDM components will not install, try plugging in a USB audio device or see the workaround in issue #62 . 

It is recommended but not strictly necessary to install DirectX 8.1 or newer after installing this driver as it contains some improvements to the kernel streaming components. You may also wish to install the WDM Audio Update from Microsoft, which is hotfix packages Q269601 for Windows 98 and KB308883 for windows 2000 before SP3.

### For best sound quality:
Go to the Multimedia control panel, click the Advanced Properties button for the Playback device, go to the Performance tab and set Sample Rate Conversion Quality to Best (all the way to the right). Audio Acceleration may be set as desired but there is no hardware EAX support. 

### To allow playback of Redbook CD Audio:
- Windows 98SE: go to the Multimedia control panel, the CD Music tab, and check the box for "Enable digital CD audio for this CD-ROM Device"
- Windows Me/2000/XP: Go to the properties of your CD-ROM drive in Device Manager, the Properties tab, and check the box for "Enable digital CD audio for this CD-ROM Device"

### Uninstallation
Remove the HD Audio Controller device in Device Manager and restart. You may then delete hda.inf in C:\Windows\Inf\Other and hda.sys in C:\Windows\System32\Drivers if desired but this is not required. 

## Current Limitations

- **I cannot guarantee compatibility with all real hardware. This driver may freeze, crash, fail to start or output horrible noises.**
- Only supports up to 16-bit stereo audio at 48khz sample rate by default. Formats up to 96khz 32-bit can be enabled by setting Registry keys for Windows 2000 and up. This is because 9x doesn't make the best choices about resampling.
- Recording is supported from line-in, microphone and CD sources but is experimental only
- Single input and output audio streams, no hardware mixing
- No EAX or other positional sound API support. EAX 2.0 can be done in software by DirectSound if the Audio Acceleration slider is set to Maximum. 
- Audio latency is ~40 ms at best. This is a kernel limit
- Bass and treble sliders in the Volume Control do not work
- Jack retasking is not supported. All jacks will be set as outputs if they can be. Only Front outputs are currently enabled, Rear and Surround will be silent. Connecting headphones will mute the speaker outputs, but line-outs will not be muted unless they are the only output.
- HDMI audio requires support from the display driver to enable the transmission of audio packets. This is only supported for a few AMD video cards with use of Velocity9x versions 1.3.0 or newer.
- Analog CD audio may not be mixed into the audio output. Use the steps described above to enable Digital Audio Extraction instead.
- DRM Protected Audio path is not supported for Windows XP. I don't believe this can be added to an unsigned driver 
- DOS Sound Blaster emulation is normally provided by Microsoft's WDM emulator `SBEMUL.SYS` which only supports 8-bit stereo digital sound and General MIDI but does not emulate OPL. You can use [VOPL3](https://github.com/sdz-mods/VOPL3) by @sdz_mods or [W98SB](https://github.com/oblakhh/W98SB) by @oblakhh to add OPL emulation for DOS. DOSBox can also be used to run games with OPL emulation. There is a patched version of SBEMUL available from SweetLow aka @LordOfMice which will support 16-bit digital sound (high DMA the same as low DMA).


## Troubleshooting

### If the driver will not start for you or has other issues, here's how to obtain a debug log:  
- Find and install Sysinternals Debug View. A version that works on Win98 is [here](https://www.digiater.nl/openvms/decus/vmslt00a/nt/dbgview.htm). 
- Install the debug version of my driver by using the HDA.sys located in the src\objchk\i386 folder. Copy this into C:\Windows\System32\Drivers if the driver was already installed 
- Disable the HD audio controller device in Device Manager
- Restart
- Open DebugView
- Enable the HD audio controller device
- Watch the debug messages come in, they should explain why the driver is failing to start 
- Save the log file from Debug View and post it to an issue or discussion thread here. 

### Startup Verbs (`InitVerbs`, `PostVerbs`, and `SkipCodecParser` Registry Keys)

HD Audio Codecs are configured by sending Verbs over the serial link. WDMHDA contains a parser that tries to configure all codecs automatically but it may not account for all possible quirks, configurations, or special hardware features.

Advanced users may send raw HDA verbs by adding `REG_DWORD` values under the driver's `Settings` registry key:
- **Windows 98SE / Me:** `HKLM\System\CurrentControlSet\Services\Class\MEDIA\000x\Settings`
- **Windows 2000 / XP:** `HKLM\System\CurrentControlSet\Control\Class\{4D36E96C-E325-11CE-BFC1-08002BE10318}\000x\Settings`

(`000x` is the instance key for your HD Audio device.)

- **`InitVerbs` / `Init0000`–`Init0254`**: Sent before the codec parser runs (after AFG reset/power-up and quirk/GPIO setup for each codec, so Pin Configuration overrides are seen by the parser).
- **`PostVerbs` / `Post0000`–`Post0254`**: Sent after the codec parser has finished (or after `InitVerbs` if `SkipCodecParser` is `1`).
- **`SkipCodecParser`**: Set to `1` to skip the AFG topology parser inside `HDA_Codec::initialize_audio_function_group()` while keeping codec objects initialized and applying `InitVerbs` / `PostVerbs`. You will have to do your own codec init with the verb lists or the hdaprobe tool. 

Set `InitVerbs` / `PostVerbs` to the number of verbs to run (max **255**), then add sequentially numbered `REG_DWORD` values (`Init0000`-`Init0254` or `Post0000`-`Post0254`, **decimal** numbering) in the order they should be sent:

| Bits  | Field                                                          |
|-------|----------------------------------------------------------------|
| 31:28 | Codec address (0-15)                                           |
| 27    | Indirect NID flag (usually 0)                                  |
| 26:20 | Node ID (NID)                                                  |
| 19:8  | Verb (12-bit, left-aligned for 4-bit verbs like 0x200 / 0x300) |
| 7:0   | Payload (16 bits from 0:15 for 4-bit verbs)                    |

**Example in `HDA.inf`:**
```inf
HKR,Settings,SkipCodecParser,0x00010001,0
HKR,Settings,InitVerbs,0x00010001,2
HKR,Settings,Init0000,0x00010001,0x01270F69
HKR,Settings,Init0001,0x00010001,0x01470740
HKR,Settings,PostVerbs,0x00010001,1
HKR,Settings,Post0000,0x00010001,0x01470740
```

To inspect widgets and test verbs interactively before adding them to the Registry, use `tools\hdaprobe.exe`:
- `hdaprobe dump [codec]`  dump list of AFG and widget info (all codecs if omitted)
- `hdaprobe verb <hex> [hex ...]`  send one or more raw 32-bit HDA verbs and print their responses

## Contributing

For build instructions, see the file [Building.md](BUILDING.md)

The release build of the driver is in the src\objfre\i386 folder of the release archives, the debug build is in src\obkchk\i386.

Testing and feedback from anyone who can run this driver on a variety of real hardware will be appreciated. 

Pull requests or issues may be submitted at the project's GitHub page. Please only send pull requests for code that has been built and tested. We reserve the right to review, rework, or reject any and all pull requests.

## AI Disclaimer

Though the majority of the code in this project is human written, Generative AI (Large Language Model) tools have been used for research, debugging help, and writing small amounts of the code. 
Update as of version 0.28: Audio input was implemented with more AI assistance than usual through Google Antigravity IDE. 

I do not intend to make this a "Vibe Coded" project; all bugs are the fault and responsibility of the humans that submit the code. If you open a pull request, please prove that you understand what you're adding.

## Licensing

This software is supplied under the MIT License with NO WARRANTY, express or implied. See the MIT LICENSE file for more information. For support, please file an issue on Github or refer to the complaints department of the Sirius Cybernetics Corporation. 

Source Code from [Microsoft's driver samples](https://github.com/microsoftarchive/msdn-code-gallery-microsoft/tree/master/Official%20Windows%20Driver%20Kit%20Sample/Windows%20Driver%20Kit%20(WDK)%208.1%20Samples/%5BC%2B%2B%5D-windows-driver-kit-81-cpp/WDK%208.1%20C%2B%2B%20Samples/AC97%20Driver%20Sample/C%2B%2B)

and [BleskOS](https://github.com/VendelinSlezak/BleskOS/blob/master/source/drivers/sound/hda.c)
used under MIT license.

Code from FreeBSD adapted under BSD license, is credited at the top of the relevant file (codec.cpp). 

[Dogbert's open source CMI-8738 driver](https://codesite-archive.appspot.com/archive/p/cmediadrivers/) has also been used as a reference.
