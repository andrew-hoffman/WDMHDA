/*****************************************************************************
 * adapter.cpp - HDA adapter driver implementation.
 *****************************************************************************
 * Original Sample Code:
 * Copyright (c) 1997-1999 Microsoft Corporation.  All rights reserved.
 * Released under MIT license as part of Windows Driver Kit 7.1
 * HD Audio driver code bt Drew Hoffman. copyright 2025-2026
 * Released under MIT license, see license file for details
 *
 * This files does setup and resource allocation/verification for the HDA
 * card. It controls which miniports are started and which resources are
 * given to each miniport. It also deals with interrupt sharing between
 * miniports by hooking the interrupt and calling the correct DPC.
 */

//
// All the GUIDS for all the miniports end up in this object.
//
#define PUT_GUIDS_HERE

#define STR_MODULENAME "HDAAdapter: "

#define DEFINE_DEBUG_VARS

#include "common.h"
#include "ioctls.h"


/*****************************************************************************
 * Defines
 */
#define MAX_MINIPORTS 5

// PortCls reserves device-extension slots 4-7 for adapter-driver use.
// Store the per-device PDO in slot 4 (offset 16 on i386, offset 32 on x64).
// Store the per-device CAdapterCommon pointer in slot 5.
#define ADAPTER_PDO_SLOT(DeviceObject) \
    (((PDEVICE_OBJECT *)(DeviceObject)->DeviceExtension)[4])
#define ADAPTER_COMMON_SLOT(DeviceObject) \
    (((PADAPTERCOMMON *)(DeviceObject)->DeviceExtension)[5])

#if (DBG)
#define SUCCEEDS(s) ASSERT(NT_SUCCESS(s))
#else
#define SUCCEEDS(s) (s)
#endif



/*****************************************************************************
 * Externals
 */
NTSTATUS
CreateMiniportWaveCyclicHDA
(
    OUT     PUNKNOWN *  Unknown,
    IN      REFCLSID,
    IN      PUNKNOWN    UnknownOuter    OPTIONAL,
    IN      POOL_TYPE   PoolType
);
NTSTATUS
CreateMiniportTopologyHDA
(
    OUT     PUNKNOWN *  Unknown,
    IN      REFCLSID,
    IN      PUNKNOWN    UnknownOuter    OPTIONAL,
    IN      POOL_TYPE   PoolType
);


/*****************************************************************************
 * Referenced forward
 */
extern "C"
NTSTATUS
AddDevice
(
    IN PDRIVER_OBJECT   DriverObject,
    IN PDEVICE_OBJECT   PhysicalDeviceObject
);

NTSTATUS
StartDevice
(
    IN  PDEVICE_OBJECT  DeviceObject,   // Device object.
    IN  PIRP            Irp,            // IO request packet.
    IN  PRESOURCELIST   ResourceList    // List of hardware resources.
);

BOOLEAN
AdapterISR
(
    IN PKINTERRUPT  Interrupt,
    IN PVOID        Context
);

NTSTATUS
AssignResources
(
    IN  PRESOURCELIST   ResourceList,           // All resources.
    OUT PRESOURCELIST * ResourceListTopology,   // Topology resources.
    OUT PRESOURCELIST * ResourceListWave,       // Wave resources.
    OUT PRESOURCELIST * ResourceListWaveTable,  // Wave table resources.
    OUT PRESOURCELIST * ResourceListFmSynth,    // FM synth resources.
    OUT PRESOURCELIST * ResourceListUart,       // UART resources.
    OUT PRESOURCELIST * ResourceListAdapter     // a copy needed by the adapter
);

// Sentinel FsContext marking handles opened on the WDMHDA probe interface
#define WDMHDA_PROBE_FSCONTEXT ((PVOID)(ULONG_PTR)0x57444D48)

extern "C"
NTSTATUS
AdapterDispatchCreate
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
);

extern "C"
NTSTATUS
AdapterDispatchClose
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
);

extern "C"
NTSTATUS
AdapterDispatchDeviceControl
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
);

#ifdef DO_RESOURCE_FILTERING
extern "C"
NTSTATUS
AdapterDispatchPnp
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
);
#endif


#pragma code_seg("INIT")

/*****************************************************************************
 * DriverEntry()
 *****************************************************************************
 * This function is called by the operating system when the driver is loaded.
 */
extern "C"
NTSTATUS
DriverEntry
(
    IN PDRIVER_OBJECT   DriverObject,
    IN PUNICODE_STRING  RegistryPathName
)
{
    PAGED_CODE();


    //
    // Tell the class driver to initialize the driver.
    //
    NTSTATUS ntStatus = PcInitializeAdapterDriver( DriverObject,
                                                   RegistryPathName,
                                                   AddDevice );

    if (NT_SUCCESS(ntStatus))
    {
        DriverObject->MajorFunction[IRP_MJ_CREATE]         = AdapterDispatchCreate;
        DriverObject->MajorFunction[IRP_MJ_CLOSE]          = AdapterDispatchClose;
        DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = AdapterDispatchDeviceControl;
    }

#ifdef DO_RESOURCE_FILTERING
    //
    // We want to do resource filtering, so we'll install our own PnP IRP handler.
    //
    if(NT_SUCCESS(ntStatus))
    {
        DriverObject->MajorFunction[IRP_MJ_PNP] = AdapterDispatchPnp;
    }
#endif

    return ntStatus;
}

#pragma code_seg("PAGE")
/*****************************************************************************
 * AddDevice()
 *****************************************************************************
 * This function is called by the operating system when the device is added.
 * Create the FDO and attach it to the device stack
 */
extern "C"
NTSTATUS
AddDevice
(
    IN PDRIVER_OBJECT   DriverObject,
    IN PDEVICE_OBJECT   PhysicalDeviceObject
)
{
    PAGED_CODE();

    ASSERT(PhysicalDeviceObject != NULL);

    DOUT(DBG_SYSINFO, ("DriverObject 0x%X", DriverObject));
	    DOUT(DBG_SYSINFO, ("PDO 0x%X", PhysicalDeviceObject));

    // Tell the class driver to add the device.
    NTSTATUS ntStatus = PcAddAdapterDevice( DriverObject,
                                            PhysicalDeviceObject,
                                            PCPFNSTARTDEVICE( StartDevice ),
                                            MAX_MINIPORTS,
                                            0 );
    if (NT_SUCCESS(ntStatus))
    {
        /*
		PcAddAdapterDevice has attached its FDO to this PDO. Save the PDO
        in PortCls' per-device extension for the later StartDevice call.
		
		this is kind of a hack because PcAddAdapterDevice already saves the PDO
		in its DeviceExtension but Portcls doesn't provide a way to access it later
		to use with other functions that need it like accessing PCI config space,
		and the offset may change between OS versions.		
		*/
		
        PDEVICE_OBJECT fdo = IoGetAttachedDeviceReference(PhysicalDeviceObject);
        if (   (fdo != NULL)
			&& (fdo != PhysicalDeviceObject)) //ensure PDO wasn't top of stack
        {
            ADAPTER_PDO_SLOT(fdo) = PhysicalDeviceObject;
            ADAPTER_COMMON_SLOT(fdo) = NULL;
			DOUT(DBG_SYSINFO, ("FDO 0x%X", fdo));
			//release extra reference to FDO, portcls already has one
            ObDereferenceObject(fdo);
        }
        else
        {
            ntStatus = STATUS_NO_SUCH_DEVICE;
        }
    }

    return ntStatus;


}

/*****************************************************************************
 * InstallSubdevice()
 *****************************************************************************/
NTSTATUS
InstallSubdevice
(
    IN      PDEVICE_OBJECT      DeviceObject,
    IN      PIRP                Irp,
    IN      PWCHAR              Name,
    IN      REFGUID             PortClassId,
    IN      REFGUID             MiniportClassId,
    IN      PFNCREATEINSTANCE   MiniportCreate      OPTIONAL,
    IN      PUNKNOWN            UnknownAdapter      OPTIONAL,
    IN      PRESOURCELIST       ResourceList,
    IN      REFGUID             PortInterfaceId,
    OUT     PUNKNOWN *          OutPortInterface,   OPTIONAL
    OUT     PUNKNOWN *          OutPortUnknown      OPTIONAL
)
{
    PAGED_CODE();
    _DbgPrintF(DEBUGLVL_VERBOSE, ("InstallSubdevice"));

    ASSERT(DeviceObject);
    ASSERT(Irp);
    ASSERT(Name);
    ASSERT(ResourceList);

    //
    // Create the port driver object
    //
    PPORT       port;
    NTSTATUS    ntStatus = PcNewPort(&port,PortClassId);

    if (NT_SUCCESS(ntStatus))
    {
        //
        // Deposit the port somewhere if it's needed.
        //
        if (OutPortInterface)
        {
            (void) port->QueryInterface
            (
                PortInterfaceId,
                (PVOID *) OutPortInterface
            );
        }

        PUNKNOWN miniport;
        if (NT_SUCCESS(ntStatus))
        {
            //
            // Create the miniport object
            //
            if (MiniportCreate)
            {
                ntStatus = MiniportCreate
                (
                    &miniport,
                    MiniportClassId,
                    NULL,
                    NonPagedPool
                );
            }
            else
            {
                ntStatus = PcNewMiniport((PMINIPORT*) &miniport,MiniportClassId);
            }
        }

        if (NT_SUCCESS(ntStatus))
        {
            //
            // Init the port driver and miniport in one go.
            //
            ntStatus = port->Init( DeviceObject,
                                   Irp,
                                   miniport,
                                   UnknownAdapter,
                                   ResourceList );

            if (NT_SUCCESS(ntStatus))
            {
                //
                // Register the subdevice (port/miniport combination).
                //
                ntStatus = PcRegisterSubdevice( DeviceObject,
                                                Name,
                                                port );
#if DBG
                if (!(NT_SUCCESS(ntStatus)))
                {
                    _DbgPrintF(DEBUGLVL_TERSE, ("StartDevice: PcRegisterSubdevice failed"));
                }
#endif
            }
            else
            {
                _DbgPrintF(DEBUGLVL_TERSE, ("InstallSubdevice: port->Init failed"));
            }

            miniport->Release();
        }
        else
        {
            _DbgPrintF(DEBUGLVL_TERSE, ("InstallSubdevice: PcNewMiniport failed"));
        }

        if (NT_SUCCESS(ntStatus))
        {
            if (OutPortUnknown)
            {
                (void) port->QueryInterface
                (
                    IID_IUnknown,
                    (PVOID *) OutPortUnknown
                );
            }
        }
        else
        {
            if (OutPortInterface && (*OutPortInterface))
            {
                (*OutPortInterface)->Release();
                *OutPortInterface = NULL;
            }
        }

        port->Release();
    }
    else
    {
        _DbgPrintF(DEBUGLVL_TERSE, ("InstallSubdevice: PcNewPort failed"));
    }

    return ntStatus;
}

/*****************************************************************************
 * StartDevice()
 *****************************************************************************
 */
NTSTATUS
StartDevice
(
    IN  PDEVICE_OBJECT  DeviceObject,           // Device object.
    IN  PIRP            Irp,                    // IO request packet.
    IN  PRESOURCELIST   ResourceList            // List of hardware resources.
)
{
    PAGED_CODE();

    ASSERT(DeviceObject);
    ASSERT(Irp);
    ASSERT(ResourceList);

    //
    // These are the sub-lists of resources that will be handed to the miniports.
    //
    PRESOURCELIST   resourceListTopology    = NULL;
    PRESOURCELIST   resourceListWave        = NULL;
    PRESOURCELIST   resourceListWaveTable   = NULL;
    PRESOURCELIST   resourceListFmSynth     = NULL;
    PRESOURCELIST   resourceListUart        = NULL;
    PRESOURCELIST   resourceListAdapter     = NULL;

    //
    // These are the port driver pointers we are keeping around for registering
    // physical connections.
    //
    PUNKNOWN    unknownTopology   = NULL;
    PUNKNOWN    unknownWave       = NULL;
    PUNKNOWN    unknownWaveTable  = NULL;
    PUNKNOWN    unknownFmSynth    = NULL;

    //
    // Assign resources to individual miniports.
    //
    NTSTATUS ntStatus = AssignResources( ResourceList,
                                         &resourceListTopology,
                                         &resourceListWave,
                                         &resourceListWaveTable,
                                         &resourceListFmSynth,
                                         &resourceListUart,
                                         &resourceListAdapter );

    if(NT_SUCCESS(ntStatus)) {
        PADAPTERCOMMON pAdapterCommon = NULL;
        if (resourceListAdapter) {
            PUNKNOWN pUnknownCommon;

            // create a new adapter common object
            ntStatus = NewAdapterCommon( &pUnknownCommon,
                                         IID_IAdapterCommon,
                                         NULL,
                                         NonPagedPool );
            if (NT_SUCCESS(ntStatus)) {
                ASSERT( pUnknownCommon );

                // query for the IAdapterCommon interface
                ntStatus = pUnknownCommon->QueryInterface( IID_IAdapterCommon,
                                                           (PVOID *)&pAdapterCommon );
                if (NT_SUCCESS(ntStatus)) {                    
                     // Initialize the object
                     // Retrieve this adapter's PDO from its PortCls extension.
                    PDEVICE_OBJECT pdo = ADAPTER_PDO_SLOT(DeviceObject);
                    if (pdo != NULL) {
                        ntStatus = pAdapterCommon->Init( resourceListAdapter,
                                                         DeviceObject, pdo );
                    } else {
                        ntStatus = STATUS_NO_SUCH_DEVICE;
                    }
					
                    if (NT_SUCCESS(ntStatus)) {
                        ADAPTER_COMMON_SLOT(DeviceObject) = pAdapterCommon;

                        // Register device interface so user-mode codec probe tools can open the device
                        {
                            UNICODE_STRING refStr;
                            UNICODE_STRING symLink;
                            RtlInitUnicodeString(&refStr, L"WDMHDA");
                            RtlZeroMemory(&symLink, sizeof(symLink));
                            NTSTATUS ifStatus = IoRegisterDeviceInterface(
                                pdo,
                                &GUID_DEVINTERFACE_WDMHDA,
                                &refStr,
                                &symLink);
                            if (NT_SUCCESS(ifStatus)) {
                                pAdapterCommon->SetDeviceInterface(&symLink);
                                ifStatus = IoSetDeviceInterfaceState(&symLink, TRUE);
                                if (!NT_SUCCESS(ifStatus)) {
                                    DOUT(DBG_ERROR, ("IoSetDeviceInterfaceState failed: 0x%08X", ifStatus));
                                }
                            } else {
                                DOUT(DBG_ERROR, ("IoRegisterDeviceInterface failed: 0x%08X", ifStatus));
                            }
                        }

                        // register with PortCls for power-management services
                        ntStatus = PcRegisterAdapterPowerManagement( (PUNKNOWN)pAdapterCommon,
                                                                     DeviceObject );
                    }
                }

                pUnknownCommon->Release();
            }

            resourceListAdapter->Release();
        }

        //
        // Start the topology miniport if it exists.
        //
        if (resourceListTopology) {
            if (NT_SUCCESS(ntStatus)) {
                ntStatus = InstallSubdevice( DeviceObject,
                                             Irp,
                                             L"Topology",
                                             CLSID_PortTopology,
                                             CLSID_PortTopology,
                                             CreateMiniportTopologyHDA,
                                             pAdapterCommon,
                                             resourceListTopology,
                                             GUID_NULL,
                                             NULL,
                                             &unknownTopology );
            }

            resourceListTopology->Release();
        }

        //
        // Start the HDA wave miniport if it exists.
        //
        if (resourceListWave) {
            if (NT_SUCCESS(ntStatus)) {
                ntStatus = InstallSubdevice( DeviceObject,
                                             Irp,
                                             L"Wave",
                                             CLSID_PortWaveCyclic,
                                             CLSID_PortWaveCyclic,
                                             CreateMiniportWaveCyclicHDA,
                                             pAdapterCommon,
                                             resourceListWave,
                                             IID_IPortWaveCyclic,
                                             pAdapterCommon->WavePortDriverDest(),
                                             &unknownWave );
            }

            resourceListWave->Release();
        }
		
        if (resourceListWaveTable) {
			// no wavetable yet
            resourceListWaveTable->Release();
        }

        if (resourceListFmSynth) {
            if (NT_SUCCESS(ntStatus)) {
                InstallSubdevice( DeviceObject,
                                  Irp,
                                  L"FMSynth",
                                  CLSID_PortMidi,
                                  CLSID_MiniportDriverFmSynth,
                                  NULL,
                                  pAdapterCommon,
                                  resourceListFmSynth,
                                  GUID_NULL,
                                  NULL,
                                  &unknownFmSynth );
            }

            resourceListFmSynth->Release();
        }

        if (resourceListUart) {
            if (NT_SUCCESS(ntStatus)) {
                InstallSubdevice( DeviceObject,
                                  Irp,
                                  L"Uart",
                                  CLSID_PortDMus,
                                  CLSID_MiniportDriverDMusUART,
                                  NULL,
                                  pAdapterCommon->GetInterruptSync(),
                                  resourceListUart,
                                  IID_IPortDMus,
                                  pAdapterCommon->MidiPortDriverDest(),
                                  NULL ); // no KS pin connection
								  // uart mixing is external
								  // may be routed to line-in
			}

            resourceListUart->Release();
        }
		
		//
        // Establish physical connections between filters as shown.
        //
        //              +------+    +------+
        //              | Wave |    | Topo |
        //  Capture <---|0    1|<===|6    2|<--- CD
        //              |      |    |      |
        //   Render --->|2    3|===>|0    3|<--- Line In
        //              +------+    |      |
        //                          |     4|<--- Mic
        //                          |      |
        //                 Synth -->|1    5|---> Line Out
        //                          +------+
        //
		
		
		//TODO: add extra pins on Minwave for multiple input capture at once
        if (unknownTopology) {
            if (unknownWave) {
                PcRegisterPhysicalConnection( (PDEVICE_OBJECT)DeviceObject,
                                            unknownTopology,
                                            6,
                                            unknownWave,
                                            1 );
                PcRegisterPhysicalConnection( (PDEVICE_OBJECT)DeviceObject,
                                            unknownWave,
                                            3,
                                            unknownTopology,
                                            0 );
            }
			
			/*
            if (unknownFmSynth) {
                PcRegisterPhysicalConnection( (PDEVICE_OBJECT)DeviceObject,
                                            unknownFmSynth,
                                            1,
                                            unknownTopology,
                                            1 );
            }
			*/
        }
		
		//Cleanup, release extra references

        if (pAdapterCommon) {
            pAdapterCommon->Release();
        }

        if (unknownTopology) {
            unknownTopology->Release();
        }

		if (unknownWave) {
            unknownWave->Release();
        }
		
        if (unknownWaveTable) {
            unknownWaveTable->Release();
        }
		
        if (unknownFmSynth) {
            unknownFmSynth->Release();
        }

    }

    return ntStatus;
}

/*****************************************************************************
 * AssignResources()
	add the available resources to the subdevice lists
 *****************************************************************************/
NTSTATUS
AssignResources
(
    IN      PRESOURCELIST   ResourceList,
    OUT     PRESOURCELIST * ResourceListTopology,
    OUT     PRESOURCELIST * ResourceListWave,
    OUT     PRESOURCELIST * ResourceListWaveTable,
    OUT     PRESOURCELIST * ResourceListFmSynth,
    OUT     PRESOURCELIST * ResourceListUart,
    OUT     PRESOURCELIST * ResourceListAdapter
)
{
    ULONG countMemory = ResourceList->NumberOfMemories();
    ULONG countIO     = ResourceList->NumberOfPorts();
    ULONG countIRQ    = ResourceList->NumberOfInterrupts();
    ULONG countDMA    = ResourceList->NumberOfDmas();

    DOUT (DBG_SYSINFO, ("AssignResources: Resources in List:\n"
                        "   Memory count: %d\n"
                        "   IO     count: %d\n"
                        "   IRQ    count: %d\n"
                        "   DMA    count: %d",
                        countMemory, countIO, countIRQ, countDMA));

    NTSTATUS ntStatus = STATUS_SUCCESS;

    // Find the 16KB memory BAR for HD Audio registers (0x4000 bytes)
    ULONG hdaMemIndex = (ULONG)-1;

    for (ULONG i = 0; i < countMemory; i++)
    {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR desc = ResourceList->FindTranslatedEntry(CmResourceTypeMemory, i);
        if (desc)
        {
            DOUT (DBG_SYSINFO, ("AssignResources: Memory %d: Phys = 0x%08lX%08lX, Length = 0x%lX (%d KB)",
                                i, desc->u.Memory.Start.HighPart, desc->u.Memory.Start.LowPart,
                                desc->u.Memory.Length, desc->u.Memory.Length / 1024));

            if (desc->u.Memory.Length == 0x4000)
            {
                hdaMemIndex = i;
            }
        }
    }

    // If only one memory BAR is present and >= 16KB, accept it as fallback
    if (hdaMemIndex == (ULONG)-1 && countMemory == 1)
    {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR desc = ResourceList->FindTranslatedEntry(CmResourceTypeMemory, 0);
        if (desc && desc->u.Memory.Length >= 0x4000)
        {
            hdaMemIndex = 0;
        }
    }

    if (hdaMemIndex == (ULONG)-1)
    {
        DOUT (DBG_ERROR, ("AssignResources: Insufficient resources. No 16KB HDA memory BAR found!"));
        ntStatus = STATUS_INSUFFICIENT_RESOURCES;
    }
	
    else if (countIRQ < 1)
    {
        DOUT (DBG_SYSINFO, ("AssignResources: Memory %d (16KB) but no IRQ (polling mode)", hdaMemIndex));
        if (countMemory > 1 || countIO > 0)
        {
            DOUT (DBG_SYSINFO, ("AssignResources: Filtering out extra resources (Memory: %d, IO: %d)",
                                countMemory, countIO));
        }
        ntStatus = STATUS_SUCCESS;
    }
    else
    {
        DOUT (DBG_SYSINFO, ("AssignResources: Selected Memory %d (16KB) and IRQ 0 for subdevices", hdaMemIndex));
        if (countMemory > 1 || countIO > 0)
        {
            DOUT (DBG_SYSINFO, ("AssignResources: Filtering out extra resources (Memory: %d, IO: %d)",
                                countMemory, countIO));
        }
        ntStatus = STATUS_SUCCESS;
    }

    *ResourceListTopology = NULL;
    if (NT_SUCCESS(ntStatus))
    {
        ntStatus =
            PcNewResourceSublist
            (
                ResourceListTopology,
                NULL,
                PagedPool,
                ResourceList,
                1
            );

        if (NT_SUCCESS(ntStatus))
        {
            SUCCEEDS((*ResourceListTopology)->
                AddMemoryFromParent(ResourceList, hdaMemIndex));
        }
    }

    *ResourceListWave = NULL;
    if (NT_SUCCESS(ntStatus)) {
        ntStatus =
            PcNewResourceSublist
            (
                ResourceListWave,
                NULL,
                PagedPool,
                ResourceList,
                countIRQ >= 1 ? 2 : 1
            );

        if (NT_SUCCESS(ntStatus))
		{
            SUCCEEDS((*ResourceListWave)->
                AddMemoryFromParent(ResourceList, hdaMemIndex));

            if (countIRQ >= 1)
			{
                SUCCEEDS((*ResourceListWave)->
                    AddInterruptFromParent(ResourceList, 0));
            }
        }
    }
	
	// HD Audio doesn't have hardware for wavetable or FM synth
	// if emulating these in software, they don't need HW resources
    *ResourceListWaveTable = NULL;
    *ResourceListFmSynth   = NULL;
	
	// there are some motherboards with HD Audio and a game-port header
	// i think the game port is provided by the SIO
	// TODO: research whether MIDI UART gets its own device and uses generic driver,
	// or needs to be installed by my inf/driver. 
	// if it doesnt share the same IRQ there's really no need
	
	*ResourceListUart      = NULL;
	
	/*
    if (NT_SUCCESS(ntStatus) && detectedUart)
    {
        ntStatus =
            PcNewResourceSublist
            (
                ResourceListUart,
                NULL,
                PagedPool,
                ResourceList,
                2
            );

        if (NT_SUCCESS(ntStatus))
        {
            SUCCEEDS((*ResourceListUart)->
                AddPortFromParent(ResourceList,0));
            SUCCEEDS((*ResourceListUart)->
                AddInterruptFromParent(ResourceList,0));
        }
    }
	*/

    *ResourceListAdapter   = NULL;
    if (NT_SUCCESS(ntStatus))
    {
        ntStatus =
            PcNewResourceSublist
            (
                ResourceListAdapter,
                NULL,
                PagedPool,
                ResourceList,
                countIRQ >= 1 ? 2 : 1
            );

        if (NT_SUCCESS(ntStatus))
        {
            SUCCEEDS((*ResourceListAdapter)->
                AddMemoryFromParent(ResourceList, hdaMemIndex));

            if (countIRQ >= 1)
            {
                SUCCEEDS((*ResourceListAdapter)->
                    AddInterruptFromParent(ResourceList, 0));
            }
        }
    }

    if (! NT_SUCCESS(ntStatus))
    {
        if (*ResourceListTopology)
        {
            (*ResourceListTopology)->Release();
            *ResourceListTopology = NULL;
        }
        if (*ResourceListWave)
        {
            (*ResourceListWave)->Release();
            *ResourceListWave = NULL;
        }
        if (*ResourceListWaveTable)
        {
            (*ResourceListWaveTable)->Release();
            *ResourceListWaveTable = NULL;
        }
        if (*ResourceListUart)
        {
            (*ResourceListUart)->Release();
            *ResourceListUart = NULL;
        }
        if (*ResourceListFmSynth)
        {
            (*ResourceListFmSynth)->Release();
            *ResourceListFmSynth = NULL;
        }
        if (*ResourceListAdapter)
        {
            (*ResourceListAdapter)->Release();
            *ResourceListAdapter = NULL;
        }
    }

    return ntStatus;
}

#pragma code_seg("PAGE")
/*****************************************************************************
 * AdapterDispatchCreate()
 *****************************************************************************
 * Accepts opens targeting the \WDMHDA probe reference string; forwards all
 * other creates (e.g. \Wave, \Topology) to PortCls.
 */
extern "C"
NTSTATUS
AdapterDispatchCreate
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
)
{
    PAGED_CODE();

    ASSERT(pDeviceObject);
    ASSERT(pIrp);

    PIO_STACK_LOCATION pIrpStack = IoGetCurrentIrpStackLocation(pIrp);
    if (pIrpStack->FileObject != NULL) {
        UNICODE_STRING probeName;
        RtlInitUnicodeString(&probeName, L"\\WDMHDA");
        if (RtlEqualUnicodeString(&pIrpStack->FileObject->FileName, &probeName, TRUE)) {
            pIrpStack->FileObject->FsContext = WDMHDA_PROBE_FSCONTEXT;
            pIrp->IoStatus.Status = STATUS_SUCCESS;
            pIrp->IoStatus.Information = 0;
            IoCompleteRequest(pIrp, IO_NO_INCREMENT);
            return STATUS_SUCCESS;
        }
    }

    return PcDispatchIrp(pDeviceObject, pIrp);
}

/*****************************************************************************
 * AdapterDispatchClose()
 *****************************************************************************
 * Completes closes for handles opened on the \WDMHDA probe interface;
 * forwards all other closes to PortCls.
 */
extern "C"
NTSTATUS
AdapterDispatchClose
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
)
{
    PAGED_CODE();

    ASSERT(pDeviceObject);
    ASSERT(pIrp);

    PIO_STACK_LOCATION pIrpStack = IoGetCurrentIrpStackLocation(pIrp);
    if (pIrpStack->FileObject != NULL &&
        pIrpStack->FileObject->FsContext == WDMHDA_PROBE_FSCONTEXT) {
        pIrp->IoStatus.Status = STATUS_SUCCESS;
        pIrp->IoStatus.Information = 0;
        IoCompleteRequest(pIrp, IO_NO_INCREMENT);
        return STATUS_SUCCESS;
    }

    return PcDispatchIrp(pDeviceObject, pIrp);
}

/*****************************************************************************
 * AdapterDispatchDeviceControl()
 *****************************************************************************
 * Intercepts IOCTL_AZALIABUS_SENDVERBS for user-mode codec probing and
 * forwards all other device control IRPs to PortCls.
 */
extern "C"
NTSTATUS
AdapterDispatchDeviceControl
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
)
{
    PAGED_CODE();

    ASSERT(pDeviceObject);
    ASSERT(pIrp);

    PIO_STACK_LOCATION pIrpStack = IoGetCurrentIrpStackLocation(pIrp);
    if (pIrpStack->Parameters.DeviceIoControl.IoControlCode != IOCTL_AZALIABUS_SENDVERBS) {
        return PcDispatchIrp(pDeviceObject, pIrp);
    }

    NTSTATUS ntStatus = STATUS_SUCCESS;
    ULONG info = 0;

    PADAPTERCOMMON pAdapterCommon = NULL;
    if (pDeviceObject->DeviceExtension != NULL) {
        pAdapterCommon = ADAPTER_COMMON_SLOT(pDeviceObject);
    }

    if (pAdapterCommon == NULL) {
        ntStatus = STATUS_DEVICE_NOT_READY;
        goto Complete;
    }

    {
        ULONG inLen  = pIrpStack->Parameters.DeviceIoControl.InputBufferLength;
        ULONG outLen = pIrpStack->Parameters.DeviceIoControl.OutputBufferLength;
        ULONG headerIn  = FIELD_OFFSET(UserModeCodecCommandPacket, Command);
        ULONG headerOut = FIELD_OFFSET(UserModeCodecResponsePacket, Response);

        if (inLen < headerIn) {
            ntStatus = STATUS_BUFFER_TOO_SMALL;
            goto Complete;
        }

        UserModeCodecCommandPacket* inPkt =
            (UserModeCodecCommandPacket*)pIrp->AssociatedIrp.SystemBuffer;
        if (inPkt == NULL) {
            ntStatus = STATUS_INVALID_PARAMETER;
            goto Complete;
        }

        ULONG numCommands = inPkt->NumCommands;
        if (numCommands == 0 || numCommands > WDMHDA_MAX_USER_VERBS) {
            ntStatus = STATUS_INVALID_PARAMETER;
            goto Complete;
        }

        ULONG inRequired  = headerIn  + (numCommands * sizeof(AzCorbEntry));
        ULONG outRequired = headerOut + (numCommands * sizeof(AzRirbEntry));

        if (inLen < inRequired || outLen < outRequired) {
            ntStatus = STATUS_BUFFER_TOO_SMALL;
            goto Complete;
        }

        // Copy input verbs out before writing responses into SystemBuffer (METHOD_BUFFERED)
        PULONG verbCopy = (PULONG)ExAllocatePoolWithTag(
            PagedPool, numCommands * sizeof(ULONG), 'vbrU');
        if (verbCopy == NULL) {
            ntStatus = STATUS_INSUFFICIENT_RESOURCES;
            goto Complete;
        }

        ULONG i;
        for (i = 0; i < numCommands; i++) {
            verbCopy[i] = (ULONG)inPkt->Command[i];
        }

        UserModeCodecResponsePacket* outPkt =
            (UserModeCodecResponsePacket*)pIrp->AssociatedIrp.SystemBuffer;
        RtlZeroMemory(outPkt, outRequired);
        outPkt->NumResponses = numCommands;

        for (i = 0; i < numCommands; i++) {
            ULONG resp = pAdapterCommon->hda_send_raw_verb(verbCopy[i]);
            outPkt->Response[i].Response = resp;
            outPkt->Response[i].Sdi = (verbCopy[i] >> 28) & 0x0F;
            outPkt->Response[i].Valid = 1;
        }

        ExFreePool(verbCopy);
        info = outRequired;
        ntStatus = STATUS_SUCCESS;
    }

Complete:
    pIrp->IoStatus.Status = ntStatus;
    pIrp->IoStatus.Information = info;
    IoCompleteRequest(pIrp, IO_NO_INCREMENT);
    return ntStatus;
}

#ifdef DO_RESOURCE_FILTERING

#pragma code_seg("PAGE")
/*****************************************************************************
 * AdapterDispatchPnp()
 *****************************************************************************/
extern "C"
NTSTATUS
AdapterDispatchPnp
(
    IN      PDEVICE_OBJECT  pDeviceObject,
    IN      PIRP            pIrp
)
{
    PAGED_CODE();

    ASSERT(pDeviceObject);
    ASSERT(pIrp);

    NTSTATUS ntStatus = STATUS_SUCCESS;

    PIO_STACK_LOCATION pIrpStack = IoGetCurrentIrpStackLocation(pIrp);

    if (pIrpStack->MinorFunction == IRP_MN_FILTER_RESOURCE_REQUIREMENTS)
    {
        _DbgPrintF(DEBUGLVL_VERBOSE,("[AdapterDispatchPnp] - IRP_MN_FILTER_RESOURCE_REQUIREMENTS"));
        pIrp->IoStatus.Status = ntStatus;
    }

    ntStatus = PcDispatchIrp( pDeviceObject, pIrp );

    return ntStatus;
}

#endif

#pragma code_seg()

/*****************************************************************************
 * _purecall()
 *****************************************************************************/
int __cdecl
_purecall( void )
{
    ASSERT( !"Pure virtual function called" );
    return 0;
}